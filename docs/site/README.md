# novasvg docs site

One page per concept. The code on every page switches between Python and C++ with the control in the top bar. The routine is libstb's (ADR-0020).

## Run

```bash
cd docs/site
npm install
npm start          # dev server; runs scripts/prepare.py first
npm run build      # static site in build/
```

`scripts/prepare.py` needs only the Python standard library. It builds `src/generated/snippets.json` from the files in `../../examples/<topic>/<lang>/main.<ext>`, fails when an example exists in one language only or has no `README.md`, and copies `benchmarks/outputs/benchmark.json` to `src/generated/` and the renders of the benchmark run (CI only, never committed) to `static/benchmarks/renders/` for the Benchmarks pages (`Engines` and `Gallery` in `src/components/bench/`). Without the renders the gallery cards say "no render".

## Test the examples

```bash
pip install .                                      # from the repository root
python -m pytest tests/python/test_examples.py     # python and cpp (cpp needs CMake and connective; it is skipped without CMake)
```

It runs every example in a temporary folder and compares the pictures with what its page says. The C++ ones are built with the CMake recipe of `docs/install.mdx`, against novasvg built and installed from this tree, and must produce the same files as the Python ones. A new example needs a check in that file when its page promises a size.

## Components

`Lang` (the code of a topic, with the language switch and, under the main example, what it printed), `Only` (text for one language), `Differ` (the "API at a glance" table with language tabs), `Grid` (a table with a header row, cells may hold `code` and links: `<Grid head={["A", "B"]} rows={[["x", "`y`"]]} />`; use it for every table without a language-specific cell), `LangSwitch` and `Compare` (a row of the pictures an example wrote).

## Add a lesson

1. Add `examples/<topic>/python/main.py`, `examples/<topic>/cpp/main.cpp` and `examples/<topic>/README.md`, where `<topic>` is the name of the page with `_` for `-` (`render-pdf.mdx` is `render_pdf`). Same job in both languages. The README says what it does, how to run it and links to the page; it does not repeat the code. More files in the topic (`examples/<topic>/python/extra.py`, ...) are extras that the page shows below the main one with `<Lang name="<topic>" file="extra" />`; an extra may exist in one language only.
2. Add `docs/<area>/<page>.mdx`, use `<Lang name="<topic>" />` for the code and `<Only lang="cpp">...</Only>` for text that applies to one language. Do not put a heading inside `<Only>`: the table of contents would list it for the other language too. End the page with an "API at a glance" section made with `<Differ rows={[...]} />`.
3. Add the page id to `sidebars.ts`.

Pictures that a page shows are the output of its example and are made in CI, not committed: `python3 scripts/prepare.py figures` runs every Python example and keeps its `out/*.png|jpg` in `static/img/examples/<topic>/` and its printed text in `src/generated/outputs.json`. A page asks for `img/examples/<topic>/<name>.png`, and the test checks that the example writes it.

The README of a topic has an `Inputs:` line (`Inputs: none` for no file) naming the files of `data/` or `data/fonts/` the example reads, and, for a topic without a C++ twin, a `Python only: <why>` line.

## Add a language

One line in `languages.json` and a `<lang>/main.<ext>` file in each topic of `examples/`.

## Publishing

The CI job `build-docs` (`.github/workflows/cmake.yml`) builds the site with `DOCS_URL` and `DOCS_BASE_URL` taken from the repository, and the orchestrator's `build-pages` and `deploy-pages` jobs publish it, with the coverage dashboard under `/coverage`, at https://mohammadraziei.github.io/novasvg/. The Benchmarks pages are `/docs/benchmarks/overview` and `/docs/benchmarks/gallery`. Locally the site is at http://localhost:3000/novasvg/.
