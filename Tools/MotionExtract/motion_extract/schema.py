"""Schema constants and semantic mapping for MotionExtract NPZ output."""

from __future__ import annotations

SCHEMA_NAME = "koma.motionextract.mediapipe_pose"
SCHEMA_VERSION = "1.0.0"

# MediaPipe Pose Landmarker 33 landmarks, canonical order.
# Source: MediaPipe Pose landmark model documentation / mediapipe solutions pose topology.
LANDMARK_NAMES: tuple[str, ...] = (
    "nose",
    "left_eye_inner",
    "left_eye",
    "left_eye_outer",
    "right_eye_inner",
    "right_eye",
    "right_eye_outer",
    "left_ear",
    "right_ear",
    "mouth_left",
    "mouth_right",
    "left_shoulder",
    "right_shoulder",
    "left_elbow",
    "right_elbow",
    "left_wrist",
    "right_wrist",
    "left_pinky",
    "right_pinky",
    "left_index",
    "right_index",
    "left_thumb",
    "right_thumb",
    "left_hip",
    "right_hip",
    "left_knee",
    "right_knee",
    "left_ankle",
    "right_ankle",
    "left_heel",
    "right_heel",
    "left_foot_index",
    "right_foot_index",
)

LANDMARK_INDEX: dict[str, int] = {name: i for i, name in enumerate(LANDMARK_NAMES)}

# Unambiguous mapping only. Do not invent roles/landmarks.
# Target format mirrors KomaEngine::Rig::SemanticRoleKey fields: Role, Laterality, Index.
SEMANTIC_MAPPING: tuple[dict[str, object], ...] = (
    {"landmark": "left_shoulder", "role": "Shoulder", "laterality": "Left", "index": None},
    {"landmark": "right_shoulder", "role": "Shoulder", "laterality": "Right", "index": None},
    {"landmark": "left_elbow", "role": "Elbow", "laterality": "Left", "index": None},
    {"landmark": "right_elbow", "role": "Elbow", "laterality": "Right", "index": None},
    {"landmark": "left_wrist", "role": "Wrist", "laterality": "Left", "index": None},
    {"landmark": "right_wrist", "role": "Wrist", "laterality": "Right", "index": None},
    {"landmark": "left_hip", "role": "Hip", "laterality": "Left", "index": None},
    {"landmark": "right_hip", "role": "Hip", "laterality": "Right", "index": None},
    {"landmark": "left_knee", "role": "Knee", "laterality": "Left", "index": None},
    {"landmark": "right_knee", "role": "Knee", "laterality": "Right", "index": None},
    {"landmark": "left_ankle", "role": "Ankle", "laterality": "Left", "index": None},
    {"landmark": "right_ankle", "role": "Ankle", "laterality": "Right", "index": None},
)

MODEL_VARIANTS = ("lite", "full", "heavy")

# Official MediaPipe Pose Landmarker model assets (float16). User downloads at install/use time.
MODEL_URLS: dict[str, str] = {
    "lite": "https://storage.googleapis.com/mediapipe-models/pose_landmarker/pose_landmarker_lite/float16/latest/pose_landmarker_lite.task",
    "full": "https://storage.googleapis.com/mediapipe-models/pose_landmarker/pose_landmarker_full/float16/latest/pose_landmarker_full.task",
    "heavy": "https://storage.googleapis.com/mediapipe-models/pose_landmarker/pose_landmarker_heavy/float16/latest/pose_landmarker_heavy.task",
}

MODEL_FILENAMES: dict[str, str] = {
    "lite": "pose_landmarker_lite.task",
    "full": "pose_landmarker_full.task",
    "heavy": "pose_landmarker_heavy.task",
}
