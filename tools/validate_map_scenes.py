#!/usr/bin/env python3
import argparse
import json
import re
from pathlib import Path

from map_scene_common import (
    read_json,
    repository_path,
    sha256_file,
    validate_glb_header,
    validate_relative_path,
    validate_vector,
)


def validate_instance(instance, models, label):
    if not isinstance(instance.get("id"), str) or not instance["id"]:
        raise ValueError(f"{label}: missing instance id")
    if instance.get("model") not in models:
        raise ValueError(f"{label}: unknown model {instance.get('model')}")
    validate_vector(instance.get("position"), 3, f"{label}.position")
    validate_vector(instance.get("rotation"), 3, f"{label}.rotation")
    validate_vector(instance.get("scale"), 3, f"{label}.scale")
    if any(float(value) == 0.0 for value in instance["scale"]):
        raise ValueError(f"{label}: zero scale is not supported")


def validate_runtime(project_root, source_map_constants):
    runtime_root = project_root / "resources" / "maps" / "runtime"
    manifest = read_json(runtime_root / "manifest.json")
    if manifest.get("schema_version") != 1 or manifest.get("asset_root") != "resources/maps/runtime":
        raise ValueError("unsupported runtime map scene manifest")
    limits = manifest.get("limits", {})
    asset_keys = set()
    asset_paths = set()
    for asset in manifest.get("assets", []):
        key = asset.get("key")
        if not isinstance(key, str) or not key or key in asset_keys:
            raise ValueError(f"duplicate or empty runtime asset key: {key}")
        asset_keys.add(key)
        validate_relative_path(asset.get("path", ""))
        path = repository_path(runtime_root, asset["path"])
        if not path.is_file():
            raise ValueError(f"runtime asset is missing: {asset['path']}")
        validate_glb_header(path)
        if sha256_file(path) != asset.get("sha256"):
            raise ValueError(f"runtime asset fingerprint mismatch: {key}")
        if asset.get("vertices", 0) > limits.get("max_vertices_per_asset", 0):
            raise ValueError(f"runtime asset vertex limit exceeded: {key}")
        if asset.get("indices", 0) > limits.get("max_indices_per_asset", 0):
            raise ValueError(f"runtime asset index limit exceeded: {key}")
        if asset.get("primitives", 0) > limits.get("max_primitives_per_asset", 0):
            raise ValueError(f"runtime asset primitive limit exceeded: {key}")
        asset_paths.add(path.resolve())
    disk_assets = {path.resolve() for path in (runtime_root / "assets").glob("*.glb")}
    if disk_assets != asset_paths:
        raise ValueError("runtime asset directory contains missing or unreferenced GLBs")

    runtime_maps = set()
    runtime_instances = 0
    for scene in manifest.get("scenes", []):
        map_constant = scene.get("map")
        if map_constant not in source_map_constants or map_constant in runtime_maps:
            raise ValueError(f"invalid or duplicate runtime map scene: {map_constant}")
        runtime_maps.add(map_constant)
        validate_vector(scene.get("world_origin"), 3, f"runtime scene {map_constant}.world_origin")
        if not isinstance(scene.get("ground_height"), (int, float)):
            raise ValueError(f"runtime scene {map_constant}.ground_height must be a number")
        for key in scene.get("batches", []):
            if key not in asset_keys:
                raise ValueError(f"runtime scene {map_constant} references an unknown asset: {key}")
            runtime_instances += 1
    if runtime_maps != source_map_constants:
        raise ValueError("runtime scene set does not match editable scene set")
    summary = manifest.get("summary", {})
    if summary.get("assets") != len(asset_keys) or summary.get("runtime_instances") != runtime_instances:
        raise ValueError("runtime map scene summary is stale")
    if summary.get("max_neighborhood_assets", 0) > limits.get("hard_neighborhood_assets", 0):
        raise ValueError("runtime neighborhood asset hard limit exceeded")
    if summary.get("max_neighborhood_instances", 0) > limits.get("hard_neighborhood_instances", 0):
        raise ValueError("runtime neighborhood instance hard limit exceeded")

    textures = list((runtime_root / "shared" / "textures").glob("*.tga"))
    if len(textures) != summary.get("textures"):
        raise ValueError("runtime texture summary is stale")
    for texture in textures:
        data = texture.read_bytes()
        if len(data) < 18 or data[2] != 2 or data[16] != 32 or not data[17] & 0x20:
            raise ValueError(f"unsupported runtime TGA: {texture}")

    c_path = project_root / "src" / "data" / "map_scenes.inc.c"
    c_text = c_path.read_text(encoding="ascii")
    expected_defines = {
        "MAP_SCENE_COUNT": len(runtime_maps),
        "MAP_SCENE_ASSET_COUNT": len(asset_keys),
        "MAP_SCENE_BATCH_COUNT": runtime_instances,
    }
    for name, expected in expected_defines.items():
        match = re.search(rf"^#define {name} (\d+)$", c_text, re.MULTILINE)
        if match is None or int(match.group(1)) != expected:
            raise ValueError(f"generated C table has a stale {name}")
    for map_constant in runtime_maps:
        if "{" + map_constant + "," not in c_text:
            raise ValueError(f"generated C table is missing {map_constant}")
    return {
        "runtime_assets": len(asset_keys),
        "runtime_instances": runtime_instances,
        "runtime_textures": len(textures),
        "max_neighborhood_assets": summary.get("max_neighborhood_assets"),
        "max_neighborhood_instances": summary.get("max_neighborhood_instances"),
    }


