"""
novasvg.utils -- high-level convenience helpers built on top of Document.

For anything more involved than "render this SVG to a PNG file" (partial
renders, custom background handling, reusing a parsed Document across
multiple renders, ...), use novasvg.Document directly instead.
"""

import logging
import os
from io import IOBase
from pathlib import Path
from typing import Optional, Union

from libstb import Color

from .novasvg_py import Document

logger = logging.getLogger(__name__)

__all__ = ["svg2png"]


def _handle_input_data(input_data: Union[str, bytes, Path, IOBase]) -> Document:
    """Parses input data and returns a loaded :class:`Document`.

    Accepts a file path (str/Path), raw SVG data (str/bytes), or a
    file-like object.

    :raises FileNotFoundError: If input_data is a path that does not exist.
    :raises ValueError: If input_data is invalid or cannot be parsed.
    :raises IOError: If a file-like object cannot be read.
    """
    doc = None
    content_str = None

    if isinstance(input_data, IOBase):
        try:
            content_str = input_data.read()
        except Exception as e:
            raise IOError(f"Failed to read from file-like object: {e}") from e

    elif isinstance(input_data, Path):
        if not input_data.is_file():
            raise FileNotFoundError(f"SVG file not found at path: {input_data}")
        doc = Document.load_file(input_data.as_posix())

    elif isinstance(input_data, (str, bytes)):
        # Heuristic: short strings that don't start with "<" are treated as
        # a file path rather than inline SVG markup.
        is_file_path = len(input_data) < 1000 and not input_data.lstrip().startswith("<")
        if is_file_path:
            if not os.path.isfile(input_data):
                raise FileNotFoundError(f"SVG file not found at path: {input_data}")
            doc = Document.load_file(input_data)
        else:
            content_str = input_data

    if doc is None:
        if content_str is not None:
            doc = Document.load_data(content_str)
        else:
            raise ValueError("Invalid input data provided.")

    if doc is None:
        raise ValueError("Failed to parse SVG content.")

    return doc


def svg2png(
    input_data: Union[str, bytes, Path, IOBase],
    output_path: Union[str, Path],
    width: int = -1,
    height: int = -1,
    background_color: Union[Color, str, None] = None,
    css: Optional[str] = None,
) -> None:
    """Renders an SVG source to a PNG file.

    :param input_data: The SVG source: a file path (str/Path), raw
        data (str/bytes), or a file-like object.
    :param output_path: Where to save the PNG image.
    :param width: Output width in pixels. -1 (default) auto-scales from
        the SVG's intrinsic size.
    :param height: Output height in pixels. -1 (default) auto-scales from
        the SVG's intrinsic size.
    :param background_color: A :class:`novasvg.Color` or a CSS colour string
        such as ``"white"`` or ``"#336699"``. Defaults to fully transparent.
    :param css: Optional CSS rules to apply to the document before
        rendering.
    :raises FileNotFoundError: If the input file does not exist.
    :raises ValueError: If the SVG content is invalid or cannot be rendered.
    :raises IOError: If the output file cannot be written.
    """
    if background_color is None:
        background_color = Color.transparent
    elif isinstance(background_color, str):
        background_color = Color(background_color)

    doc = _handle_input_data(input_data)

    if css:
        try:
            doc.apply_style_sheet(css)
        except Exception as e:
            # Rendering may still succeed without the requested styling, so
            # this is a warning rather than a raised exception.
            logger.warning(f"Failed to apply CSS stylesheet: {e}")

    image = doc.render_to_image(width, height, background_color)
    if image.width == 0 or image.height == 0:
        raise ValueError("Failed to render the image (result is empty).")

    output_str = str(output_path)
    try:
        image.write_png(output_str)
    except Exception as e:
        raise IOError(f"Failed to write PNG to '{output_str}': {e}") from e

    logger.info(f"Successfully saved PNG to '{output_str}'")
