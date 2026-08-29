#!/usr/bin/env python3
import argparse
import functools
import hashlib
import json
import math
import os
import shutil
import struct
from pathlib import Path

from map_scene_common import read_json, sha256_file, write_json_if_changed
from validate_map_scenes import validate as validate_sources


COMPONENT_FORMATS = {
    5123: ("H", 2),
    5125: ("I", 4),
    5126: ("f", 4),
}
MAX_VERTICES = 100000
MAX_INDICES = 150000
MAX_PRIMITIVES = 24
HARD_NEIGHBORHOOD_ASSETS = 64
HARD_NEIGHBORHOOD_INSTANCES = 256
SOFT_NEIGHBORHOOD_ASSETS = 48


def align4(data):
    data.extend(b"\x00" * ((-len(data)) & 3))


def read_glb(path):
    data = Path(path).read_bytes()
    if len(data) < 28 or data[:4] != b"glTF" or struct.unpack_from("<I", data, 4)[0] != 2:
        raise ValueError(f"invalid GLB 2.0 file: {path}")
    if struct.unpack_from("<I", data, 8)[0] != len(data):
        raise ValueError(f"invalid GLB length: {path}")
    offset = 12
    document = None
    binary = None
    while offset + 8 <= len(data):
        length, kind = struct.unpack_from("<II", data, offset)
        payload = data[offset + 8:offset + 8 + length]
        if len(payload) != length:
            raise ValueError(f"truncated GLB chunk: {path}")
        if kind == 0x4E4F534A:
            document = json.loads(payload.rstrip(b" \x00").decode("utf-8"))
        elif kind == 0x004E4942:
            binary = payload
        offset += 8 + length
    if document is None or binary is None:
        raise ValueError(f"GLB has no JSON or BIN chunk: {path}")
    return document, binary


def accessor_values(document, binary, index, components):
    accessor = document["accessors"][index]
    view = document["bufferViews"][accessor["bufferView"]]
    component_type = accessor["componentType"]
    if component_type not in COMPONENT_FORMATS:
        raise ValueError(f"unsupported GLB component type: {component_type}")
    code, size = COMPONENT_FORMATS[component_type]
    stride = view.get("byteStride", size * components)
    start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
    unpack = struct.Struct("<" + code * components).unpack_from
    return [unpack(binary, start + item * stride) for item in range(accessor["count"])]


def find_texture_path(glb_path, uri):
    candidate = (glb_path.parent / uri).resolve()
    if candidate.is_file():
        return candidate
    tga = candidate.with_suffix(".tga")
    if tga.is_file():
        return tga
    raise ValueError(f"model texture is missing: {glb_path}: {uri}")


def material_descriptor(document, primitive, glb_path):
    materials = document.get("materials", [])
    material_index = primitive.get("material", -1)
    material = materials[material_index] if 0 <= material_index < len(materials) else {}
    pbr = material.get("pbrMetallicRoughness", {})
    texture_hash = None
    texture_path = None
    base_texture = pbr.get("baseColorTexture")
    if base_texture is not None:
        texture = document.get("textures", [])[base_texture["index"]]
        image = document.get("images", [])[texture["source"]]
        if "uri" not in image:
            raise ValueError(f"embedded GLB images are not supported: {glb_path}")
        texture_path = find_texture_path(glb_path, image["uri"])
        texture_hash = sha256_file(texture_path)
    descriptor = {
        "base_color_factor": [float(value) for value in pbr.get("baseColorFactor", [1, 1, 1, 1])],
        "alpha_mode": material.get("alphaMode", "OPAQUE"),
        "alpha_cutoff": float(material.get("alphaCutoff", 0.5)),
        "double_sided": bool(material.get("doubleSided", False)),
        "texture": texture_hash,
    }
    return json.dumps(descriptor, sort_keys=True, separators=(",", ":")), descriptor, texture_path


