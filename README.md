<div align="center">

<img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/refs/heads/master/data/nova.svg" width="160"
     onerror="this.onerror=null; this.src='data/nova.svg';" alt="NovaSVG logo">

# NovaSVG

**A C++17 SVG renderer: parse, query, restyle and rasterize SVG, built on [libstb](https://github.com/mohammadraziei/libstb).**

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE.txt)
[![C++17](https://img.shields.io/badge/C++-17-blue.svg)](https://en.cppreference.com/w/cpp/17)
[![CMake](https://img.shields.io/badge/CMake-3.19+-blue.svg)](https://cmake.org/)
[![PyPI](https://img.shields.io/pypi/v/novasvg.svg)](https://pypi.org/project/novasvg/)
[![codecov](https://codecov.io/gh/MohammadRaziei/novasvg/branch/master/graph/badge.svg)](https://codecov.io/gh/MohammadRaziei/novasvg)

[Documentation](https://mohammadraziei.github.io/novasvg) ·
[Benchmarks](https://mohammadraziei.github.io/novasvg/benchmarks) ·
[Python](https://pypi.org/project/novasvg/) ·
[Issues](https://github.com/MohammadRaziei/novasvg/issues)

</div>

---

## Why NovaSVG

- **One dependency.** Images, zlib and fonts come from [libstb](https://github.com/mohammadraziei/libstb), a shared library that CMake gets for you (the libstb wheel, or a git checkout; see below). No system libraries, no fontconfig.
- **Renders what real diagrams contain.** Gradients, patterns, clip paths, masks, markers, a full SVG filter pipeline, CSS styling, embedded fonts, and `<foreignObject>` text, which is what Mermaid uses for every label.
- **Close to a browser.** Compared against Chromium on a 60-sample corpus, including 49 Mermaid diagrams. See [how it stacks up](#how-it-compares).
- **More than a renderer.** Query elements with CSS selectors, rewrite styles, read bounding boxes and matrices, and render a single element on its own.
- **Three ways in.** C++ library, a `novasvg` command-line tool, and Python bindings with no dependencies.
- **Portable.** Windows, Linux and macOS, with the same text layout on every platform.

## Quick start

### C++

```cpp
#include <nova/svg/svg.h>
#include <iostream>

int main() {
    auto doc = nova::svg::document::load_file("artwork.svg");
    if (!doc) return 1;

    // 640 px wide, height follows the aspect ratio, white background
    stb::image image = doc->render_to_image(640, -1, stb::color::white());
    image.write_png("artwork.png");          // also write_jpg / write_bmp / write_tga

    // Query it like a DOM
    for (auto& rect : doc->query_selector_all("rect"))
        std::cout << rect.attribute("id") << '\n';

    std::cout << doc->width() << " x " << doc->height() << '\n';
}
```

### Command line

```bash
novasvg input.svg                                  # -> input.png
novasvg input.svg -o out.png -w 800 -b FFFFFF      # width 800, white background
novasvg input.svg -o out.pdf                       # a vector PDF, not a bitmap
novasvg input.svg --style "rect { fill: tomato; }" # restyle before rendering
novasvg info input.svg                             # size, bounding box, element count
novasvg query "circle" input.svg --json            # CSS-selector search
novasvg batch svg_dir/ png_dir/                    # convert a whole folder
```

### Python

```bash
pip install novasvg        # no dependencies; NumPy is only needed for Bitmap.numpy()
```

```python
import novasvg

novasvg.svg2png("artwork.svg", "artwork.png", width=800)     # one call

doc = novasvg.Document.load_from_file("artwork.svg")         # or keep the document
bitmap = doc.render_to_bitmap(width=800)
bitmap.write_to_png("artwork.png")
```

More in [README_PYTHON.md](README_PYTHON.md).

## Installation

**CMake `FetchContent`.**

```cmake
include(FetchContent)
FetchContent_Declare(novasvg
    GIT_REPOSITORY https://github.com/MohammadRaziei/novasvg.git
    GIT_TAG        master)
FetchContent_MakeAvailable(novasvg)

target_link_libraries(my_app PRIVATE novasvg::novasvg)
```

libstb is declared in `[tool.polybind.deps.libstb]` of `pyproject.toml` and resolved by [polybind](https://github.com/mohammadraziei/polybind) while CMake configures, so configuring needs Python with polybind (`pip install polybind`). `-DPOLYBIND_DEPS_PROVIDER_LIBSTB=fetch` builds libstb from git instead of using the wheel (`NOVA_SANITIZE` does that by itself), and `-DFETCHCONTENT_SOURCE_DIR_LIBSTB=<checkout>` uses a local libstb with it. The tag that passed the tests is in `polybind.lock`.

**Installed package.**

```bash
cmake -B build && cmake --build build -j
sudo cmake --install build
```

```cmake
find_package(novasvg REQUIRED)
target_link_libraries(my_app PRIVATE novasvg::novasvg)   # or novasvg::noflag for no extra compile flags
```

Building from source also produces the `novasvg` command-line tool at `build/novasvg`.

## How it compares

The same SVGs rendered by each engine, with Chromium as the reference. These samples were picked because the engines disagree on them.

| Sample | Chromium | novasvg | resvg | lunasvg | cairosvg | thorvg | nanosvg |
|---|---|---|---|---|---|---|---|
| `clip-mask` | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/ground_truth/clip-mask.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/novasvg/clip-mask.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/resvg/clip-mask.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/lunasvg/clip-mask.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/cairosvg/clip-mask.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/thorvg/clip-mask.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/nanosvg/clip-mask.png" width="100"> |
| `mermaid-02-flowchart` | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/ground_truth/mermaid-02-flowchart.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/novasvg/mermaid-02-flowchart.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/resvg/mermaid-02-flowchart.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/lunasvg/mermaid-02-flowchart.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/cairosvg/mermaid-02-flowchart.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/thorvg/mermaid-02-flowchart.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/nanosvg/mermaid-02-flowchart.png" width="100"> |
| `css-use-symbol` | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/ground_truth/css-use-symbol.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/novasvg/css-use-symbol.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/resvg/css-use-symbol.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/lunasvg/css-use-symbol.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/cairosvg/css-use-symbol.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/thorvg/css-use-symbol.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/nanosvg/css-use-symbol.png" width="100"> |
| `mermaid-47-flowchart-br-bold-label` | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/ground_truth/mermaid-47-flowchart-br-bold-label.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/novasvg/mermaid-47-flowchart-br-bold-label.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/resvg/mermaid-47-flowchart-br-bold-label.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/lunasvg/mermaid-47-flowchart-br-bold-label.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/cairosvg/mermaid-47-flowchart-br-bold-label.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/thorvg/mermaid-47-flowchart-br-bold-label.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/nanosvg/mermaid-47-flowchart-br-bold-label.png" width="100"> |
| `mermaid-33-treemap` | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/ground_truth/mermaid-33-treemap.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/novasvg/mermaid-33-treemap.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/resvg/mermaid-33-treemap.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/lunasvg/mermaid-33-treemap.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/cairosvg/mermaid-33-treemap.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/thorvg/mermaid-33-treemap.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/nanosvg/mermaid-33-treemap.png" width="100"> |
| `gradient-filter` | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/ground_truth/gradient-filter.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/novasvg/gradient-filter.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/resvg/gradient-filter.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/lunasvg/gradient-filter.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/cairosvg/gradient-filter.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/thorvg/gradient-filter.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/nanosvg/gradient-filter.png" width="100"> |
| `mermaid-40-erd-relations` | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/ground_truth/mermaid-40-erd-relations.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/novasvg/mermaid-40-erd-relations.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/resvg/mermaid-40-erd-relations.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/lunasvg/mermaid-40-erd-relations.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/cairosvg/mermaid-40-erd-relations.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/thorvg/mermaid-40-erd-relations.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/nanosvg/mermaid-40-erd-relations.png" width="100"> |
| `mermaid-01-venn` | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/ground_truth/mermaid-01-venn.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/novasvg/mermaid-01-venn.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/resvg/mermaid-01-venn.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/lunasvg/mermaid-01-venn.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/cairosvg/mermaid-01-venn.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/thorvg/mermaid-01-venn.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/nanosvg/mermaid-01-venn.png" width="100"> |
| `filter-primitives` | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/ground_truth/filter-primitives.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/novasvg/filter-primitives.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/resvg/filter-primitives.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/lunasvg/filter-primitives.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/cairosvg/filter-primitives.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/thorvg/filter-primitives.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/nanosvg/filter-primitives.png" width="100"> |
| `mermaid-32-radar` | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/ground_truth/mermaid-32-radar.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/novasvg/mermaid-32-radar.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/resvg/mermaid-32-radar.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/lunasvg/mermaid-32-radar.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/cairosvg/mermaid-32-radar.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/thorvg/mermaid-32-radar.png" width="100"> | <img src="https://raw.githubusercontent.com/MohammadRaziei/novasvg/master/benchmarks/outputs/renders/nanosvg/mermaid-32-radar.png" width="100"> |

**Want the numbers behind the pictures?** The full benchmark page lists every one of the 60 samples with its **RMSE against Chromium** and its **render time in ms** for every engine. You can click any render to zoom in.

### 👉 [mohammadraziei.github.io/novasvg/benchmarks](https://mohammadraziei.github.io/novasvg/benchmarks)

You can also rebuild all of it yourself; see [`benchmarks/README.md`](benchmarks/README.md).

## What it renders

| Area | Supported |
|---|---|
| Shapes and paths | `rect`, `circle`, `ellipse`, `line`, `polyline`, `polygon`, `path`, markers |
| Painting | solid colors, linear and radial gradients, patterns, opacity, `mix-blend-mode` |
| Compositing | `clip-path`, `mask` (luminance), nested groups, `<use>` / `<symbol>`, `<switch>` |
| Filters | `feGaussianBlur`, `feOffset`, `feFlood`, `feComposite` (Over, In, Out, Atop, Xor, arithmetic), `feMerge`, `feDropShadow`, with real `in` / `in2` / `result` chaining |
| CSS | `<style>` sheets, class and attribute selectors, `style=""`, `!important`, the CSS `transform:` property |
| Images | `<image>` with base64 data URIs |
| Text | system fonts, built-in fallback font, `@font-face` with embedded TTF/OTF, `<foreignObject>` text with word-wrap |

Not implemented yet: per-primitive filter regions, `feColorMatrix` / `feTurbulence` / `feDisplacementMap`, WOFF/WOFF2 fonts, and full HTML/CSS layout inside `<foreignObject>`. See [`COMPARISON.md`](COMPARISON.md) for details.

### Fonts

Font lookup works like a browser, with no OS font library involved. A `font-family` stack is walked name by name: an installed or registered font first, then a metric-compatible stand-in (`arial` → Liberation Sans / Arimo, `times new roman` → Liberation Serif / Tinos, `calibri` → Carlito, ...), then the generic keywords. Latin subsets of DejaVu Sans (regular, bold, oblique, bold oblique), DejaVu Sans Mono and DejaVu Serif (regular and bold) are compiled in as the last resort (125 KB, zlib-compressed), so text renders even on a machine with no fonts installed: `monospace` gets equal-width characters and `serif` gets serifs. For the best fidelity, install a metric-compatible family such as `fonts-liberation`.

```cpp
#include <nova/vg/font.h>

nova::vg::add_font_file("Inter-Regular.ttf");   // every face of the file, under the family and weight the font declares
```

Disable the embedded font with `-DNOVA_EMBED_DEFAULT_FONT=OFF` or by defining `NOVA_DISABLE_EMBEDDED_FONT`.

The installed fonts are used by default. To make the output independent of the machine, leave them out: only the fonts you added and the embedded ones answer. It is a setting, not a build option, so it can be changed at any time and undone:

```cpp
nova::vg::set_system_fonts_enabled(false);   // before the first text is drawn, the installed fonts are never read
```

In Python it is `novasvg.fonts.set_system_fonts_enabled(False)`, and on the command line `novasvg --no-system-fonts input.svg`.

## API overview

| Class | Main members |
|---|---|
| `nova::svg::document` | `load_file()` · `load_data()` · `render_to_image()` · `render_to_pixmap()` · `query_selector_all()` · `apply_style_sheet()` · `width()` / `height()` · `bounding_box()` |
| `nova::svg::document` (PDF) | `render_to_pdf()` · `save_pdf()`: a one-page vector PDF (C++, Python and the CLI); masks and clip masks stay vector, text can be selected and searched, or embedded as real text in a font subset (`pdf_text`, `--pdf-text`), `title()` is the PDF's title |
| `nova::svg::element` | `attribute()` / `set_attribute()` / `has_attribute()` · `render()` · `local_bounding_box()` / `global_bounding_box()` · `local_matrix()` / `global_matrix()` |
| `nova::svg` (free functions) | `measure_text()` size a text without building a document · `is_valid_selector()` tell a wrong selector from one that matches nothing |
| `nova::vg` | `add_font_file()` register a font file · `set_system_fonts_enabled()` / `system_fonts_enabled()` use the installed fonts or not (`nova/vg/font.h`) |
| `stb::image` (libstb) | `write_png()` / `write_jpg()` / `write_bmp()` / `write_tga()` · `data()` · `width()` / `height()` / `stride()` |
| `nova::vg::pixmap` | the drawing layer's surface (ARGB32 premultiplied), for `nova::vg` users |
| `stb::matrix` (libstb) | `translate()` · `scale()` · `rotate()` · `shear()` · `inverse()` · `then()` |

Documentation: [mohammadraziei.github.io/novasvg](https://mohammadraziei.github.io/novasvg), built from `docs/site` (see its README to run it locally). The headers in `include/nova/` are the C++ reference.

## Command-line reference

| Option | Description |
|---|---|
| `-o, --output <file>` | Output file, by extension: `.png` `.bmp` `.tga` `.jpg` or `.pdf` (default: input name with `.png`). A `.pdf` is a one-page vector PDF at the SVG's own size, so `-w`, `-H`, `-s` and `-b` do not apply to it |
| `-w, --width <px>` / `-H, --height <px>` | Output size |
| `-s, --scale <factor>` | Scale factor, e.g. `2.0` |
| `-b, --background-color <hex>` | `RRGGBB` or `RRGGBBAA` (default: transparent) |
| `--style <css>` / `--css-file <file>` | Apply CSS before rendering |

| Subcommand | Description |
|---|---|
| `convert` | Convert to an image or PDF. This is the default, so `novasvg in.svg` works on its own |
| `info` | Size, bounding box and element count; add `--json` for machine-readable output |
| `query` | Find elements by CSS selector, e.g. `novasvg query "rect[fill='red']" in.svg`; a selector that is not valid is an error (exit 1), `--json` for machine-readable output |
| `batch` | Convert every SVG in a directory |

`novasvg --help` and `novasvg <subcommand> --help` always list the current options.

## Build options

| Option | Description | Default |
|---|---|---|
| `NOVA_BUILD_EXAMPLES` | Build the C++ examples | `ON` when top-level |
| `NOVA_BUILD_TESTS` | Build the unit tests | `ON` when top-level |
| `NOVA_BUILD_PYTHON` | Build the Python bindings | `ON` when top-level |
| `NOVA_INSTALL` | Install the CMake package (`novasvg::novasvg`, `novasvg::noflag`) | `ON` when top-level |
| `NOVA_EMBED_DEFAULT_FONT` | Compile in the fallback fonts (DejaVu Sans, Sans Mono and Serif subsets) | `ON` |
| `NOVA_FOREIGN_OBJECT_SIMPLE` | Build the built-in simple HTML renderer for `<foreignObject>` | `ON` |
| `NOVA_SANITIZE` | Build novasvg and libstb with AddressSanitizer and UndefinedBehaviorSanitizer (GCC and Clang) | `OFF` |

## Repository layout

```
include/nova/       the public headers (nova/vg, nova/svg)
src/sources/        the engine (svg, vg, utils)
src/cli, src/bindings/  command-line tool and Python bindings
examples/<topic>/   one folder per documentation topic, in Python and C++
examples/cpp/       two older C++ samples (to be replaced by topics)
tests/              C++ (doctest) and Python (pytest) tests
benchmarks/         comparison against resvg, lunasvg, thorvg, nanosvg, cairosvg and Chromium
data/               sample SVGs, Mermaid corpus, bundled fonts
docs/site/          documentation site (Docusaurus); docs/adr/ holds the decisions
```

## Contributing

Issues and pull requests are welcome. Please fork, work on a feature branch, add a test when you change behaviour, and open a PR.

```bash
cmake -B build -DNOVA_BUILD_TESTS=ON && cmake --build build -j
ctest --test-dir build
```

## License

[MIT](LICENSE.txt)

## Acknowledgments

NovaSVG grew out of the architecture of [lunasvg](https://github.com/sammycage/lunasvg), restructured as a small library on top of libstb. The story is in [`docs/about.md`](docs/about.md).

---

<div align="center">
<em>NovaSVG: a new star in lightweight SVG processing</em>
</div>
