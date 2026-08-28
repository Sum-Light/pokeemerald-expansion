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


def validate_model_collision(model, label):
    collision = model.get("collision")
    if collision is None:
        return
    if not isinstance(collision, dict) or collision.get("mode") not in ("grid", "local_grid"):
        raise ValueError(f"{label}.collision has an unsupported mode")
    grid = collision.get("grid", {})
    cells = grid.get("cells", [])
    width, height = grid.get("width"), grid.get("height")
    if width not in (16, 32) or height != width or not isinstance(cells, list) or len(cells) != width * height:
        raise ValueError(f"{label}.collision.grid must be a 16x16 or 32x32 row-major grid")
    if grid.get("order", "row_major") != "row_major" or grid.get("origin", "center") != "center":
        raise ValueError(f"{label}.collision.grid must use row_major order and center origin")
    for index, cell in enumerate(cells):
        if isinstance(cell, int):
            if not 0 <= cell <= 0xFFFF:
                raise ValueError(f"{label}.collision.grid.cells[{index}] must be a u16")
            continue
        if not isinstance(cell, dict):
            raise ValueError(f"{label}.collision.grid.cells[{index}] must be a u16 or object")
        flags = cell.get("flags")
        if not isinstance(flags, int) or flags < 0 or flags & ~7:
            raise ValueError(f"{label}.collision.grid.cells[{index}] has invalid flags")
        limits = ((1, "collision", 3), (2, "behavior", 255), (4, "elevation", 15))
        for bit, name, maximum in limits:
            if flags & bit and (not isinstance(cell.get(name), int) or not 0 <= cell[name] <= maximum):
                raise ValueError(f"{label}.collision.grid.cells[{index}].{name} is out of range")
        occlusion = cell.get("occlusion", 0)
        if not isinstance(occlusion, int) or occlusion not in (0, 1, 2):
            raise ValueError(f"{label}.collision.grid.cells[{index}].occlusion must be 0, 1, or 2")


def validate_runtime(project_root, source_map_constants):
    runtime_root = project_root / "resources" / "maps" / "runtime"
    manifest = read_json(runtime_root / "manifest.json")
    if manifest.get("schema_version") != 3 or manifest.get("asset_root") != "resources/maps/runtime":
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
        for batch in scene.get("batches", []):
            if not isinstance(batch, dict):
                raise ValueError(f"runtime scene {map_constant} has an invalid model batch")
            key = batch.get("asset")
            if key not in asset_keys:
                raise ValueError(f"runtime scene {map_constant} references an unknown asset: {key}")
            if not isinstance(batch.get("runtime_instance_id"), int) or batch["runtime_instance_id"] < 0:
                raise ValueError(f"runtime scene {map_constant} has an invalid runtime instance id")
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
    collision_path = project_root / "src" / "data" / "map_3d_collision.inc.c"
    collision_text = collision_path.read_text(encoding="ascii")
    collision_match = re.search(r"^#define MAP_SCENE_COLLISION_COUNT (\d+)$", collision_text, re.MULTILINE)
    if collision_match is None or int(collision_match.group(1)) != summary.get("model_grid_cells", -1):
        raise ValueError("generated model grid table is stale")
    occlusion_match = re.search(r"^#define MAP_SCENE_OCCLUSION_COUNT (\d+)$", collision_text, re.MULTILINE)
    if occlusion_match is None or int(occlusion_match.group(1)) != summary.get("model_occlusion_cells", -1):
        raise ValueError("generated model occlusion table is stale")
    return {
        "runtime_assets": len(asset_keys),
        "runtime_instances": runtime_instances,
        "runtime_textures": len(textures),
        "max_neighborhood_assets": summary.get("max_neighborhood_assets"),
        "max_neighborhood_instances": summary.get("max_neighborhood_instances"),
    }


