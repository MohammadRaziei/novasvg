"""
novasvg -- an SVG library, with Python bindings.

Core document/rendering classes (Document, Element, Node, Box, Color, and
libstb's Image and Matrix, which they take and return) live at the top level, alongside svg2png() for the common
"render this SVG to a PNG file" case (see novasvg.utils for its
implementation).

Font loading and text/HTML-label measurement (FontFace, Font,
add_font_face_from_file, get_font_face, measure_foreign_object, ...) live
under novasvg.fonts -- import that submodule directly rather than reaching
for these through the top-level namespace:

    import novasvg.fonts as fonts
    fonts.add_font_face_from_file("DejaVu Sans", False, False, "DejaVuSans.ttf")
"""

# First: on Windows there is no rpath, and this imports libstb, which registers the directory of stb.dll (its wheel) before the
# extension below needs the DLL. The module is written into the wheel by the build (polybind_package() in CMake).
from . import polybind_runtime  # noqa: F401

import libstb as _libstb
from libstb import Color, Image, InvalidColorError, Matrix  # nova::color, nova::image, nova::matrix are stb's

from .novasvg_py import Box
from .novasvg_py import Document
from .novasvg_py import Element
from .novasvg_py import Node
from .novasvg_py import PdfMode
from .novasvg_py import PdfText
from .novasvg_py import TextNode
from .novasvg_py import is_valid_selector
from .novasvg_py import version_string

from . import fonts
from .utils import svg2png

# The C++ loggers of novasvg ("novasvg", "novasvg.svg", "novasvg.pdf", "novasvg.font") write to Python's logging under the
# same names: logging.getLogger("novasvg").setLevel(logging.DEBUG) is all a caller does.
_libstb.logging_bridge(True, "novasvg")

__version__ = version_string()
__author__ = "Mohammad Raziei"

__all__ = [
    "Box", "Color", "Document", "Element", "Image", "InvalidColorError", "Matrix", "Node", "PdfMode", "PdfText", "TextNode",
    "is_valid_selector",
    "fonts",
    "svg2png",
    "__version__", "__author__",
]
