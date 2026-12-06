"""The benchmark's output layout and the two steps that make it.

    run_benchmark.py   renders/<engine>/<sample>.png + result.json, one folder per engine
    gather.py          merges the result.json files -> benchmark.json (+ RMSE vs Chromium, + the grades, + summary)

The docs site draws its benchmark cards from benchmark.json alone (docs/site, ADR-0020).
"""
import json
import re
import sys
from argparse import Namespace
from pathlib import Path

import pytest

pytest.importorskip("numpy")
libstb = pytest.importorskip("libstb")
import numpy as np  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "benchmarks" / "report"))
sys.path.insert(0, str(ROOT / "benchmarks" / "python"))

import gather as gt  # noqa: E402
import run_benchmark as rb  # noqa: E402

BLACK, OFF_BY_10 = (0, 0, 0, 255), (10, 0, 0, 255)  # RMSE between them = sqrt(10^2 / 4) = 5


def _solid_png(path, size, colour):
    pixels = np.empty((size[1], size[0], 4), dtype=np.uint8)
    pixels[:] = colour
    libstb.imwrite(str(path), pixels)


def make_engine(out, key, samples, label=None, generated="2026-01-02 03:04 UTC", version="1.0"):
    """Write what run_benchmark.py would: renders/<key>/<name>.png and result.json.
    samples: {name: (seconds, colour)}; colour None = the sample failed."""
    d = Path(out) / "renders" / key
    d.mkdir(parents=True)
    rows = []
    for name, (seconds, colour) in samples.items():
        if colour is not None:
            _solid_png(d / f"{name}.png", (4, 3), colour)
        rows.append({"name": name, "filename": f"{name}.svg", "desc": f"{name} desc", "render_w": 4, "render_h": 3,
                     "ok": colour is not None, "seconds": seconds if colour is not None else None,
                     "error": None if colour is not None else "boom",
                     "png": f"{name}.png" if colour is not None else None})
    (d / "result.json").write_text(json.dumps({
        "engine": key, "label": label or key, "version": version, "generated": generated,
        "runs": 5, "width": 320, "height": 320, "samples": rows}), encoding="utf-8")


@pytest.fixture()
def out(tmp_path):
    make_engine(tmp_path, "ground_truth", {"circle": (0.5, BLACK), "tiger": (0.5, BLACK)}, label="Chromium (ground truth)")
    make_engine(tmp_path, "novasvg", {"circle": (0.002, BLACK), "tiger": (0.004, OFF_BY_10)})
    make_engine(tmp_path, "resvg", {"circle": (0.004, OFF_BY_10), "tiger": (None, None)})
    return tmp_path


# --- gather.py -------------------------------------------------------------------------------------

def test_gather_merges_the_engine_folders_into_one_json(out):
    data = json.loads(gt.gather(out).read_text(encoding="utf-8"))
    assert list(data["summary"]) == ["ground_truth", "novasvg", "resvg"]  # display order, not alphabetical
    assert [f["name"] for f in data["files"]] == ["circle", "tiger"]
    assert data["matrix"]["circle"]["novasvg"]["png"] == "renders/novasvg/circle.png"
    assert data["matrix"]["tiger"]["resvg"]["png"] is None and data["matrix"]["tiger"]["resvg"]["error"] == "boom"
    assert (data["runs"], data["width"], data["height"]) == (5, 320, 320)


def test_gather_scores_every_render_against_the_chromium_render_of_the_same_sample(out):
    m = json.loads(gt.gather(out).read_text(encoding="utf-8"))["matrix"]
    assert m["circle"]["novasvg"]["rmse"] == 0.0
    assert m["tiger"]["novasvg"]["rmse"] == pytest.approx(5.0)
    assert m["circle"]["resvg"]["rmse"] == pytest.approx(5.0)
    assert m["circle"]["ground_truth"]["rmse"] is None  # the reference is not scored against itself
    assert m["tiger"]["resvg"]["rmse"] is None          # nothing rendered, nothing to score


