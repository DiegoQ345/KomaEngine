"""Validation helpers for MotionExtract NPZ files."""

from __future__ import annotations

from pathlib import Path
from typing import Any

import numpy as np

from .schema import LANDMARK_NAMES, SCHEMA_NAME

REQUIRED_KEYS = {
    "schema_name",
    "schema_version",
    "backend_name",
    "backend_version",
    "model_variant",
    "coordinate_convention_normalized",
    "coordinate_convention_world",
    "world_units",
    "world_spatial_reference",
    "source_video_path",
    "source_video_name",
    "source_fps",
    "source_width",
    "source_height",
    "source_frame_count",
    "source_duration_seconds",
    "frames_processed",
    "frames_detected",
    "frames_without_detection",
    "landmark_names",
    "landmark_count",
    "semantic_mapping_json",
    "frame_index",
    "timestamp_seconds",
    "detected",
    "landmarks_normalized",
    "world_landmarks",
    "visibility",
    "presence",
}


class NPZValidationError(ValueError):
    pass


def _scalar_str(arr: np.ndarray) -> str:
    v = arr.item() if hasattr(arr, "item") else arr
    return str(v)


def validate_npz_payload(data: dict[str, Any]) -> list[str]:
    errors: list[str] = []
    missing = REQUIRED_KEYS - set(data.keys())
    if missing:
        errors.append(f"Missing keys: {sorted(missing)}")
        return errors

    if _scalar_str(data["schema_name"]) != SCHEMA_NAME:
        errors.append(f"Unexpected schema_name: {_scalar_str(data['schema_name'])}")

    lm_count = int(data["landmark_count"].item())
    if lm_count != len(LANDMARK_NAMES):
        errors.append(f"landmark_count {lm_count} != {len(LANDMARK_NAMES)}")

    names = [str(x) for x in data["landmark_names"].tolist()]
    if names != list(LANDMARK_NAMES):
        errors.append("landmark_names do not match canonical 33-landmark order")

    n = int(data["frames_processed"].item())
    if n < 0:
        errors.append("frames_processed must be >= 0")

    def check_shape(key: str, shape: tuple[int, ...]) -> None:
        if key not in data:
            return
        if tuple(data[key].shape) != shape:
            errors.append(f"{key} shape {data[key].shape} != expected {shape}")

    check_shape("frame_index", (n,))
    check_shape("timestamp_seconds", (n,))
    check_shape("detected", (n,))
    check_shape("landmarks_normalized", (n, lm_count, 3))
    check_shape("world_landmarks", (n, lm_count, 3))
    check_shape("visibility", (n, lm_count))
    check_shape("presence", (n, lm_count))

    if errors:
        return errors

    ts = data["timestamp_seconds"].astype(np.float64)
    if not np.all(np.isfinite(ts)):
        errors.append("timestamp_seconds contains non-finite values")
    else:
        # Strictly increasing for consistency with MotionClip and temporal ordering.
        if n > 1 and not np.all(ts[1:] > ts[:-1]):
            errors.append("timestamp_seconds must be strictly increasing")

    det = data["detected"].astype(np.bool_)
    det_count = int(np.count_nonzero(det))
    if int(data["frames_detected"].item()) != det_count:
        errors.append("frames_detected does not match detected array")
    if int(data["frames_without_detection"].item()) != n - det_count:
        errors.append("frames_without_detection does not match detected array")
    if n != int(data["frame_index"].shape[0]):
        errors.append("frame_index length mismatch")

    # frame indices should be non-negative and increasing
    fi = data["frame_index"].astype(np.int64)
    if n > 0 and np.any(fi < 0):
        errors.append("frame_index contains negative values")
    if n > 1 and not np.all(fi[1:] > fi[:-1]):
        errors.append("frame_index must be strictly increasing")

    # values checks for detected frames
    for key in ("landmarks_normalized", "world_landmarks", "visibility", "presence"):
        arr = data[key]
        if not np.all(np.isfinite(arr[det])) if det_count else True:
            errors.append(f"{key} contains non-finite values in detected frames")
    if det_count:
        vis = data["visibility"][det]
        pres = data["presence"][det]
        if np.any(vis < 0.0) or np.any(vis > 1.0):
            errors.append("visibility out of [0,1] in detected frames")
        if np.any(pres < 0.0) or np.any(pres > 1.0):
            errors.append("presence out of [0,1] in detected frames")

    return errors


def validate_npz_file(path: str | Path) -> list[str]:
    p = Path(path)
    if not p.exists():
        return [f"File does not exist: {p}"]
    try:
        with np.load(p, allow_pickle=False) as data:
            payload = {k: data[k] for k in data.files}
    except Exception as e:
        return [f"Failed to read NPZ: {e}"]
    return validate_npz_payload(payload)


def assert_valid_npz(path: str | Path) -> None:
    errors = validate_npz_file(path)
    if errors:
        raise NPZValidationError("; ".join(errors))
