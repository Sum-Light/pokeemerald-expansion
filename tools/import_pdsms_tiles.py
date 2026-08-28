#!/usr/bin/env python3
import argparse
import hashlib
import json
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

from PIL import Image

from compile_map_scenes import make_glb
from map_scene_common import read_json, sha256_file, write_json_if_changed


def slug(value):
    result = re.sub(r"[^a-z0-9]+", "_", value.lower()).strip("_")
    return result or "tileset"


def display_folder_name(value):
    return value.replace("_", " ")


def write_top_origin_tga(source, destination):
    image = Image.open(source).convert("RGBA")
    width, height = image.size
    header = bytearray(18)
    header[2] = 2
    header[12:14] = width.to_bytes(2, "little")
    header[14:16] = height.to_bytes(2, "little")
    header[16] = 32
    header[17] = 0x28
    rgba = image.tobytes()
    pixels = bytearray(len(rgba))
    for index in range(0, len(rgba), 4):
        pixels[index:index + 4] = (rgba[index + 2], rgba[index + 1], rgba[index], rgba[index + 3])
    destination.write_bytes(bytes(header) + bytes(pixels))


def read_mtl(path):
    materials = {}
    current = None
    for raw in path.read_text(encoding="utf-8").splitlines():
        parts = raw.strip().split(maxsplit=1)
        if not parts:
            continue
        if parts[0] == "newmtl":
            current = parts[1]
            materials[current] = None
        elif parts[0] == "map_Kd" and current:
            materials[current] = path.parent / parts[1]
    return materials


def obj_chunks(path):
    positions = []
    uvs = []
    material = None
    groups = {}
    mtl_path = None
    for raw in path.read_text(encoding="utf-8").splitlines():
        parts = raw.strip().split()
        if not parts:
            continue
        if parts[0] == "mtllib":
            mtl_path = path.parent / " ".join(parts[1:])
        elif parts[0] == "v":
            positions.append(tuple(float(value) for value in parts[1:4]))
        elif parts[0] == "vt":
            uvs.append(tuple(float(value) for value in parts[1:3]))
        elif parts[0] == "usemtl":
            material = parts[1]
        elif parts[0] == "f":
            if material is None:
                raise ValueError(f"face without material: {path}")
            group = groups.setdefault(material, {"positions": [], "uvs": [], "indices": []})
            corners = []
            for token in parts[1:]:
                indices = token.split("/")
                corners.append((int(indices[0]) - 1, int(indices[1]) - 1))
            for triangle in ((0, 1, 2),) if len(corners) == 3 else ((0, 1, 2), (0, 2, 3)):
                for corner in triangle:
                    vertex_index, uv_index = corners[corner]
                    group["indices"].append(len(group["positions"]))
                    group["positions"].append(positions[vertex_index])
                    group["uvs"].append(uvs[uv_index])
    materials = read_mtl(mtl_path)
    chunks = []
    for name, group in groups.items():
        texture = materials.get(name)
        if texture is None or not texture.is_file():
            continue
        descriptor = {
            "base_color_factor": [1.0, 1.0, 1.0, 1.0],
            "alpha_mode": "MASK",
            "alpha_cutoff": 0.5,
            "double_sided": True,
            "texture": sha256_file(texture),
        }
        chunks.append({**group,
                       "material_key": json.dumps(descriptor, sort_keys=True, separators=(",", ":")),
                       "material": descriptor, "texture_path": texture})
    if not chunks:
        raise ValueError(f"tile has no textured geometry: {path}")
    return chunks


