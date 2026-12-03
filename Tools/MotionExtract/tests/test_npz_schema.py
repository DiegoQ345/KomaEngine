from __future__ import annotations

import json
from pathlib import Path

import numpy as np
import pytest

from motion_extract.npz_io import build_npz_payload, read_npz, write_npz
from motion_extract.schema import LANDMARK_NAMES, SCHEMA_NAME, SCHEMA_VERSION, SEMANTIC_MAPPING
from motion_extract.validate import assert_valid_npz, validate_npz_file


def make_result(n: int = 3, detected_all: bool = True) -> dict:
    frames = []
    for i in range(n):
        det = detected_all or (i != 1)
        if det:
            lm = [[float(i), float(j), float(j) / 10.0] for j in range(33)]
            wlm = [[float(i) / 10.0, float(j) / 10.0, -0.1] for j in range(33)]
            vis = [1.0 - (j * 0.01) for j in range(33)]
            pres = [0.9 for _ in range(33)]
        else:
            lm = wlm = vis = pres = None
        frames.append({
            "frame_index": i,
            "timestamp_seconds": i / 30.0,
            "detected": det,
            "landmarks": lm,
            "world_landmarks": wlm,
            "visibility": vis,
            "presence": pres,
        })
    return {
        "frames": frames,
        "metadata": {
            "backend_name": "mediapipe.tasks.vision.PoseLandmarker",
            "backend_version": "1.2.3",
            "model_variant": "full",
            "model_asset": "pose_landmarker_full.task",
            "coordinate_convention_normalized": "normalized image coords",
            "coordinate_convention_world": "world meters hips midpoint",
            "world_units": "meters",
            "world_spatial_reference": "mediapipe_pose_world_hips_midpoint",
            "source_video_path": "C:/tmp/video.mp4",
            "source_video_name": "video.mp4",
            "source_video_size_bytes": 123,
            "source_fps": 30.0,
            "source_width": 1920,
            "source_height": 1080,
            "source_frame_count": n,
            "source_duration_seconds": n / 30.0,
            "frames_processed": n,
            "frames_detected": n if detected_all else n - 1,
            "frames_without_detection": 0 if detected_all else 1,
            "extra": {"device_requested": "cpu"},
        },
    }


def test_schema_write_and_validate(tmp_path: Path):
    out = tmp_path / "out.npz"
    write_npz(make_result(3), out)
    assert out.exists()
    assert validate_npz_file(out) == []
    assert_valid_npz(out)


def test_npz_dimensions_and_types(tmp_path: Path):
    out = tmp_path / "out.npz"
    write_npz(make_result(4), out)
    with np.load(out, allow_pickle=False) as d:
        assert d["schema_name"].item() == SCHEMA_NAME
        assert d["schema_version"].item() == SCHEMA_VERSION
        assert d["landmark_count"].item() == 33
        assert d["frame_index"].shape == (4,)
        assert d["timestamp_seconds"].shape == (4,)
        assert d["detected"].shape == (4,)
        assert d["landmarks_normalized"].shape == (4, 33, 3)
        assert d["world_landmarks"].shape == (4, 33, 3)
        assert d["visibility"].shape == (4, 33)
        assert d["presence"].shape == (4, 33)
        assert d["frame_index"].dtype == np.int64
        assert d["timestamp_seconds"].dtype == np.float64
        assert d["detected"].dtype == np.bool_
        assert d["landmarks_normalized"].dtype == np.float32


def test_timestamps_ordered_and_finite(tmp_path: Path):
    out = tmp_path / "out.npz"
    write_npz(make_result(5), out)
    with np.load(out, allow_pickle=False) as d:
        ts = d["timestamp_seconds"]
        assert np.all(np.isfinite(ts))
        assert np.all(ts[1:] > ts[:-1])


def test_frames_without_detection(tmp_path: Path):
    out = tmp_path / "out.npz"
    write_npz(make_result(3, detected_all=False), out)
    errors = validate_npz_file(out)
    assert errors == []
    with np.load(out, allow_pickle=False) as d:
        assert d["detected"].tolist() == [True, False, True]
        assert np.all(np.isnan(d["landmarks_normalized"][1]))
        assert np.all(np.isnan(d["world_landmarks"][1]))
        assert int(d["frames_detected"].item()) == 2
        assert int(d["frames_without_detection"].item()) == 1


def test_landmarks_and_scores_conserved(tmp_path: Path):
    res = make_result(2)
    res["frames"][0]["landmarks"][11] = [0.1, 0.2, -0.3]
    res["frames"][0]["world_landmarks"][11] = [1.0, 2.0, 3.0]
    res["frames"][0]["visibility"][11] = 0.77
    res["frames"][0]["presence"][11] = 0.88
    out = tmp_path / "out.npz"
    write_npz(res, out)
    with np.load(out, allow_pickle=False) as d:
        np.testing.assert_allclose(d["landmarks_normalized"][0, 11], [0.1, 0.2, -0.3], atol=1e-6)
        np.testing.assert_allclose(d["world_landmarks"][0, 11], [1.0, 2.0, 3.0], atol=1e-6)
        assert np.isclose(d["visibility"][0, 11], 0.77)
        assert np.isclose(d["presence"][0, 11], 0.88)


def test_independent_reader_numpy_load(tmp_path: Path):
    # Independent of extraction logic: raw numpy.load reads the file.
    out = tmp_path / "out.npz"
    write_npz(make_result(3), out)
    with np.load(out, allow_pickle=False) as d:
        assert set(["schema_name", "schema_version", "landmarks_normalized", "world_landmarks"]).issubset(d.files)
        assert d["landmarks_normalized"].shape == (3, 33, 3)
        names = [str(x) for x in d["landmark_names"].tolist()]
        assert names == list(LANDMARK_NAMES)
        mapping = json.loads(str(d["semantic_mapping_json"].item()))
        assert mapping == list(SEMANTIC_MAPPING)


def test_reject_non_npz_extension(tmp_path: Path):
    with pytest.raises(Exception):
        write_npz(make_result(1), tmp_path / "out.json")