@functools.lru_cache(maxsize=256)
def load_model(glb_path_text):
    glb_path = Path(glb_path_text)
    document, binary = read_glb(glb_path)
    meshes = document.get("meshes", [])
    if len(meshes) != 1:
        raise ValueError(f"map models must contain exactly one mesh: {glb_path}")
    primitives = []
    for primitive in meshes[0].get("primitives", []):
        if primitive.get("mode", 4) != 4 or "POSITION" not in primitive.get("attributes", {}) or "indices" not in primitive:
            raise ValueError(f"map models support indexed triangles only: {glb_path}")
        positions = accessor_values(document, binary, primitive["attributes"]["POSITION"], 3)
        uv_accessor = primitive["attributes"].get("TEXCOORD_0")
        uvs = (accessor_values(document, binary, uv_accessor, 2)
               if uv_accessor is not None else [(0.0, 0.0)] * len(positions))
        indices = [value[0] for value in accessor_values(document, binary, primitive["indices"], 1)]
        if len(indices) % 3 or any(index >= len(positions) for index in indices):
            raise ValueError(f"map model contains invalid triangle indices: {glb_path}")
        key, descriptor, texture_path = material_descriptor(document, primitive, glb_path)
        primitives.append({
            "positions": positions,
            "uvs": uvs,
            "indices": indices,
            "material_key": key,
            "material": descriptor,
            "texture_path": texture_path,
        })
    if not primitives:
        raise ValueError(f"map model contains no renderable primitives: {glb_path}")
    return primitives


def transform_position(position, source_scale, transform, visual_offset_px=(0, 0, 0)):
    x = float(position[0]) * source_scale * float(transform["scale"][0])
    y = float(position[1]) * source_scale * float(transform["scale"][1])
    z = float(position[2]) * source_scale * float(transform["scale"][2])
    x += float(visual_offset_px[0]) / 16.0 * float(transform["scale"][0])
    y += float(visual_offset_px[1]) / 16.0 * float(transform["scale"][1])
    z += float(visual_offset_px[2]) / 16.0 * float(transform["scale"][2])
    rx, ry, rz = [math.radians(float(value)) for value in transform["rotation"]]
    sin_x, cos_x = math.sin(rx), math.cos(rx)
    sin_y, cos_y = math.sin(ry), math.cos(ry)
    sin_z, cos_z = math.sin(rz), math.cos(rz)
    a, b = y * cos_x - z * sin_x, y * sin_x + z * cos_x
    y, z = a, b
    a, b = x * cos_y + z * sin_y, -x * sin_y + z * cos_y
    x, z = a, b
    a, b = x * cos_z - y * sin_z, x * sin_z + y * cos_z
    x, y = a, b
    return (
        x + float(transform["position"][0]),
        y + float(transform["position"][1]),
        z + float(transform["position"][2]),
    )


def enabled_model_instances(scene, models):
    return [instance for instance in scene.get("instances", [])
            if instance.get("enabled", True)
            and models[instance["model"]].get("category", "building") in ("building", "tile")]


def scene_layer_orders(scene):
    layers = scene.get("layers", [])
    if layers:
        count = len(layers)
        return {layer["id"]: count - index for index, layer in enumerate(layers)}
    legacy = ["environment", "surface", "dynamic"]
    names = legacy + [instance.get("layer", "environment")
                      for instance in scene.get("instances", [])
                      if instance.get("layer", "environment") not in legacy]
    return {name: index for index, name in enumerate(dict.fromkeys(names))}


def transformed_chunks(project_root, model, instance):
    chunks = []
    glb_path = (project_root / model["path"]).resolve()
    for primitive in load_model(str(glb_path)):
        chunks.append({
            "positions": [transform_position(value, float(model["source_scale"]), instance,
                                               model.get("visual_offset_px", [0, 0, 0]))
                          for value in primitive["positions"]],
            "uvs": primitive["uvs"],
            "indices": primitive["indices"],
            "material_key": primitive["material_key"],
            "material": primitive["material"],
            "texture_path": primitive["texture_path"],
        })
    return chunks


def partition_chunks(chunks):
    batches = []
    current = []
    vertices = 0
    indices = 0
    materials = set()
    for chunk in chunks:
        next_materials = materials | {chunk["material_key"]}
        exceeds = (current and
                   (vertices + len(chunk["positions"]) > MAX_VERTICES
                    or indices + len(chunk["indices"]) > MAX_INDICES
                    or len(next_materials) > MAX_PRIMITIVES))
        if exceeds:
            batches.append(current)
            current = []
            vertices = 0
            indices = 0
            materials = set()
        if len(chunk["positions"]) > MAX_VERTICES or len(chunk["indices"]) > MAX_INDICES:
            raise ValueError("one source primitive exceeds the runtime batch limits")
        current.append(chunk)
        vertices += len(chunk["positions"])
        indices += len(chunk["indices"])
        materials.add(chunk["material_key"])
    if current:
        batches.append(current)
    return batches


