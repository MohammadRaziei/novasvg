"""Every file argument of novasvg takes a str, a bytes or an os.PathLike (a pathlib.Path), like libstb's (ADR-0005 of libstb): the binding
converts it to the stb::path that the C++ API takes. Before, a pathlib.Path was a TypeError."""

import shutil
from pathlib import Path

import novasvg
import pytest

DATA = Path(__file__).resolve().parents[2] / "data"
FONT = next((DATA / "fonts").glob("*.ttf"))
MAGIC = {"png": b"\x89PNG", "jpg": b"\xff\xd8", "bmp": b"BM"}


def as_str(p):
    return str(p)


def as_bytes(p):
    return str(p).encode()


@pytest.mark.parametrize("convert", [Path, as_str, as_bytes], ids=["Path", "str", "bytes"])
def test_load_from_file_takes_any_path(convert):
    doc = novasvg.Document.load_from_file(convert(DATA / "circle.svg"))
    assert doc is not None and doc.width == 80


def test_load_from_file_names_the_argument_path():
    assert novasvg.Document.load_from_file(path=DATA / "circle.svg") is not None


def test_a_missing_file_is_none_not_an_error(tmp_path):
    assert novasvg.Document.load_from_file(tmp_path / "nope.svg") is None


def test_a_non_ascii_file_name_loads(tmp_path):
    name = tmp_path / "données-ü-图.svg"
    shutil.copy(DATA / "circle.svg", name)
    assert novasvg.Document.load_from_file(name) is not None


def test_save_pdf_takes_a_path(tmp_path):
    doc = novasvg.Document.load_from_file(DATA / "circle.svg")
    out = tmp_path / "círculo.pdf"
    assert doc.save_pdf(out) is True
    assert out.read_bytes().startswith(b"%PDF")
    assert doc.save_pdf(path=str(tmp_path / "b.pdf")) is True


@pytest.mark.parametrize("method,magic", [("write_to_png", "png"), ("write_to_jpg", "jpg"), ("write_to_bmp", "bmp")])
def test_bitmap_write_to_takes_a_path(tmp_path, method, magic):
    bitmap = novasvg.Document.load_from_file(DATA / "circle.svg").render_to_bitmap(40, 40, novasvg.Color.white())
    out = tmp_path / f"ü.{magic}"
    assert getattr(bitmap, method)(out) is True
    assert out.read_bytes().startswith(MAGIC[magic])


def test_bitmap_write_picks_the_format_from_the_suffix_of_a_path(tmp_path):
    bitmap = novasvg.Document.load_from_file(DATA / "circle.svg").render_to_bitmap(40, 40, novasvg.Color.white())
    out = tmp_path / "x.BMP"
    assert bitmap.write(out) is True
    assert out.read_bytes().startswith(b"BM")
    assert bitmap.write(tmp_path / "x.unknown") is True
    assert (tmp_path / "x.unknown").read_bytes().startswith(b"\x89PNG")  # PNG when the suffix is not known, as it always was


def test_writing_into_a_missing_folder_is_false(tmp_path):
    bitmap = novasvg.Document.load_from_file(DATA / "circle.svg").render_to_bitmap(10, 10)
    assert bitmap.write_to_png(tmp_path / "no" / "such" / "dir.png") is False


def test_add_font_file_takes_a_path():
    assert novasvg.fonts.add_font_file(FONT) > 0
    assert novasvg.fonts.add_font_file(str(FONT)) > 0
    assert novasvg.fonts.add_font_file(FONT.parent / "no-such-file.ttf") == 0
