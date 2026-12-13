# ADR-0022: The public API names libstb's types under `nova::`

**Status:** Accepted. Implemented in C++ (types.h, logging.h) and in Python (Image, Matrix and Color are libstb's classes, InvalidColorError is its exception, and the loggers of novasvg go to `logging` through `libstb.logging_bridge(True, "novasvg")`; Box stays novasvg's).
**Date:** 2026-12-12
**Deciders:** Mohammad Raziei (maintainer).

## Context

ADR-0003 made `stb::image` the public pixel type, and the same is true of `stb::color`, `stb::matrix`, `stb::path` and
`stb::logging`. They are right as types, but a caller of novasvg then has to know libstb to read the API.

## Decision

- `<nova/types.h>`: `nova::image`, `nova::color`, `nova::matrix` and `nova::path` are aliases (`using`) of the libstb types.
  `<nova/logging.h>`: `namespace nova::logging = stb::logging`. They sit directly under `nova`, not in `nova::svg` or
  `nova::vg`, because both layers use them (the vg headers too, ADR-0009).
- Public headers, the README, the docs and the examples use the nova names. Internal sources and tests may still say `stb::`.
- An alias is not a new type: a value moves between novasvg and libstb with no conversion, and a compiler message may
  still print `stb::image`. A wrapper class was rejected: it would copy every method of `stb::image` and cost a conversion.

## Cost

One more header to include (`types.h` is included by the public headers, nothing to do for the caller).
