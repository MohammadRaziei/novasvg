"""Run every example in examples/<topic>/ and check what its docs page claims (docs/adr/0020).

    pytest tests/python/test_examples.py

A topic is examples/<topic>/<lang>/main.<ext> with a README.md. Each example runs in an empty temporary folder that holds only the files named on
the `Inputs:` line of its README, so what a reader copies is what is tested. For every topic:

- the Python example runs, and the pictures it writes to out/ are images libstb can open, at the sizes the page promises;
- every picture its page shows (img/examples/<topic>/<name>) is one of them (the site makes those pictures from this very run, in CI);
- the C++ example, built with the CMake recipe of docs/site/docs/install.mdx against novasvg built and installed from this source tree, prints the
  same text and writes the same bytes. A topic whose README says `Python only:` (NumPy, Pillow, DLPack) has no C++ twin.

The C++ side needs CMake, a compiler and connective; it is skipped when CMake is not there.
"""

import importlib.util
import os
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

import libstb as stb
import novasvg
import pytest

REPO = Path(__file__).resolve().parents[2]
SITE = REPO / "docs" / "site"

_spec = importlib.util.spec_from_file_location("docs_prepare", SITE / "scripts" / "prepare.py")
prepare = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(prepare)

# The examples and the CMake recipe run `import novasvg` and `import libstb` in a child process, whose sys.path does not hold the folder that
# pytest was started in (the coverage and test targets run from the install dir): give them the folders these tests imported both from.
ENV = {
    **os.environ,
    "PYTHONPATH": os.pathsep.join(
        filter(None, [str(Path(novasvg.__file__).resolve().parents[1]), str(Path(stb.__file__).resolve().parents[1]), os.environ.get("PYTHONPATH")])
    ),
}

# the sizes a topic promises on its page: {topic: {file: (width, height)}}
SIZES = {
    "quickstart": {"nova.png": (400, 201), "nova.jpg": (400, 201)},
    "edit": {"edited.png": (300, 200), "rect.png": (100, 100)},
    "fonts": {"hello.png": (320, 80)},
    "image": {"bar.png": (200, 101), "canvas.png": (240, 120)},
}

# The Python packages a topic imports besides novasvg: its tests are skipped where they are missing (some wheels have no NumPy, as in the other tests).
NEEDS = {"image": ["numpy"]}

TOPICS = sorted(t for t, files in prepare.collect().items() if "main" in files)


def pictures(out):
    return sorted(p.name for p in out.iterdir() if p.suffix.lower() in prepare.PICTURES) if out.is_dir() else []


def shown_by_pages(topic):
    """The picture names that the pages of a topic ask for: img/examples/<topic>/<name>."""
    names = set()
    for page in (SITE / "docs").rglob("*.mdx"):
        names |= set(re.findall(rf"img/examples/{re.escape(topic)}/([A-Za-z0-9_.-]+)", page.read_text(encoding="utf-8")))
    return names


def recipe():
    """The cmake block of the install page that uses the installed package (find_package(novasvg REQUIRED)), plus the copy of the DLLs
    that Windows needs (the page says it in text)."""
    text = (SITE / "docs" / "install.mdx").read_text(encoding="utf-8")
    blocks = [b for b in re.findall(r"```cmake\n(.*?)```", text, re.S) if "find_package(novasvg REQUIRED)" in b]
    assert len(blocks) == 1, "the install page must have exactly one cmake block with find_package(novasvg REQUIRED)"
    block = blocks[0]
    assert "project(app" in block and "add_executable(app main.cpp)" in block, "the block must be a whole CMakeLists.txt for main.cpp"
    return block + (
        "\nif(WIN32 AND NOT CMAKE_VERSION VERSION_LESS 3.21)\n"
        "    add_custom_command(TARGET app POST_BUILD\n"
        "        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:app> $<TARGET_FILE_DIR:app>\n"
        "        COMMAND_EXPAND_LISTS)\n"
        "endif()\n"
    )


