import struct
import zlib

import novasvg
import pytest
from novasvg_fixtures import *

class TestBindings:
    """Test cases for direct C++ class bindings."""

    def test_document_load_from_string(self, sample_svg_content):
        doc = novasvg.Document.load_data(sample_svg_content)
        assert doc is not None
        assert doc.width == 100
        assert doc.height == 100

    def test_document_get_element_by_id(self):
        svg = '<svg id="root" width="10" height="10"><rect id="myRect" x="5" y="5" width="5" height="5"/></svg>'
        doc = novasvg.Document.load_data(svg)
        rect = doc.element_by_id("myRect")
        assert not rect.is_null()
        assert rect.has_attribute("x")

    def test_matrix_operations(self):
        m = novasvg.Matrix()
        assert m.a == 1.0
        assert m.e == 0.0
        
        m.translate(10, 20)
        assert m.e == 10.0
        assert m.f == 20.0

    def test_image_and_matrix_are_libstbs_classes(self):
        import libstb
        assert novasvg.Image is libstb.Image
        assert novasvg.Matrix is libstb.Matrix

    def test_render_to_image_properties(self):
        img = novasvg.Document.load_data(_svg("#336699", size=10)).render_to_image(10, 10)
        assert isinstance(img, novasvg.Image)
        assert (img.width, img.height, img.channels) == (10, 10, 4)

    def test_render_onto_an_existing_image(self):
        import numpy as np
        target = novasvg.Image(np.zeros((8, 8, 4), np.uint8))
        novasvg.Document.load_data(_svg("#336699")).render(target)
        assert tuple(target.numpy()[4, 4]) == (0x33, 0x66, 0x99, 255)

    def test_element_render_to_image(self):
        doc = novasvg.Document.load_data(_svg("#336699"))
        img = doc.element_by_id("r").render_to_image(4, 4)
        assert (img.width, img.height) == (4, 4)


def _decode_png_rgba(data):
    """Minimal 8-bit RGBA non-interlaced PNG decoder (all five row filters),
    just enough to check what novasvg's encoder actually wrote -- pixels as
    (r, g, b, a) tuples, row-major -- without depending on Pillow."""
    assert data[:8] == b"\x89PNG\r\n\x1a\n"
    pos, idat = 8, b""
    width = height = None
    while pos < len(data):
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        if kind == b"IHDR":
            width, height, depth, ctype, _, _, interlace = struct.unpack(">IIBBBBB", body)
            assert (depth, ctype, interlace) == (8, 6, 0)
        elif kind == b"IDAT":
            idat += body
        pos += 12 + length
    raw, stride = zlib.decompress(idat), width * 4
    rows, prev = [], bytes(stride)
    for y in range(height):
        f, line = raw[y * (stride + 1)], bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - 4] if i >= 4 else 0
            b, c = prev[i], (prev[i - 4] if i >= 4 else 0)
            if f == 1:
                line[i] = (line[i] + a) & 255
            elif f == 2:
                line[i] = (line[i] + b) & 255
            elif f == 3:
                line[i] = (line[i] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pred = a if pa <= pb and pa <= pc else (b if pb <= pc else c)
                line[i] = (line[i] + pred) & 255
        rows.append(bytes(line))
        prev = bytes(line)
    return width, height, [tuple(r[x * 4:x * 4 + 4]) for r in rows for x in range(width)]


def _svg(fill, opacity=1.0, size=8):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{size}" height="{size}">'
            f'<rect id="r" width="{size}" height="{size}" fill="{fill}" fill-opacity="{opacity}"/></svg>')


def _solid_image(fill, opacity=1.0, size=8):
    return novasvg.Document.load_data(_svg(fill, opacity, size)).render_to_image(size, size)


class TestRenderedImage:
    """The pixels of render_to_image() are straight-alpha RGBA, whatever the renderer draws in."""

    def test_colors_are_rgba_in_the_array_and_the_encoded_png(self):
        # Asymmetric on purpose: a red/blue swap must not be able to hide behind a symmetric color.
        img = _solid_image("#336699")
        assert set(map(tuple, img.numpy().reshape(-1, 4))) == {(0x33, 0x66, 0x99, 255)}
        w, h, px = _decode_png_rgba(img.to_png())
        assert (w, h) == (8, 8)
        assert set(px) == {(0x33, 0x66, 0x99, 255)}

    def test_semi_transparent_color_is_straight_alpha(self):
        r, g, b, a = (int(v) for v in _solid_image("#ff0000", opacity=0.5).numpy()[0, 0])
        assert (r, g, b) == (255, 0, 0)  # straight (not premultiplied) alpha
        assert abs(a - 127) <= 1

    def test_background_color_is_a_color(self):
        doc = novasvg.Document.load_data('<svg xmlns="http://www.w3.org/2000/svg" width="4" height="4"/>')
        assert tuple(doc.render_to_image(4, 4, novasvg.Color.red).numpy()[0, 0]) == (255, 0, 0, 255)
        assert tuple(doc.render_to_image(4, 4, novasvg.Color.from_value(0xFF0000FF)).numpy()[0, 0]) == (255, 0, 0, 255)
        assert tuple(doc.render_to_image(4, 4).numpy()[0, 0]) == (0, 0, 0, 0)  # the default is transparent
        with pytest.raises(TypeError):
            doc.render_to_image(4, 4, 0xFF0000FF)  # an int is not a colour (as everywhere in libstb)

    def test_color_and_its_error_are_libstbs(self):
        import libstb
        assert novasvg.Color is libstb.Color
        assert novasvg.InvalidColorError is libstb.InvalidColorError

    def test_encoded_jpeg_quality_changes_output(self):
        svg = ('<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64">'
               '<circle cx="32" cy="32" r="20" fill="#e91e63"/><rect x="4" y="4" width="20" height="9" fill="#1e88e5"/></svg>')
        img = novasvg.Document.load_data(svg).render_to_image(64, 64, novasvg.Color.white)
        assert len(img.to_jpg(quality=10)) < len(img.to_jpg(quality=95))
