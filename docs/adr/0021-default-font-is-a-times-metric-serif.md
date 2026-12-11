# ADR-0021: A text with no font-family is a serif with the metrics of Times New Roman

- **Status:** Accepted, implemented
- **Date:** 2026-12-11
- **Deciders:** the project owner ("the size is what matters; do the most principled thing, even if it means a default font")

## Context

`data/feature-base64-image.svg` has a `<text>` with a `font-size` and no `font-family`. Chromium drew it in its default serif and the text spanned x 40 to 280 of 320 px. novasvg drew it in DejaVu Sans and the text spanned 9 to 312: the same `font-size`, a font that is wider. Two things caused it:

1. an empty family fell to the first row of the generic table, `sans-serif`; the initial value of `font-family` is user-agent defined, and the user agents the output is compared with use a serif;
2. `serif` itself was `DejaVu Serif` on Linux and, without any font, the embedded DejaVu Serif. DejaVu Serif is wide (W 2105 of 2048 units, Times 1933), so even text that names `serif` was wider than in a browser.

## Decision

- An empty family is `serif`.
- `serif` is the Times New Roman family on every platform: Times New Roman, Liberation Serif, Tinos, Nimbus Roman, FreeSerif, the first one installed (the same list `font-family: "Times New Roman"` falls back through, one list in `font.cpp`), then the embedded fallback.
- The embedded serif is **Tinos** 1.340 (SIL OFL 1.1; the metrics of Times New Roman, the design of Liberation Serif 2): regular, bold, italic and bold italic, Latin subsets made by `tools/gen_default_font.py`. The italic faces are there because the default is a serif now and a text with `<i>` is common; with no italic face it would stay upright.
- `sans-serif` and `monospace` do not change.

## Consequences

- The text of the example is x 41 to 278 at 320 px, against 40 to 280 in Chromium.
- Output no longer depends on which serif a machine has installed, as long as it is not one of the Times-metric families: DejaVu Serif is not used for `serif` even when it is installed.
- The embedded fonts are 144 KB, from 125 KB.
- A document that wants the old default writes `font-family="sans-serif"`.
- `sans-serif` is still DejaVu Sans on Linux and Arial elsewhere; making it Arial-metric (Liberation Sans, Arimo, and an embedded Arimo) is the same change for the sans and is not made here.
