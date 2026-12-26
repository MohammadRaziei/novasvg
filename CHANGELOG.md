## Unreleased

- **polybind 0.12.0.** The vendored copy is kept by `polybind sync` (`[tool.polybind.vendor]`; versions and hashes are in `polybind.lock`, the `VENDORED` stamp is gone), and `polybind repair` replaces the three hand-written wheel repair commands. Building needs `polybind>=0.12.0`.

## [0.12.2] - 2026-12-24

### Changed

- **The vendored resolver is polybind 0.11.0 and reads `polybind.lock` itself.** `cmake/vendor/polybind/deps.json` is gone, and building novasvg needs `polybind>=0.11.0`.
- **The version is managed with `polybind version`;** `version.py` is removed.

## [0.12.1] - 2026-12-21

### Added

- **The wheel carries the C++ SDK, like the libstb and httpp wheels.** `novasvg/sdk/{include,lib,lib/cmake/novasvg}` holds the headers, the static libraries (`libnova_vg.a`, `libnovasvg_core.a`) and `novasvgConfig.cmake` (about 7 MB more). `novasvg.get_include_dir()`, `get_lib_dir()` and `get_cmake_dir()` return the directories, and `novasvg py --cmake-dir` (also `--include-dir`, `--lib-dir`) prints them, so a C++ project can use the wheel with `execute_process` and `find_package(novasvg CONFIG)`, or declare `python.package = "novasvg"` for polybind. libstb is not bundled: `novasvgConfig.cmake` finds it in the libstb wheel beside the package. `-DNOVA_WHEEL_SDK=OFF` leaves the SDK out of the wheel.
- **Four pages in the documentation site, in Python and C++, replacing `README_PYTHON.md`:** [Query and edit](https://mohammadraziei.github.io/novasvg/docs/edit), [PDF output](https://mohammadraziei.github.io/novasvg/docs/pdf), [Fonts](https://mohammadraziei.github.io/novasvg/docs/fonts) and, for Python, [Images in NumPy and Pillow](https://mohammadraziei.github.io/novasvg/docs/image). Each has its example in `examples/<topic>/` in both languages, and `tests/python/test_examples.py` checks that the C++ one prints the same text and writes the same bytes as the Python one. The reasons for the API changes below are in [ADR-0026](docs/adr/0026-layout-pixmap-and-python-properties.md).
- **A C++ build needs no Python.** polybind's resolver and the settings (`deps.json`) are vendored in `cmake/vendor/polybind` (`polybind vendor --deps`), so CMake clones libstb from git with `-DPOLYBIND_DEPS_PROVIDER_LIBSTB=fetch` and never looks for an interpreter. With Python (the default, `auto`), the libstb wheel is installed into the build directory with `uv` or `pip` and libstb is not compiled; if that fails it falls back to git.

### Changed

- **API: `document::force_layout()` is gone** (C++ and Python). Layout is lazy and every change marks it stale, so `width()`, `height()`, `bounding_box()` and every render lay out on their own; `update_layout()` stays for paying the cost up front.
- **API: the pixmap overloads (`render(pixmap&)`, `render_to_pixmap()`) are no longer in the installed headers.** They were `@internal` already; the header declares them only when `NOVA_INTERNAL_API` is defined, which the library and the build tree's tests do and installed consumers do not. Use the `nova::image` overloads.
- **Python: the geometry getters are properties, like `width`, `height` and `title`:** `Document.bounding_box` and `Element.local_matrix`, `global_matrix`, `local_bounding_box`, `global_bounding_box`, `bounding_box` (no parentheses).
- **Removed `README_PYTHON.md`.** The Python usage lives in the documentation site.
- **One `novasvg` command, the same with pip as from a source build** ([ADR-0023](docs/adr/0023-command-line-launcher.md), the strategy of httpp). `novasvg in.svg`, `novasvg info`, `novasvg query`, `novasvg batch` and `novasvg --version` all work after `pip install novasvg`: before, the `novasvg` command of the wheel was a Python program with the subcommands `install` and `cli`, and everything else was an error (`invalid choice: 'query'`); the executable was `novasvg-cli`. The command is now `novasvg_cli.main`, a stdlib-only module next to the package (so starting it does not import the extension or libstb) that runs the native executable and returns its exit status. `python -m novasvg ARGS` is the same program. The executable is at `novasvg/sdk/bin/novasvg` (was `novasvg/bin/novasvg`), the shape of an SDK prefix.
- **Removed: `novasvg install cpp|matlab`** (it printed that it had installed something and did nothing) and the launcher's `--log-level` (it set Python's `logging` for that command; the executable has its own `--log-level`).
- `--include-path` and `--cmake-path` printed directories that did not exist; `--include-dir` and `--cmake-dir` point into `novasvg/sdk` now (the two aliases are retired, see below).
- **API:** `document::load_file()` and `load_data()` take an optional `load_error*` that says why a load failed (`cannot_open`, `syntax` with the line and column where the parser stopped, `no_svg`, `truncated`); the same sentence is in the log. **`Document.load_file()` and `load_data()` raise** in Python (`OSError` when the file cannot be opened, `ValueError` otherwise, with that sentence) instead of returning `None`.
- **API:** `document::query_selector()` (C++ and Python) returns the first match, or a null element: it stops at the first match and builds no list.
- **API:** `render_to_image()` and `render_to_pixmap()` (document and element, C++ and Python) take `scale`. With neither width nor height the size is the document's size times `scale`, rounded up, the rule every size already had. The CLI cast to `int` for `-s` (rounded down, so `-s 1.5` of 100.5 gave 150 where the library gives 151); it uses `scale` now, and prints the real output size.
- **API:** the names `element` takes (`has_attribute`, `attribute`, `set_attribute`, `remove_attribute`, `child`) are `std::string_view`: no string is made to look an attribute up, and the custom attributes are found by name without one. Source compatible; the ABI is not.
- **CLI:** every usage error exits with `2` (it was the parser's `105`, `109`, ...), as `argparse` and `getopt` do; `0` and `1` are as before.
- Fixed a use-after-free in `Attribute.remove()` / `element.remove_attribute()` of a built-in attribute such as `cx`: the element that holds the defaults was destroyed before it was read. It went unnoticed on glibc and crashed the test run on musl (aarch64).
- **`novasvg py ...` is the Python half of the command, like `httpp py ...`** ([ADR-0024](docs/adr/0024-py-namespace-and-the-old-cli-retired.md)). `novasvg py path` (or `novasvg py --cmake-dir`, `--include-dir`, `--lib-dir`, `--header-path`, `--binary-path`) prints where the SDK of the installation is; every other command is the native executable, as before. The executable of an SDK install answers `py` with how to get the Python install.
- The `novasvg` launcher runs the executable with `subprocess.call` on every platform and returns its exit status; on POSIX it used to `exec` it.
- **Removed: the old CLI forms.** `novasvg --cmake-dir` and the other path flags without `py` (now an unknown option), `python -m novasvg --cmake-dir` (now `python -m novasvg py --cmake-dir`, so CMake `execute_process` calls change too), `novasvg cli ARGS`, the script `novasvg-cli`, `--include-path`, `--cmake-path`, and the module `novasvg.native_cli` (`novasvg_cli_path()`, `run()`: use `subprocess` with `novasvg_cli.binary_path()`).

## [0.12.0] - 2026-12-17

### Changed

- **What a `<use>` instantiates is not part of the document.** The copy of the target that `<use>` builds under itself was visible to `children()`, `query_selector_all()` (a `g` selector found the `<g>` and its copy under every `<use>`) and the sibling functions; it is hidden from them now. It is drawn as before.
- **A `node`, `element` or `text_node` keeps its `document` alive.** It was a raw pointer into the tree: using one after the document was freed crashed (in Python, a plain `doc.query_selector_all(...)[0]` on a document nobody else held). `document` is now `enable_shared_from_this` and every handle owns a share of it, so `load_file()` and `load_data()` return `std::shared_ptr<document>` (was `unique_ptr`) and the tree lives until the last handle is gone. Python needs nothing extra: `Document.load_*` hands out the same shared owner.
- **A style declaration's value is trimmed.** `style="fill: red"` gave `attribute("fill")` the value `" red"`; it is `"red"`.
- **`set_attribute("style", ...)` applies the declarations in it** (it stored the text and changed nothing).
- **`has_attribute()`, `attribute()` and `set_attribute()` see the unknown attributes too.** `data-*`, `aria-*` and the like were kept for CSS attribute selectors but invisible to these three, and `set_attribute("data-k", ...)` did nothing. They read and write them now, and a later `apply_style_sheet()` selects on the new value.
- **libstb 0.12.3 is the floor (`~=0.12.3`).** The Python binding imports `libstb.Image`, `libstb.Matrix` and `libstb.Color` (the named colours as attributes and `Color` are libstb 0.12.2) and bridges its loggers with `stb::nanobind::logging_bridge` of `<stb/nanobind/logging.hpp>` (libstb 0.12.3).
- **Python: `Color` and `InvalidColorError` are libstb's, and the named colours are attributes.** `novasvg.Color is libstb.Color`: `Color.white`, not `Color.white()` (libstb makes them read-only class attributes). A background is a `Color`: the packed-int overload of `render_to_image` is gone (`Color.from_value(0xRRGGBBAA)`), as an int is not a colour anywhere in libstb, and so is the packed int of `svg2png(background_color=...)`, which takes a `Color` or a CSS string. novasvg needs the libstb that has `Color` and `logging_bridge(enabled, name)`.
- **Python: the loggers of novasvg write to `logging`.** The extension module itself installs the bridge when it is imported (`stb::nanobind::logging_bridge(true, "novasvg")`), so `logging.getLogger("novasvg").setLevel(logging.DEBUG)` shows what `novasvg`, `novasvg.svg`, `novasvg.pdf` and `novasvg.font` log. It is not `libstb.logging_bridge(True, "novasvg")`: a handler is only seen in the registry of the libstb the extension is linked with, and on musllinux the `libstb_py` of the libstb wheel has a static copy of the core of its own, so that call listened to a registry novasvg does not log to. `nova::logging` is the C++ name of libstb's logging.
- **Python: the pixel type is libstb's `Image`; `Bitmap` is gone.** `Document.render_to_bitmap` / `Element.render_to_bitmap` are `render_to_image` and return a `libstb.Image` (8-bit, straight-alpha RGBA, so no `convert_to_rgba()` step and no premultiplied view); `render(image, matrix)` draws onto an `Image`. `novasvg.Image` is `libstb.Image` and `novasvg.Matrix` is `libstb.Matrix` (the same classes, not copies), so `numpy()`, `tobytes()`, DLPack, the buffer protocol, `to_png()` / `to_jpg()` / `to_bmp()` / `to_tga()` and `write_png()` / `write_jpg()` / `write_bmp()` / `write_tga()` are libstb's. Removed with no replacement in novasvg: `Bitmap`, `Bitmap(width, height)`, `clear`, `stride`, `convert_to_rgba`, `to_bytes`, `write_to_*`, `from_array` / `from_dlpack`, `to_pil` / `from_pil`, `to_stb` / `from_stb` (use `Image(array)` and `PIL.Image.fromarray(image)`). `Matrix` is libstb's, so `is_identity` is a property there. `import novasvg` imports the Python module of libstb, and the extension no longer has a nanobind domain of its own (it would hide libstb's classes).
- **The Python names are the C++ names.** Renamed in Python, with no alias for the old one: `Document.load_from_file` / `load_from_data` are `load_file` / `load_data`, `Document.get_element_by_id` is `element_by_id`, `Document.apply_stylesheet` is `apply_style_sheet`, and on `Element` `get_attribute`, `get_local_matrix`, `get_global_matrix`, `get_local_bounding_box`, `get_global_bounding_box` and `get_bounding_box` lose the `get_` (`attribute`, `local_matrix`, `global_matrix`, `local_bounding_box`, `global_bounding_box`, `bounding_box`). The argument of `Document.query_selector_all` is `selector` (it was `content`). `Color.to_int()` is removed: use `Color.value()`.
- **A text with no `font-family` is set in `serif`, and `serif` has the metrics of Times New Roman** (ADR-0021). The initial value of `font-family` is the browser's own, and a browser's is a serif, so the text of an SVG that names no font was wider than in Chromium (DejaVu Sans against Times). `serif` is now Times New Roman, then Liberation Serif, Tinos, Nimbus Roman or FreeSerif, whichever is installed (DejaVu Serif is no longer the Linux stand-in: it is wider), then the embedded fallback, which is Tinos (regular, bold, italic and bold italic, 13 KB each, SIL OFL 1.1, `data/fonts/LICENSE-Tinos.txt`) in place of DejaVu Serif. `serif` italic is a face of its own now, not the upright one. `sans-serif` and `monospace` are as they were. A document that relied on the old default writes `font-family="sans-serif"`.

