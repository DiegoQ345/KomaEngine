"""NPZ writer/reader for MotionExtract schema."""

from __future__ import annotations

import json
import os
from pathlib import Path
from typing import Any

import numpy as np

from .schema import LANDMARK_NAMES, SCHEMA_NAME, SCHEMA_VERSION, SEMANTIC_MAPPING


class NPZWriteError(RuntimeError):
    pass


def _as_scalar_str(value: str) -> np.ndarray:
    return np.array(value, dtype=np.str_)


def build_npz_payload(result: dict[str, Any]) -> dict[str, np.ndarray]:
    """Build a validated numpy payload dict for NPZ serialization."""
    frames = result["frames"]
    n = len(frames)
    lm_count = len(LANDMARK_NAMES)

    frame_index = np.full((n,), -1, dtype=np.int64)
    timestamp_seconds = np.full((n,), np.nan, dtype=np.float64)
    detected = np.zeros((n,), dtype=np.bool_)
    landmarks = np.full((n, lm_count, 3), np.nan, dtype=np.float32)
    world_landmarks = np.full((n, lm_count, 3), np.nan, dtype=np.float32)
    visibility = np.full((n, lm_count), 0.0, dtype=np.float32)
    presence = np.full((n, lm_count), 0.0, dtype=np.float32)

    for i, f in enumerate(frames):
        frame_index[i] = int(f["frame_index"])
        timestamp_seconds[i] = float(f["timestamp_seconds"])
        det = bool(f.get("detected", False))
        detected[i] = det
        if not det:
            continue
        lm = f.get("landmarks")
        wlm = f.get("world_landmarks")
        vis = f.get("visibility")
        pres = f.get("presence")
        if lm is not None:
            landmarks[i] = np.asarray(lm, dtype=np.float32).reshape(lm_count, 3)
        if wlm is not None:
            world_landmarks[i] = np.asarray(wlm, dtype=np.float32).reshape(lm_count, 3)
        if vis is not None:
            visibility[i] = np.asarray(vis, dtype=np.float32).reshape(lm_count)
        if pres is not None:
            presence[i] = np.asarray(pres, dtype=np.float32).reshape(lm_count)

    meta = result["metadata"]
    payload: dict[str, np.ndarray] = {
        "schema_name": _as_scalar_str(SCHEMA_NAME),
        "schema_version": _as_scalar_str(SCHEMA_VERSION),
        "backend_name": _as_scalar_str(str(meta.get("backend_name", ""))),
        "backend_version": _as_scalar_str(str(meta.get("backend_version", ""))),
        "model_variant": _as_scalar_str(str(meta.get("model_variant", ""))),
        "model_asset": _as_scalar_str(str(meta.get("model_asset", ""))),
        "coordinate_convention_normalized": _as_scalar_str(str(meta.get("coordinate_convention_normalized", ""))),
        "coordinate_convention_world": _as_scalar_str(str(meta.get("coordinate_convention_world", ""))),
        "world_units": _as_scalar_str(str(meta.get("world_units", ""))),
        "world_spatial_reference": _as_scalar_str(str(meta.get("world_spatial_reference", ""))),
        "source_video_path": _as_scalar_str(str(meta.get("source_video_path", ""))),
        "source_video_name": _as_scalar_str(str(meta.get("source_video_name", ""))),
        "source_video_size_bytes": np.array(int(meta.get("source_video_size_bytes", 0)), dtype=np.int64),
        "source_fps": np.array(float(meta.get("source_fps", 0.0)), dtype=np.float64),
        "source_width": np.array(int(meta.get("source_width", 0)), dtype=np.int32),
        "source_height": np.array(int(meta.get("source_height", 0)), dtype=np.int32),
        "source_frame_count": np.array(int(meta.get("source_frame_count", 0)), dtype=np.int32),
        "source_duration_seconds": np.array(float(meta.get("source_duration_seconds", 0.0)), dtype=np.float64),
        "frames_processed": np.array(int(meta.get("frames_processed", n)), dtype=np.int32),
        "frames_detected": np.array(int(meta.get("frames_detected", 0)), dtype=np.int32),
        "frames_without_detection": np.array(int(meta.get("frames_without_detection", 0)), dtype=np.int32),
        "landmark_names": np.array(list(LANDMARK_NAMES), dtype=np.str_),
        "landmark_count": np.array(lm_count, dtype=np.int32),
        "semantic_mapping_json": _as_scalar_str(json.dumps(list(SEMANTIC_MAPPING), ensure_ascii=False)),
        "extra_metadata_json": _as_scalar_str(json.dumps(meta.get("extra", {}), ensure_ascii=False)),
        "frame_index": frame_index,
        "timestamp_seconds": timestamp_seconds,
        "detected": detected,
        "landmarks_normalized": landmarks,
        "world_landmarks": world_landmarks,
        "visibility": visibility,
        "presence": presence,
    }
    return payload


def write_npz(result: dict[str, Any], output_path: str | os.PathLike[str]) -> Path:
    out = Path(output_path)
    if out.suffix.lower() != ".npz":
        raise NPZWriteError(f"Output must have .npz extension: {out}")
    out.parent.mkdir(parents=True, exist_ok=True)
    payload = build_npz_payload(result)

    tmp = out.with_name(out.name + ".tmp")
    try:
        with tmp.open("wb") as f:
            np.savez(f, **payload)
        os.replace(tmp, out)
    except Exception as e:
        try:
            if tmp.exists():
                tmp.unlink()
        except Exception:
            pass
        # Do not leave an apparently valid output on failure.
        try:
            if out.exists() and out.stat().st_size == 0:
                out.unlink()
        except Exception:
            pass
        raise NPZWriteError(f"Failed to write NPZ '{out}': {e}") from e
    return out


def read_npz(path: str | os.PathLike[str]) -> dict[str, Any]:
    p = Path(path)
    with np.load(p, allow_pickle=False) as data:
        return {k: data[k] for k in data.files}