def test_gather_summarises_each_engine(out):
    s = json.loads(gt.gather(out).read_text(encoding="utf-8"))["summary"]
    assert s["novasvg"]["avg_ms"] == pytest.approx(3.0) and s["novasvg"]["total_ms"] == pytest.approx(6.0)
    assert s["novasvg"]["rmse"] == pytest.approx(2.5)
    assert (s["resvg"]["ok"], s["resvg"]["total"]) == (1, 2)
    assert s["resvg"]["rmse"] == pytest.approx(5.0)


def test_an_engine_that_could_not_run_is_reported_but_not_summarised(out):
    d = out / "renders" / "thorvg"
    d.mkdir()
    (d / "result.json").write_text(json.dumps({"engine": "thorvg", "unavailable": "not built"}), encoding="utf-8")
    data = json.loads(gt.gather(out).read_text(encoding="utf-8"))
    assert data["engine_load_errors"] == {"thorvg": "not built"} and "thorvg" not in data["summary"]


def test_a_folder_without_result_json_is_skipped_with_a_warning(out, capsys):
    (out / "renders" / "lunasvg").mkdir()  # a run that died before writing its result
    assert "lunasvg" not in json.loads(gt.gather(out).read_text(encoding="utf-8"))["summary"]
    assert "lunasvg" in capsys.readouterr().err


def test_without_chromium_everything_still_gathers_just_without_rmse(out):
    import shutil
    shutil.rmtree(out / "renders" / "ground_truth")
    data = json.loads(gt.gather(out).read_text(encoding="utf-8"))
    assert data["summary"]["novasvg"]["rmse"] is None and data["summary"]["novasvg"]["ok"] == 2


def test_the_newest_engine_run_dates_the_report_and_mixed_settings_are_flagged(out, capsys):
    make_engine(out, "lunasvg", {"circle": (0.003, BLACK)}, generated="2026-02-03 04:05 UTC")
    assert json.loads(gt.gather(out).read_text(encoding="utf-8"))["generated"] == "2026-02-03 04:05 UTC"
    p = out / "renders" / "lunasvg" / "result.json"
    r = json.loads(p.read_text()); r["runs"] = 9; p.write_text(json.dumps(r))
    gt.gather(out)
    assert "different runs" in capsys.readouterr().err


def test_gather_refuses_to_write_an_empty_benchmark(tmp_path):
    with pytest.raises(SystemExit, match="no engine results"):
        gt.gather(tmp_path)


# --- run_benchmark.py: what one engine's run leaves behind ------------------------------------------

def _args():
    return Namespace(runs=5, width=320, height=320)


def _resolved():
    return [("circle", Path("circle.svg"), "plain shape", 320, 320), ("tiger", Path("tiger.svg"), "art", 320, 160)]


def test_write_result_describes_one_engine_and_links_only_pngs_that_exist(tmp_path):
    d = rb.fresh_dir(tmp_path, "novasvg")
    _solid_png(d / "circle.png", (2, 2), (0, 0, 0, 0))
    results = {"circle": {"ok": True, "seconds": 0.002, "error": None},
               "tiger": {"ok": True, "seconds": 0.003, "error": None}}  # claims OK but wrote no PNG
    rb.write_result(d, "novasvg", "novasvg", "v1", _args(), _resolved(), results)
    doc = json.loads((d / "result.json").read_text(encoding="utf-8"))
    assert (doc["engine"], doc["version"], doc["runs"], doc["width"]) == ("novasvg", "v1", 5, 320)
    circle, tiger = doc["samples"]
    assert circle["png"] == "circle.png" and circle["ok"]
    assert tiger["png"] is None and not tiger["ok"] and "no PNG" in tiger["error"]
    assert (tiger["render_w"], tiger["render_h"], tiger["filename"]) == (320, 160, "tiger.svg")


def test_a_rerun_clears_the_engines_old_renders_and_leaves_other_engines_alone(tmp_path):
    (tmp_path / "renders" / "resvg").mkdir(parents=True)
    (tmp_path / "renders" / "resvg" / "keep.png").write_bytes(b"x")
    d = rb.fresh_dir(tmp_path, "novasvg")
    (d / "stale.png").write_bytes(b"x")
    d = rb.fresh_dir(tmp_path, "novasvg")
    assert list(d.iterdir()) == [] and (tmp_path / "renders" / "resvg" / "keep.png").exists()


