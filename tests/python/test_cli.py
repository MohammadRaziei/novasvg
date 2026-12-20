"""The native CLI as the Python package ships it: it is found, and its JSON output is JSON."""
import json
import os
import subprocess
import sys

import pytest

import novasvg_cli

SVG = (
    '<svg xmlns="http://www.w3.org/2000/svg" width="40" height="20">'
    '<path id="a&quot;b" fill="red" d="M0 0H10V10H0Z"/><path d="M20 0H30V10H20Z"/></svg>'
)


@pytest.fixture(scope="module")
def cli():
    return str(novasvg_cli.binary_path())


@pytest.fixture()
def svg(tmp_path):
    path = tmp_path / "in.svg"
    path.write_text(SVG, encoding="utf-8")
    return path


def run(cli, *args):
    # Windows has no rpath: the binary finds stb.dll only through PATH, which novasvg_cli puts the libstb directory on.
    return subprocess.run([cli, *map(str, args)], capture_output=True, text=True, check=True, env=novasvg_cli._cli_environment()).stdout


def test_info_json_is_valid(cli, svg):
    info = json.loads(run(cli, "info", svg, "--json"))
    assert info["width"] == 40 and info["height"] == 20
    assert info["file"] == str(svg)


def test_query_json_is_valid_and_escaped(cli, svg):
    result = json.loads(run(cli, "query", "path", svg, "--json"))
    assert result["count"] == 2
    first = result["elements"][0]
    assert first["attributes"]["id"] == 'a"b'
    assert set(first["global_bbox"]) == {"x", "y", "width", "height"}


def test_batch_converts_every_svg(cli, svg, tmp_path):
    out = tmp_path / "out"
    run(cli, "batch", svg.parent, out)
    assert (out / "in.png").exists()


def test_pdf_output_is_a_pdf_not_a_renamed_png(cli, svg, tmp_path):
    out = tmp_path / "out.pdf"
    run(cli, svg, "-o", out)
    assert out.read_bytes().startswith(b"%PDF-")


def test_png_output_is_still_a_png(cli, svg, tmp_path):
    out = tmp_path / "out.png"
    run(cli, svg, "-o", out)
    assert out.read_bytes().startswith(b"\x89PNG")


def test_query_rejects_a_selector_that_is_not_one(cli, svg):
    result = subprocess.run([cli, "query", "[[", str(svg)], capture_output=True, text=True, env=novasvg_cli._cli_environment())
    assert result.returncode != 0
    assert "selector" in result.stderr.lower()
    # ... and one that is valid but matches nothing still succeeds.
    assert json.loads(run(cli, "query", "circle", svg, "--json"))["count"] == 0


def test_cli_environment_puts_libstb_on_path_on_windows_only():
    pytest.importorskip("libstb")
    lib = novasvg_cli._libstb_lib_dir()
    assert lib is not None and lib.is_dir()
    windows = novasvg_cli._cli_environment("win32")
    assert windows["PATH"].split(os.pathsep)[0] == str(lib)
    assert windows["PATH"].split(os.pathsep)[1:] == os.environ.get("PATH", "").split(os.pathsep)
    assert novasvg_cli._cli_environment("linux") == os.environ


@pytest.mark.parametrize("has_add_dll_directory", [
    True,
    pytest.param(False, marks=pytest.mark.skipif(sys.platform == "win32", reason="Windows cannot find stb.dll without registering its directory")),
])
def test_import_registers_the_libstb_dll_directory_only_where_there_is_one(has_add_dll_directory):
    """
    Where os.add_dll_directory exists (Windows, which has no rpath) `import novasvg` registers the directory of stb.dll, found on
    sys.path (libstb, which it imports, registers the same one); elsewhere nothing is registered. It imports the Python module of libstb in both
    cases: Image, Matrix and Color are its classes.
    """
    lib = novasvg_cli._libstb_lib_dir()
    if lib is None:
        pytest.skip("libstb is not installed")
    code = ("import os, sys\n"
            "registered = []\n"
            + ("real = getattr(os, 'add_dll_directory', None)\n"
               "os.add_dll_directory = lambda path: (registered.append(path), real(path) if real else None)[1]\n"
               if has_add_dll_directory else
               "if hasattr(os, 'add_dll_directory'): del os.add_dll_directory\n")
            + "import novasvg\n"
            + "import json\n"
            + "print(json.dumps([registered, 'libstb' in sys.modules]))")
    out = subprocess.run([sys.executable, "-c", code], capture_output=True, text=True, check=True)
    registered, libstb_imported = json.loads(out.stdout)
    assert libstb_imported is True
    if has_add_dll_directory:
        # The directory of stb.dll is registered (by novasvg, and by libstb's own package, which `import novasvg` imports). A wheel
        # repaired by delvewheel registers its own "<name>.libs" too: that is not what this tests, so the others are not looked at.
        assert os.path.normcase(os.path.realpath(lib)) in {os.path.normcase(os.path.realpath(p)) for p in registered}
    else:
        assert registered == []


def test_no_system_fonts_is_a_global_option(cli, svg, tmp_path):
    assert "--no-system-fonts" in run(cli, "--help")
    out = tmp_path / "out.png"
    run(cli, "--no-system-fonts", svg, "-o", out)           # the implicit convert
    assert out.stat().st_size > 0
    assert json.loads(run(cli, "--no-system-fonts", "info", svg, "--json"))["width"] == 40   # ahead of a subcommand



def test_the_executable_alone_says_where_the_python_commands_are(cli):
    # The launcher handles `py` before the executable starts; the executable of an SDK install has no Python, and says so (httpp ADR-0126).
    result = subprocess.run([cli, "py", "--help"], capture_output=True, text=True, env=novasvg_cli._cli_environment())
    assert result.returncode == 2
    assert "only exist in the Python install" in result.stderr


def _status(cli, *args):
    return subprocess.run([cli, *map(str, args)], capture_output=True, text=True, env=novasvg_cli._cli_environment())


@pytest.mark.parametrize("args", [["no-such-file.svg"], ["--no-such-option"], ["info"]])
def test_every_usage_error_is_exit_code_2(cli, args):
    # A file that does not exist, an option that is not known and a missing argument are all one answer: 2 (not the parser's 105, 109, ...).
    assert _status(cli, *args).returncode == 2


def test_help_and_version_are_exit_code_0(cli):
    assert _status(cli, "--help").returncode == 0
    assert _status(cli, "--version").returncode == 0


def test_a_scaled_size_is_rounded_up_like_every_other_size(cli, tmp_path):
    from PIL import Image

    wide = tmp_path / "wide.svg"
    wide.write_text('<svg xmlns="http://www.w3.org/2000/svg" width="100.5" height="40"><rect width="9" height="9"/></svg>')
    out = tmp_path / "wide.png"
    result = _status(cli, wide, "-s", "1.5", "-o", out)
    assert result.returncode == 0, result.stderr
    assert "Output size: 151x60px" in result.stdout  # a cast to int said 150
    with Image.open(out) as image:
        assert image.size == (151, 60)
