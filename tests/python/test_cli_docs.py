"""The sample outputs in docs/site/docs/cli.mdx are what the command prints, so that the page cannot go on saying what it no longer does."""

import re
import shlex
import subprocess
from pathlib import Path

import novasvg_cli
import pytest

DOC = Path(__file__).parents[2] / "docs" / "site" / "docs" / "cli.mdx"
LOGO = Path(__file__).parents[1] / "data" / "cli" / "logo.svg"
BLOCK = re.compile(r"```text\n\$ novasvg ([^\n]+)\n(.*?)```", re.S)  # the command is one line; re.S is for the output
# `batch` lists the files in the order of the file system and `py path` prints where this machine has the SDK: not comparable.
SAMPLES = [(command, shown) for command, shown in BLOCK.findall(DOC.read_text(encoding="utf-8")) if not command.startswith(("batch", "py"))]


def test_the_page_has_samples():
    assert len(SAMPLES) >= 3


@pytest.mark.parametrize("command, shown", SAMPLES, ids=[command for command, _ in SAMPLES])
def test_a_sample_of_the_page_is_what_the_command_prints(command, shown, tmp_path):
    # git on Windows may check the file out with CRLF (6 bytes more): the page says 305 bytes, so write it with LF.
    (tmp_path / "logo.svg").write_bytes(LOGO.read_bytes().replace(b"\r\n", b"\n"))
    result = subprocess.run([str(novasvg_cli.binary_path()), *shlex.split(command)], cwd=tmp_path, capture_output=True, text=True,
                            env=novasvg_cli._cli_environment())
    assert result.returncode == 0, result.stderr
    assert result.stdout.strip() == shown.strip()