def import_tiles(project_root, jar_path, java_home):
    catalog_path = project_root / "resources" / "map_models" / "model_catalog.json"
    catalog = read_json(catalog_path)
    existing = {model["id"]: model for model in catalog.get("models", [])}
    output_root = project_root / "resources" / "map_models" / "tiles"
    staging_root = output_root.with_name(output_root.name + ".importing")
    previous_root = output_root.with_name(output_root.name + ".previous")
    shutil.rmtree(staging_root, ignore_errors=True)
    shutil.rmtree(previous_root, ignore_errors=True)
    java = java_home / "bin" / "java.exe"
    javac = java_home / "bin" / "javac.exe"
    helper = project_root / "tools" / "pdsms" / "ExportTileset.java"
    models = []
    try:
        with tempfile.TemporaryDirectory(prefix="pdsms_tiles_") as temporary:
            temporary = Path(temporary)
            classes = temporary / "classes"
            classes.mkdir()
            subprocess.run([str(javac), "-cp", str(jar_path), "-d", str(classes), str(helper)], check=True)
            with zipfile.ZipFile(jar_path) as archive:
                tilesets = sorted(name for name in archive.namelist()
                                  if name.startswith("tilesets/") and name.endswith(".pdsts"))
                for tileset_index, resource in enumerate(tilesets):
                    folder = Path(resource).parent
                    folder_slug = slug(folder.as_posix())
                    for entry in archive.namelist():
                        if entry.startswith(folder.as_posix() + "/") and not entry.endswith("/"):
                            destination = temporary / "source" / entry
                            destination.parent.mkdir(parents=True, exist_ok=True)
                            destination.write_bytes(archive.read(entry))
                    exported = temporary / "export" / folder_slug
                    exported.mkdir(parents=True, exist_ok=True)
                    subprocess.run([str(java), "-cp", f"{classes};{jar_path}", "pdsms.ExportTileset",
                                    str(temporary / "source" / resource), str(exported), folder_slug], check=True)
                    thumbnail_source = temporary / "source" / folder / "TilesetThumbnail.png"
                    if not thumbnail_source.is_file():
                        raise ValueError(f"tileset thumbnail is missing: {folder}")
                    sheet_destination = staging_root / folder_slug / "tileset_sheet.png"
                    sheet_destination.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copyfile(thumbnail_source, sheet_destination)
                    final_sheet_path = output_root / folder_slug / "tileset_sheet.png"
                    index_lines = (exported / "index.tsv").read_text(encoding="utf-8").splitlines()
                    for tile_index, line in enumerate(index_lines):
                        model_id, width, height, source_name = line.split("\t")
                        destination = staging_root / folder_slug / model_id
                        destination.mkdir(parents=True, exist_ok=True)
                        glb, textures, _ = make_glb(obj_chunks(exported / f"{model_id}.obj"))
                        staging_glb_path = destination / "tile.glb"
                        staging_glb_path.write_bytes(glb)
                        for digest, source in textures.items():
                            write_top_origin_tga(source, destination / f"{digest}.tga")
                        final_glb_path = output_root / folder_slug / model_id / "tile.glb"
                        old = existing.get(model_id, {})
                        model = {
                            "id": model_id,
                            "path": final_glb_path.relative_to(project_root).as_posix(),
                            "category": "tile",
                            "tileset_folder": display_folder_name(
                                folder.parts[1] if len(folder.parts) > 1 else folder.as_posix()),
                            "tileset_name": folder.name,
                            "tileset_sheet": final_sheet_path.relative_to(project_root).as_posix(),
                            "tile_index": tile_index,
                            "tile_size": [int(width), int(height)],
                            "source_name": source_name,
                            "pivot": "source_origin",
                            "source_scale": 1.0,
                            "visual_offset_px": [-int(width) * 8, 0, int(height) * 8],
                            "render_mode": "auto",
                            "placement": {"snap": 1.0, "rotation_step": 90.0},
                            "sha256": hashlib.sha256(glb).hexdigest(),
                        }
                        for key in ("collision", "visual_offset_px"):
                            if key in old:
                                model[key] = old[key]
                        models.append(model)
                    print(f"[{tileset_index + 1}/{len(tilesets)}] {folder}: {len(index_lines)} tiles")

        if output_root.exists():
            output_root.rename(previous_root)
        try:
            staging_root.rename(output_root)
        except Exception:
            if previous_root.exists() and not output_root.exists():
                previous_root.rename(output_root)
            raise
        shutil.rmtree(previous_root, ignore_errors=True)
    except Exception:
        shutil.rmtree(staging_root, ignore_errors=True)
        raise
    building_models = [model for model in catalog.get("models", [])
                       if model.get("category") == "building"]
    catalog["models"] = sorted(building_models + models, key=lambda model: model["id"])
    write_json_if_changed(catalog_path, catalog)
    return {"tilesets": len(tilesets),
            "tile_models": len(models), "building_models": len(building_models)}


def main():
    parser = argparse.ArgumentParser(description="Import Pokemon DS Map Studio Tile List models.")
    parser.add_argument("--project-root", type=Path, required=True)
    parser.add_argument("--jar", type=Path, required=True)
    parser.add_argument("--java-home", type=Path, default=Path(r"C:\Program Files\Java\jdk-26.0.1"))
    args = parser.parse_args()
    print(json.dumps(import_tiles(args.project_root.resolve(), args.jar.resolve(), args.java_home.resolve()),
                     separators=(",", ":")))


if __name__ == "__main__":
    main()