### Added

- **`document::to_svg(indent)`, `document::save_svg(path, indent)` and `element::to_svg(indent)`.** The document as SVG text: what novasvg understood of the file, not the file itself. Loading the text gives a document that draws the same, and writing that gives the same text (checked on every sample file of the repository, pixel for pixel). Kept: elements and attributes under the names they were written with, including what novasvg does not draw (`<metadata>`, `<desc>`, `<rdf:RDF>`), text, the content of a `foreignObject` as it was read, `<a>`, `xlink:href` and `xml:space`, and the stylesheets, written as one `<style>` each first in the root (the `<style>` elements of the file are merged into one; a sheet given to `apply_style_sheet()` is one more). Every attribute is written in the form that keeps its value winning: file attributes stay attributes, what a `style` gave stays in a `style`, what `set_attribute()` changed to a CSS property goes into a `style` as `!important`, and what a stylesheet gave is not written (the stylesheet gives it again); `var()` stays `var()`. `xmlns` and, when `xlink:href` is used, `xmlns:xlink` are declared on the root if the file did not. Nothing is added inside `<text>` or an element that holds text, so the text is not changed; `indent` is what goes in front of a line once per level, and an empty one writes a single line. Lost: comments, processing instructions, the XML declaration, DOCTYPE, the `type` and `id` of `<style>` elements, and the order of the attributes of an unknown element. `element::to_svg()` writes an element alone: no stylesheet, so every value it has now is a plain attribute. Python: `Document.to_svg()`, `Document.save_svg()`, `Element.to_svg()`.
- **`<a>` is written `a`, and `xlink:href` and `xml:space` keep their prefix.** `element::name()` of an `<a>` is `a` (it is still drawn as a group, and `g` and `a` are different tags for a selector: `a` does not match a `<g>`, nor `g` an `<a>`). The two attributes that have a second spelling, `xlink:href` and `xml:space`, are listed by `attributes()` under the name they were written or set with (`attribute("href")` and `attribute("xlink:href")` find the same one).
- **Elements novasvg does not know stay in the tree.** `<metadata>`, `<desc>`, `<title>`, `<sodipodi:namedview>`, `<rdf:RDF>` and the like were skipped whole by the parser; now each is an element under the name it is written with, with its attributes, its text and its children (everything inside an unknown element is unknown too). They are for the API and for `to_svg()`, never drawn, never touched by a stylesheet, and `use`, `switch` and the filter and gradient code pass over them as before. `element::name()` is the written name (`rdf:RDF`), `children()`, `first_child()`, `child(name)`, `query_selector_all()` (by tag, `#id`, `.class`, `:first-child`, `:nth-child()`... and `*`) and `element_by_id()` reach them, and `attribute()`, `attributes()` and `set_attribute()` work on them: `id` and `class` are properties as everywhere, every other attribute is kept as the string it was written with (`style` and `xlink:href` stay as written). An end tag closes the nearest open unknown element of its name (with what was left open inside it), and an end tag with none open is an error, as in XML: `<g><br><rect/></g>` does not load, as before, instead of swallowing the rect. Comments in an unknown element are still dropped. Because they are elements now, `:first-child`, `:nth-child()`, `:only-child`, `:empty` and the sibling combinators count them, as CSS says.
- **Navigation: `node::next_sibling()` / `previous_sibling()`, `element::first_child()` / `last_child()` and `element::child(name)`.** They walk the children the way `children()` lists them (elements and text nodes), one step in constant time, and `child(name)` is the first child element with that tag (`g` also finds `<a>`). Null nodes at the ends. Python has the same names.
- **`nova::svg::attribute`: an attribute as a live handle, and `element::name()`, `element::attributes()`, `element::remove_attribute()`.** `element::attribute(name)` returns an `attribute` (it was a `const std::string&`; use `.value()`): a handle made of the element and the name, so it sees later changes, is null while the element has no such attribute, and keeps the document alive. It has `name()`, `value()`, `set_value()` (adds the attribute if it is null), `remove()` and `as_int()` / `as_double()` / `as_bool()` with a default, as in pugixml. `set_attribute()` now returns the `attribute` it set and `remove_attribute()` returns whether there was one. `element::name()` is the tag (`circle`; `g` for `<a>`, which novasvg draws as a group). `element::attributes()` lists the attributes as handles: the known ones in the order they were first set, then the unknown ones (`data-*`, `aria-*`) sorted by name. `remove_attribute()` takes an attribute away whichever source gave it its value (the file, its style, a stylesheet) and puts what it set back to the default. Python: `Element.name` (a property), `Element.attribute()` returning an `Attribute` (properties `name` and `value`, the latter assignable; `is_null()`, `remove()`, `as_int()`, `as_double()`, `as_bool()`), `Element.attributes()`, `Element.remove_attribute()`.
- **`cmake --install` installs libstb beside novasvg with every provider.** With `fetch` libstb installed itself already; with the wheel (`python`, `uv`, `pip`) `polybind_install_dep(libstb SDK)` (polybind 0.8.2) now installs the library, the headers and a CMake package of libstb below the prefix, so `bin/novasvg` runs from the installation (its RUNPATH `$ORIGIN/../lib`) and `find_package(novasvg)` finds libstb in the same prefix. With `system` libstb stays where it is installed. A wheel build (`SKBUILD`) does not take libstb along: it depends on the libstb wheel. polybind 0.8.2 is the floor.
- **`nova::image`, `nova::color`, `nova::matrix`, `nova::path` and `nova::logging`** (`<nova/types.h>`, `<nova/logging.h>`): the public headers, the README and the examples use these names, so code that only uses novasvg does not have to write `stb::`. They are aliases of the libstb types (`using image = stb::image;`, `namespace logging = stb::logging;`), the same types and not wrappers, so existing code that says `stb::image` keeps compiling.
- **`novasvg/polybind_runtime/bundle.json`**, the report of the native dependencies the build resolved (libstb: version, provider, runtime requirement, nothing installed into the wheel); `polybind bundle --package novasvg` prints it.
- **`nova::vg::set_system_fonts_enabled()` / `system_fonts_enabled()`: the installed fonts are a setting.** With them off, only the fonts you added and the built-in ones answer, so text comes out the same on every machine. It can be changed at any time, from any thread, takes effect on the next lookup and can be undone; switched off before the first text is drawn, the installed fonts are never read. Python: `novasvg.fonts.set_system_fonts_enabled()` / `system_fonts_enabled()`. Command line: `--no-system-fonts`. The cache keeps the installed faces apart from the added ones (`font_face_cache::load_system()`, `use_system_fonts()`), so switching them off never hides a font the application added.

