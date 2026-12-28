"""novasvg/connective_runtime: the module connective writes into the wheel (connective_package() in CMake) and its report."""

import json
import os
from pathlib import Path

import pytest

import novasvg
import novasvg_cli
from novasvg import connective_runtime


def test_the_package_imports_the_runtime_module_first():
    assert novasvg.connective_runtime is connective_runtime


def test_deps_name_the_libstb_the_build_resolved():
    assert connective_runtime.DEPS["libstb"]


def test_libstb_is_not_bundled():
    # The wheel depends on the libstb wheel: a second stb.dll inside this one would load twice.
    assert connective_runtime.DLL_DIRS == ()


def test_report_lists_libstb_as_a_runtime_requirement_that_was_not_installed_into_the_wheel():
    report = json.loads((Path(connective_runtime.__file__).parent / "bundle.json").read_text())
    assert report["schema"] == 1 and report["package"] == "novasvg"
    libstb = report["dependencies"]["libstb"]
    assert libstb["runtime"] is True
    assert libstb["version"] == connective_runtime.DEPS["libstb"]
    assert libstb["installed"] == {}


def test_dll_directories_are_registered_only_where_there_is_no_rpath():
    expected = []
    if hasattr(os, "add_dll_directory") and connective_runtime.RUNTIME_DLL_DIRS:
        # Windows, libstb taken from its wheel: its library directory, found on sys.path (libstb itself is not imported)
        lib = novasvg_cli._libstb_lib_dir()
        assert lib is not None
        expected = [os.path.normcase(os.path.realpath(lib))]
    assert [os.path.normcase(os.path.realpath(h.path)) for h in connective_runtime._dll_handles] == expected


def test_runtime_dll_dirs_say_where_the_shared_library_of_libstb_is():
    report = json.loads((Path(connective_runtime.__file__).parent / "bundle.json").read_text())
    if report["dependencies"]["libstb"]["provider"] in ("pip", "uv"):
        # taken from the libstb wheel: the module finds its library there, on Windows, without importing the package
        assert connective_runtime.RUNTIME_DLL_DIRS == {"libstb": "sdk/lib"}
    else:
        assert connective_runtime.RUNTIME_DLL_DIRS == {}   # fetched: built into this tree, found through the runpath
