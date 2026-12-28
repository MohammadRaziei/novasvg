# ADR-0024: `novasvg py ...` is the Python half of the command; the old CLI forms are retired

**Status:** Accepted. Implemented. Supersedes points 4 and 5 of ADR-0023 and its two rejected alternatives about `py` and about dropping `novasvg-cli`. The strategy is that of httpp (its ADR-0041 and ADR-0126).
**Date:** 2026-12-19
**Deciders:** Mohammad Raziei (maintainer).

## Context

ADR-0023 made `novasvg` one command: the native executable, started by a launcher. It kept three leftovers: the options that print a
location (`novasvg --cmake-dir` and the rest) were answered by the launcher in the middle of the native grammar; `novasvg cli ARGS` and the
script `novasvg-cli` still worked; and `novasvg.native_cli` stayed as a second Python entry to the same executable. httpp has the cleaner
shape: native commands are plain, and everything that needs Python goes behind `py` (`httpp py run`, `httpp py path`), so there is no
Python option mixed into the native grammar, and a user can tell by the word `py` what needs the pip install.

## Decision

1. **`novasvg py ...` is the Python half.** Today that is `novasvg py path`, and the same flags without `path`: `novasvg py --cmake-dir`.
   Flags: `--include-dir`, `--lib-dir`, `--cmake-dir`, `--header-path`, `--binary-path`. `path` without a flag prints every location, labeled.
   The code is `py_main` in the launcher `novasvg_cli.py` (argparse, stdlib only, imported only for `py`), not in `novasvg/__main__.py` as in
   httpp: the only command needs no import of the package, and the launcher must not import it (a test checks that).
2. **The native commands are unchanged:** `novasvg in.svg`, `convert`, `info`, `query`, `batch`, `--version`.
3. **The old spellings are retired, with no hint:** `novasvg --include-dir` and the other path flags without `py`, `novasvg cli ARGS`, the script `novasvg-cli`,
   the aliases `--include-path` and `--cmake-path`, and the module `novasvg.native_cli` (`novasvg_cli_path()`, `run()`). `python -m novasvg ARGS` is still the
   same program as the command, so `python -m novasvg py --cmake-dir` replaces `python -m novasvg --cmake-dir`.
4. **The native executable does not start Python.** For `py` it answers on standard error `the py commands (path) only exist in the
   Python install: run `pip install novasvg` to enable them` and exits with 2; `py` is listed in `--help` for that reason.
5. **The launcher always runs the executable with `subprocess.call`** and returns its status (130 on Ctrl+C), also on POSIX: it no longer
   replaces itself with `os.execve` (ADR-0023 point 3). One code path on every platform; the cost is a Python process that waits for the command, which is negligible next to an SVG render.
6. **Tests** use `novasvg_cli` where they used `native_cli` (`binary_path()`, `_cli_environment()`, `_libstb_lib_dir()`).

## Rejected alternatives

- **Keep the path flags at top level beside `py`.** Two spellings of the same thing, and Python options inside the CLI11 grammar again.
- **Keep `novasvg-cli` and `novasvg cli` for old scripts.** ADR-0023 kept them for that reason. They only ever existed in a wheel that is not released
  yet (0.12.0 has no SDK and no unified command), so the scripts that use them are few, and the launcher no longer carries a prefix to strip.
- **Keep `native_cli.run()` for Python programs that want the exit code.** `subprocess.run(["novasvg", ...])` or `novasvg_cli.binary_path()` do it
  without a second API.

## Consequences

- Breaking for anything that called `novasvg --cmake-dir`, `python -m novasvg --cmake-dir` (CMake `execute_process`, connective-style
  `cmake_dir_command`), `novasvg cli`, `novasvg-cli` or `novasvg.native_cli`: they fail as an unknown option, command or import. The docs and the CHANGELOG say so.
- `python -m novasvg py ...` imports the package first (Python runs `novasvg/__init__` before `__main__`); the `novasvg` console script does not.
