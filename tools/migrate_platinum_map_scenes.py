#!/usr/bin/env python3
import argparse
import json
from pathlib import Path

from map_scene_common import read_json, sha256_file, transform_from_object, write_json_if_changed


MATRIX_NAME = "matrix_0000"
# Platinum overworld models place their local floor at source Y=32. The
# extracted catalog uses a 1/16 source scale, so normalize that floor to the
# generic map scene's ground_height instead of carrying a hidden Y offset.
PLATINUM_GROUND_OFFSET = 2.0


def map_name(x, y):
    return f"PlatinumMatrix0000_Cell_{x:02d}_{y:02d}"


def map_constant(x, y):
    return f"MAP_PLATINUM_MATRIX_0000_CELL_{x:02d}_{y:02d}"


def model_record(project_root, matrix_root, asset, category, pivot="source_origin"):
    relative_glb = Path(asset["output_glbs"][0])
    absolute_glb = matrix_root / relative_glb
    return {
        "id": asset["key"],
        "path": absolute_glb.relative_to(project_root).as_posix(),
        "category": category,
        "pivot": pivot,
        "source_scale": 0.0625,
        "render_mode": "auto",
        "placement": {
            "snap": 1.0,
            "rotation_step": 90.0,
        },
        "sha256": sha256_file(absolute_glb),
    }


def building_instance(building, index):
    transform = transform_from_object(building)
    transform["position"][0] += 16.0
    transform["position"][1] -= PLATINUM_GROUND_OFFSET
    transform["position"][2] += 16.0
    return {
        "id": f"building_{index:04d}",
        "model": building["asset_key"],
        **transform,
        "layer": "environment",
        "enabled": True,
    }


def migrate(project_root, force, export_scenes=False):
    project_root = project_root.resolve()
    matrix_root = project_root / "resources" / "maps" / "platinum" / MATRIX_NAME
    manifest = read_json(matrix_root / "manifest.json")
    source_terrain = {asset["key"]: asset for asset in manifest["assets"]["terrain"]}
    source_buildings = {asset["key"]: asset for asset in manifest["assets"]["buildings"]}

    terrain_models = {}
    for asset in source_terrain.values():
        terrain_models[asset["key"]] = model_record(
            project_root, matrix_root, asset, "terrain")
    building_models = {}
    for asset in source_buildings.values():
        building_models[asset["key"]] = model_record(
            project_root, matrix_root, asset, "building")

    scenes = []
    for cell in manifest["cells"]:
        x, y = int(cell["x"]), int(cell["y"])
        altitude = int(cell["altitude"])
        instances = []
        for index, building in enumerate(cell["buildings"]):
            asset = source_buildings[building["asset_key"]]
            instances.append(building_instance(building, index))
        scene = {
            "schema_version": 1,
            "map": map_constant(x, y),
            "dimensions": [32, 32],
            "world_origin": [x * 32.0, 0.0, y * 32.0],
            "ground_height": altitude * 0.5,
            "instances": instances,
            "source": {
                "matrix": 0,
                "cell": [x, y],
                "altitude": altitude,
            },
        }
        scenes.append((map_name(x, y), scene))

    catalog_path = project_root / "resources" / "map_models" / "model_catalog.json"
    terrain_catalog_path = project_root / "resources" / "map_models" / "terrain" / "model_catalog.json"
    existing_models = {}
    if catalog_path.is_file():
        existing_models = {model["id"]: model for model in read_json(catalog_path).get("models", [])}
    if terrain_catalog_path.is_file():
        existing_models.update({model["id"]: model for model in read_json(terrain_catalog_path).get("models", [])})
    for model_id, model in building_models.items():
        existing = existing_models.get(model_id, {})
        if "collision" in existing:
            model["collision"] = existing["collision"]
        if "visual_offset_px" in existing:
            model["visual_offset_px"] = existing["visual_offset_px"]

    tile_models = [model for model in existing_models.values()
                   if model.get("category") == "tile"]
    catalog = {
        "schema_version": 1,
        "coordinate_system": "+x_right,+y_up,+z_down",
        "models": sorted([*building_models.values(), *tile_models], key=lambda item: item["id"]),
    }
    terrain_catalog = {
        "schema_version": 1,
        "coordinate_system": "+x_right,+y_up,+z_down",
        "archived": True,
        "models": sorted(terrain_models.values(), key=lambda item: item["id"]),
    }
    changed = int(write_json_if_changed(catalog_path, catalog))
    changed += int(write_json_if_changed(terrain_catalog_path, terrain_catalog))
    if export_scenes:
        for name, scene in scenes:
            scene_path = project_root / "data" / "maps" / name / "scene.json"
            if scene_path.exists() and not force:
                raise ValueError(f"scene already exists; pass --force for an explicit migration: {scene_path}")
            changed += int(write_json_if_changed(scene_path, scene))
    return {
        "catalog_models": len(catalog["models"]),
        "archived_terrain_models": len(terrain_catalog["models"]),
        "map_scenes": len(scenes) if export_scenes else 0,
        "available_map_scenes": len(scenes),
        "scene_instances": sum(len(scene["instances"]) for _, scene in scenes) if export_scenes else 0,
        "export_scenes": export_scenes,
        "changed_files": changed,
    }


def main():
    parser = argparse.ArgumentParser(description="Generate a source-model catalog and optionally export Platinum scenes.")
    parser.add_argument("--project-root", type=Path, required=True)
    parser.add_argument("--force", action="store_true")
    parser.add_argument("--export-scenes", action="store_true",
                        help="also create Platinum map scene files; disabled by default")
    args = parser.parse_args()
    print(json.dumps(migrate(args.project_root, args.force, args.export_scenes), separators=(",", ":")))


if __name__ == "__main__":
    main()