def append_buffer(binary, payload):
    align4(binary)
    offset = len(binary)
    binary.extend(payload)
    return offset, len(payload)


def make_glb(chunks):
    grouped = {}
    order = []
    for chunk in chunks:
        key = chunk["material_key"]
        if key not in grouped:
            grouped[key] = {
                "positions": [], "uvs": [], "indices": [],
                "material": chunk["material"], "texture_path": chunk["texture_path"],
            }
            order.append(key)
        group = grouped[key]
        base = len(group["positions"])
        group["positions"].extend(chunk["positions"])
        group["uvs"].extend(chunk["uvs"])
        group["indices"].extend(base + int(index) for index in chunk["indices"])

    binary = bytearray()
    buffer_views = []
    accessors = []
    output_primitives = []
    materials = []
    textures = []
    images = []
    copied_textures = {}
    for key in order:
        group = grouped[key]
        positions = group["positions"]
        uvs = group["uvs"]
        indices = group["indices"]
        position_payload = b"".join(struct.pack("<fff", *value) for value in positions)
        offset, length = append_buffer(binary, position_payload)
        position_view = len(buffer_views)
        buffer_views.append({"buffer": 0, "byteOffset": offset, "byteLength": length, "target": 34962})
        position_accessor = len(accessors)
        accessors.append({
            "bufferView": position_view, "componentType": 5126,
            "count": len(positions), "type": "VEC3",
            "min": [min(value[axis] for value in positions) for axis in range(3)],
            "max": [max(value[axis] for value in positions) for axis in range(3)],
        })
        uv_payload = b"".join(struct.pack("<ff", *value) for value in uvs)
        offset, length = append_buffer(binary, uv_payload)
        uv_view = len(buffer_views)
        buffer_views.append({"buffer": 0, "byteOffset": offset, "byteLength": length, "target": 34962})
        uv_accessor = len(accessors)
        accessors.append({"bufferView": uv_view, "componentType": 5126, "count": len(uvs), "type": "VEC2"})
        component_type = 5123 if len(positions) <= 65535 else 5125
        code = "H" if component_type == 5123 else "I"
        index_payload = b"".join(struct.pack("<" + code, value) for value in indices)
        offset, length = append_buffer(binary, index_payload)
        index_view = len(buffer_views)
        buffer_views.append({"buffer": 0, "byteOffset": offset, "byteLength": length, "target": 34963})
        index_accessor = len(accessors)
        accessors.append({"bufferView": index_view, "componentType": component_type,
                          "count": len(indices), "type": "SCALAR"})

        descriptor = group["material"]
        pbr = {"baseColorFactor": descriptor["base_color_factor"], "metallicFactor": 0.0, "roughnessFactor": 1.0}
        texture_hash = descriptor["texture"]
        if texture_hash:
            image_index = len(images)
            images.append({"uri": texture_hash + ".png"})
            texture_index = len(textures)
            textures.append({"source": image_index})
            pbr["baseColorTexture"] = {"index": texture_index}
            copied_textures[texture_hash] = group["texture_path"]
        material = {"pbrMetallicRoughness": pbr}
        if descriptor["alpha_mode"] != "OPAQUE":
            material["alphaMode"] = descriptor["alpha_mode"]
        if descriptor["alpha_mode"] == "MASK":
            material["alphaCutoff"] = descriptor["alpha_cutoff"]
        if descriptor["double_sided"]:
            material["doubleSided"] = True
        material_index = len(materials)
        materials.append(material)
        output_primitives.append({
            "attributes": {"POSITION": position_accessor, "TEXCOORD_0": uv_accessor},
            "indices": index_accessor, "material": material_index, "mode": 4,
        })
    align4(binary)
    document = {
        "asset": {"version": "2.0", "generator": "pokeemerald-expansion compile_map_scenes"},
        "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0}],
        "meshes": [{"primitives": output_primitives}],
        "buffers": [{"byteLength": len(binary)}], "bufferViews": buffer_views,
        "accessors": accessors, "materials": materials,
    }
    if textures:
        document["textures"] = textures
        document["images"] = images
    json_bytes = json.dumps(document, separators=(",", ":"), ensure_ascii=True).encode("utf-8")
    json_bytes += b" " * ((-len(json_bytes)) & 3)
    total = 12 + 8 + len(json_bytes) + 8 + len(binary)
    glb = (struct.pack("<III", 0x46546C67, 2, total)
           + struct.pack("<II", len(json_bytes), 0x4E4F534A) + json_bytes
           + struct.pack("<II", len(binary), 0x004E4942) + binary)
    return glb, copied_textures, {
        "vertices": sum(len(grouped[key]["positions"]) for key in order),
        "indices": sum(len(grouped[key]["indices"]) for key in order),
        "primitives": len(order),
    }


