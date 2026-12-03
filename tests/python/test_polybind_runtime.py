"""novasvg/polybind_runtime: the module polybind writes into the wheel (polybind_package() in CMake) and its report."""

import json
from pathlib import Path

import pytest

import novasvg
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


@pytest.mark.skipif(not hasattr(polybind_runtime, "_dll_handles"), reason="always there; guards a rename")
def test_no_dll_directory_is_registered_off_windows():
    assert polybind_runtime._dll_handles == []
