# ADR-0020: The documentation site is built like libstb's: `docs/site`, one page per concept, examples as real files

- **Status:** Accepted, step 1 done (the routine, the quick start and the CI job); the chapters follow
- **Date:** 2026-12-05
- **Deciders:** the project owner ("look at how docs work in libstb; I want exactly the same in novasvg, not what is there now")

## Context

novasvg had two references built by CMake (`novasvg_docs`, option `NOVA_BUILD_DOCS`): Doxygen for C++ with a hand-made landing page, and Sphinx for Python, plus the command line pages, a showcase of images and two page templates. They needed `doxygen`, `graphviz` and a built extension, the code on the pages was pasted by hand, and nothing ran it. libstb, the library novasvg stands on, has one site in `docs/site/` with a simpler routine (its ADR-0004), and the owner wants one routine for both.

## Decision

- The site is `docs/site/` (Docusaurus). One page per concept; the code on a page follows a language switch in the top bar (`languages.json`), and each page ends with an "API at a glance" table (`Differ`).
- The code lives in `examples/<topic>/<lang>/main.<ext>` with a `README.md` in `examples/<topic>/`, never pasted into a page. `scripts/prepare.py check` fails when a topic lacks a language or a README, or has no page of its name.
- `tests/python/test_examples.py` runs every example in a clean folder with only the files its README names (`Inputs:`, looked up in `data/` and `data/fonts/`), builds the C++ one with the CMake recipe read from the install page against novasvg built and installed from the working tree, and requires the same printed text and the same bytes from both languages. A topic whose README says `Python only:` has no C++ twin.
- **The pictures and the printed output on the pages are made in CI, never committed.** `scripts/prepare.py figures` runs every Python example, keeps the pictures it writes to `out/` in `static/img/examples/<topic>/` and its printed text in `src/generated/outputs.json` (both ignored by git).
- The CI job `build-docs` (in `cmake.yml`) runs the check, the examples test, the type check and the build, and uploads the result as `cmake-documentation`. The orchestrator's `build-pages` and `deploy-pages` publish it with the coverage dashboard under `/coverage`, as before.
- **The benchmark is data, and the site draws it.** `benchmarks/report/gather.py` writes `benchmarks/outputs/benchmark.json` (time, RMSE and visual defect grade of every engine on every sample, plus a per-engine summary), the only file of `outputs/` that is committed. The HTML report (`generate_report.py`, `charts.py`, `index.html`, `docs/novasvg-docs.css`, `docs/bench-teaser.js`) is gone, and so are the PNGs of `outputs/renders/`: they are ignored by git and made by the benchmark run in CI (job `benchmark` of `cmake.yml`, which `build-docs` waits for and takes the artifact of). Two pages, Overview (one card per engine) and Gallery (every sample with every engine's render, filterable), are drawn by `src/components/bench/` from the JSON; `prepare.py bench` copies the JSON to `src/generated/` and the renders to `static/benchmarks/renders/`.
- **The grades are a kept input, not a measurement.** `benchmarks/ratings.json` holds a visual defect grade (VDG: 0 accurate, 1 defective, 2 broken, against the Chromium render) for every sample and engine, with a reason for every grade above 0. It replaces the earlier "human defect grade" file, whose name claimed a grader the data does not have. A test fails when `ratings.json` and the kept `benchmark.json` disagree.
- The CMake option `NOVA_BUILD_DOCS`, the target `novasvg_docs`, the Doxyfile, the Sphinx sources, `convert_page.py`, `generate_index.py`, the page templates and the `docs/cli/` pages are removed. Nothing refers to them, and the history keeps them.
- `docs/adr/`, `docs/images/`, `docs/about.md`, `docs/naming-table.md` and `docs/showcase/` stay where they are: the README and the tests link to them.

## Rejected alternatives

- **Keep Doxygen and Sphinx beside the site.** The routine is meant to be the same as libstb's, and the two builds needed apt packages and a built extension. The cost is that there is no generated API reference for now; the headers in `include/nova/` are the reference.
- **Run the C++ examples against a `FetchContent` of the repository.** It would compile novasvg once per topic. The test builds and installs it once per session instead, and the recipe on the install page is the "installed package" one.

## Consequences

- The Python and C++ examples of a topic must write the same bytes, so a difference between the two renderers shows up in the test instead of on a page.
- Python names that differ from the C++ ones (`get_attribute` and `attribute`) are visible side by side in each page's "API at a glance" table.
- The `benchmark` job builds five engines from source (cargo, meson, Chromium through Playwright) on every run, so it is the slowest job of the workflow; it could be cached or moved to a schedule if that hurts.
- Pages not written yet: rendering options, editing the document, selectors and stylesheets, PDF output, fonts and text measuring, interop (NumPy, Pillow, libstb, DLPack) and the command line tool.
