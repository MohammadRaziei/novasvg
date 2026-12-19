"""The C++ SDK that the wheel carries (novasvg/sdk): where it is, and that `python -m novasvg py` prints the same directories."""
import os
import subprocess
import sys

import pytest

import novasvg

DIRS = {"--include-dir": novasvg.get_include_dir, "--lib-dir": novasvg.get_lib_dir, "--cmake-dir": novasvg.get_cmake_dir}


def _in_a_wheel():
    return os.path.isdir(os.path.join(os.path.dirname(novasvg.__file__), "sdk"))


@pytest.mark.parametrize("flag", DIRS)
def test_the_command_line_prints_the_directory_of_the_function(flag):
    out = subprocess.run([sys.executable, "-m", "novasvg", "py", flag], capture_output=True, text=True, check=True)
    assert out.stdout.strip() == DIRS[flag]()


def test_the_directories_are_below_the_package():
    package = os.path.dirname(os.path.abspath(novasvg.__file__))
    for get in DIRS.values():
        assert os.path.commonpath([package, get()]) == package


@pytest.mark.skipif(not _in_a_wheel(), reason="a build tree, not a wheel, or a wheel built with -DNOVA_WHEEL_SDK=OFF")
def test_the_sdk_is_complete():
    assert os.path.isfile(os.path.join(novasvg.get_include_dir(), "nova", "svg", "svg.h"))
    assert os.path.isfile(os.path.join(novasvg.get_cmake_dir(), "novasvgConfig.cmake"))
    names = os.listdir(novasvg.get_lib_dir())
    assert any(n.startswith("libnovasvg_core") or n == "novasvg_core.lib" for n in names)
