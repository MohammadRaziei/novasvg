#!/usr/bin/env python3
"""Prepare the generated inputs of the docs site. Standard library only.

    python3 scripts/prepare.py snippets   build src/generated/snippets.json from ../../examples/<topic>/<lang>/main.<ext>
    python3 scripts/prepare.py check      fail when a topic's main example misses a language, has no README.md or has no page of its name
    python3 scripts/prepare.py figures    run every Python example and keep its pictures (static/img/examples/<topic>/) and its printed output
                                          (src/generated/outputs.json) for the pages; needs novasvg installed
    python3 scripts/prepare.py bench      copy benchmarks/outputs/benchmark.json to src/generated/ and the renders of the benchmark run to static/benchmarks/renders/
    python3 scripts/prepare.py all        snippets + check + bench + figures (figures only when novasvg can be imported, else a warning)
"""

import json
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
EXAMPLES = REPO / "examples"
GITHUB = "https://github.com/mohammadraziei/novasvg"
BRANCH = "master"
LANGS = json.loads((ROOT / "languages.json").read_text(encoding="utf-8"))
OUT = ROOT / "src" / "generated"


def collect():
    """{topic: {file: {language id: path}}} from examples/<topic>/<lang>/<file>.<ext>. `main` is the example of the page;
    any other file is an extra that a page shows below it (an extra may exist in one language only)."""
    found = {}
    for lang in LANGS:
        for f in sorted(EXAMPLES.glob(f"*/{lang['id']}/*.{lang['ext']}")):
            found.setdefault(f.parent.parent.name, {}).setdefault(f.stem, {})[lang["id"]] = f
    return found


DATA = REPO / "data"
PICTURES = {".png", ".jpg", ".jpeg"}


def readme(topic):
    return (EXAMPLES / topic / "README.md").read_text(encoding="utf-8") if (EXAMPLES / topic / "README.md").is_file() else ""


def inputs(topic):
    """The files an example reads, from the `Inputs:` line of its README (`Inputs: none` for no file). They are looked up in
    data/ and data/fonts and copied flat into the folder the example runs in, which is what the README tells a reader to do."""
    m = re.search(r"^Inputs:\s*(.+?)\s*$", readme(topic), re.M)
    if not m:
        return None
    return [] if m.group(1).lower() == "none" else [n.strip() for n in m.group(1).split(",")]


def python_only(topic):
    """True when the README says `Python only: <why>`: the topic has no C++ twin (NumPy, Pillow, DLPack)."""
    return re.search(r"^Python only:", readme(topic), re.M) is not None


def input_path(name):
    for folder in ("", "fonts"):
        if (DATA / folder / name).is_file():
            return DATA / folder / name
    return None


def run_python(topic, work, python=None, env=None):
    """Runs examples/<topic>/python/main.py in `work` (an empty folder) with its inputs copied in; returns (the out/ folder, stdout)."""
    for name in inputs(topic) or []:
        shutil.copy(input_path(name), Path(work) / name)
    done = subprocess.run([python or sys.executable, str(EXAMPLES / topic / "python" / "main.py")], cwd=work, capture_output=True, text=True, timeout=300, env=env)
    if done.returncode != 0:
        raise RuntimeError(f"examples/{topic}/python/main.py failed ({done.returncode}):\n{done.stdout}{done.stderr}")
    return Path(work) / "out", done.stdout


def novasvg_importable():
    return subprocess.run([sys.executable, "-c", "import novasvg"], capture_output=True).returncode == 0