def cmake(*args):
    done = subprocess.run(["cmake", *args], capture_output=True, text=True, timeout=1800, env=ENV)
    assert done.returncode == 0, f"cmake {' '.join(args)} failed:\n{done.stdout[-3000:]}{done.stderr[-3000:]}"


@pytest.fixture(scope="session")
def sdk(tmp_path_factory):
    """novasvg built and installed from this source tree, once, as the install page says."""
    work = tmp_path_factory.mktemp("sdk")
    arch = ["-A", "Win32"] if sys.platform == "win32" and struct.calcsize("P") == 4 else []
    cmake(
        "-S", str(REPO), "-B", str(work / "build"), "-DCMAKE_BUILD_TYPE=Release", "-DNOVA_BUILD_PYTHON=OFF", "-DNOVA_BUILD_TESTS=OFF",
        "-DNOVA_BUILD_EXAMPLES=OFF", *arch,
    )
    cmake("--build", str(work / "build"), "--config", "Release")
    cmake("--install", str(work / "build"), "--config", "Release", "--prefix", str(work / "prefix"))
    return work / "prefix"


def run_cpp(topic, work, sdk):
    """Builds examples/<topic>/cpp/main.cpp with the install page's recipe and runs it; returns (the out/ folder, stdout)."""
    src = work / "src"
    src.mkdir()
    (src / "CMakeLists.txt").write_text(recipe(), encoding="utf-8")
    shutil.copy(prepare.EXAMPLES / topic / "cpp" / "main.cpp", src / "main.cpp")
    build = work / "build"
    arch = ["-A", "Win32"] if sys.platform == "win32" and struct.calcsize("P") == 4 else []
    cmake("-S", str(src), "-B", str(build), "-DCMAKE_BUILD_TYPE=Release", f"-DCMAKE_PREFIX_PATH={sdk}", *arch)
    cmake("--build", str(build), "--config", "Release")
    exe = next(p for p in [build / "app", build / "app.exe", build / "Release" / "app.exe"] if p.is_file())
    run = work / "run"
    run.mkdir()
    for name in prepare.inputs(topic) or []:
        shutil.copy(prepare.input_path(name), run / name)
    done = subprocess.run([str(exe)], cwd=run, capture_output=True, text=True, timeout=300, env=ENV)
    assert done.returncode == 0, f"examples/{topic}/cpp/main.cpp failed:\n{done.stdout}{done.stderr}"
    return run / "out", done.stdout


def need(topic):
    for module in NEEDS.get(topic, []):
        pytest.importorskip(module)


def test_inventory():
    assert TOPICS, "no example found"
    assert prepare.cmd_check() == 0


@pytest.mark.parametrize("topic", TOPICS)
def test_python_example(topic, tmp_path):
    need(topic)
    out, stdout = prepare.run_python(topic, tmp_path, env=ENV)
    made = pictures(out)
    for name in made:
        stb.Image.open(out / name)  # a picture libstb itself can read back
    for name, size in SIZES.get(topic, {}).items():
        img = stb.Image.open(out / name)
        assert (img.width, img.height) == size, name
    missing = shown_by_pages(topic) - set(made)
    assert not missing, f"the pages of {topic} show {sorted(missing)}, which the example does not write"


@pytest.mark.skipif(shutil.which("cmake") is None, reason="CMake is not installed")
@pytest.mark.parametrize("topic", [t for t in TOPICS if not prepare.python_only(t)])
def test_cpp_example_does_what_python_does(topic, tmp_path, sdk):
    need(topic)
    (tmp_path / "py").mkdir()
    (tmp_path / "cpp").mkdir()
    py_out, py_text = prepare.run_python(topic, tmp_path / "py", env=ENV)
    cpp_out, cpp_text = run_cpp(topic, tmp_path / "cpp", sdk)
    assert pictures(cpp_out) == pictures(py_out)
    for name in pictures(py_out):
        assert (cpp_out / name).read_bytes() == (py_out / name).read_bytes(), f"{name}: C++ and Python write different bytes"
    assert cpp_text == py_text, "C++ and Python print different text"