### Removed

- **The build macro `NOVA_DISABLE_LOAD_SYSTEM_FONTS`.** It was read where the global font cache is defined, which is in the compiled library: a definition on the executable that wanted it (a test) never reached it, so the installed fonts were loaded anyway (the embedded-font test failed on macOS, where Arial and Times New Roman are installed, and passed on Linux only because the installed DejaVu is the embedded font). The runtime setting replaces it.
- **The build macro `NOVA_DISABLE_FONT_FACE_CACHE_LOAD`.** Nothing set it, and libstb, which does the loading, is a required shared library, so the build that answered `-1` from `add_font_file()`, `load_file()`, `load_dir()` and `load_system()` could not exist. They now always load; whether the installed fonts are used at run time is `set_system_fonts_enabled()`.

### Changed

- **Every file argument is an `stb::path`, and Python takes a `pathlib.Path`.** `document::load_file`, `document::save_pdf` and `vg::add_font_file` take `const stb::path&` instead of `const std::string&` (a `std::string` or a string literal still converts), and read and write through libstb's path, so a non-ASCII name works on Windows too. In Python `Document.load_from_file`, `Document.save_pdf`, `fonts.add_font_file` and `Bitmap.write_to_png/jpg/bmp/tga` and `Bitmap.write` accept a `str`, `bytes` or `os.PathLike` (before, only a `str`: a `pathlib.Path` was a `TypeError`). The keyword is `path` everywhere (it was `filename`), as in libstb. The C++ samples and the quick start use `stb::path` and no `std::filesystem`.
- **libstb 0.12.** Its API takes `stb::path` (UTF-8 text) instead of `std::filesystem::path`, so the font and image loading code converts where it calls libstb (`font_face_cache` keeps its `std::filesystem::path` signature), and the tests make their temporary files in an `stb::temp_path`. The dependency range is `~=0.12.0`.
- **No more "header-only" / "single-header" claims.** novasvg is a compiled library on top of libstb: the package description, the Python docstring, the documentation pages and footers, the Doxygen brief, the coverage dashboards, the install note and the CMake comments say so now. The install note no longer suggests copying `include/novasvg/` or downloading a `novasvg.h`.
- **Embedding novasvg in another project works again.** libstb is resolved from novasvg's own settings (`polybind_deps_load(ROOT ...)`) instead of the parent project's, and the `polybind_deps_record` target is only added when novasvg is the top-level project. The benchmarks documented the wrong override name for a local tree (`FETCHCONTENT_SOURCE_DIR_NOVASVG_SRC` is the right one).

- **One standard for header guards.** Every header under `include/nova` and `src/sources` (and two helper headers) has `#ifndef` / `#define` / `#pragma once` / `#endif // NAME`, with a name that follows its place in the tree (`NOVASVG_SVG_H`, `NOVAVG_FONT_H`, `NOVAVG_INTERNAL_FONT_H`, ...). `svg.h` had the generic `NOVA_H`, and a public and an internal `font.h` could not have had distinct guards under the old names. `src/sources/vg/internal.h` lost a second, older guard.

- **libstb is a declared dependency, resolved by polybind.** `[tool.polybind.deps.libstb]` in `pyproject.toml` (`~=0.12.0`) replaces the `FetchContent` block, `NOVA_LIBSTB_GIT_REPOSITORY` and `NOVA_LIBSTB_GIT_TAG`. The wheel now requires the `libstb` wheel (the `stb` extra is gone) and is built against that same libstb, instead of master fetched at build time and then loaded from a different libstb at run time. A CMake configure needs Python with polybind; `-DPOLYBIND_DEPS_PROVIDER_LIBSTB=fetch` builds libstb from git (the tag is recorded in `polybind.lock`), `NOVA_SANITIZE` does that on its own. The CLI in the wheel finds libstb (its runpath pointed at a directory that does not exist in a wheel).

### Added

