# 3D Map Pipeline

桌面宿主支持把普通 Emerald 地图与仓库内的 GLB 建筑模型组合显示。地图碰撞、事件和
连接仍由原有 `map.bin` 与 `map.json` 控制；3D 场景只负责视觉表现。

## 数据所有权

| 路径 | 用途 |
| --- | --- |
| `resources/maps/platinum/matrix_0000/` | 仓库内白金 terrain/building 源模型 |
| `resources/map_models/model_catalog.json` | porymap 可见的 222 个 building 与 5567 个 Tile List 模型目录 |
| `resources/map_models/tiles/` | 从 Pokemon DS Map Studio 内置 tileset 导入的单 Tile GLB/TGA 资源 |
| `resources/map_models/terrain/model_catalog.json` | 176 个 terrain 模型的独立归档目录，编辑器不读取 |
| `data/maps/<MapName>/scene.json` | 地图局部坐标中的模型摆放配置 |
| `resources/maps/runtime/` | 编译后的 GLB 批次和 TGA 纹理 |
| `src/data/map_scenes.inc.c` | 运行时地图、批次和资源路径查找表 |

`scene.json` 是摆放配置的编辑源，runtime 目录和 C 查找表都是生成物。模型 category
不改变碰撞或事件语义。

当前只启用 `LittlerootTown/scene.json`，包含 1 个建筑实例。白金 468 张地图的
`scene.json`、layout 和普通地图数据没有生成。

## 默认生成

仓库内的统一入口是：

```powershell
.\tools\generate_platinum_data.ps1
```

默认流程：

1. 读取 `matrix_0000/manifest.json` 已列出的源模型。
2. 将 222 个 building 登记到主模型目录。
3. 将 176 个 terrain 只登记到独立归档目录。
4. 编译当前实际存在的 `data/maps/*/scene.json`。
5. 校验 runtime GLB、TGA、manifest 和 C 查找表。

不会按材质拆分树木、植物、地表覆盖或其他可复用部件，也不会创建
`parts/`、`scene/` 或 `terrain_editable/`。默认也不会导出白金地图。

## 可选地图导出

只有显式指定 `-ExportMaps` 才会额外生成 468 张白金地图的 `scene.json`、
`map.json`、layout、`map.bin` 和碰撞数据：

```powershell
.\tools\generate_platinum_data.ps1 -ExportMaps
```

底层地图生成器 [generate_platinum_maps.ps1](../tools/generate_platinum_maps.ps1)
已经迁入本仓库，但不由默认流程调用。

## 更新外部导出

当外部模型导出发生变化时，先将完整导出放在
`imports/platinum/matrix_0000/`，再同步 GLB、纹理与元数据：

```powershell
.\tools\sync_platinum_map_assets.ps1
.\tools\generate_platinum_data.ps1
```

也可以由总入口完成两步：

```powershell
.\tools\generate_platinum_data.ps1 -SyncAssets
```

## 场景编译

编辑模型目录或任意 `scene.json` 后运行：

```powershell
.\tools\validate_map_scenes.ps1

Windows 主机编译会自动先执行一次 `map-scenes` 目标，再编译包含场景表的 3D
渲染器对象。因此通过 Porymap 保存或编译场景后，直接运行
`.\tools\build_wsl_fast.ps1` 即可识别新增、移动、删除的模型；脚本还会把新的
`map_scenes.inc.c`、`map_3d_collision.inc.c` 和 runtime 资源同步回 Windows 源码树。
.\tools\compile_map_scenes.ps1
.\tools\validate_map_scenes.ps1
```

编译器只处理实际存在的 `data/maps/*/scene.json`。主模型目录和 porymap 包含
building 与 Tile List；terrain 保留在独立资源/归档目录，当前不显示、不编辑，也不进入运行时
GLB。每个 building 实例独立生成批次，以便把 16x16 单格遮挡绑定到正确的模型实例。
同一地图中重复使用的同一种 Tile 会合并为一个 runtime model group，避免逐格消耗资源槽位。

## Pokemon DS Map Studio Tile List

`tools/import_pdsms_tiles.py` 通过 Pokemon DS Map Studio 自身的 tileset 读取类导入
JAR 内置的 30 个 `.pdsts` 文件。当前目录包含 5567 个独立 Tile 模型，按
Diamond/Pearl、Platinum、Heart Gold/Soul Silver、Black/White、Black/White 2 和
Various 文件夹分类。重新导入命令为：

```powershell
python tools/import_pdsms_tiles.py --project-root . `
  --jar "C:\Users\YbbNa\Downloads\Pokemon.DS.Map.Studio-2.2\Pokemon DS Map Studio-2.2\lib\Pokemon DS Map Studio-2.2.jar"
