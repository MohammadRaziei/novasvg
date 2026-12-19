"""novasvg/polybind_runtime: the module polybind writes into the wheel (polybind_package() in CMake) and its report."""

import json
import os
from pathlib import Path

import pytest

import novasvg
import novasvg_cli
from novasvg import polybind_runtime


def test_the_package_imports_the_runtime_module_first():
    assert novasvg.polybind_runtime is polybind_runtime


def test_deps_name_the_libstb_the_build_resolved():
    assert polybind_runtime.DEPS["libstb"]


def test_libstb_is_not_bundled():
    # The wheel depends on the libstb wheel: a second stb.dll inside this one would load twice.
    assert polybind_runtime.DLL_DIRS == ()


def test_report_lists_libstb_as_a_runtime_requirement_that_was_not_installed_into_the_wheel():
    report = json.loads((Path(polybind_runtime.__file__).parent / "bundle.json").read_text())
    assert report["schema"] == 1 and report["package"] == "novasvg"
    libstb = report["dependencies"]["libstb"]
    assert libstb["runtime"] is True
    assert libstb["version"] == polybind_runtime.DEPS["libstb"]
    assert libstb["installed"] == {}


def test_dll_directories_are_registered_only_where_there_is_no_rpath():
    expected = []
    if hasattr(os, "add_dll_directory") and polybind_runtime.RUNTIME_DLL_DIRS:
        # Windows, libstb taken from its wheel: its library directory, found on sys.path (libstb itself is not imported)
        lib = novasvg_cli._libstb_lib_dir()
        assert lib is not None
        expected = [os.path.normcase(os.path.realpath(lib))]
    assert [os.path.normcase(os.path.realpath(h.path)) for h in polybind_runtime._dll_handles] == expected


def test_runtime_dll_dirs_say_where_the_shared_library_of_libstb_is():
    report = json.loads((Path(polybind_runtime.__file__).parent / "bundle.json").read_text())
    if report["dependencies"]["libstb"]["provider"] in ("pip", "uv"):
        # taken from the libstb wheel: the module finds its library there, on Windows, without importing the package
        assert polybind_runtime.RUNTIME_DLL_DIRS == {"libstb": "sdk/lib"}
    else:
        assert polybind_runtime.RUNTIME_DLL_DIRS == {}   # fetched: built into this tree, found through the runpath