def test_an_engine_that_cannot_run_leaves_a_folder_saying_why(tmp_path):
    rb.write_unavailable(tmp_path, "thorvg", "thorvg_native_bench not built/provided")
    doc = json.loads((tmp_path / "renders" / "thorvg" / "result.json").read_text(encoding="utf-8"))
    assert doc == {"engine": "thorvg", "unavailable": "thorvg_native_bench not built/provided"}


# --- Visual defect grade (VDG) ------------------------------------------------------------------------


def _ratings(tmp_path, ratings, **extra):
    path = tmp_path / "ratings_in.json"
    path.write_text(json.dumps({"metric": "vdg", "name": "Visual defect grade", "abbr": "VDG",
                                "scale": {"0": "accurate", "1": "defective", "2": "broken"},
                                "ratings": ratings, **extra}), encoding="utf-8")
    return path


def test_gather_merges_the_grades_into_the_cells_and_counts_them_per_engine(out, tmp_path):
    rated = _ratings(tmp_path, {"circle": {"novasvg": {"vdg": 0}, "resvg": {"vdg": 1, "note": "text gone"}},
                                "tiger": {"novasvg": {"vdg": 2, "note": "blank"}}})
    data = json.loads(gt.gather(out, rated).read_text(encoding="utf-8"))
    assert data["metrics"]["vdg"]["abbr"] == "VDG"
    assert data["matrix"]["circle"]["resvg"]["vdg"] == 1 and data["matrix"]["circle"]["resvg"]["vdg_note"] == "text gone"
    assert "vdg_note" not in data["matrix"]["circle"]["novasvg"]
    assert data["summary"]["novasvg"]["vdg"] == {"0": 1, "1": 0, "2": 1, "rated": 2, "total": 2}
    assert data["summary"]["resvg"]["vdg"]["rated"] == 1 and data["summary"]["resvg"]["vdg"]["total"] == 2
    assert "vdg" not in data["summary"]["ground_truth"]  # the reference is not graded
    assert not (out / "ratings.json").exists()  # everything the page needs is already in benchmark.json


def test_without_ratings_the_json_has_no_grades(out):
    data = json.loads(gt.gather(out).read_text(encoding="utf-8"))
    assert data["metrics"] == {} and all("vdg" not in c for row in data["matrix"].values() for c in row.values())


def test_a_grade_that_is_not_0_1_2_or_for_an_unknown_render_is_reported_and_ignored(out, tmp_path, capsys):
    rated = _ratings(tmp_path, {"circle": {"novasvg": {"vdg": 3}, "nope": {"vdg": 0}}, "ghost": {"novasvg": {"vdg": 0}}})
    data = json.loads(gt.gather(out, rated).read_text(encoding="utf-8"))
    err = capsys.readouterr().err
    assert "vdg must be 0, 1 or 2" in err and "ghost/novasvg" in err
    assert "vdg" not in data["matrix"]["circle"]["novasvg"]
    assert data["summary"]["novasvg"]["vdg"]["rated"] == 0


def test_the_kept_ratings_grade_every_render_of_the_kept_digest():
    """benchmarks/ratings.json and benchmarks/outputs/benchmark.json are committed together: a sample or an engine that one has and the other lacks
    would show as an ungraded card on the docs site."""
    ratings = json.loads((ROOT / "benchmarks" / "ratings.json").read_text(encoding="utf-8"))["ratings"]
    digest = json.loads((ROOT / "benchmarks" / "outputs" / "benchmark.json").read_text(encoding="utf-8"))
    engines = [k for k in digest["summary"] if k != gt.REFERENCE]
    assert set(ratings) == {f["name"] for f in digest["files"]}
    for sample, row in ratings.items():
        assert set(row) == set(engines), sample
        assert all(entry["vdg"] in gt.GRADES for entry in row.values()), sample
        assert all(entry.get("note") for entry in row.values() if entry["vdg"] != 0), f"{sample}: a grade above 0 needs its reason"
        assert all(digest["matrix"][sample][e].get("vdg") == row[e]["vdg"] for e in engines), f"{sample}: benchmark.json is stale, run gather.py"

