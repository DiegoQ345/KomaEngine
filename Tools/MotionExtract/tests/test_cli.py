from __future__ import annotations

from pathlib import Path

import pytest

from motion_extract.cli import build_parser, main, validate_args, CLIError


def test_parser_required_args():
    p = build_parser()
    with pytest.raises(SystemExit):
        p.parse_args([])


def test_parser_defaults():
    p = build_parser()
    args = p.parse_args(["--input", "in.mp4", "--output", "out.npz"])
    assert args.model == "full"
    assert args.device == "cpu"


def test_validate_nonexistent_input(tmp_path: Path):
    p = build_parser()
    args = p.parse_args(["--input", str(tmp_path / "missing.mp4"), "--output", str(tmp_path / "out.npz")])
    with pytest.raises(CLIError):
        validate_args(args)


def test_validate_bad_input_extension(tmp_path: Path):
    inp = tmp_path / "video.txt"
    inp.write_text("nope", encoding="utf-8")
    p = build_parser()
    args = p.parse_args(["--input", str(inp), "--output", str(tmp_path / "out.npz")])
    with pytest.raises(CLIError):
        validate_args(args)


def test_validate_bad_output_extension(tmp_path: Path):
    inp = tmp_path / "video.mp4"
    inp.write_bytes(b"fake")
    p = build_parser()
    args = p.parse_args(["--input", str(inp), "--output", str(tmp_path / "out.json")])
    with pytest.raises(CLIError):
        validate_args(args)


def test_main_returns_error_for_missing_input(tmp_path: Path):
    rc = main(["--input", str(tmp_path / "missing.mp4"), "--output", str(tmp_path / "out.npz")])
    assert rc != 0
