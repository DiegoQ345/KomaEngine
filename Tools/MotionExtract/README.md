# MotionExtract

Standalone CLI tool for extracting MediaPipe Pose Landmarker motion from video into a versioned NPZ file.

This tool is **external to KomaEngine**. It must not add Python/MediaPipe dependencies to Engine CMake or C++ builds.

## Requirements

- Windows 10/11 (validated on Windows 10 Pro 10.0.19045 in 08-139/08-140)
- Python 3.10+ (Python 3.12 recommended; matches 08-139 validation)
- Internet access on first run to download the selected MediaPipe `.task` model, unless `--model-path` points to a local model file

## Install from scratch (Windows CMD)

From repository root:

```cmd
cd Tools\MotionExtract
py -3.12 -m venv .venv
.venv\Scripts\activate
python -m pip install --upgrade pip
python -m pip install -e .
```

For development/tests:

```cmd
python -m pip install -e .[dev]
```

## Model download / location

By default, if `--model-path` is not provided, the tool downloads the selected official MediaPipe Pose Landmarker model to:

`%LOCALAPPDATA%\koma-motion-extract\models\`

Model URLs (official MediaPipe model storage, float16/latest):

- lite: `pose_landmarker_lite.task`
- full: `pose_landmarker_full.task`
- heavy: `pose_landmarker_heavy.task`

Review MediaPipe model terms before redistributing model files. Do not commit model weights to the repository.

## CLI usage

From repository root, after activating the environment:

```cmd
python -m motion_extract --input Docs/Diagnostics/08-139/reference/pexels_4767084_jumping_jacks.mp4 --output output/jumping_jacks.npz --model full
```

Options:

- `--input PATH` (required): input video (`.mp4,.avi,.mov,.mkv,.webm,.m4v`)
- `--output PATH` (required): output `.npz`
- `--model {lite,full,heavy}` (default: `full`)
- `--device {cpu,gpu}` (default: `cpu`; GPU depends on MediaPipe build/runtime support)
- `--model-path PATH` (optional): explicit local `.task` model file
- `--no-progress`: disable progress logs
- `--progress-format {text,jsonl}` (default: `text`): `jsonl` emits structured progress/result/error events to stdout (one JSON object per line) for process integration; human-readable messages go to stderr when relevant.

The command returns non-zero on error and does not leave a partial valid NPZ output.

## Output summary

The CLI prints processed/detected frames, init/inference/total seconds, and effective FPS. The NPZ contains per-frame data and global metadata.

## NPZ schema (v1.0.0)

Schema name: `koma.motionextract.mediapipe_pose`

### Global metadata

- `schema_name`, `schema_version`
- `backend_name`, `backend_version`
- `model_variant`, `model_asset`
- `coordinate_convention_normalized`, `coordinate_convention_world`
- `world_units`, `world_spatial_reference`
- `source_video_path`, `source_video_name`, `source_video_size_bytes`
- `source_fps`, `source_width`, `source_height`, `source_frame_count`, `source_duration_seconds`
- `frames_processed`, `frames_detected`, `frames_without_detection`
- `landmark_names` (33 canonical MediaPipe pose landmarks)
- `landmark_count` (33)
- `semantic_mapping_json` (explicit unambiguous mapping; see below)
- `extra_metadata_json`

### Per-frame arrays

- `frame_index` `(N,) int64`
- `timestamp_seconds` `(N,) float64`, `timestamp_seconds = frame_index / source_fps`
- `detected` `(N,) bool`
- `landmarks_normalized` `(N,33,3) float32` - MediaPipe normalized image coordinates
- `world_landmarks` `(N,33,3) float32` - MediaPipe world landmarks
- `visibility` `(N,33) float32`
- `presence` `(N,33) float32`

Frames without detection: `detected=false`, landmark/scores arrays filled with NaN/0 as applicable; timestamps/frame indices still present.

## Coordinate conventions

- **Normalized landmarks**: MediaPipe normalized image coordinates. `x,y` are relative to image width/height. `z` is depth in image-space scale relative to hips midpoint (smaller z closer to camera), as documented by MediaPipe. Not meters.
- **World landmarks**: MediaPipe pose world landmarks. Documented by MediaPipe as meters with origin at midpoint between hips. Treat as estimated monocular 3D; not ground-truth skeletal rotations.
- Do not mix normalized and world landmarks. Do not label unknown units/references as absolute world coordinates.

## Semantic mapping (unambiguous only)

The NPZ includes `semantic_mapping_json` with explicit mappings from MediaPipe landmarks to KomaEngine `SemanticRoleKey` fields (`role`, `laterality`, `index`) only where unambiguous:

| MediaPipe landmark | Role | Laterality | Index |
|---|---|---|---|
| left_shoulder / right_shoulder | Shoulder | Left / Right | null |
| left_elbow / right_elbow | Elbow | Left / Right | null |
| left_wrist / right_wrist | Wrist | Left / Right | null |
| left_hip / right_hip | Hip | Left / Right | null |
| left_knee / right_knee | Knee | Left / Right | null |
| left_ankle / right_ankle | Ankle | Left / Right | null |

Not mapped automatically: Head/Nose/Eyes/Ears, Pelvis midpoint, Spine, Neck, Clavicle, fingers/feet details. Original 33 landmarks are always preserved in NPZ.

## Limitations

- Positions only (3D landmark estimates). **No reliable joint rotations**, no BVH/GLB export, no retargeting, no IK, no engine skeleton animation.
- MediaPipe 3D is monocular estimation; depth/scale can be noisy.
- GPU delegate availability depends on MediaPipe build/platform; default is CPU for reliability.
- Timestamps are derived from `frame_index / source_fps`; video container timestamp precision may vary.
- `MotionClip` currently requires semantic `MotionJointId` (SemanticRoleKey) and does not represent raw 33-landmark MediaPipe topology without lossy mapping. This tool outputs NPZ intermediate format; a future MotionIO adapter can convert mapped subset to `MotionClip`.

## Common errors

- **Input video does not exist / unsupported extension**: check path and extension.
- **Output must be .npz**: use `.npz` extension.
- **Model download fails**: download `.task` manually from official MediaPipe model URL and pass `--model-path`.
- **GPU processing disabled**: use `--device cpu` (default).
- **Extraction errors occurred**: tool fails without leaving a valid partial NPZ; inspect stderr for frame/error details.

## Tests

```cmd
.venv\Scripts\activate
python -m pytest -q
```

Unit tests cover args, schema validation, NPZ shapes/types/coherence, timestamps, no-detection frames, and independent NPZ reading. Real MediaPipe integration is validated separately with the 08-139 reference video.