def validate_terrain_archive(project_root):
    path = project_root / "resources" / "map_models" / "terrain" / "model_catalog.json"
    archive = read_json(path)
    if (archive.get("schema_version") != 1 or archive.get("archived") is not True
            or archive.get("coordinate_system") != "+x_right,+y_up,+z_down"):
        raise ValueError("unsupported terrain model archive")
    ids = set()
    for model in archive.get("models", []):
        model_id = model.get("id")
        if not isinstance(model_id, str) or not model_id or model_id in ids:
            raise ValueError(f"duplicate or empty archived terrain model id: {model_id}")
        if model.get("category") != "terrain":
            raise ValueError(f"terrain archive contains non-terrain model: {model_id}")
        validate_relative_path(model.get("path", ""))
        model_path = repository_path(project_root, model["path"])
        if not model_path.is_file() or sha256_file(model_path) != model.get("sha256"):
            raise ValueError(f"archived terrain model is missing or stale: {model_id}")
        validate_glb_header(model_path)
        ids.add(model_id)
    return len(ids)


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
        validate_model_collision(model, f"model {model_id}")
        visual_offset = model.get("visual_offset_px", [0, 0, 0])
        validate_vector(visual_offset, 3, f"model {model_id}.visual_offset_px")
        if any(not isinstance(value, int) for value in visual_offset):
            raise ValueError(f"model {model_id}.visual_offset_px must contain integer pixels")
        if any(abs(value) > 4096 for value in visual_offset):
            raise ValueError(f"model {model_id}.visual_offset_px is out of range")
        models[model_id] = model
        category = model.get("category", "uncategorized")
        if category not in ("building", "tile"):
            raise ValueError(f"editable model catalog contains unsupported model category: {model_id}")
        if category == "tile":
            tile_index = model.get("tile_index")
            tile_size = model.get("tile_size")
            if not isinstance(tile_index, int) or tile_index < 0:
                raise ValueError(f"tile model has invalid tile_index: {model_id}")
            if (not isinstance(tile_size, list) or len(tile_size) != 2
                    or any(not isinstance(value, int) or value <= 0 or value > 8 for value in tile_size)):
                raise ValueError(f"tile model has invalid tile_size: {model_id}")
            validate_relative_path(model.get("tileset_sheet", ""))
            sheet_path = repository_path(project_root, model["tileset_sheet"])
            if not sheet_path.is_file():
                raise ValueError(f"tile sheet is missing: {model['tileset_sheet']}")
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
            raise ValueError(f"{label}: terrain runtime models are no longer supported")
        layers = scene.get("layers", [])
        layer_ids = set()
        if layers:
            if not isinstance(layers, list):
                raise ValueError(f"{label}.layers must be an array")
            for layer_index, layer in enumerate(layers):
                layer_label = f"{label}.layers[{layer_index}]"
                if not isinstance(layer, dict):
                    raise ValueError(f"{layer_label} must be an object")
                layer_id = layer.get("id")
                if not isinstance(layer_id, str) or not layer_id or layer_id in layer_ids:
                    raise ValueError(f"{layer_label} has a duplicate or empty id")
                if not isinstance(layer.get("name"), str) or not layer["name"]:
                    raise ValueError(f"{layer_label} has an empty name")
                if "visible" in layer and not isinstance(layer["visible"], bool):
                    raise ValueError(f"{layer_label}.visible must be boolean")
                layer_ids.add(layer_id)
        instance_ids = set()
        for index, instance in enumerate(scene.get("instances", [])):
            validate_instance(instance, models, f"{label}.instances[{index}]")
            if models[instance["model"]].get("category") not in ("building", "tile"):
                raise ValueError(f"{label}.instances[{index}]: unsupported model category")
            if instance["id"] in instance_ids:
                raise ValueError(f"{label}: duplicate instance id {instance['id']}")
            if layers and instance.get("layer") not in layer_ids:
                raise ValueError(f"{label}.instances[{index}]: unknown layer {instance.get('layer')}")
            instance_ids.add(instance["id"])
            total_instances += 1
    result = {
        "model_catalog": catalog_path.relative_to(project_root).as_posix(),
        "models": len(models),
        "categories": categories,
        "map_scenes": len(scenes),
        "instances": total_instances,
        "status": "ok",
        "archived_terrain_models": validate_terrain_archive(project_root),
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
