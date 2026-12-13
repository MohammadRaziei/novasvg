# NovaSVG for Python

Python bindings for [NovaSVG](README.md), built with nanobind and scikit-build-core.

```bash
pip install novasvg
```

**One runtime dependency: libstb**, installed with the wheel (it renders and encodes PNG, JPEG, BMP and TGA, and `Image` and `Matrix` are its classes). No Pillow and no NumPy needed: NumPy only for `Image.numpy()`, Pillow only if you hand an `Image` to it; if one is missing, that call raises an `ImportError` that says so, and everything else keeps working.

Requires Python 3.9 or newer. Building from source also needs a C++17 compiler and CMake:

```bash
git clone https://github.com/mohammadraziei/novasvg
cd novasvg
pip install .
```

## Quick start

```python
import novasvg
from novasvg import Color

# One call: SVG file, string, bytes or file object -> PNG
novasvg.svg2png("artwork.svg", "artwork.png", width=800, background_color=Color.white)

# Or keep the parsed document and render it as many times as you like
doc = novasvg.Document.load_file("artwork.svg")
print(doc.width, doc.height)

image = doc.render_to_image(width=800)        # height follows the aspect ratio
image.write_png("artwork.png")
png_bytes = image.to_png()                    # or in memory, no temp file
```

## API

### `Document`

```python
doc = novasvg.Document.load_file("image.svg")
doc = novasvg.Document.load_data(svg_string)     # str or bytes

doc.width, doc.height                  # floats
doc.bounding_box()                     # Box

image = doc.render_to_image(width=400, height=300)
image = doc.render_to_image(400, 300, Color.white)      # with a background
image = doc.render_to_image(400, 300, Color.from_value(0xFFFFFFFF))   # packed 0xRRGGBBAA

root     = doc.document_element()
element  = doc.element_by_id("my-element")
elements = doc.query_selector_all("rect, circle")         # CSS selectors
doc.apply_style_sheet("circle { fill: purple; }")
```

### `Image`

`doc.render_to_image()` returns a [libstb](https://github.com/MohammadRaziei/libstb) `Image`: `novasvg.Image` is `libstb.Image` (the C++ `nova::image` is `stb::image`), 8-bit, straight-alpha RGBA, shape `(height, width, 4)`. Everything libstb does with an image works on it:

```python
import numpy as np
import novasvg

image = novasvg.Document.load_file("art.svg").render_to_image(400, background_color=novasvg.Color.white)

image.width, image.height, image.channels
image.numpy()                   # ndarray view, no copy (np.asarray(image) is the same)
memoryview(image)               # writable 3-D uint8 view, no NumPy needed
np.from_dlpack(image)           # DLPack: also torch / jax / cupy.from_dlpack(image)
PIL.Image.fromarray(image)      # Pillow, through __array_interface__

# Encode in memory, or write a file
png = image.to_png()            # also to_jpg(quality=90), to_bmp(), to_tga()
image.write_png("out.png")      # also write_jpg, write_bmp, write_tga; image.write("out.jpg") picks the format from the suffix
small = image.resize(200, 150)

# Draw onto an image of your own (an Image(array) of straight RGBA), blending over what is there
canvas = novasvg.Image(np.zeros((600, 800, 4), np.uint8))
doc.render(canvas)
```

JPEG has no alpha channel. Render onto an opaque background (`doc.render_to_image(w, h, Color.white)`) before `to_jpg()`, otherwise transparent areas come out black. NumPy and Pillow are optional extras; `import novasvg` never loads them. The module of libstb is imported by `import novasvg` (it owns `Image` and `Matrix`), and the wheel depends on the libstb wheel.

### `Element`

```python
rect = doc.element_by_id("rect1")

if rect.has_attribute("fill"):
    color = rect.attribute("fill")
rect.set_attribute("fill", "#00FF00")

rect.local_bounding_box()      # Box
rect.global_bounding_box()     # Box
rect.local_matrix()            # Matrix
rect.children()

rect.render_to_image(width=200, height=200)       # render just this element
rect.render(image, matrix)                         # or onto an existing image
```

### `Matrix`, `Box`, `Color`

`Matrix` and `Color` are libstb's (`novasvg.Matrix is libstb.Matrix`, `novasvg.Color is libstb.Color`), `Box` is novasvg's.

```python
from novasvg import Matrix, Color

m = Matrix().translate(100, 50).scale(2.0)   # each call applies first, before what the matrix already does
r = Matrix.rotation(0.785)                   # radians
m.inverse()                                  # None when there is none

Color(255, 0, 0, 255)           # r, g, b, a
Color("#336699")                # or any CSS colour: "orange", "rgb(255 0 0 / 50%)", ...
Color.from_value(0xFF0000FF)    # packed 0xRRGGBBAA
Color.white, Color.transparent  # the named colours are attributes, no parentheses
```

A colour argument is a `Color`; an `int` is not a colour (`Color(77)` is the gray 77). `novasvg.InvalidColorError`, a `ValueError`, is raised for a string that is not a colour.

### Logging

novasvg writes to loggers named `novasvg`, `novasvg.svg`, `novasvg.pdf` and `novasvg.font`. They go to Python's `logging` under the same names, so no libstb knowledge is needed:

```python
import logging

logging.basicConfig()
logging.getLogger("novasvg").setLevel(logging.DEBUG)   # what is loaded, rendered, skipped
```

### Fonts

Font loading and text measurement live in `novasvg.fonts`:

```python
import novasvg.fonts as fonts

fonts.add_font_face_from_file("Inter", False, False, "Inter-Regular.ttf")   # family, bold, italic, path
face = fonts.get_font_face("Inter", False, False)
fonts.set_system_fonts_enabled(False)   # leave the installed fonts out: the same output on every machine
```

## Example: edit, then render

```python
import novasvg

svg = """
<svg width="300" height="200" xmlns="http://www.w3.org/2000/svg">
    <rect id="rect1" x="50" y="50" width="100" height="100" fill="blue"/>
    <circle id="circle1" cx="150" cy="100" r="40" fill="red"/>
</svg>
"""

doc = novasvg.Document.load_data(svg)

rect = doc.element_by_id("rect1")
rect.set_attribute("fill", "#00FF00")
rect.set_attribute("stroke", "black")
rect.set_attribute("stroke-width", "3")

doc.render_to_image(600).write_png("edited.png")
```

## Command line

The native `novasvg` command-line tool (convert, info, query, batch) is documented in the [main README](README.md#command-line).

## Troubleshooting

**Build fails.** You need a C++17 compiler (GCC 7+, Clang 5+, MSVC 2017+), CMake, and the Python development headers (`python3-dev` on Ubuntu).

**`ImportError` from `numpy()` or `to_pil()`.** Install NumPy (`pip install numpy`) or Pillow (`pip install pillow`). Nothing else needs them.

**Text looks wrong.** Install a metric-compatible font family such as `fonts-liberation`, or register your own with `fonts.add_font_face_from_file`. If it differs from one machine to another, `fonts.set_system_fonts_enabled(False)` (`--no-system-fonts` on the command line) leaves the installed fonts out. See the [Fonts section](README.md#fonts) of the main README.

## License

MIT, see [LICENSE.txt](LICENSE.txt). Issues: https://github.com/mohammadraziei/novasvg/issues. Docs: https://mohammadraziei.github.io/novasvg