def depth_two_scene_keys(scene, map_json_by_constant):
    visited = {scene["map"]}
    frontier = {scene["map"]}
    for _ in range(2):
        following = set()
        for map_constant in frontier:
            connections = map_json_by_constant.get(map_constant, {}).get("connections") or []
            if isinstance(connections, dict):
                connections = [connections]
            for connection in connections:
                target = connection.get("map")
                if target and target not in visited:
                    visited.add(target)
                    following.add(target)
        frontier = following
    return visited


def c_float(value):
    text = format(float(value), ".9g")
    if "." not in text and "e" not in text.lower():
        text += ".0"
    return text + "f"


def compile_collision_rows(scene, models):
    rows = {}
    for instance in enabled_model_instances(scene, models):
        model = models[instance["model"]]
        collision = model.get("collision", instance.get("collision", {}))
        if collision.get("mode") not in ("grid", "local_grid"):
            continue
        grid = collision.get("grid", {})
        cells = grid.get("cells", [])
        width, height = grid.get("width"), grid.get("height")
        if width not in (16, 32) or height != width or len(cells) != width * height:
            raise ValueError(f"model collision grid must be 16x16 or 32x32: {instance['model']}")
        if any(abs(float(instance["rotation"][axis])) > 0.0001 for axis in (0, 2)):
            raise ValueError(f"model collision grid only supports Y rotation: {instance['id']}")
        quarter_turn = float(instance["rotation"][1]) / 90.0
        if not math.isclose(quarter_turn, round(quarter_turn), abs_tol=0.0001):
            raise ValueError(f"model collision grid rotation must be a multiple of 90: {instance['id']}")
        if any(not math.isclose(float(value), 1.0, abs_tol=0.0001) for value in instance["scale"]):
            raise ValueError(f"model collision grid requires unit scale: {instance['id']}")
        # Platinum model origins can sit on half or finer source coordinates. The
        # terrain attributes address the containing tile, matching the integer
        # component recorded by the source manifest.
        ox = math.floor(float(instance["position"][0]) + 0.0001)
        oy = math.floor(float(instance["position"][2]) + 0.0001)
        turns = round(quarter_turn) % 4
        for index, value in enumerate(cells):
            if isinstance(value, dict):
                flags = int(value.get("flags", 0))
                if flags & ~7:
                    raise ValueError(f"model collision cell has invalid flags: {instance['id']}")
                collision_value = int(value.get("collision", 0)) if flags & 1 else 0
                behavior = int(value.get("behavior", 0)) if flags & 2 else 0
                elevation = int(value.get("elevation", 0)) if flags & 4 else 0
            else:
                packed = int(value)
                flags = 0 if packed == 0 else 3
                collision_value, behavior, elevation = (1 if packed & 0x8000 else 0), packed & 0xFF, 0
            if flags == 0:
                continue
            if (not 0 <= collision_value <= 3 or not 0 <= behavior <= 255
                    or not 0 <= elevation <= 15):
                raise ValueError(f"model collision cell is out of range: {instance['id']}")
            x, y = index % width - width // 2, index // width - height // 2
            if turns == 1: x, y = -y, x
            elif turns == 2: x, y = -x, -y
            elif turns == 3: x, y = y, -x
            key = (scene["map"], ox + x, oy + y)
            values = (collision_value, behavior, elevation)
            previous = rows.get(key, (0, 0, 0, 0))
            merged = list(previous)
            for field, bit in enumerate((1, 2, 4), start=1):
                if flags & bit:
                    if previous[0] & bit and previous[field] != values[field - 1]:
                        raise ValueError(f"conflicting model collision field at {key}: {instance['id']}")
                    merged[0] |= bit
                    merged[field] = values[field - 1]
            rows[key] = tuple(merged)
    return [(map_id, x, y, *values) for (map_id, x, y), values in sorted(rows.items())]


