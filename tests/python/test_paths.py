"""Every file argument of novasvg takes a str, a bytes or an os.PathLike (a pathlib.Path), like libstb's (ADR-0005 of libstb): the binding
converts it to the stb::path that the C++ API takes. Before, a pathlib.Path was a TypeError."""

import shutil
from pathlib import Path

import novasvg
import pytest

DATA = Path(__file__).resolve().parents[2] / "data"
FONT = next((DATA / "fonts").glob("*.ttf"))


def as_str(p):
    return str(p)


def as_bytes(p):
    return str(p).encode()


@pytest.mark.parametrize("convert", [Path, as_str, as_bytes], ids=["Path", "str", "bytes"])
def test_load_from_file_takes_any_path(convert):
    doc = novasvg.Document.load_file(convert(DATA / "circle.svg"))
    assert doc is not None and doc.width == 80


def test_load_from_file_names_the_argument_path():
    assert novasvg.Document.load_file(path=DATA / "circle.svg") is not None


def test_a_missing_file_is_an_oserror_that_names_it(tmp_path):
    with pytest.raises(OSError, match="nope.svg"):
        novasvg.Document.load_file(tmp_path / "nope.svg")


def test_a_non_ascii_file_name_loads(tmp_path):
    name = tmp_path / "données-ü-图.svg"
    shutil.copy(DATA / "circle.svg", name)
    assert novasvg.Document.load_file(name) is not None


def test_save_pdf_takes_a_path(tmp_path):
    doc = novasvg.Document.load_file(DATA / "circle.svg")
    out = tmp_path / "círculo.pdf"
    assert doc.save_pdf(out) is True
    assert out.read_bytes().startswith(b"%PDF")
    assert doc.save_pdf(path=str(tmp_path / "b.pdf")) is True


def test_add_font_file_takes_a_path():
    assert novasvg.fonts.add_font_file(FONT) > 0
    assert novasvg.fonts.add_font_file(str(FONT)) > 0
    assert novasvg.fonts.add_font_file(FONT.parent / "no-such-file.ttf") == 0
