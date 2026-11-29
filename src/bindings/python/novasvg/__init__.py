"""
novasvg -- an SVG library, with Python bindings.

Core document/rendering classes (Document, Element, Node, Matrix, Box,
Bitmap, Color) live at the top level, alongside svg2png() for the common
"render this SVG to a PNG file" case (see novasvg.utils for its
implementation).

Font loading and text/HTML-label measurement (FontFace, Font,
add_font_face_from_file, get_font_face, measure_foreign_object, ...) live
under novasvg.fonts -- import that submodule directly rather than reaching
for these through the top-level namespace:

    import novasvg.fonts as fonts
    fonts.add_font_face_from_file("DejaVu Sans", False, False, "DejaVuSans.ttf")
"""

import os as _os

if hasattr(_os, "add_dll_directory"):
    # Windows only: there is no rpath, and the DLLs of an extension module are not searched on PATH. libstb registers the
    # directory of stb.dll when it is imported, which has to happen before the extension below needs the DLL.
    try:
        import libstb as _libstb  # noqa: F401
    except ImportError:
        pass  # the extension then fails with the loader's own message about the missing DLL

from .novasvg_py import Bitmap
from .novasvg_py import Box
from .novasvg_py import Color
from .novasvg_py import Document
from .novasvg_py import Element
from .novasvg_py import InvalidColorError
from .novasvg_py import Matrix
from .novasvg_py import Node
from .novasvg_py import PdfMode
from .novasvg_py import PdfText
from .novasvg_py import TextNode
from .novasvg_py import is_valid_selector
from .novasvg_py import version_string

from . import fonts
from . import interop as _interop  # adds Bitmap.to_pil / Bitmap.from_pil
from .utils import svg2png

__version__ = version_string()
__author__ = "Mohammad Raziei"

__all__ = [
    "Bitmap", "Box", "Color", "Document", "Element", "InvalidColorError", "Matrix", "Node", "PdfMode", "PdfText", "TextNode",
    "is_valid_selector",
    "fonts",
    "svg2png",
    "__version__", "__author__",
]
