# 3D Map Pipeline

## Project-DP desktop integration

Project-DP owns the migrated desktop 3D pipeline. Its model catalog is
`resources/map_models/model_catalog.json`, with building assets under
`resources/map_models/buildings/` and imported tile assets under
`resources/map_models/tiles/`. Porymap scene edits remain source data in
`data/maps/*/scene.json`.

Every `Makefile_pc` host build runs the `map-scenes` target before compiling
the renderer. That target regenerates `resources/maps/runtime/`,
`src/data/map_scenes.inc.c`, and `src/data/map_3d_collision.inc.c`, so saved
3D placement, layer, collision, behavior, elevation, and occlusion changes are
included in the next Windows executable build.

桌面宿主支持把普通 Emerald 地图与仓库内的 GLB 建筑模型组合显示。地图碰撞、事件和
连接仍由原有 `map.bin` 与 `map.json` 控制；3D 场景只负责视觉表现。

## 数据所有权

| 路径 | 用途 |
| --- | --- |
| `resources/maps/platinum/matrix_0000/` | 仓库内白金 terrain/building 源模型 |
| `resources/map_models/model_catalog.json` | 源模型目录与文件指纹 |
| `data/maps/<MapName>/scene.json` | 地图局部坐标中的模型摆放配置 |
| `resources/maps/runtime/` | 编译后的 GLB 批次和 TGA 纹理 |
| `src/data/map_scenes.inc.c` | 运行时地图、批次和资源路径查找表 |

`scene.json` 是摆放配置的编辑源，runtime 目录和 C 查找表都是生成物。模型 category
不改变碰撞或事件语义。

当前只启用 `LittlerootTown/scene.json`，包含 3 个建筑实例。白金 468 张地图的
`scene.json`、layout 和普通地图数据没有生成。

## 默认生成

仓库内的统一入口是：

```powershell
.\tools\generate_platinum_data.ps1
```

默认流程：

1. 读取 `matrix_0000/manifest.json` 已列出的源模型。
2. 直接登记 176 个 terrain GLB 和 222 个 building GLB。
3. 生成 `resources/map_models/model_catalog.json`。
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
.\tools\compile_map_scenes.ps1
.\tools\validate_map_scenes.ps1
```

编译器只处理实际存在的 `data/maps/*/scene.json`。模型目录包含全部源 terrain 和
building 模型，而当前 runtime 仍只生成未白镇引用的模型批次。

## 坐标与显示

- 坐标为 `+x` 向右、`+y` 向上、`+z` 向下。
- 位置使用地图局部 world unit；一格 Emerald tile 对应一个 world unit。
- 白金源模型的 `source_scale` 为 `0.0625`。
- SDL 依次绘制 GBA 基础层、3D 场景、BG0/OBJ 覆盖层。
- 鼠标滚轮以 5 度步长调节 25 到 85 度的俯仰角。
- 地图相机每移动一格，2D 地图和 3D 模型都移动 16 个屏幕像素；俯仰角只改变模型高度表现和深度顺序，不压缩地表坐标或相机跟随速度。
- runtime 资源相对当前工作目录或可执行文件目录解析，因此可以从仓库根目录运行，也可以直接启动 `build/windows/pokeemerald.exe`；自定义部署可设置 `POKEEMERALD_MAP_ASSET_ROOT`。
- 3D renderer 只在 overworld callback 和存在当前地图场景时启用。