```

Porymap 的 **Tile List** 页直接显示 PDSMS 原始 `TilesetThumbnail.png`：按原顺序、
最多 8 格宽，并按每个 Tile 的原始宽高计算可点击区域。可先选择 Tileset Folder
和具体 Tileset，再在 sheet 上点击 Tile。
Tile 与 building 使用同一套 16x16 collision、behavior、elevation、occlusion 和
visual offset 数据。启用 Tile Brush 后可在地图上连续绘制；右键拖动会擦除所选
Tile。同一格可以叠加不同 Tile 模型，以支持地表和前景模型分层。

## 坐标与显示

- 坐标为 `+x` 向右、`+y` 向上、`+z` 向下。
- 位置使用地图局部 world unit；一格 Emerald tile 对应一个 world unit。
- 白金源模型的 `source_scale` 为 `0.0625`。
- SDL 依次绘制 GBA 基础层、3D 场景、BG0/OBJ 覆盖层；当高优先级 BG1-BG3 像素胜出时会清除对应 OBJ 覆盖像素，以保留原生 GBA 遮挡关系。
- 鼠标滚轮以 5 度步长调节 25 到 85 度的俯仰角。
- 地图相机每移动一格，2D 地图和 3D 模型都移动 16 个屏幕像素；俯仰角只改变模型高度表现和深度顺序，不压缩地表坐标或相机跟随速度。
- runtime 资源相对当前工作目录或可执行文件目录解析，因此可以从仓库根目录运行，也可以直接启动 `build/windows/pokeemerald.exe`；自定义部署可设置 `POKEEMERALD_MAP_ASSET_ROOT`。
- 3D renderer 只在 overworld callback 和存在当前地图场景时启用。

## Scene Layers

Each scene may define an ordered `layers` array. The array is stored from
top to bottom in porymap, has no editor-imposed count limit, and each model
instance refers to one layer by its stable `id`:

```json
"layers": [
  {"id": "foreground", "name": "Foreground", "visible": true},
  {"id": "ground", "name": "Ground", "visible": true}
]
```

Porymap's scene editor can add, remove, rename, reorder, and hide layers.
Visibility is an editor/display setting and is saved in the scene file; a
hidden layer is still compiled so changing visibility never changes gameplay
data. Layer order is a secondary render key: actual 3D depth still wins, and
the layer order only resolves pixels at the same depth. Opaque and masked
models render from the top layer down, while blended models are composited
from the bottom layer up.

Models in different layers can occupy the same map cell. Their collision and
behavior fields are merged independently of layer order, while their
occlusion fields remain attached to each runtime model instance. This allows
a ground Tile with player-in-front occlusion and a tree Tile with
model-in-front occlusion to coexist in one cell.

## Model Collision Grid

Building and Tile List models can own an optional shared `collision.grid` in
`resources/map_models/model_catalog.json`. Model grids are `16 x 16`,
row-major, center anchored, and use one world tile per cell. An instance supplies
only a tile-aligned position and a Y rotation of `0`, `90`, `180`, or `270`.
Its scale must remain `1` while it uses a collision grid.

Each non-empty grid cell uses independent field flags:

```json
{
  "flags": 15,
  "collision": 1,
  "behavior": 68,
  "elevation": 3,
  "occlusion": 2
}
```

- bit `1`: override the GBA `MapGridGetCollisionAt` value (`0..3`)
- bit `2`: override `MapGridGetMetatileBehaviorAt` (`0..255`)
- bit `4`: override `MapGridGetElevationAt` (`0..15`)
- `occlusion`: per-cell player/model order: `0` inherits the map tile, `1` puts
  the player in front, `2` puts the model in front.

Missing fields inherit the underlying `map.bin` tile. The model never creates a
synthetic metatile ID. The compiler rotates and translates the local grid into
`src/data/map_3d_collision.inc.c`; conflicting values written to the same map
tile fail compilation. The SDL2 host applies cells with the collision flag in
`MapGridGetCollisionAt`; behavior and elevation remain disabled at runtime while
their generated data is validated. Occlusion is emitted separately with the
runtime model instance ID. The SDL host only redraws model pixels for cells with
occlusion `2`; an empty cell falls through to the normal map-tile/player order.
GBA builds retain unchanged map-bin-only behavior.

Porymap exposes this through the **Model Library**'s **Model Grid** panel.
Select a building or Tile List model and open its **Edit Model Grid** action. The large
canvas supports continuous collision/elevation, behavior-byte, and occlusion brushes over
the model preview. The editor writes the shared model catalog entry, so all
instances of that model use the same grid.

The Platinum source manifest does not identify which blocked cells belong to a
particular building. Run the following after importing assets to reset every
building to an empty, inheriting grid:

```powershell
python tools/initialize_platinum_model_grids.py --project-root .
```

Existing grids are preserved by default. Use `--force` to deliberately clear
all 256 cells of every building back to `flags: 0`. Collision, behavior,
elevation and cell occlusion are then painted explicitly in porymap.

## Model Visual Offset

Each catalog model may define `visual_offset_px: [x, y, z]`. Values are signed
integer pixels in the model's local coordinate system and default to zero when
the field is omitted. The compiler applies this offset to rendered geometry
only; the model's 16x16 logical grid and the underlying map tile remain fixed.
In porymap, open **Edit Model Grid**, use the **Model Visual Offset (px)**
fields for exact values, or hold **Shift** while left-dragging the preview to
move it in one-pixel X/Z increments. Y is available through the numeric field.
This corrects source-model origin differences without changing collision,
behavior, elevation, or occlusion coordinates.

## Player Occlusion

The old model-level `mode`, `anchor`, `elevation`, and `bias` metadata is not
used. Occlusion belongs to each 16x16 model cell and has exactly three values:

- `0`: empty, inherit the map tile's normal player/model ordering;
- `1`: object in front, so the normal GBA sprite overlay remains visible;
- `2`: model in front, so the renderer redraws only that model instance's
  visible opaque or masked pixels over the player's pixel mask.

The renderer carries an object-event owner ID for each visible OBJ pixel. Main
player/NPC sprites and their linked overworld shadows share the same owner, so
each object uses its own current map cell. Porymap's **Occlusion** tab paints
these values with `-`, `P`, and `M`. The compiler stores non-empty cells as
`(map, x, y, runtime_instance_id, mode)`. Multiple rows at the same map cell
are valid when they belong to different runtime model instances. At render
time the owner of the visible model pixel is checked against all matching
rows, so each model's cell mode is evaluated independently.

## Transparency Depth

Opaque and `MASK` primitives write the 3D depth buffer. `BLEND` primitives are
composited afterward with depth testing but do not write depth. This prevents
transparent terrain textures from leaving broken bright strips over later map
geometry.