- **PDF: text can be real text in an embedded font** (ADR-0019), chosen per call like Illustrator's outline-or-embed: `render_to_pdf(text=...)` / `save_pdf(..., text=...)` (C++ `document::pdf_text`, Python `PdfText`) and `novasvg --pdf-text outlines|embed|embed-ignore-license`. `outlines` (the default) is what it always was. `embed` writes the text in a subset of the font (a Type 0 font, the glyphs the page uses, `/ToUnicode` and an `/ActualText` per run); a font whose license (OS/2 fsType) forbids embedding, or that is CFF or a variable font at a chosen weight, keeps its text as outlines and a warning is logged once per font. `embed_ignore_license` skips the license check: whoever asks for it answers for the license. Needs libstb with `stb::subsetter`. Checked with pdfium, pypdf and fontTools.
- **PDF: the text can be selected, searched and extracted** (ADR-0018). The outlines that draw text are now accompanied by an invisible text layer (text render mode 3, a font without glyphs and a `/ToUnicode` map), so a viewer can select, search and copy the text; nothing is drawn differently (the 68 sample PDFs render pixel for pixel as before). A text that is filled and stroked is written once, text that only makes a mask is not written, and hidden text never was. No font program is embedded. Right-to-left text is extracted in its visual order.
- **`Document.title` / `document::title()`**: the text of the root `<svg>`'s first `<title>` child. `render_to_pdf()` writes it as the PDF's `/Title`.
- **One document can be rendered from several threads at once** (ADR-0017). Layout and the paint-bounding-box memo, which a `const` call fills in lazily, are done under a lock on the document; checked with ThreadSanitizer over every sample. Documents that share nothing were already independent. Errors stay values, not exceptions (ADR-0017 writes that down).
- **PDF: `<mask>` and clip masks stay vector** (ADR-0016). A group with one `<mask>` (luminance or `mask-type: alpha`) or one clip path that needs masking (several shapes, text, `<use>`) is a PDF soft mask over a transparency group instead of a bitmap: the shapes and text stay vector at any zoom and the file does not grow with the page. Opacity and `mix-blend-mode` on the same group compose with it. A mask and a clip mask together on one element, a filter, and a mask or clip path that has a mask or clip path of its own still go through a bitmap, as before. Known difference: a PDF luminosity mask weighs R, G, B as 0.30 / 0.59 / 0.11, an SVG one as 0.2125 / 0.7154 / 0.0721, so a saturated colour in a mask differs by up to about 13 % (grey, black, white and gradients between them are identical). New in the internal canvas API: `layer_params::mask` / `layer_mask`, `canvas::vector_masks()`.
- **Python: what the C++ API and the CLI had.** `novasvg.fonts.add_font_file(path)` (every face of a .ttf/.otf/.ttc, returns how many), `novasvg.fonts.measure_text(text, font_family, font_size, bold=False, italic=False)` and the numeric-weight form `measure_text(text, font_family, font_size, 700)` (returns `TextMetrics`: `width`, `ascent`, `descent`, `line_gap`; `True` means bold, not weight 1), `novasvg.is_valid_selector(selector)`, and `Document.render_to_pdf(mode=PdfMode.VECTOR, dpi=192.0)` / `Document.save_pdf(filename, mode, dpi)` with `novasvg.PdfMode.VECTOR | RASTER`.
- **`nova::svg::is_valid_selector(selector)`**: `query_selector_all()` returns an empty list both for a selector that matches nothing and for one that is wrong; this tells them apart. `novasvg query` uses it, so a bad selector is an error (exit 1, "Invalid or unsupported selector") instead of "Found 0 element(s)" with exit 0.
- Tests for the XML prolog and entities (`test_xml_prolog.cpp`: DOCTYPE, comments, predefined entities, character references, CDATA; a DTD `<!ENTITY>` is not expanded, now a documented limit) and for the dash fix (`test_stroke_dash.cpp`). ADR-0013 now holds the measured parse shares (5% to 20% of a render for drawings) and is closed as not worth a rewrite.
- **`monospace` and `serif` have an embedded fallback**: DejaVu Sans Mono and DejaVu Serif (regular and bold each, Latin subsets, 12 to 17 KB each) are compiled in next to DejaVu Sans, so on a machine without fonts `font-family: monospace` is drawn with equal-width characters and `serif` with serifs, instead of the proportional Sans. There is no oblique Mono or Serif, so an italic request gets the upright face. The Mono and Serif subsets are from DejaVu 2.37, the Sans ones from 2.35. The full Mono and Serif fonts are not kept in the repository, only the subsets: `tools/gen_default_font.py` takes the directory that holds them as its argument.
- **`novasvg in.svg -o out.pdf` writes a real one-page vector PDF** (page size = the SVG's size) instead of a PNG with a `.pdf` name. `-w`, `-H`, `-s` and `-b` do not apply to a PDF and print a warning. Any other unknown extension is still PNG.
- **`NOVA_SANITIZE`** CMake option: builds novasvg and the libstb it fetches with AddressSanitizer and UndefinedBehaviorSanitizer (GCC and Clang). Off by default in every build type, and `pyproject.toml` pins it off for wheels. With `NOVA_BUILD_PYTHON` it warns that `import novasvg` needs `libasan` preloaded; run the C++ tests under it instead.
- **`nova::vg::add_font_file(path)`** (new public header `nova/vg/font.h`): registers every face of a font file under the family name, weight range and italic flag the font declares. It is what `measure_text` and the tests need to use a font from a file without touching internal headers.
- **`measure_text(text, family, size, int weight, bool italic = false)`**: the numeric `font-weight` form (1 to 1000, clamped). `measure_text(..., 700)` equals `measure_text(..., true)`; the `bool bold` form stays.
- **PDF output: gradients with `spreadMethod` reflect and repeat** are painted as such (they were written as pad), and a `pdf_canvas::set_info()` / `/Info` entry with the producer and, for callers of the canvas, a title. A page has no date, so the same drawing still gives the same bytes.
- **`foreign_object_font::weight`** (`nova/svg/foreign_object.h`): the CSS font-weight (1 to 1000) a foreignObject painter is asked to draw with. `bold` stays and is `weight >= 600`, for painters that only know regular and bold; novasvg sets both.
- **`@font-face` `font-weight` descriptor**: one weight, a keyword or a range (`300 800`). A static font is registered as the face of that weight (two rules of one family, 300 and 700, used to be two regular faces and the newest won); a variable font serves the declared range as far as its own axis goes. With no descriptor a variable font keeps its whole axis. New `font_face_cache::add_font_face(family, weight_min, weight_max, italic, face)`.
- **Variable fonts render at the weight asked for.** An installed variable font (Open Sans, Inter, Roboto Flex) is one face for every weight; `font_face_cache` now sets its weight axis to 700 for bold and 400 for regular (the result is made once per face and kept), so `font-weight: bold` is no longer drawn regular. This needs libstb with `font::with_weight` (variable fonts).
- **`font-weight` is a number from 1 to 1000** end to end (`css_font_weight` is an `int` now; it was `normal` or `bold`). `bolder` and `lighter` follow the parent's weight as CSS asks, an invalid value is regular as before, and a variable font is set to that weight (clamped to its axis); for static faces the nearest weight wins and, on a tie, the heavier face for a heavy request. `font_face_cache::get_font_face*` take an `int weight` (the `bool bold` forms stay). A variable font added by hand (`add_font_face`, `@font-face`) takes its weight range from its own `wght` axis.
- **`nova::svg::measure_text()` and `nova::svg::text_metrics`**: size a piece of text (width, ascent, descent, line gap) without building a document. It uses the same font-family list lookup, shaping and kerning as `<text>`, and the tests check it against the box of a real `<text>` element.

### Changed

- **PDF: all the W3C blend modes** (`overlay`, `color-dodge`, `color-burn`, `hard-light`, `soft-light`, `hue`, `saturation`, `color`, `luminosity`) are written to the page; only the six oldest were, the rest came out as `Normal`. `add` has no PDF name and stays `Normal`. See ADR-0015 for the fade gradients; a two-colour fade interpolates non-premultiplied in PDF and, it seems, premultiplied in the raster render.
- **PDF: a gradient whose stops have different alpha (a fade) is painted as one**, as a luminosity soft mask (`/SMask`) over the same gradient, in linear and radial form, with pad, reflect and repeat, on fills and strokes, under transforms, `fill-opacity` and group `opacity`. It used to be painted opaque, with a warning. Checked against the raster render with pdfium and poppler (mean difference under 1.2 per channel on a test page), and `qpdf --check` finds no errors. Every graphics state now names its soft mask (`/SMask /None` when it has none).
- **A zero-sum `stroke-dasharray` is `none`** (SVG 1.1 section 11.4), where it used to reach libstb as it was: libstb logged "the dash pattern is not usable" for every stroke, which mermaid's `stroke-dasharray: 0` turned into dozens of warnings on stderr for one diagram (35 on `40-erd-relations`, now 0). The rendering did not change.
- **`pyproject.toml` uses `[[tool.dynamic-metadata]]`** for the version (the `[tool.scikit-build.metadata]` table is deprecated and scikit-build-core warned about it on every build). That table is read from scikit-build-core 1.0.0 on (0.11.x and 0.12.x ignore it and silently build `0.0.0`), so `requires` is `>=1.0.0` now (built and tested with 1.0.0, 1.1.0 and 1.1.2); with build isolation pip installs the newest one anyway.
- **The embedded fallback fonts are byte arrays now, not base64.** `src/sources/vg/default_font.h` (98 KB of base64 text) is gone: `tools/gen_default_font.py` writes the Latin subsets as zlib-compressed `data/fonts/embedded/*.ttf.z` (125 KB in all, committed), and `cmake/EmbedFile.cmake` turns them into a header of `unsigned char` arrays in the build tree at configure time. The build needs no Python or other tool. The font bytes are identical to before. (The old generator script wrote to a path and a namespace that no longer existed; it works again.)
- **`novasvg query --json` printed invalid JSON**: the `global_bbox` object was never closed (and had a stray quote), and strings were not escaped, so an attribute value or a Windows path in `info --json` could break it too. All strings go through one `json_escape` now.
- **Layers and patterns are part of the `canvas` interface.** `canvas` gained `begin_layer` / `end_layer` (a group with opacity, blend mode and, for masks, clip masks and filters, a callback that runs on its pixels), `set_pattern` and `raster_scale`. The svg layer no longer casts to `pdf_canvas` or `raster_canvas`; a PDF page decides itself whether a group is a vector transparency group or a bitmap. Output is unchanged: the sample renders and 68 sample PDFs match the build before the change byte for byte (except the fix below).
- **foreignObject text uses numeric weights.** A run's style is `{weight, italic}` instead of two bits: `font-weight: 300` or `550` inside the HTML reaches the face (a variable font is set to it), `<b>` and `<strong>` are `bolder` than the weight they sit in (400 gives 700, 700 gives 900), and `lighter` and `bolder` follow the parent. `measure_foreign_object` takes an `int weight` instead of `bool bold`.
- Faces of equal distance in the cache: up to 500 the lighter face wins, above 500 the heavier one (the CSS font matching order); a variable font's bold flag no longer counts against it when its weight range holds the request.
- novasvg builds against the builder-style libstb API: `stb::loader(...)` for decoding images and `stb::shaping(...)` for shaping a part of a run replace `stb::load_options` and `stb::shape_options`, which libstb no longer has.
- `svgparser.hpp` split into `svg_style.h` (types and declarations) and `svg_style.cpp` (bodies); the CSS helpers are no longer copied into every translation unit that included the header.
- **Every `mix-blend-mode` keyword is supported**: `color-dodge`, `color-burn`, `hard-light`, `soft-light`, `hue`, `saturation`, `color` and `luminosity` join the nine that worked (libstb 's new `blend_mode` values; they painted as `normal` before). Keywords are matched case-insensitively; `plus-lighter` is a composite operator in CSS, not a keyword of this property, so it still paints as `normal`. Intentional golden changes: `golden-blend-modes` (its `color-dodge` and `hard-light` tiles) is re-baselined and `golden-blend-modes-2` is new; sample pixels of both agree with the W3C formulas to within one level. A unit test covers all eight keywords.
- **Gradients and textures are plain objects.** The malloc'd, hand-counted `paint_t` family (`solid_paint_t`, `gradient_paint_t` with a stops array after the struct, `texture_paint_t` with a `shared_ptr` constructed in place, `paint_create_*`, `paint_reference/destroy/get_reference_count`, `canvas_set_paint/get_paint`, `paint.{h,cpp}`) is gone. `gradient_paint` (a `std::vector` of stops, clamped and made non-decreasing when it is set) and `texture_paint` are structs, `paint_source` is a `std::variant` of the two, and a canvas state holds a `std::shared_ptr<const paint_source>` (none means the plain color), so a saved state shares the paint without a count. Sampling (`paint_gradient`, `paint_texture` in `paint_spans.cpp`) is unchanged; output is identical (golden, tolerance 0).
- **`font_face_cache` is a plain class.** The C layer under it (`font_face_cache_t`, `font_face_cache_create/reference/destroy/reference_count/reset/add/add_file/get/load_file/load_dir/load_sys`, with its hand-made reference count) is gone: the class owns the table and the mutex, has a public constructor (an empty cache; the global one loads the system fonts on first use) and the methods `add_font_face`, `add_file`, `load_file`, `load_dir`, `load_system`, `reset`, `get_font_face_local`. Selection is unchanged (bold and italic, then width, then weight, the newest face wins a tie); output is unchanged (golden, tolerance 0).
- **The font layer is stb::font.** `font_face` is a shared pointer to a `stb::font` (`get()` returns it; two copies are the same face when `get()` is equal) and `font_face_data`, its glyph cache, its mutex, its C-style out-parameter metrics and its manual reference count are gone: what depends on a pixel size (shaping, glyph outlines, `x_height`, `glyph_boxes`) lives in `sized_font`, and the outlines are cached inside libstb now (`font::outline`). Files and memory load through `stb::font::open`/`from_memory`; `add_font_face_from_data` and `font_face(data, length)` copy the bytes (no `destroy_func`/`closure`); `font_face_cache_get` returns a `font_face`. The hand-written UTF-8/16/32 `text_iterator` and `text_encoding` are gone (text is `std::u32string_view`, decoded with libstb's `utf8_decode_lossy`, encoded with `utf8_encode`); `font_face.{h,cpp}` is now `font_face_cache.cpp`. Removed the C canvas calls nobody used (`canvas_add_glyph`, `canvas_clip_text`, `canvas_font_metrics`, `canvas_glyph_metrics`, `canvas_text_extents`, `canvas_select_font_face`, `canvas_add_font_face`/`_file`, `canvas_set/get_font_face(_cache)`). Output is unchanged (golden, tolerance 0; a 1500-line text benchmark renders byte-identical and as fast as before). Malformed UTF-8 in text now becomes U+FFFD per bad byte (it decoded to arbitrary code points before).
- The Python module's nested build now gets `FETCHCONTENT_SOURCE_DIR_LIBSTB` too, so it builds against the same libstb as the rest.
- **`mix-blend-mode: overlay`** is supported (libstb's `blend_mode::overlay`; it painted as `normal` before). `golden-blend-modes` is re-baselined for it, the only golden image that changed; a unit test checks the W3C formula. `color-dodge`, `color-burn`, `hard-light`, `soft-light` and the non-separable modes are still treated as `normal`.
- **The Python module builds again**: `binding.cpp` follows the current font API (`global_font_face_cache()`, `sized_font`); its nanobind module has a domain of its own (`NB_DOMAIN novasvg`), so `import libstb, novasvg` no longer aborts on both registering `stb::matrix`; the extension's runpath points at `libstb/sdk/lib`, where libstb installs its library now.
- **Spans, base64, pixmap and parsers from libstb or shared** (libstb `span_set`, `try_base64_decode`, `premultiplied_image::fill` / `into_image`): `span_buffer_t` and the `novasvg_array_*` macros are `stb::span_set` (about 170 lines); `base64_decode` is `stb::try_base64_decode` (browsers' forgiving decode: white space ignored, padding optional but complete); a finished render leaves the canvas without a copy; `vg::blend_mode` and the CSS mix-blend-mode enum are `stb::composite_op` + `stb::blend_mode`. `utils.cpp` is gone: the SVG number and separator parser lives once in `parserutils.h` (`parse_number` leaves its input alone when it fails), and the transform list and path data parsers use it. A transform with an `em` or `ex` length is invalid (it was by accident of the exponent rule, only sometimes). Golden images identical.
- **Dead code out of `rasterize()`**: `cubics_only` (quadratics raised to cubics before libstb's rasterizer, which converts them itself); golden images identical.
- **Row compositing and font discovery come from libstb** (libstb issues 10 and 11). The Porter-Duff operators and CSS
  blend modes on rows of premultiplied pixels are `stb::composite_row` / `stb::composite_solid_row` (about 280 lines of
  `blend.{h,cpp}` and the hand-written SSE2 fill are gone; gradient and texture sampling stay). The font cache lists
  faces with `stb::font::scan` / `system_fonts` (the sfnt reader of `font_face.cpp` is gone, about 250 lines) and picks
  a face by bold, italic, width and weight, so `DejaVu Sans` no longer resolves to the Light or Condensed face; a face
  is also known under its legacy family name (`DejaVu Sans Light`). The system font folders are libstb's (user font
  folders are now searched too). Output unchanged: golden images identical at tolerance 0.
- **The library is split into `nova::svg` and `nova::vg`.** `nova::vg` is the drawing layer (canvas, `pixmap`, fonts,
  PDF output) and `nova::svg` the SVG engine on top of it; the headers live under `include/nova/`. foreignObject
  rendering is an extension (ADR-0010).
- **STL-like naming.** Types, functions, members and enumerators are `snake_case`; keywords used as names get a
  trailing underscore (`auto_`, `class_`, ...). A variable, member or parameter that has the name of a type gets a
  trailing underscore as well (`fill_rule_`, `selector_()`), and `rect::Empty` is `rect::empty_rect`.
- **`Bitmap` is `vg::pixmap`; the public image type is `stb::image`** (ADR-0003). Fonts and image codecs come from
  libstb (ADR-0005, ADR-0006).

### Fixed

- **A `white-space: break-spaces` label wraps where a browser wraps it.** That is mermaid's wrap mode (`display: table; white-space: break-spaces; width: 200px`), and in it the space at the end of a line is kept and takes up room, unlike in `normal`, where it hangs: a word goes on a line only if the space after it fits too, and a centred line is centred with its space (half a space to the left). novasvg counted the word alone, so `mermaid-13-flowchart-long-label` came out in 5 lines where Chromium has 6, with the lines half a space off. The last word of a paragraph has no space after it, so it still fits as before; `normal`, `nowrap` and `pre` are as they were.
- **Windows wheel tests: two tests that assumed Linux.** `test_query_rejects_a_selector_that_is_not_one` ran the binary without `native_cli._cli_environment()` (exit status `0xC0000135`, `stb.dll` not found), and `test_no_dll_directory_is_registered_off_windows` expected no handles everywhere; it now expects libstb's directory exactly where `os.add_dll_directory` exists and the library was taken from its wheel.
- **Windows: `import novasvg` finds `stb.dll` without importing libstb, and the CLI tests find it too.** `novasvg/polybind_runtime` (polybind 0.7.3) now looks the libstb package up on `sys.path` and registers its `sdk/lib` with `os.add_dll_directory()` instead of importing the package, so it also works with libstb blocked (`test_bitmap_interop_no_numpy`). The CLI tests run the binary with `native_cli._cli_environment()`, which puts that directory on `PATH` (a binary has no `add_dll_directory`), and `test_import_registers_the_libstb_dll_directory_only_where_there_is_one` no longer replaces the real `os.add_dll_directory` on Windows with a no-op.
- **Windows wheels build and import.** `delvewheel repair` looked for `stb.dll` and failed with "Unable to find library: stb.dll", because the DLL is in the libstb wheel, not in this one: `[tool.cibuildwheel.windows]` excludes it, as Linux and macOS already did. Without a runpath `import novasvg` also needs libstb's DLL directory to be registered first, so `novasvg/__init__.py` imports `novasvg.polybind_runtime` (written into the wheel by `polybind_package()`, polybind 0.7.2), which imports libstb; it replaces the Windows-only `import libstb` that was there.
- **PDF: a gradient or a tiling pattern inside a group was drawn at three quarters of its size and mirrored in y.** In a group (`opacity`, `mix-blend-mode`, a mask) the PDF content works in pixels, but the pattern matrix still carried the page's px to pt scale and flip. Only the fade mask of ADR-0015 knew it. Gradients under group opacity now reach their far end (checked against the raster render with pdfium and poppler).
- `Element` and `Document` shared their size-fitting and layer-blending code by copy; it is one helper now. No change in output.
- **Fixes of 0.11.5 and 0.11.6, brought over from the header-only line.**
  - A `<line>` that runs left or up (`x2 < x1`, `y2 < y1`) has a box of positive size. A negative one made the box empty, so a group with `opacity` that held only such a line (d3's axis ticks, `y2="-111"`; Mermaid's gantt grid) drew nothing.
  - `<foreignObject>` text wraps after a hyphen, like a browser: Mermaid's `DELIVERY-ADDRESS` is two lines at 120 px. A line breaks right after a hyphen-minus inside a word, except after a hyphen that opens the word or follows another hyphen and before a digit or another hyphen (`a-1`, `--x` stay whole). Measure and paint use the same rule.
  - `<foreignObject>`: `<code>`, `<tt>`, `<kbd>`, `<samp>` and an inline `font-family: monospace` (also after a quoted name, `'Courier New', monospace`) are drawn and measured with the `monospace` face.
  - `<foreignObject>`: a word too long for a label that may wrap overflows at its natural size from the box's left edge instead of being condensed into the box; only a `white-space: nowrap` line wider than its box is condensed.

- **PDF output kept the opacity of a gradient fill.** `fill-opacity` (and any alpha shared by all stops) on a gradient was dropped, so translucent gradients came out opaque in PDF. A gradient whose stops differ in alpha (a fade) is still painted opaque, with a warning.
- **Right-to-left and Arabic text.** Text is now laid out by libstb's `font::shape`: bidirectional order, joined
  Arabic letters, ligatures, mirrored brackets and kerning come from one place, in the canvas, the PDF canvas and
  `font::measure_text` / `glyph_boxes`. Before, Hebrew came out in reverse order and Arabic letters were not joined.
  Latin text is unchanged (the 66 other golden images are bit-identical).

### Removed

- **Working files at the repository root:** `REFACTOR_CHECKLIST.md`, `checklist.md`, `playwright_render.py` and the unused
  `requirements.txt` (it said novasvg has no runtime dependencies; libstb is one). They are in the git history.
- **The C API `path_t`** (`path.cpp`, `path.h`, about 900 lines) and the bridges to it. The canvas builds and the
  rasterizer takes an `stb::outline` directly; SVG path data, arcs and the rounded-rect/ellipse shapes live in
  `outline_util.cpp` (same geometry as before: the 67 golden images are bit-identical).
- The single-header (dist) build and the vendored stb sources (ADR-0001, ADR-0005).

### Internal

- **Python coverage leaves out `novasvg/polybind_runtime`.** polybind writes that module into the install tree, so it has no file under `src/bindings/python`, and `genhtml` stopped `novasvg_coverage_total` with "source ... does not exist".
- `nova::utils` (`src/sources/utils/text.h`): `is_space`, `trim`, `ltrim`, `rtrim`, `to_lower`, shared by the svg and
  vg layers instead of per-function lambdas.
- Private C struct tags no longer share a name with a class (`font_face_impl`, `font_face_cache_impl`); a clash made
  `delete face` recurse into the class destructor.
- snake_case pass 3: the last PascalCase types (`align_type`, `spread_method`, `length_context`, `simple_selector`,
  `match_type`, `gradient_stop(s)`, `length_adjust`, `marker_units`, `meet_or_slice`, `orient_type`, `dash_array`,
  `attribute_selector`, `pseudo_class_selector`), the matching camelCase variables and members (with a trailing `_`
  where the name equals a type), and `property_id` enumerators. SVG attribute names in strings stay as the SVG spells them.
- `NOVA_INLINE` is gone (it was `inline`); `include/nova/config.h` no longer defines it.
- ADR-0011 step 1: the eight C enums in `render.h` (`fill_rule_t`, `line_cap_t`, `line_join_t`, `spread_method_t`,
  `texture_type_t`, `text_encoding_t`, `path_command_t`, `operator_t`) are now `enum class`; the duplicate enum classes in
  `canvas.h` and their cast code are gone. `operator_t` became `blend_mode` (all Porter-Duff and CSS modes); `xor` is `exclusive_or` (`xor` is a C++ keyword; also `porter_duff::exclusive_or`).
- ADR-0011 step 2 (part 1): `matrix_t` and `point_t` are `stb::matrix` and `stb::point`. The 17 `matrix_*` C functions are gone:
  call sites use `stb::matrix::translation/scaling/rotation/shearing`, `.translate/.scale/.rotate/.shear`, `.then`, `.map` and
  `.inverse()`; three helpers remain in `render.h` (`map_points`, `mapped_bounds`, `parse_matrix`). `transform::inverse()`
  of a singular matrix now gives the identity instead of an uninitialised matrix. `to_matrix` (a copy) is removed.
- ADR-0011 step 3 (part 1): `font_face_t` is the class `font_face_data` (`font_face.h`); the twelve `font_face_*(face, ...)` functions
  are its member functions (`face->shape(...)`, `face->get_metrics(...)`), the loaders are `font_face_data::load_from_file/data`, and
  `render.h` lost ten declarations. Reference counting stays intrusive until the C canvas layer goes.
- Less duplication with libstb (ADR-0011): `fill_rule`, `line_cap`, `line_join` are libstb's; `stroke_style_t`, `stroke_dash_t` and
  `stroke_data_t` are `stb::stroke_style`; `span_t` is `stb::span`; the drawing state is allocated with `new` (it holds a `std::vector`).
- `color_t` (a float RGBA, plus `color_init_*`, `color_to_*` and the `NOVA_*_COLOR` macros) is gone: colours are `stb::color` everywhere,
  gradient stops included (their colour was already 8-bit through `with_alpha`; golden 0 diff). `color_parse` now fills a `stb::color`
  and the SVG code no longer round-trips colours through a packed ARGB value.
- `add_rect_path`, `add_round_rect_path`, `add_ellipse_path` are gone: `stb::outline::add_rect`, `add_rounded_rect`, `add_ellipse`
  draw the same shapes.
- Builds against libstb 6af6df8 (GPOS mark placement, `glyph_kind`, shaping of a text range): no code change was needed, golden 0 diff.
- Builds against libstb 7ede1f4 (CSS colours, Porter-Duff operators, `map_rect`, `outline::arc_to`, `tight_bounds`; `hsl()` rounds like
  browsers). Less duplication with libstb (ADR-0011): `color_parse` and the 148-name colour table, `map_points`/`mapped_bounds`,
  `arc_to`/`arc_to_radians` and `bounding_rect` are gone and `stb::color::try_parse`, `stb::matrix::map`/`map_rect`, `stb::outline::arc_to`
  and `outline::tight_bounds` are used. Three golden images (`01-venn`, `34-venn`, `42-mindmap-shapes`) changed on arc edge pixels only
  (libstb splits a semicircle into three cubics, we used two).
- `ref_count_t` is `std::atomic<int>` on every platform (the three per-compiler variants are gone).
- `README_PYTHON.md` used the C++ spelling `stb::color` in its Python examples (a rename slip); it is `Color` again. The generated
  `docs/naming-table-internal.md` is deleted and `docs/naming-table.md` is marked as the applied, historical record of ADR-0004.
- Text is shaped as a run (ADR-0012): kerning, ligatures and joined letters that cross a `<tspan>` or per-character position boundary
  are kept (`shaping_context`, libstb's `shape(utf8, begin, end)`); `letter-spacing` turns the optional ligatures off. Golden 0 diff.
- `surface_t` is `stb::premultiplied_image` (libstb issue 9): `surface.{h,cpp}` (the malloc'd, intrusively counted surface, its
  loaders and `surface_clear`) are gone. `pixmap`, `raster_canvas`, the canvas and texture paints share one through `std::shared_ptr`;
  images are decoded by `stb::image` and premultiplied with `premultiplied_image::from_image` (`pixmap_from_image`);
  `convert_argb_to_rgba` / `convert_rgba_to_argb` (unused) are removed; `base64_decode` moved to `vg/utils.cpp`. Golden 0 diff.
- `NOVA_LIBSTB_GIT_TAG` is `master` again. Checked against libstb e9702c0 (`premultiplied_image`, `image::premultiplied()`, GSUB/GPOS for
  left-to-right text): no code change was needed, golden 0 diff.
- `nova::utils` has `starts_with` and `iequals` (C++17 has neither on `string_view`); the angle-unit lambda in `vg/utils.cpp`, the `!important`
  loop, the font-file extension loop and the `data:` check use them.
- The last non-snake_case names: `property_id::RefX/RefY` -> `ref_x/ref_y`, and the unused accessors `refX()/refY()` -> `ref_x()/ref_y()`.
- Two tests for a damaged WOFF (a table that claims 16 MiB of data, a file cut in half): the font is dropped and the text falls back.
- ADR-0012 (proposed): shape a text run once and split the glyphs into fragments (`svg_text.cpp` does not do it yet).

## [0.11.5] - 2026-11-05

### Fixed

- **CSS attribute selectors on attributes novasvg has no property for.** `[data-k]`, `[data-k="1"]`,
  `.a[data-k="1"]`, `rect[data-k="1"]` and chains like `[data-look="neo"][data-color-id="color-0"].node` (what
  Mermaid 12.3 emits to color ER entities and other nodes) never matched, because the parser dropped every
  attribute it has no `property_id` for. Such attributes are now kept on the element (and copied by `<use>`) and
  matched by name. Not covered: attribute selectors against the HTML inside a `<foreignObject>`.

## [0.11.4] - 2026-10-30

### Added

- **CSS custom properties and `var()`.** `--name: value` is read from an element's `style=""` and from
  stylesheets (`:root{--c:red}`, `svg{...}`, `.a{...}`, with the usual cascade: inline over sheet, `!important`
  over both), custom properties **inherit** down the tree, and `var(--name)` / `var(--name, fallback)` is
  replaced in every property value, in presentation attributes as well as in `style` and sheets. A custom
  property can use `var()` itself (what a theme chain like `--_fg: var(--pele-fg, #1f1f1f)` does); the
  fallback is used when a property does not exist or cannot be resolved (a cycle); a value that cannot be
  resolved at all is left unparsed, as if it were not there. Names are case-sensitive. Values are resolved
  once the document (and every sheet applied so far, `Document::applyStyleSheet()` included) is known, so a
  sheet that comes after the element still counts, and a `<use>` copy gets the value its original computed.
  Before this, any `var()` made the property invalid -- a `fill="var(--c)"` was painted black -- which broke
  SVGs that theme themselves with CSS variables (e.g. [pele](https://pele.run)'s output).
  Not covered yet: `var()` inside the HTML of a `<foreignObject>`, and `calc()`/`env()`.

- Benchmarks: a **Human defect grade (HDG)** next to RMSE, which counts pixels rather than what a person
  sees. Every render is graded against the Chromium one on an ordinal scale where lower is better:
  `0` accurate, `1` defective, `2` broken. The grades are kept by hand in `benchmarks/ratings.json`
  (`{"hdg": 0|1|2, "note": ...}` per sample and engine; a first draft covers the 60 samples x 6 engines),
  merged by `report/gather.py` into `render_benchmark.json` (`hdg` / `hdg_note` per cell, per-engine counts
  in `summary`, the metric's description under `metrics.hdg`) and shown in the report as a check / warning /
  stop icon under each render, a legend, and an HDG column in the engine table. An unrated render shows as
  "not rated"; a grade that is not 0, 1 or 2 is reported and ignored.

### Changed

- Benchmarks: nanosvg has no version macro and no release tags, so the report now shows the commit the
  bench was built against (`git 239e102`) instead of a placeholder. CMake reads it from the fetched checkout
  and passes it to `nanosvg_native_bench` as `NANOSVG_COMMIT`.
- Benchmarks: the RMSE comparison against the Chromium ground truth (`benchmarks/python/compare.py`)
  decodes the PNGs with [libstb](https://github.com/MohammadRaziei/libstb) instead of Pillow. It is
  lighter and about 5x faster to decode, and the pixels it reads are identical, so the RMSE values do
  not change. `benchmarks/python/requirements.txt` lists `libstb>=0.7.0` in place of `Pillow`. Pillow stays an
  optional extra for `Bitmap.to_pil()` / `Bitmap.from_pil()`.

### Tests

- `test_benchmark_report.py` covers the HDG merge, the per-engine counts, the "not rated" and invalid-grade
  cases and the icons in the page.
- The benchmark tests (`test_benchmark_corpus.py`, `test_benchmark_report.py`) build their PNGs with
  libstb instead of Pillow. `libstb>=0.7.0` joins the `test` extra and `requirements-dev.txt`; Pillow is kept
  there for the Bitmap interop tests.

## [0.11.2] - 2026-10-17

### Added

- CSS: the structural pseudo-classes `:nth-child()`, `:nth-last-child()`, `:nth-of-type()` and
  `:nth-last-of-type()`, with the full `An+B` syntax (`odd`, `even`, `3`, `2n`, `2n+1`, `-n+3`,
  `2n + 1`...). They are matched against the element's siblings, counted from the first or the last one,
  all siblings or only those of the same element type.

### Fixed

- A single rule the CSS parser could not handle discarded **every following rule** of the `<style>`
  sheet. An unsupported pseudo-class with an argument, such as `:nth-of-type(2)` (which was not
  recognised until now), made `parseStyleSheet` stop at that rule, so rules that came after it, such
  as `#id .node rect{fill:#fff}`, were never applied. Shapes then fell back to an inherited value, e.g.
  the dark root `fill`. This is how SVGs written by merman (mermaid-rs) came out as solid dark boxes.
  An invalid or unsupported rule is now skipped on its own, up to its closing `}`, and parsing carries
  on with the next rule, as CSS error recovery prescribes.

### Tests

- `tests/python/test_css_nth_and_recovery.py`: `An+B` formulas, `nth-last-*`, `nth-of-type` counting
  only same-type siblings, the merman regression (rules after an `:nth-of-type()` rule still apply),
  and dropping an invalid rule without losing the rules before or after it.

## [0.11.1] - 2026-10-17

### Added

- `novasvg::InvalidColorError` (C++, derives from `std::invalid_argument`) and `novasvg.InvalidColorError`
  (Python, a `ValueError` subclass), raised for every color parse failure: empty string, missing `#`,
  wrong length, non-hex digit and unknown color name. Existing `except ValueError` /
  `catch (const std::invalid_argument&)` code keeps working.

### Fixed

- `Color("#gggggg")` raised a bare `ValueError: stoi`. The message now names the problem, e.g.
  `Invalid hex color '#gggggg': 'g' is not a hex digit (0-9, a-f, A-F)`, and a wrong length lists the
  accepted forms.
- `Color::fromHash` silently accepted a bad trailing digit: `#12345g` parsed as a valid color because
  `std::stoi` stops at the first invalid character. Every digit is now checked.

## [0.11.0] - 2026-10-17

### Added

- **Python: `Bitmap` interoperability with the array ecosystem.** NumPy, Pillow and
  [libstb](https://github.com/MohammadRaziei/libstb) are optional extras
  (`novasvg[numpy]`, `novasvg[pillow]`, `novasvg[stb]`); `import novasvg` never loads them.
  - Zero-copy export of the Bitmap's own memory: the buffer protocol (`memoryview(bitmap)`,
    a writable 3-D `(height, width, 4)` uint8 view, no NumPy needed), `bitmap.numpy()` /
    `np.asarray(bitmap)`, DLPack (`__dlpack__`, `__dlpack_device__`: `np.from_dlpack`,
    `torch.from_dlpack`, `jax.numpy.from_dlpack`, `cupy.from_dlpack`) and
    `__array_interface__`, plus `bitmap.shape`.
  - Conversions to ordinary straight-alpha RGBA, as copies: `bitmap.tobytes()`,
    `bitmap.numpy(rgba=True)`, `bitmap.to_pil()` (Pillow) and `bitmap.to_stb()` (libstb).
  - Import, always as a copy: `Bitmap(array)`, `Bitmap.from_array(x, raw=False)`,
    `Bitmap.from_dlpack(x, raw=False)`, `Bitmap.from_pil(img)`, `Bitmap.from_stb(img)`.
    Accepts uint8 `(H, W)` or `(H, W, 1..4)` (L, LA, RGB, RGBA, straight alpha) from any
    buffer, DLPack object or `__array_interface__` object. `raw=True` takes `(H, W, 4)` already
    in the Bitmap's own layout.
  - `Bitmap.copy()`, `copy.copy` and `copy.deepcopy` give an independent deep copy
    (the C++ copy constructor shares pixels). `Bitmap.__repr__`.
- CI: native `ubuntu-24.04-arm` runner for ARM64 wheels, replacing emulation.
- Tests for all of the above, including a run with NumPy, Pillow and libstb blocked.

### Changed

- `Bitmap.numpy()` now takes the keyword-only arguments `rgba`, `dtype` and `copy`. The default is
  unchanged: a zero-copy view of the raw pixels. For a null bitmap it returns an empty
  `(0, 0, 4)` array instead of `None`.
- NumPy is optional: `numpy()` and `np.asarray(bitmap)` raise a clear `ImportError` when it is
  missing, and everything else keeps working.
- `README_PYTHON.md` documents the interop and the pixel format.

### Notes

- A Bitmap always stores premultiplied ARGB32 (BGRA bytes on little-endian). Zero-copy views show
  that memory as it is, so pass a Bitmap to Pillow or libstb through `to_pil()` / `to_stb()`,
  not `PIL.Image.fromarray(bitmap)` or `libstb.Image(bitmap)`, which would read the colours in the
  wrong order.
- `convert_to_rgba()` rewrites the buffer in place; do not combine it with `numpy(rgba=True)` or
  `tobytes()`, which would convert a second time.