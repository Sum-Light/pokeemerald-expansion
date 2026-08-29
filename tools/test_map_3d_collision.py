#!/usr/bin/env python3
import unittest
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from compile_map_scenes import compile_collision_rows, compile_player_occlusion_rows, scene_layer_orders


def grid(*entries, size=16):
    cells = [0] * (size * size)
    for x, y, value in entries:
        cells[y * size + x] = value
    return {"mode": "grid", "grid": {
        "width": size, "height": size, "order": "row_major", "origin": "center", "cells": cells,
    }}


def instance(model, rotation=0):
    return {
        "id": "building_0", "model": model, "enabled": True,
        "position": [10, 0, 20], "rotation": [0, rotation, 0], "scale": [1, 1, 1],
    }


class Map3DCollisionCompilerTest(unittest.TestCase):
    def test_scene_layers_are_top_to_bottom(self):
        scene = {"layers": [
            {"id": "tree", "name": "Trees"},
            {"id": "ground", "name": "Ground"},
        ]}
        self.assertEqual(scene_layer_orders(scene), {"tree": 2, "ground": 1})

    def test_fields_and_rotation_are_compiled(self):
        models = {"house": {"collision": grid(
            (8, 8, {"flags": 1, "collision": 3}),
            (9, 8, {"flags": 6, "behavior": 0x44, "elevation": 7}),
        )}}
        rows = compile_collision_rows({"map": "MAP_TEST", "instances": [instance("house", 90)]}, models)
        self.assertEqual(rows, [
            ("MAP_TEST", 10, 20, 1, 3, 0, 0),
            ("MAP_TEST", 10, 21, 6, 0, 0x44, 7),
        ])

    def test_matching_fields_merge_and_conflicts_fail(self):
        models = {
            "collision": {"collision": grid((8, 8, {"flags": 1, "collision": 1}))},
            "behavior": {"collision": grid((8, 8, {"flags": 2, "behavior": 5}))},
            "conflict": {"collision": grid((8, 8, {"flags": 1, "collision": 2}))},
        }
        scene = {"map": "MAP_TEST", "instances": [instance("collision"), instance("behavior")]}
        self.assertEqual(compile_collision_rows(scene, models), [("MAP_TEST", 10, 20, 3, 1, 5, 0)])
        scene["instances"].append(instance("conflict"))
        with self.assertRaisesRegex(ValueError, "conflicting model collision field"):
            compile_collision_rows(scene, models)

    def test_32_by_32_terrain_grid_uses_center_origin(self):
        models = {"terrain": {"category": "terrain", "collision": grid(
            (0, 0, {"flags": 3, "collision": 1, "behavior": 2}),
            (31, 31, {"flags": 2, "behavior": 0x15}),
            size=32,
        )}}
        rows = compile_collision_rows(
            {"map": "MAP_TEST", "instances": [instance("terrain")]}, models)
        self.assertEqual(rows, [])

    def test_occlusion_is_rotated_and_bound_to_instance(self):
        models = {"house": {"collision": grid(
            (8, 8, {"flags": 0, "occlusion": 0}),
            (9, 8, {"flags": 0, "occlusion": 2}),
        )}}
        obj = instance("house", 90)
        rows = compile_player_occlusion_rows(
            {"map": "MAP_TEST", "instances": [obj]}, models, [(obj, 7)])
        self.assertEqual(rows, [("MAP_TEST", 10, 21, 7, 2)])

    def test_invalid_occlusion_fails(self):
        models = {"house": {"collision": grid(
            (8, 8, {"flags": 0, "occlusion": 3}),
        )}}
        obj = instance("house")
        with self.assertRaisesRegex(ValueError, "must be 0, 1, or 2"):
            compile_player_occlusion_rows(
                {"map": "MAP_TEST", "instances": [obj]}, models, [(obj, 0)])

    def test_overlapping_layers_keep_each_runtime_instance(self):
        models = {
            "grass": {"collision": grid((8, 8, {"flags": 0, "occlusion": 1}))},
            "tree": {"collision": grid((8, 8, {"flags": 0, "occlusion": 2}))},
        }
        grass = instance("grass")
        tree = instance("tree")
        rows = compile_player_occlusion_rows(
            {"map": "MAP_TEST", "instances": [grass, tree]}, models,
            [(grass, 4), (tree, 9)])
        self.assertEqual(rows, [
            ("MAP_TEST", 10, 20, 4, 1),
            ("MAP_TEST", 10, 20, 9, 2),
        ])

    def test_overlapping_packed_instances_keep_strongest_mode(self):
        models = {
            "grass": {"collision": grid((8, 8, {"flags": 0, "occlusion": 1}))},
            "tree": {"collision": grid((8, 8, {"flags": 0, "occlusion": 2}))},
        }
        grass = instance("grass")
        tree = instance("tree")
        rows = compile_player_occlusion_rows(
            {"map": "MAP_TEST", "instances": [grass, tree]}, models,
            [(grass, 4), (tree, 4)])
        self.assertEqual(rows, [("MAP_TEST", 10, 20, 4, 2)])


if __name__ == "__main__":
    unittest.main()