def validate(project_root, include_runtime=True):
    project_root = project_root.resolve()
    catalog_path = project_root / "resources" / "map_models" / "model_catalog.json"
    catalog = read_json(catalog_path)
    if catalog.get("schema_version") != 1:
        raise ValueError("unsupported model catalog schema")
    if catalog.get("coordinate_system") != "+x_right,+y_up,+z_down":
        raise ValueError("unsupported model catalog coordinate system")
    models = {}
    categories = {}
    for model in catalog.get("models", []):
        model_id = model.get("id")
        if not isinstance(model_id, str) or not model_id or model_id in models:
            raise ValueError(f"duplicate or empty model id: {model_id}")
        validate_relative_path(model.get("path", ""))
        path = repository_path(project_root, model["path"])
        if not path.is_file():
            raise ValueError(f"model is missing: {model['path']}")
        validate_glb_header(path)
        if sha256_file(path) != model.get("sha256"):
            raise ValueError(f"model fingerprint mismatch: {model_id}")
        source_scale = model.get("source_scale")
        if not isinstance(source_scale, (int, float)) or float(source_scale) <= 0:
            raise ValueError(f"model has invalid source_scale: {model_id}")
        models[model_id] = model
        category = model.get("category", "uncategorized")
        categories[category] = categories.get(category, 0) + 1

    scenes = sorted((project_root / "data" / "maps").glob("*/scene.json"))
    map_constants = set()
    total_instances = 0
    for scene_path in scenes:
        scene = read_json(scene_path)
        label = scene_path.relative_to(project_root).as_posix()
        if scene.get("schema_version") != 1:
            raise ValueError(f"{label}: unsupported scene schema")
        map_json_path = scene_path.with_name("map.json")
        map_json = read_json(map_json_path)
        if scene.get("map") != map_json.get("id"):
            raise ValueError(f"{label}: scene map does not match map.json")
        if scene["map"] in map_constants:
            raise ValueError(f"{label}: duplicate map scene {scene['map']}")
        map_constants.add(scene["map"])
        validate_vector(scene.get("dimensions"), 2, f"{label}.dimensions")
        validate_vector(scene.get("world_origin"), 3, f"{label}.world_origin")
        ground_height = scene.get("ground_height")
        if not isinstance(ground_height, (int, float)):
            raise ValueError(f"{label}.ground_height must be a number")
        terrain = scene.get("terrain")
        if terrain is not None:
            validate_instance(terrain, models, f"{label}.terrain")
        instance_ids = set()
        for index, instance in enumerate(scene.get("instances", [])):
            validate_instance(instance, models, f"{label}.instances[{index}]")
            if instance["id"] in instance_ids:
                raise ValueError(f"{label}: duplicate instance id {instance['id']}")
            instance_ids.add(instance["id"])
            total_instances += 1
    result = {
        "model_catalog": catalog_path.relative_to(project_root).as_posix(),
        "models": len(models),
        "categories": categories,
        "map_scenes": len(scenes),
        "instances": total_instances,
        "status": "ok",
    }
    if include_runtime:
        result.update(validate_runtime(project_root, map_constants))
    return result


def main():
    parser = argparse.ArgumentParser(description="Validate generic 3D map scenes.")
    parser.add_argument("--project-root", type=Path, required=True)
    parser.add_argument("--source-only", action="store_true",
                        help="validate editable inputs without requiring current runtime outputs")
    args = parser.parse_args()
    print(json.dumps(validate(args.project_root, include_runtime=not args.source_only),
                     separators=(",", ":"), sort_keys=True))


if __name__ == "__main__":
    main()
