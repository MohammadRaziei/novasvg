# ADR-0025: why a load failed, `query_selector`, `scale`, names as `string_view`, exit code 2

**Status:** Accepted. Implemented.
**Date:** 2026-12-20
**Deciders:** Mohammad Raziei (maintainer).

## Context

Five things in the API cost the caller something that the library knew:

1. `load_file()` and `load_data()` returned `nullptr`, and the reason (a missing file, a syntax error and where, no `<svg>`) existed only as an unstructured log line.
2. There was `query_selector_all()` and no first match; one match meant a list and a full tree walk.
3. A document's size is a `float` (an SVG length can be 100.5) and a bitmap's is an `int`. The library bridges them in one place, `fit_size()`, which rounds up. A caller who wanted another size had to do the bridge itself, and the CLI did, with a cast to `int` that rounds down: `-s 1.5` on a 100.5 wide document gave 150 pixels where the library gives 151.
4. Attribute names were `const std::string&`: a call with a literal made a string, and the custom attributes (looked up by name in a `std::map<std::string, ...>`) made another for the lookup.
5. The CLI returned the command line parser's own codes (`105`, `109`) for a usage error.

## Decision

1. **`load_error`**, an optional out parameter `load_error* error = nullptr` on `load_file`, `load_data(std::string)` and `load_data(ptr, length)`: a kind (`cannot_open`, `syntax`, `no_svg`, `truncated`), a sentence, and a line and column counted from 1 (0 when unknown). The line and column are computed from the unread rest of the input, on a failure only, so the parser has no new work on the success path and none of its twenty failure returns changed. `load_data(const char*)` has no such parameter, so that `load_data(text, 0)` is not ambiguous (a literal `0` would also be a null `load_error*`). The same sentence is in the log. **Python raises** (`OSError` for a file that cannot be opened, `ValueError` for the rest, with the sentence as the message), and no longer returns `None`: a loader that answers a failure with `None` makes the caller's next line fail with a message about `None`.
2. **`document::query_selector()`** returns the first match (document order), a null element for no match or an invalid selector, like the handles do elsewhere. It uses a traversal that stops (`svg_element::find_first`), builds no list. `query_selector_all()` is unchanged.
3. **`scale`** is the last parameter of `render_to_image()` and `render_to_pixmap()`, on the document and on the element. It applies when neither width nor height is given and is not positive means 1. The size is `ceil(size * scale)` in `fit_size()`, the rule that was already there, clamped so that the cast to `int` cannot overflow. The CLI passes `-s` on and prints the size of the image it made. Not a `render_options` struct: a second way to say what the existing parameters say, on four functions, for one new number.
4. **`std::string_view`** for the names `element` takes. The attribute handle copies the name it keeps. The custom attributes are `std::map<std::string, std::string, std::less<>>`, so a lookup by `string_view` makes no string; an update of an existing key makes none either.
5. **Exit code 2** for every usage error, as `argparse` and `getopt` do (and as `novasvg py` already did). `0` and `1` are unchanged.

## Not done

- **`std::optional` from `attribute()`.** The handle already says `is_null()`, and it stays live when the attribute is set or removed; a second way to read the same thing would be a second thing to keep equal.

## Consequences

- Source compatible for callers. The ABI changes (`std::string_view` parameters, one more parameter on four functions, `load_error` parameters): a build against the new header needs the new library, as with any 0.x release.
- Tests: `tests/cpp/test_load_error.cpp`, `tests/python/test_api_polish.py`, and the CLI cases in `tests/python/test_cli.py`. The new C++ tests and `test_element_attributes.cpp` were also run under AddressSanitizer and UndefinedBehaviorSanitizer with no report.
