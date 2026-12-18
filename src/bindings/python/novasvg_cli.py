"""The `novasvg` command: finds the native executable inside the package and runs it.

Every command (convert, info, query, batch, --version, ...) is the executable `novasvg/sdk/bin/novasvg` (`novasvg.exe` on
Windows), built from src/cli/novasvg_cli.cpp. On POSIX this launcher replaces itself with it (`exec`), so nothing of Python is left
running. `python -m novasvg ARGS` calls `main` here, so it is the same program. Stdlib only.

The only options handled here are those that print where a part of the installation is (`--include-dir`, `--lib-dir`,
`--cmake-dir`, `--binary-path`, `--header-path`): they answer from the location of this file and need no executable.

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
    """The `novasvg` package next to this module."""
    return Path(__file__).resolve().parent / "novasvg"


def sdk_dir():
    """The C++ SDK of the wheel: <package>/sdk/{bin,include,lib}."""
    return package_dir() / "sdk"


def binary_path():
    """Where the native executable is in this installation (it may be missing: a build with -DNOVA_BUILD_CLI=OFF)."""
    return sdk_dir() / "bin" / _EXE_NAME


# What `novasvg --<option>` prints. A function, so that nothing is looked up before it is asked for.
_PATH_OPTIONS = {
    "--include-dir": lambda: sdk_dir() / "include",
    "--include-path": lambda: sdk_dir() / "include",
    "--header-path": lambda: sdk_dir() / "include" / "nova" / "svg" / "svg.h",
    "--lib-dir": lambda: sdk_dir() / "lib",
    "--cmake-dir": lambda: sdk_dir() / "lib" / "cmake" / "novasvg",
    "--cmake-path": lambda: sdk_dir() / "lib" / "cmake" / "novasvg",
    "--binary-path": binary_path,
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
    """Run `novasvg/sdk/bin/novasvg ARGS...`. On POSIX it does not return unless the program could not be started; on Windows it returns its exit code."""
    exe = binary_path()
    if not exe.is_file():
        print(f"novasvg: error: the native executable is missing ({exe}); reinstall novasvg, or build it without -DNOVA_BUILD_CLI=OFF", file=sys.stderr)
        return 1
    try:
        ensure_executable(exe)
    except OSError as e:
        print(f"novasvg: error: {exe} is not executable and cannot be made so ({e})", file=sys.stderr)
        return 1

    env = _cli_environment()
    sys.stdout.flush()
    sys.stderr.flush()
    argv = [str(exe), *args]
    if os.name == "nt":
        try:
            return subprocess.call(argv, env=env)
        except KeyboardInterrupt:
            return 130  # the usual status of a process ended by SIGINT
        except OSError as e:
            print(f"novasvg: error: cannot start {exe} ({e})", file=sys.stderr)
            return 1
    try:
        os.execve(str(exe), argv, env)
    except OSError as e:
        print(f"novasvg: error: cannot start {exe} ({e})", file=sys.stderr)
        return 1


def main(argv=None):
    argv = sys.argv[1:] if argv is None else list(argv)
    if len(argv) == 1 and argv[0] in _PATH_OPTIONS:
        print(_PATH_OPTIONS[argv[0]]())
        return 0
    # `novasvg cli ARGS` was how the pip package ran the executable (and is what `novasvg-cli` was): it still works.
    if argv and argv[0] == "cli":
        argv = argv[1:]
    return run_native(argv)


if __name__ == "__main__":
    sys.exit(main())
