#!/usr/bin/env python3
import argparse
import json
from pathlib import Path

from map_scene_common import read_json, write_json_if_changed


BUILDING_SIZE = 16


def grid(cells, size):
    return {
        "mode": "grid",
        "grid": {
            "width": size,
            "height": size,
            "order": "row_major",
            "origin": "center",
            "cells": cells,
        },
    }


def initialize(project_root, force=False, dry_run=False):
    project_root = Path(project_root).resolve()
    catalog_path = project_root / "resources" / "map_models" / "model_catalog.json"
    catalog = read_json(catalog_path)

    stats = {
        "models": len(catalog.get("models", [])),
        "building_grids": 0,
        "preserved_grids": 0,
        "building_override_cells": 0,
        "changed": False,
    }
    for model in catalog.get("models", []):
        if "collision" in model and not force:
            stats["preserved_grids"] += 1
            continue
        if model.get("category") == "building":
            # The Platinum source declares building collision as
            # cell_terrain_attributes: a combined map result with no ownership
            # metadata. Keep the reusable model grid empty until it is painted
            # explicitly in porymap.
            cells = [{"flags": 0, "occlusion": 0}
                     for _ in range(BUILDING_SIZE * BUILDING_SIZE)]
            model["collision"] = grid(cells, BUILDING_SIZE)
            stats["building_grids"] += 1
            stats["building_override_cells"] += sum(bool(cell["flags"]) for cell in cells)

    if not dry_run:
        stats["changed"] = write_json_if_changed(catalog_path, catalog)
    return stats


def main():
    parser = argparse.ArgumentParser(
        description="Initialize empty, inheriting building model grids.")
    parser.add_argument("--project-root", type=Path, required=True)
    parser.add_argument("--force", action="store_true", help="replace existing model grids")
    parser.add_argument("--dry-run", action="store_true", help="report without writing the catalog")
    args = parser.parse_args()
    print(json.dumps(initialize(args.project_root, args.force, args.dry_run), sort_keys=True))


if __name__ == "__main__":
    main()
