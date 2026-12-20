# ADR-0026: layout is not a call, the pixmap is internal, the getters are properties

**Status:** Accepted. Implemented.
**Date:** 2026-12-21
**Deciders:** Mohammad Raziei (maintainer).

## Context

A read of the 0.12 API found three places where the surface said more than the library meant:

1. `document` had `update_layout()` and `force_layout()`. Layout is lazy and every attribute change marks it stale (`parse_attribute()` sets the flag), so `width()`, `height()`, `bounding_box()` and every render lay out on their own. A caller could not tell which of the two to call, and the answer was neither.
2. `render(pixmap&)` and `render_to_pixmap()` were marked `@internal` in a comment and still sat in the installed header, next to the `nova::image` overloads the public API is made of (ADR-0003).
3. In Python `width`, `height` and `title` were properties and `bounding_box()`, `local_matrix()` and the other geometry getters were methods, with no rule behind the split.

## Decision

1. **One layout call, `update_layout()`**, for paying the cost up front (before rendering from several threads, say). `force_layout()` is removed from `document` (C++ and Python); the CLI calls `update_layout()`.
2. **The pixmap overloads are declared only under `NOVA_INTERNAL_API`.** The library defines it privately, and the build tree's tests get it through `$<BUILD_INTERFACE:...>`, so tests of the internal units (pixmap, canvas, font cache) keep working and installed consumers never see it. A comment is not a boundary; a preprocessor condition is.
3. **Getters that take no argument are properties in Python**: `Document.bounding_box`, and on `Element` `local_matrix`, `global_matrix`, `local_bounding_box`, `global_bounding_box`, `bounding_box`. Calls that take arguments or build a list (`children()`, `attributes()`, `query_selector_all()`) stay methods.

## Options Considered

- **Keep both layout calls and document them.** Rejected: two calls for something that happens by itself is a question the caller should never have to ask.
- **Move the pixmap overloads to a separate internal header.** More files and an include change for the same effect; the condition keeps the declarations beside the code they belong to.
- **`has_attribute()` is removed in favour of `bool(attribute())`.** Not done: it costs nothing, reads better, and the tests and callers use it.
- **`load_data(const char*)` without an error out-parameter is removed.** Not done: it exists on purpose so that `load_data(text, 0)` is not ambiguous.

## Consequences

Three source-incompatible changes, listed in the CHANGELOG, for callers that used `force_layout()`, the pixmap overloads from outside the build tree, or the Python getters with parentheses. The version is below 1.0, which is when such changes are cheap.
