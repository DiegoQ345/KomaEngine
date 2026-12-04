"""MediaPipe Pose Landmarker extraction."""

from __future__ import annotations

import os
import time
from pathlib import Path
from typing import Any

import cv2
import numpy as np

from .schema import LANDMARK_NAMES, MODEL_FILENAMES, MODEL_URLS, MODEL_VARIANTS


class ExtractionError(RuntimeError):
    pass


def default_model_cache_dir() -> Path:
    base = os.environ.get("LOCALAPPDATA") or os.environ.get("XDG_CACHE_HOME") or str(Path.home() / ".cache")
    return Path(base) / "koma-motion-extract" / "models"


def ensure_model(model_variant: str, model_path: str | None = None) -> Path:
    if model_variant not in MODEL_VARIANTS:
        raise ExtractionError(f"Unsupported model variant '{model_variant}'. Expected one of: {', '.join(MODEL_VARIANTS)}")
    if model_path:
        p = Path(model_path)
        if not p.exists():
            raise ExtractionError(f"Model file not found: {p}")
        return p

    cache_dir = default_model_cache_dir()
    cache_dir.mkdir(parents=True, exist_ok=True)
    target = cache_dir / MODEL_FILENAMES[model_variant]
    if target.exists() and target.stat().st_size > 0:
        return target

    url = MODEL_URLS[model_variant]
    tmp = target.with_suffix(target.suffix + ".tmp")
    try:
        import urllib.request

        print(f"Downloading MediaPipe model '{model_variant}' from {url}")
        urllib.request.urlretrieve(url, tmp)
        os.replace(tmp, target)
    except Exception as e:
        try:
            if tmp.exists():
                tmp.unlink()
        except Exception:
            pass
        raise ExtractionError(
            f"Failed to download model '{model_variant}'. Download manually from {url} "
            f"and pass --model-path. Error: {e}"
        ) from e
    return target


def _landmark_to_xyz(lm: Any) -> list[float]:
    return [float(lm.x), float(lm.y), float(lm.z)]


def _landmark_scores(lm: Any) -> tuple[float, float]:
    vis = float(getattr(lm, "visibility", 0.0))
    pres = float(getattr(lm, "presence", 0.0))
    return vis, pres