def compile_player_occlusion_rows(scene, models, runtime_instances):
    rows = {}
    for instance, runtime_instance_id in runtime_instances:
        model = models[instance["model"]]
        collision = model.get("collision", instance.get("collision", {}))
        if collision.get("mode") not in ("grid", "local_grid"):
            continue
        grid = collision.get("grid", {})
        cells = grid.get("cells", [])
        width, height = grid.get("width"), grid.get("height")
        if width != 16 or height != 16 or len(cells) != 256:
            raise ValueError(f"building occlusion grid must be 16x16: {instance['model']}")
        if any(abs(float(instance["rotation"][axis])) > 0.0001 for axis in (0, 2)):
            raise ValueError(f"model occlusion grid only supports Y rotation: {instance['id']}")
        quarter_turn = float(instance["rotation"][1]) / 90.0
        if not math.isclose(quarter_turn, round(quarter_turn), abs_tol=0.0001):
            raise ValueError(f"model occlusion grid rotation must be a multiple of 90: {instance['id']}")
        if any(not math.isclose(float(value), 1.0, abs_tol=0.0001) for value in instance["scale"]):
            raise ValueError(f"model occlusion grid requires unit scale: {instance['id']}")
        ox = math.floor(float(instance["position"][0]) + 0.0001)
        oy = math.floor(float(instance["position"][2]) + 0.0001)
        turns = round(quarter_turn) % 4
        for index, value in enumerate(cells):
            occlusion = int(value.get("occlusion", 0)) if isinstance(value, dict) else 0
            if occlusion not in (0, 1, 2):
                raise ValueError(f"model occlusion cell must be 0, 1, or 2: {instance['id']}")
            if occlusion == 0:
                continue
            x, y = index % width - width // 2, index // width - height // 2
            if turns == 1: x, y = -y, x
            elif turns == 2: x, y = -x, -y
            elif turns == 3: x, y = y, -x
            key = (scene["map"], ox + x, oy + y, runtime_instance_id)
            previous = rows.get(key)
            if previous is None:
                rows[key] = occlusion
            elif previous != occlusion:
                # Tile instances with the same model/layer are intentionally
                # packed into one runtime batch. If their footprints overlap,
                # they share an owner ID in the rasterizer, so keep the
                # strongest explicit relation for that owner/cell. Records
                # belonging to different runtime IDs remain separate rows.
                rows[key] = max(previous, occlusion)
    return [(map_id, x, y, instance_id, mode)
            for (map_id, x, y, instance_id), mode in sorted(rows.items())]


def write_runtime_c(project_root, assets, runtime_scenes, collision_rows, occlusion_rows):
    sorted_assets = sorted(assets.values(), key=lambda value: value["key"])
    asset_indexes = {asset["key"]: index for index, asset in enumerate(sorted_assets)}
    batch_assets = []
    scene_rows = []
    for scene in sorted(runtime_scenes, key=lambda value: value["map"]):
        start = len(batch_assets)
        batch_assets.extend({**batch, "asset_index": asset_indexes[batch["asset"]]}
                            for batch in scene["batches"])
        scene_rows.append((scene, start, len(scene["batches"])))
    lines = [
        "// Generated by tools/compile_map_scenes.py. Do not edit by hand.",
        f"#define MAP_SCENE_COUNT {len(scene_rows)}",
        f"#define MAP_SCENE_ASSET_COUNT {len(sorted_assets)}",
        f"#define MAP_SCENE_BATCH_COUNT {len(batch_assets)}",
        "",
        "static const char *const sMapSceneAssetPaths[MAP_SCENE_ASSET_COUNT] =",
        "{",
    ]
    lines.extend(f'    "{asset["path"]}",' for asset in sorted_assets)
    lines.extend(["};", "", "static const struct MapSceneBatch sMapSceneBatches[MAP_SCENE_BATCH_COUNT] =", "{"])
    for batch in batch_assets:
        lines.append("    {%d, %d, %d}," % (
            batch["asset_index"], batch["runtime_instance_id"], batch["render_layer"]))
    lines.extend(["};", "", "static const struct MapScene sMapScenes[MAP_SCENE_COUNT] =", "{"])
    for scene, start, count in scene_rows:
        origin = scene["world_origin"]
        lines.append(
            "    {%s, %s, %s, %s, %s, %d, %d}," % (
                scene["map"], c_float(origin[0]), c_float(origin[1]), c_float(origin[2]),
                c_float(scene["ground_height"]), start, count,
            )
        )
    lines.extend(["};", ""])
    path = project_root / "src" / "data" / "map_scenes.inc.c"
    text = "\n".join(lines)
    if not path.is_file() or path.read_text(encoding="ascii") != text:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="ascii")
    collision_lines = [
        "// Generated by tools/compile_map_scenes.py. Do not edit by hand.",
        f"#define MAP_SCENE_COLLISION_COUNT {len(collision_rows)}",
        "",
        "static const struct Map3DCollisionCell sMapSceneCollision[MAP_SCENE_COLLISION_COUNT > 0 ? MAP_SCENE_COLLISION_COUNT : 1] =",
        "{",
    ]
    collision_lines.extend("    {%s, %d, %d, %d, %d, %d, %d}," % row for row in collision_rows)
    if not collision_rows:
        collision_lines.append("    {0},")
    collision_lines.extend([
        "};", "",
        f"#define MAP_SCENE_OCCLUSION_COUNT {len(occlusion_rows)}", "",
        "static const struct Map3DOcclusionCell sMapSceneOcclusion[MAP_SCENE_OCCLUSION_COUNT > 0 ? MAP_SCENE_OCCLUSION_COUNT : 1] =",
        "{",
    ])
    collision_lines.extend("    {%s, %d, %d, %d, %d}," % row for row in occlusion_rows)
    if not occlusion_rows:
        collision_lines.append("    {0},")
    collision_lines.extend(["};", ""])
    collision_path = project_root / "src" / "data" / "map_3d_collision.inc.c"
    collision_text = "\n".join(collision_lines)
    if not collision_path.is_file() or collision_path.read_text(encoding="ascii") != collision_text:
        collision_path.write_text(collision_text, encoding="ascii")


