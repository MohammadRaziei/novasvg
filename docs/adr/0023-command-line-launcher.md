# ADR-0023: The `novasvg` command: one native executable inside the package, started by a launcher next to it

**Status:** Accepted. Implemented. Points 4 and 5 and the two rejected alternatives about `py` and `novasvg-cli` are superseded by [ADR-0024](0024-py-namespace-and-the-old-cli-retired.md). The strategy is that of httpp (its ADR-0041).
**Date:** 2026-12-19
**Deciders:** Mohammad Raziei (maintainer).

## Context

The pip package had two commands. `novasvg` was a Python program (`novasvg.__main__:main`, argparse) with the subcommands `install` and
`cli` and a few options that print paths; `novasvg-cli` ran the native executable. So `novasvg in.svg`, which the README and the
install guide show, failed with `invalid choice` after `pip install novasvg`, and the same program had a different name depending on how
it was installed. Starting `novasvg` also imported the package (the extension, and libstb with it) to run a program that does not need
it. The executable sat in `novasvg/bin`, and the path options printed directories that did not exist.

## Decision

1. **One command, `novasvg`.** `novasvg ARGS` is the native executable (`novasvg_cli` target, `OUTPUT_NAME novasvg`) with the same
   arguments, in a wheel and in a source build. The commands (`convert`, `info`, `query`, `batch`) exist only in C++, once.
2. **The executable is in the package, in the shape of an SDK prefix:** `novasvg/sdk/bin/novasvg` (`novasvg.exe`), next to
   `novasvg/sdk/{include,lib}`. Its runpath is `$ORIGIN/../../../libstb/sdk/lib` (the libstb wheel is in site-packages).
3. **A launcher starts it:** `src/bindings/python/novasvg_cli.py`, installed as a module next to the package, **not** inside it
   (a module inside would make Python import `novasvg/__init__` first). Stdlib only. It restores a lost execute bit, then replaces
   itself with the executable (`os.execve`; a child process on Windows, with the directory of libstb on `PATH`, as Windows has no rpath).
   `python -m novasvg ARGS` calls the same `main`. `[project.scripts]`: `novasvg = "novasvg_cli:main"`.
4. **The options that print a location** (`--include-dir`, `--lib-dir`, `--cmake-dir`, `--header-path`, `--binary-path`, and the old
   spellings `--include-path`, `--cmake-path`) are answered by the launcher from where it is installed. They need no executable and no import.
5. **Compatibility:** `novasvg cli ARGS` and `novasvg-cli` (a second script for the same `main`) still work. `novasvg.native_cli`
   stays as the Python API (`novasvg_cli_path()`, `run()`, which runs a child process and exits with its status).

## Rejected alternatives

- **Keep the Python `novasvg` and forward unknown arguments to the executable.** The argparse layer has to import the package, and
  it keeps a second grammar that has to agree with the CLI11 one in C++.
- **A `py` namespace for Python commands (httpp has `httpp py run`).** novasvg has no command that needs Python: the only Python
  commands were `install`, which printed success and did nothing, and the path options, which need no import. `install` is removed.
- **Drop `novasvg-cli` and `novasvg cli`.** Scripts that use them exist, and the cost of keeping them is one line.

## Consequences

- Breaking, but only for things that did not work: `novasvg install ...` is gone; the launcher's own `--log-level` is gone (the
  executable has one). The executable moved from `novasvg/bin` to `novasvg/sdk/bin`; code that used `native_cli.novasvg_cli_path()` is not affected.
- Starting a command costs one Python start before the `exec`, and no import of the extension.
- A test checks that the launcher does not import `novasvg` or `libstb`.
- Verified (Linux x86_64, Python 3.12): a wheel built from this tree, installed in a clean virtual environment: `novasvg --version`,
  `novasvg in.svg`, `info`, `query` (also `--json`, and a bad selector gives status 1), `cli query`, `novasvg-cli query`, `python -m novasvg`,
  and every path option prints something that exists. The Python test suite: 548 passed, 1 skipped (`pypdf` missing).
- Not verified: Windows (`subprocess.call`, `PATH` for stb.dll) and macOS (`@loader_path/../../../libstb/sdk/lib`, `delocate`),
  `auditwheel repair` on an executable under `novasvg/sdk/bin`.
