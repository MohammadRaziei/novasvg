"""Generate the .pyi stub of a nanobind module: gen_stubs.py <module> <directory of the module> <output file>.

The module imports libstb (its Image and Matrix are libstb's classes), so the stubs can only be made where the libstb
Python package is importable. Where it is not (the install tree of a CMake-driven build, before libstb is installed),
this says so and succeeds: the stub is an optional file of the package.
"""

import importlib.util
import subprocess
import sys

module, directory, output = sys.argv[1:4]

if importlib.util.find_spec("libstb") is None:
    print(f"stub generation for {module} skipped: the libstb Python package is not importable here")
    sys.exit(0)

sys.exit(subprocess.call([sys.executable, "-m", "nanobind.stubgen", "-m", module, "-i", directory, "-o", output]))
