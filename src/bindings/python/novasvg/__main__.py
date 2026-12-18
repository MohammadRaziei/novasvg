"""`python -m novasvg ARGS` is the same program as the `novasvg` command (`novasvg_cli.main`)."""

import sys

from novasvg_cli import main

if __name__ == "__main__":
    sys.exit(main())
