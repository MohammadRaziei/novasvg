"""The `novasvg` command: a launcher next to the package that runs the native executable (the same strategy as httpp)."""
import os
import subprocess
import sys

import pytest

import novasvg
import novasvg_cli
from novasvg import native_cli

SVG = (
    '<svg xmlns="http://www.w3.org/2000/svg" width="40" height="20">'
    '<rect id="r" fill="red" width="10" height="10"/><circle cx="25" cy="10" r="5"/></svg>'
)


@pytest.fixture()
def svg(tmp_path):
    path = tmp_path / "in.svg"
    path.write_text(SVG, encoding="utf-8")
    return path


def launcher(*args, **kwargs):
    """`python -m novasvg ARGS`, which is `novasvg_cli.main` in a fresh interpreter (on POSIX it execs the executable)."""
    return subprocess.run([sys.executable, "-m", "novasvg", *map(str, args)],
                          capture_output=True, text=True, env=native_cli._cli_environment(), **kwargs)


def test_the_launcher_does_not_import_the_package():
    # The reason it is a module next to the package: starting a native command must not import the extension (and libstb).
    code = "import sys, novasvg_cli; sys.exit(0 if 'novasvg' not in sys.modules and 'libstb' not in sys.modules else 1)"
    assert subprocess.run([sys.executable, "-c", code]).returncode == 0


def test_the_executable_is_in_the_sdk_folder_of_the_package():
    assert novasvg_cli.binary_path() == novasvg_cli.sdk_dir() / "bin" / ("novasvg.exe" if os.name == "nt" else "novasvg")
    assert novasvg_cli.binary_path().is_file()
    assert novasvg_cli.sdk_dir() == novasvg_cli.package_dir() / "sdk"
    assert native_cli.novasvg_cli_path() == novasvg_cli.binary_path()


@pytest.mark.parametrize("option, expected", [
    ("--include-dir", novasvg.get_include_dir),
    ("--include-path", novasvg.get_include_dir),
    ("--lib-dir", novasvg.get_lib_dir),
    ("--cmake-dir", novasvg.get_cmake_dir),
    ("--cmake-path", novasvg.get_cmake_dir),
])
def test_path_options_agree_with_the_python_functions(option, expected):
    result = launcher(option)
    assert result.returncode == 0, result.stderr
    assert result.stdout.strip() == expected()


def test_path_options_point_at_things_that_exist():
    # They used to print directories that did not exist.
    for option in ("--include-dir", "--lib-dir", "--cmake-dir", "--header-path", "--binary-path"):
        printed = launcher(option).stdout.strip()
        assert os.path.exists(printed), (option, printed)


def test_every_command_of_the_executable_works_through_the_launcher(svg, tmp_path):
    out = tmp_path / "out.png"
    assert launcher(svg, "-o", out).returncode == 0          # the default command: `novasvg in.svg -o out.png`
    assert out.read_bytes()[:8] == b"\x89PNG\r\n\x1a\n"
    info = launcher("info", svg, "--json")
    assert info.returncode == 0, info.stderr
    assert launcher("query", "rect", svg).returncode == 0
    assert launcher("--version").stdout.strip() != ""


def test_the_old_cli_subcommand_still_works(svg):
    old = launcher("cli", "query", "rect", svg)
    new = launcher("query", "rect", svg)
    assert old.returncode == new.returncode == 0
    assert old.stdout == new.stdout


def test_the_exit_status_of_the_executable_is_the_status_of_the_command(svg):
    assert launcher("query", "[[", svg).returncode == 1       # a selector that is not one
    assert launcher("--no-such-option").returncode != 0


def test_a_missing_executable_is_an_error_message_not_a_traceback(monkeypatch, capsys, tmp_path):
    monkeypatch.setattr(novasvg_cli, "binary_path", lambda: tmp_path / "nope")
    assert novasvg_cli.main(["--version"]) == 1
    err = capsys.readouterr().err
    assert "native executable is missing" in err and "Traceback" not in err


def test_a_lost_execute_bit_is_restored(tmp_path):
    if os.name == "nt":
        pytest.skip("Windows has no execute bits")
    exe = tmp_path / "novasvg"
    exe.write_text("#!/bin/sh\n")
    exe.chmod(0o644)
    novasvg_cli.ensure_executable(exe)
    assert os.access(exe, os.X_OK)