def extract_video(
    input_path: str | os.PathLike[str],
    model_variant: str = "full",
    device: str = "cpu",
    model_path: str | None = None,
    progress: bool = True,
    progress_callback=None,
) -> dict[str, Any]:
    import mediapipe as mp
    from mediapipe.tasks import python
    from mediapipe.tasks.python import vision

    if device not in {"cpu", "gpu"}:
        raise ExtractionError(f"Unsupported device '{device}'. Expected 'cpu' or 'gpu'.")

    src = Path(input_path)
    if not src.exists():
        raise ExtractionError(f"Input video does not exist: {src}")

    cap = cv2.VideoCapture(str(src))
    if not cap.isOpened():
        raise ExtractionError(f"Could not open video: {src}")

    try:
        fps = float(cap.get(cv2.CAP_PROP_FPS))
        width = int(cap.get(cv2.CAP_PROP_FRAME_WIDTH))
        height = int(cap.get(cv2.CAP_PROP_FRAME_HEIGHT))
        frame_count = int(cap.get(cv2.CAP_PROP_FRAME_COUNT))
        if not np.isfinite(fps) or fps <= 0.0:
            raise ExtractionError(f"Invalid FPS reported by video: {fps}")
        if width <= 0 or height <= 0:
            raise ExtractionError(f"Invalid video dimensions: {width}x{height}")
        if frame_count < 0:
            raise ExtractionError(f"Invalid frame count reported by video: {frame_count}")

        model_file = ensure_model(model_variant, model_path=model_path)
        BaseOptions = python.BaseOptions
        delegate = BaseOptions.Delegate.CPU if device == "cpu" else BaseOptions.Delegate.GPU
        options = vision.PoseLandmarkerOptions(
            base_options=BaseOptions(model_asset_path=str(model_file), delegate=delegate),
            running_mode=vision.RunningMode.VIDEO,
            num_poses=1,
            min_pose_detection_confidence=0.5,
            min_pose_presence_confidence=0.5,
            min_tracking_confidence=0.5,
            output_segmentation_masks=False,
        )

        frames: list[dict[str, Any]] = []
        errors: list[dict[str, Any]] = []
        frames_detected = 0
        t0 = time.perf_counter()
        init_t0 = time.perf_counter()

        with vision.PoseLandmarker.create_from_options(options) as landmarker:
            init_seconds = time.perf_counter() - init_t0
            if progress_callback:
                progress_callback({"type":"progress","stage":"model_init","frames_processed":0,"frames_total":frame_count,"frames_detected":0,"frames_without_detection":0,"effective_fps":None,"message":"Model initialized"})
            infer_t0 = time.perf_counter()
            idx = 0
            while True:
                ok, frame_bgr = cap.read()
                if not ok:
                    break
                timestamp_seconds = idx / fps
                ts_ms = int(timestamp_seconds * 1000.0)
                rgb = cv2.cvtColor(frame_bgr, cv2.COLOR_BGR2RGB)
                mp_image = mp.Image(image_format=mp.ImageFormat.SRGB, data=rgb)
                rec: dict[str, Any] = {
                    "frame_index": idx,
                    "timestamp_seconds": float(timestamp_seconds),
                    "detected": False,
                    "landmarks": None,
                    "world_landmarks": None,
                    "visibility": None,
                    "presence": None,
                }
                try:
                    r = landmarker.detect_for_video(mp_image, ts_ms)
                    has = bool(r.pose_landmarks) and bool(r.pose_world_landmarks)
                    if has:
                        lm0 = r.pose_landmarks[0]
                        wlm0 = r.pose_world_landmarks[0]
                        if len(lm0) != len(LANDMARK_NAMES) or len(wlm0) != len(LANDMARK_NAMES):
                            errors.append({
                                "frame_index": idx,
                                "error": f"Unexpected landmark count: normalized={len(lm0)} world={len(wlm0)}",
                            })
                        else:
                            lms = [_landmark_to_xyz(l) for l in lm0]
                            wlms = [_landmark_to_xyz(l) for l in wlm0]
                            vis = [float(getattr(l, "visibility", 0.0)) for l in lm0]
                            pres = [float(getattr(l, "presence", 0.0)) for l in lm0]
                            rec["detected"] = True
                            rec["landmarks"] = lms
                            rec["world_landmarks"] = wlms
                            rec["visibility"] = vis
                            rec["presence"] = pres
                            frames_detected += 1
                    frames.append(rec)
                except Exception as e:
                    errors.append({"frame_index": idx, "error": str(e)})
                    frames.append(rec)

                idx += 1
                if progress and (idx % 25 == 0 or idx == frame_count):
                    elapsed = time.perf_counter() - infer_t0
                    fps_eff = idx / elapsed if elapsed > 0 else 0.0
                    msg = f"processed {idx}/{frame_count} frames ({fps_eff:.2f} fps eff)"
                    if progress_callback:
                        progress_callback({
                            "type": "progress",
                            "stage": "processing",
                            "frames_processed": idx,
                            "frames_total": frame_count,
                            "frames_detected": frames_detected,
                            "frames_without_detection": idx - frames_detected,
                            "effective_fps": fps_eff,
                            "message": msg,
                        })
                    else:
                        print(f"  {msg}")

            infer_seconds = time.perf_counter() - infer_t0
        total_seconds = time.perf_counter() - t0

        if len(frames) == 0:
            raise ExtractionError("No frames were read from the video.")

        if errors:
            # Fail extraction rather than producing an apparently valid partial output.
            msg = "; ".join([f"frame {e['frame_index']}: {e['error']}" for e in errors[:5]])
            raise ExtractionError(f"Extraction errors occurred ({len(errors)}). {msg}")

        backend_version = getattr(mp, "__version__", "unknown")
        duration_seconds = len(frames) / fps
        if progress_callback:
            progress_callback({"type":"progress","stage":"complete","frames_processed":len(frames),"frames_total":frame_count,"frames_detected":frames_detected,"frames_without_detection":len(frames)-frames_detected,"effective_fps":(len(frames)/infer_seconds) if infer_seconds>0 else None,"message":"Extraction complete"})
        result = {
            "frames": frames,
            "metadata": {
                "backend_name": "mediapipe.tasks.vision.PoseLandmarker",
                "backend_version": str(backend_version),
                "model_variant": model_variant,
                "model_asset": str(model_file),
                "coordinate_convention_normalized": (
                    "MediaPipe normalized image coordinates: x,y in [0,1] relative to image width/height; "
                    "z is depth relative to hips midpoint in image-space scale (smaller z closer to camera); "
                    "visibility/presence in [0,1] when provided."
                ),
                "coordinate_convention_world": (
                    "MediaPipe pose world landmarks: x,y,z in meters with origin at midpoint between hips, "
                    "as documented by MediaPipe Pose Landmarker. Treat as estimated monocular 3D; "
                    "do not assume full skeletal joint rotations or ground-truth metric accuracy."
                ),
                "world_units": "meters",
                "world_spatial_reference": "mediapipe_pose_world_hips_midpoint",
                "source_video_path": str(src.resolve()),
                "source_video_name": src.name,
                "source_video_size_bytes": int(src.stat().st_size),
                "source_fps": fps,
                "source_width": width,
                "source_height": height,
                "source_frame_count": frame_count,
                "source_duration_seconds": duration_seconds,
                "frames_processed": len(frames),
                "frames_detected": frames_detected,
                "frames_without_detection": len(frames) - frames_detected,
                "extra": {
                    "device_requested": device,
                    "num_poses": 1,
                    "min_pose_detection_confidence": 0.5,
                    "min_pose_presence_confidence": 0.5,
                    "min_tracking_confidence": 0.5,
                    "timestamp_strategy": "timestamp_seconds = frame_index / source_fps; ts_ms = int(timestamp_seconds*1000) for MediaPipe VIDEO mode",
                    "init_seconds": init_seconds,
                    "inference_seconds": infer_seconds,
                    "total_seconds": total_seconds,
                    "effective_fps": (len(frames) / infer_seconds) if infer_seconds > 0 else None,
                },
            },
        }
        return result
    finally:
        cap.release()