def compile_scenes(project_root):
    project_root = project_root.resolve()
    validate_sources(project_root, include_runtime=False)
    catalog = read_json(project_root / "resources" / "map_models" / "model_catalog.json")
    models = {model["id"]: model for model in catalog["models"]}
    scene_paths = sorted((project_root / "data" / "maps").glob("*/scene.json"))
    runtime_root = project_root / "resources" / "maps" / "runtime"
    asset_root = runtime_root / "assets"
    texture_root = runtime_root / "shared" / "textures"
    asset_root.mkdir(parents=True, exist_ok=True)
    texture_root.mkdir(parents=True, exist_ok=True)
    assets = {}
    runtime_scenes = []
    collision_rows = []
    occlusion_rows = []
    next_runtime_instance_id = 0
    expected_assets = set()
    expected_textures = set()
    max_stats = {"vertices": 0, "indices": 0, "primitives": 0, "batches_per_map": 0}
    for scene_path in scene_paths:
        scene = read_json(scene_path)
        layer_orders = scene_layer_orders(scene)
        collision_rows.extend(compile_collision_rows(scene, models))
        batches = []
        visual_groups = []
        tile_groups = {}
        for instance in enabled_model_instances(scene, models):
            model = models[instance["model"]]
            if model.get("category") == "tile":
                layer_id = instance.get("layer", "environment")
                tile_groups.setdefault((layer_id, instance["model"]), []).append(instance)
            else:
                layer_id = instance.get("layer", "environment")
                visual_groups.append((instance["id"], model, [instance], layer_orders[layer_id]))
        for (layer_id, model_id), instances in sorted(tile_groups.items()):
            visual_groups.append((f"tile_group_{layer_id}_{model_id}", models[model_id], instances,
                                  layer_orders[layer_id]))
        visual_groups.sort(key=lambda group: (-group[3], group[0]))
        for group_id, model, instances, render_layer in visual_groups:
            runtime_instance_id = next_runtime_instance_id
            next_runtime_instance_id += 1
            occlusion_rows.extend(compile_player_occlusion_rows(
                scene, models, [(instance, runtime_instance_id) for instance in instances]))
            group_chunks = []
            for instance in instances:
                group_chunks.extend(transformed_chunks(project_root, model, instance))
            for chunks in partition_chunks(group_chunks):
                glb, textures, stats = make_glb(chunks)
                digest = hashlib.sha256(glb).hexdigest()
                destination = asset_root / (digest + ".glb")
                if not destination.is_file() or destination.read_bytes() != glb:
                    destination.write_bytes(glb)
                expected_assets.add(destination.resolve())
                key = "map_scene_" + digest[:16]
                assets[key] = {
                    "key": key,
                    "path": destination.relative_to(runtime_root).as_posix(),
                    "sha256": digest,
                    **stats,
                }
                batches.append({"asset": key, "model": model["id"],
                                "instance": group_id,
                                "runtime_instance_id": runtime_instance_id,
                                "render_layer": render_layer})
                for texture_hash, source in textures.items():
                    texture_destination = texture_root / (texture_hash + ".tga")
                    if not texture_destination.is_file() or sha256_file(texture_destination) != texture_hash:
                        shutil.copyfile(str(source), str(texture_destination))
                    expected_textures.add(texture_destination.resolve())
                for name in ("vertices", "indices", "primitives"):
                    max_stats[name] = max(max_stats[name], stats[name])
        max_stats["batches_per_map"] = max(max_stats["batches_per_map"], len(batches))
        runtime_scenes.append({
            "map": scene["map"],
            "source": scene_path.relative_to(project_root).as_posix(),
            "world_origin": scene["world_origin"],
            "ground_height": scene["ground_height"],
            "batches": batches,
        })

    for path in asset_root.glob("*.glb"):
        if path.resolve() not in expected_assets:
            path.unlink()
    for path in texture_root.glob("*.tga"):
        if path.resolve() not in expected_textures:
            path.unlink()

    runtime_by_map = {scene["map"]: scene for scene in runtime_scenes}
    map_json_by_constant = {}
    for scene_path in scene_paths:
        map_json = read_json(scene_path.with_name("map.json"))
        map_json_by_constant[map_json["id"]] = map_json
    max_neighborhood_assets = 0
    max_neighborhood_instances = 0
    for scene in runtime_scenes:
        keys = set()
        instances = 0
        for map_constant in depth_two_scene_keys(scene, map_json_by_constant):
            runtime_scene = runtime_by_map.get(map_constant)
            if runtime_scene is None:
                continue
            keys.update(batch["asset"] for batch in runtime_scene["batches"])
            instances += len(runtime_scene["batches"])
        max_neighborhood_assets = max(max_neighborhood_assets, len(keys))
        max_neighborhood_instances = max(max_neighborhood_instances, instances)
    if max_neighborhood_assets > HARD_NEIGHBORHOOD_ASSETS or max_neighborhood_instances > HARD_NEIGHBORHOOD_INSTANCES:
        raise ValueError(f"runtime neighborhood exceeds hard limits: {max_neighborhood_assets} assets, {max_neighborhood_instances} instances")
    manifest = {
        "schema_version": 3,
        "asset_root": "resources/maps/runtime",
        "assets": sorted(assets.values(), key=lambda value: value["key"]),
        "scenes": sorted(runtime_scenes, key=lambda value: value["map"]),
        "limits": {
            "max_vertices_per_asset": MAX_VERTICES,
            "max_indices_per_asset": MAX_INDICES,
            "max_primitives_per_asset": MAX_PRIMITIVES,
            "soft_neighborhood_assets": SOFT_NEIGHBORHOOD_ASSETS,
            "hard_neighborhood_assets": HARD_NEIGHBORHOOD_ASSETS,
            "hard_neighborhood_instances": HARD_NEIGHBORHOOD_INSTANCES,
        },
        "summary": {
            "source_scenes": len(scene_paths),
            "assets": len(assets),
            "runtime_instances": sum(len(scene["batches"]) for scene in runtime_scenes),
            "model_grid_cells": len(collision_rows),
            "model_occlusion_cells": len(occlusion_rows),
            "textures": len(expected_textures),
            "max_neighborhood_assets": max_neighborhood_assets,
            "max_neighborhood_instances": max_neighborhood_instances,
            **max_stats,
        },
    }
    if max_neighborhood_assets > SOFT_NEIGHBORHOOD_ASSETS:
        manifest["summary"]["capacity_warning"] = "soft neighborhood asset limit exceeded"
    write_json_if_changed(runtime_root / "manifest.json", manifest)
    write_runtime_c(project_root, assets, runtime_scenes, collision_rows, occlusion_rows)
    return manifest["summary"]


def main():
    parser = argparse.ArgumentParser(description="Compile editable 3D map scenes into runtime GLBs.")
    parser.add_argument("--project-root", type=Path, required=True)
    args = parser.parse_args()
    print(json.dumps(compile_scenes(args.project_root), separators=(",", ":"), sort_keys=True))


if __name__ == "__main__":
    main()
