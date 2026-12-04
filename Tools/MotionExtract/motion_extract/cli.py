"""Command-line interface for MotionExtract."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

from .extractor import ExtractionError, extract_video
from .npz_io import NPZWriteError, write_npz
from .schema import MODEL_VARIANTS
from .validate import assert_valid_npz


class CLIError(RuntimeError):
    pass


def build_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(
        prog="motion_extract",
        description="Extract MediaPipe Pose Landmarker motion from a video into a versioned NPZ file.",
    )
    p.add_argument("--input", required=True, help="Path to input video file.")
    p.add_argument("--output", required=True, help="Path to output .npz file.")
    p.add_argument("--model", default="full", choices=list(MODEL_VARIANTS), help="MediaPipe model variant (default: full).")
    p.add_argument("--device", default="cpu", choices=["cpu", "gpu"], help="Execution device (default: cpu).")
    p.add_argument("--model-path", default=None, help="Optional explicit path to a MediaPipe .task model file.")
    p.add_argument("--no-progress", action="store_true", help="Disable per-frame progress output.")
    p.add_argument("--progress-format", default="text", choices=["text", "jsonl"], help="Progress output format (default: text). jsonl emits structured events to stdout.")
    return p


def validate_args(args: argparse.Namespace) -> None:
    inp = Path(args.input)
    out = Path(args.output)
    if not inp.exists():
        raise CLIError(f"Input video does not exist: {inp}")
    if not inp.is_file():
        raise CLIError(f"Input path is not a file: {inp}")
    if inp.suffix.lower() not in {".mp4", ".avi", ".mov", ".mkv", ".webm", ".m4v"}:
        raise CLIError(f"Unsupported input video extension: {inp.suffix}")
    if out.suffix.lower() != ".npz":
        raise CLIError(f"Output must be a .npz file: {out}")
    if args.model_path:
        mp = Path(args.model_path)
        if not mp.exists():
            raise CLIError(f"Model path does not exist: {mp}")
        if not mp.is_file():
            raise CLIError(f"Model path is not a file: {mp}")


def _emit_jsonl(obj: dict) -> None:
    import json as _json
    print(_json.dumps(obj, ensure_ascii=False), flush=True)


def run(args: argparse.Namespace) -> int:
    validate_args(args)
    out = Path(args.output)
    out.parent.mkdir(parents=True, exist_ok=True)

    jsonl = getattr(args, "progress_format", "text") == "jsonl"
    cb = _emit_jsonl if jsonl else None
    if jsonl:
        _emit_jsonl({"type":"progress","stage":"start","message":"MotionExtract start","input":str(args.input),"output":str(out),"model":args.model,"device":args.device})
    else:
        print(f"MotionExtract: input={args.input}")
        print(f"  model={args.model} device={args.device}")

    result = extract_video(
        args.input,
        model_variant=args.model,
        device=args.device,
        model_path=args.model_path,
        progress=not args.no_progress,
        progress_callback=cb,
    )

    write_npz(result, out)
    assert_valid_npz(out)

    meta = result["metadata"]
    extra = meta.get("extra", {})
    summary = {
        "output": str(out),
        "frames_processed": meta["frames_processed"],
        "frames_detected": meta["frames_detected"],
        "frames_without_detection": meta["frames_without_detection"],
        "init_seconds": extra.get("init_seconds"),
        "inference_seconds": extra.get("inference_seconds"),
        "total_seconds": extra.get("total_seconds"),
        "effective_fps": extra.get("effective_fps"),
    }
    if jsonl:
        _emit_jsonl({"type":"result","stage":"complete","ok":True, **summary})
    else:
        print("Extraction complete")
        print(f"  output: {out}")
        print(f"  frames_processed: {meta['frames_processed']}")
        print(f"  frames_detected: {meta['frames_detected']}")
        print(f"  frames_without_detection: {meta['frames_without_detection']}")
        print(f"  init_seconds: {extra.get('init_seconds')}")
        print(f"  inference_seconds: {extra.get('inference_seconds')}")
        print(f"  total_seconds: {extra.get('total_seconds')}")
        print(f"  effective_fps: {extra.get('effective_fps')}")
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    try:
        return run(args)
    except (CLIError, ExtractionError, NPZWriteError, ValueError) as e:
        jsonl = getattr(args, "progress_format", "text") == "jsonl"
        if jsonl:
            _emit_jsonl({"type":"error","stage":"error","ok":False,"error":str(e)})
        print(f"ERROR: {e}", file=sys.stderr)
        return 2
    except KeyboardInterrupt:
        print("ERROR: interrupted", file=sys.stderr)
        return 130
    except Exception as e:
        jsonl = getattr(args, "progress_format", "text") == "jsonl"
        if jsonl:
            _emit_jsonl({"type":"error","stage":"error","ok":False,"error":str(e)})
        print(f"ERROR: unexpected failure: {e}", file=sys.stderr)
        return 1