def cmd_figures():
    """The pictures and the printed output of the examples are made here, never committed: the pages show what the examples do today."""
    pictures = ROOT / "static" / "img" / "examples"
    shutil.rmtree(pictures, ignore_errors=True)
    outputs = {}
    for topic in sorted(collect()):
        if "python" not in collect()[topic].get("main", {}):
            continue
        with tempfile.TemporaryDirectory() as work:
            out, stdout = run_python(topic, work)
            outputs[topic] = stdout.rstrip("\n")
            if out.is_dir():
                for f in sorted(out.iterdir()):
                    if f.suffix.lower() in PICTURES:
                        (pictures / topic).mkdir(parents=True, exist_ok=True)
                        shutil.copyfile(f, pictures / topic / f.name)
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / "outputs.json").write_text(json.dumps(outputs, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"figures: {len(outputs)} examples run, {sum(1 for _ in pictures.rglob('*.*'))} pictures")


def cmd_snippets():
    data = {}
    for topic, files in collect().items():
        folder = f"examples/{topic}"
        data[topic] = {
            "readme": f"{GITHUB}/tree/{BRANCH}/{folder}",
            "files": {
                stem: {
                    lang: {
                        "code": f.read_text(encoding="utf-8").rstrip("\n"),
                        "path": f.relative_to(REPO).as_posix(),
                        "url": f"{GITHUB}/blob/{BRANCH}/{f.relative_to(REPO).as_posix()}",
                    }
                    for lang, f in per_lang.items()
                }
                for stem, per_lang in sorted(files.items())
            },
        }
    OUT.mkdir(parents=True, exist_ok=True)
    if not (OUT / "outputs.json").exists():
        (OUT / "outputs.json").write_text("{}\n", encoding="utf-8")
    (OUT / "snippets.json").write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"snippets.json: {len(data)} examples")
    if not data:
        print("warning: no example files found; pages that use <Lang> will show nothing", file=sys.stderr)


def cmd_bench():
    """The benchmark cards of the docs draw from benchmarks/outputs/benchmark.json (kept in git, made by benchmarks/report/gather.py) and show the
    renders that the benchmark run leaves in benchmarks/outputs/renders/ (CI only, never committed). Neither is required: without the JSON the pages say
    the benchmark has not been run, and a card without its picture says so."""
    out = REPO / "benchmarks" / "outputs"
    generated = ROOT / "src" / "generated"
    generated.mkdir(parents=True, exist_ok=True)
    digest = out / "benchmark.json"
    if digest.is_file():
        shutil.copy(digest, generated / "benchmark.json")
    else:
        (generated / "benchmark.json").write_text("{}\n", encoding="utf-8")
        print(f"warning: {digest} not found; the benchmark pages will say the benchmark has not been run", file=sys.stderr)
    dst = ROOT / "static" / "benchmarks" / "renders"
    shutil.rmtree(ROOT / "static" / "benchmarks", ignore_errors=True)
    pictures = sorted((out / "renders").glob("*/*.png"))
    for png in pictures:
        (dst / png.parent.name).mkdir(parents=True, exist_ok=True)
        shutil.copy(png, dst / png.parent.name / png.name)
    print(f"benchmark: {'benchmark.json' if digest.is_file() else 'no digest'}, {len(pictures)} render(s)")


def cmd_check():
    ids = [lang["id"] for lang in LANGS]
    pages = {f.stem for f in (ROOT / "docs").rglob("*.mdx")}
    bad = []
    for topic, files in sorted(collect().items()):
        only = python_only(topic)
        if "main" not in files:
            bad.append(f"  {topic}: no main file")
        else:
            wanted = ["python"] if only else ids
            missing = [i for i in wanted if i not in files["main"]]
            if missing:
                bad.append(f"  {topic}: main is missing in {', '.join(missing)}")
            if only and "cpp" in files["main"]:
                bad.append(f"  {topic}: says `Python only:` in its README but has a C++ main")
        if not (EXAMPLES / topic / "README.md").is_file():
            bad.append(f"  {topic}: no README.md")
        else:
            names = inputs(topic)
            if names is None:
                bad.append(f"  {topic}: README.md has no `Inputs:` line (`Inputs: none` when the example reads no file)")
            for name in names or []:
                if input_path(name) is None:
                    bad.append(f"  {topic}: input {name} is in neither data/ nor data/fonts")
        if topic.replace("_", "-") not in pages:
            bad.append(f"  {topic}: no page docs/**/{topic.replace('_', '-')}.mdx (a topic has the name of its page)")
    if bad:
        print("examples check failed:\n" + "\n".join(bad), file=sys.stderr)
        return 1
    print("examples check: ok")
    return 0


def main(argv):
    cmd = argv[1] if len(argv) > 1 else "all"
    if cmd == "snippets":
        cmd_snippets()
        return 0
    if cmd == "check":
        return cmd_check()
    if cmd == "bench":
        cmd_bench()
        return 0
    if cmd == "figures":
        cmd_figures()
        return 0
    if cmd == "all":
        cmd_snippets()
        cmd_bench()
        if novasvg_importable():
            cmd_figures()
        else:
            print("warning: novasvg cannot be imported, so the pictures and outputs of the examples were not made (pip install novasvg)", file=sys.stderr)
        return cmd_check()
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
