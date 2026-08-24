#!/usr/bin/env python3
import hashlib
import json
import math
import struct
from pathlib import Path


def read_json(path):
    with Path(path).open("r", encoding="utf-8") as stream:
        return json.load(stream)


def write_json_if_changed(path, value):
    path = Path(path)
    text = json.dumps(value, ensure_ascii=True, indent=2) + "\n"
    if path.is_file() and path.read_text(encoding="utf-8") == text:
        return False
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8", newline="\n") as stream:
        stream.write(text)
    return True


def sha256_file(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def repository_path(project_root, path):
    project_root = Path(project_root).resolve()
    candidate = (project_root / Path(path)).resolve()
    try:
        candidate.relative_to(project_root)
    except ValueError as error:
        raise ValueError(f"path escaped the repository: {path}") from error
    return candidate


def validate_relative_path(path):
    value = Path(path)
    if value.is_absolute() or ".." in value.parts or not value.parts:
        raise ValueError(f"expected a repository-relative path: {path}")


def validate_vector(value, length, label):
    if not isinstance(value, list) or len(value) != length:
        raise ValueError(f"{label} must contain {length} values")
    if not all(isinstance(item, (int, float)) and math.isfinite(float(item)) for item in value):
        raise ValueError(f"{label} contains a non-finite number")


def validate_glb_header(path):
    data = Path(path).read_bytes()
    if len(data) < 28 or data[:4] != b"glTF":
        raise ValueError(f"invalid GLB header: {path}")
    version, length = struct.unpack_from("<II", data, 4)
    if version != 2 or length != len(data):
        raise ValueError(f"invalid GLB 2.0 length: {path}")


def transform_from_object(value):
    return {
        "position": [float(value["position"][axis]) for axis in ("x", "y", "z")],
        "rotation": [float(value["rotation_degrees"][axis]) for axis in ("x", "y", "z")],
        "scale": [float(value["scale"][axis]) for axis in ("x", "y", "z")],
    }
