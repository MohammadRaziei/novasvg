"""The C++ loggers of novasvg write to Python's `logging`, under the same names (the bridge `import novasvg` installs)."""

import logging

import novasvg
import pytest


def _records(caplog, prefix="novasvg"):
    return [r for r in caplog.records if r.name == prefix or r.name.startswith(prefix + ".")]


def test_a_parse_error_reaches_python_logging_as_an_error_of_novasvg_svg(caplog):
    with caplog.at_level(logging.DEBUG, logger="novasvg"):
        try:
            novasvg.Document.load_data("this is not an svg")
        except Exception:
            pass  # whether load_data raises is not what is tested here
    errors = [r for r in _records(caplog) if r.levelno == logging.ERROR]
    assert errors and errors[0].name == "novasvg.svg"
    assert "cannot load the document" in errors[0].getMessage()
    assert "not well-formed" in errors[0].getMessage()  # and where: line and column of the first byte it did not read
    assert "line 1" in errors[0].getMessage()


def test_a_debug_record_is_there_when_python_asks_for_debug(caplog, tmp_path):
    svg = tmp_path / "a.svg"
    svg.write_text('<svg xmlns="http://www.w3.org/2000/svg" width="4" height="4"/>')
    with caplog.at_level(logging.DEBUG, logger="novasvg"):
        novasvg.Document.load_file(svg)
    debug = [r for r in _records(caplog, "novasvg.svg") if r.levelno == logging.DEBUG]
    assert debug and "loading" in debug[0].getMessage()


def test_the_python_level_decides_what_is_shown(caplog):
    with caplog.at_level(logging.CRITICAL, logger="novasvg"):
        try:
            novasvg.Document.load_data("this is not an svg")
        except Exception:
            pass
    assert _records(caplog) == []


def test_import_novasvg_does_not_touch_the_libstb_logger_bridge():
    import libstb

    libstb.logging_bridge(False)  # libstb's own tree off: novasvg's must stay on
    try:
        assert logging.getLogger("novasvg").isEnabledFor(logging.CRITICAL)
        records = []

        class Catch(logging.Handler):
            def emit(self, record):
                records.append(record)

        handler = Catch(level=logging.DEBUG)
        logging.getLogger("novasvg").addHandler(handler)
        logging.getLogger("novasvg").setLevel(logging.DEBUG)
        try:
            try:
                novasvg.Document.load_data("this is not an svg")
            except Exception:
                pass
        finally:
            logging.getLogger("novasvg").removeHandler(handler)
            logging.getLogger("novasvg").setLevel(logging.NOTSET)
        assert any(r.name == "novasvg.svg" for r in records)
    finally:
        libstb.logging_bridge(True)
