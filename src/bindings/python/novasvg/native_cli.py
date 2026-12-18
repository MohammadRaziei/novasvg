"""Compatibility layer. The `novasvg` command is the top-level module `novasvg_cli` (next to this package, not in it): see its docstring.

What stays here is the Python API that existed before: find the executable, and run it in a child process and exit with its status
(the command itself replaces its process with the executable instead, so a Python program that wants the exit code uses this).
"""

import subprocess
import sys

import novasvg_cli as _launcher

_libstb_lib_dir = _launcher._libstb_lib_dir
_cli_environment = _launcher._cli_environment


def novasvg_cli_path():
    """
    The native executable (novasvg/sdk/bin/novasvg, novasvg.exe on Windows), with its execute bits restored on Unix if an
    installer dropped them. Exits with status 1 and a message if it is not there.
    """
    path = _launcher.binary_path()
    if not path.is_file():
        sys.stderr.write(f"Error: CLI binary not found at expected location: {path}\n")
        sys.exit(1)
    try:
        _launcher.ensure_executable(path)
    except OSError as e:
        sys.stderr.write(f"Warning: Could not set executable permissions: {e}\n")
    return path


def run(args=None):
    """Run the executable with `args` (default: sys.argv[1:]) in a child process and exit with its status."""
    args = sys.argv[1:] if args is None else list(args)
    binary = novasvg_cli_path()
    try:
        result = subprocess.run([str(binary), *args], check=False, env=_cli_environment())
        sys.exit(result.returncode)
    except OSError as e:
        sys.stderr.write(f"Error executing binary: {e}\n")
        sys.exit(1)
    except KeyboardInterrupt:
        sys.exit(130)


if __name__ == "__main__":
    run()
