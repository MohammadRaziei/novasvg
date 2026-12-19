"""The `novasvg` command: finds the native executable inside the package and runs it.

The commands without Python (convert, info, query, batch, --version, ...) are the executable `novasvg/sdk/bin/novasvg` (`novasvg.exe` on
Windows), built from src/cli/novasvg_cli.cpp. This launcher runs it with `subprocess.call` (the same on every platform) and returns its exit code.
`novasvg py ...` is the Python half and runs in this process: `novasvg py path` prints where the parts of the installation are (`--include-dir`, `--lib-dir`, `--cmake-dir`, `--header-path`, `--binary-path`), answered from the location of this file with no executable.
`python -m novasvg ARGS` calls `main` here, so it is the same program (the strategy of httpp, ADR-0041). Stdlib only.

This module sits next to the `novasvg` package in site-packages, not inside it, on purpose: a module inside the package would make Python
import `novasvg/__init__` (the compiled extension, and libstb with it) before this code runs, to start a program that does not need it.
Do not import `novasvg` at the top of this file.
"""

import importlib.util
import os
import stat
import subprocess
import sys
from pathlib import Path

_EXE_NAME = "novasvg.exe" if os.name == "nt" else "novasvg"


def package_dir():
    """The `novasvg` package next to this module. No `resolve()`: on Windows it returns the case the disk has (`Lib`), not the one of sys.path (`lib`)."""
    return Path(__file__).parent / "novasvg"


def sdk_dir():
    """The C++ SDK of the wheel: <package>/sdk/{bin,include,lib}."""
    return package_dir() / "sdk"


def binary_path():
    """Where the native executable is in this installation (it may be missing: a build with -DNOVA_BUILD_CLI=OFF)."""
    return sdk_dir() / "bin" / _EXE_NAME


# What `novasvg py path --<flag>` prints. Functions, so that nothing is looked up before it is asked for.
_PATHS = {
    "include-dir": ("include", lambda: sdk_dir() / "include"),
    "lib-dir": ("lib", lambda: sdk_dir() / "lib"),
    "cmake-dir": ("cmake", lambda: sdk_dir() / "lib" / "cmake" / "novasvg"),
    "header-path": ("header", lambda: sdk_dir() / "include" / "nova" / "svg" / "svg.h"),
    "binary-path": ("binary", binary_path),
}


def _libstb_lib_dir():
    """Directory with the shared library of the installed libstb package (<package>/sdk/lib), or None. Does not import libstb."""
    spec = importlib.util.find_spec("libstb")
    if spec is None or not spec.submodule_search_locations:
        return None
    lib = Path(next(iter(spec.submodule_search_locations))) / "sdk" / "lib"
    return lib if lib.is_dir() else None


def _cli_environment(platform=sys.platform):
    """
    Environment for the executable. Windows has no rpath: the executable finds stb.dll only next to itself or on PATH, so the
    directory of the libstb package goes in front of PATH there. Elsewhere the executable's runpath finds libstb.
    """
    env = os.environ.copy()
    if platform == "win32":
        lib = _libstb_lib_dir()
        if lib is not None:
            env["PATH"] = str(lib) + os.pathsep + env.get("PATH", "")
    return env


def ensure_executable(path):
    """Give the file its execute bits if an installer dropped them (a wheel does not always keep file modes). Raises OSError if it cannot."""
    if os.name == "nt" or os.access(path, os.X_OK):
        return
    path.chmod(path.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)


def run_native(args):
    """Run `novasvg/sdk/bin/novasvg ARGS...` and return its exit code."""
    exe = binary_path()
    if not exe.is_file():
        print(f"novasvg: error: the native executable is missing ({exe}); reinstall novasvg, or build it without -DNOVA_BUILD_CLI=OFF", file=sys.stderr)
        return 1
    try:
        ensure_executable(exe)
    except OSError as e:
        print(f"novasvg: error: {exe} is not executable and cannot be made so ({e})", file=sys.stderr)
        return 1

    sys.stdout.flush()
    sys.stderr.flush()
    try:
        return subprocess.call([str(exe), *args], env=_cli_environment())
    except KeyboardInterrupt:
        return 130  # the usual status of a process ended by SIGINT
    except OSError as e:
        print(f"novasvg: error: cannot start {exe} ({e})", file=sys.stderr)
        return 1


def py_main(argv):
    """The Python commands, the arguments after `py`. ponytail: only `path`, which needs no import, so it lives here and not in
    novasvg/__main__.py as httpp's does; a command that needs the package goes there (`from novasvg.__main__ import py_main`)."""
    import argparse  # here, not at the top: a native command does not pay for it

    flags = argparse.ArgumentParser(add_help=False)
    for flag, (label, _) in _PATHS.items():
        flags.add_argument(f"--{flag}", action="store_true", help=f"Print the {label} location and exit.")
    parser = argparse.ArgumentParser(prog="novasvg py", parents=[flags], description="novasvg Python commands: where the SDK of this "
                                     "installation is. The native commands (convert, info, query, batch) are `novasvg info` etc., without `py`.")
    parser.add_subparsers(dest="command").add_parser("path", parents=[flags], help="Print the locations (also as top-level flags: `novasvg py --cmake-dir`).")
    args = vars(parser.parse_args(argv))
    chosen = [flag for flag in _PATHS if args[flag.replace("-", "_")]]
    if not chosen and args["command"] is None:
        parser.print_usage(sys.stderr)
        return 2
    if chosen:
        for flag in chosen:
            print(_PATHS[flag][1]())
    else:  # `path` with no flag: all of them, labeled
        for label, where in _PATHS.values():
            print(f"{label + ':':<8} {where()}")
    return 0


def main(argv=None):
    argv = sys.argv[1:] if argv is None else list(argv)
    if argv and argv[0] == "py":
        return py_main(argv[1:])
    return run_native(argv)


if __name__ == "__main__":
    sys.exit(main())
