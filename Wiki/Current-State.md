# Current State

## 已实现

| 领域 | 当前能力 |
| --- | --- |
| Host hardware | 进程内 registers、palette、VRAM、OAM、BIOS、DMA 和 cycle timing |
| Video | SDL2 window、240x160 integer scaling、forced blank、BG/OBJ/window/affine modes 0/1/2 |
| 3D maps | GLB/TGA 软件渲染、深度缓冲、地图连接邻域缓存、BG0/OBJ 覆盖合成与滚轮俯仰 |
| 3D data | 398 项源模型（176 terrain、222 building）；当前只编译未白镇 3 个建筑实例，默认不导出白金地图 |
| Input | 键盘、热插拔 controller、focus 清理、Windows held-key polling |
| Pacing | 单一 59.7275 Hz frame clock、1x-9x 和按住无限加速 |
| Save | Expansion flash sector 映像与跨平台事务式替换 |
| RTC | reset/status/date/time 的 BCD 验证和宿主时钟操作 |
| Audio | M4A sequencing、DirectSound、DPCM、envelope、gain、reverb、CGB 四声道 |
| Script/data | effect-tagged command/special/native pointer 调用和完整宿主对象图 |
| Windows | 32 位 PE、SDL2.dll staging、原生 dummy-driver 启动 |
| Safety | battle transition、Pokedex、field effect 等高风险生命周期防护 |

## 明确限制

- Bitmap display modes 3、4、5 未实现。
- RFU/link transport 未实现；wireless 检测和回调在宿主端报告不可用。
- FIFO/timer/DMA-special 的硬件级音频消费仍未实现。
- generic multiboot、serial 和 GameCube multiboot 不执行真实传输。
- `SoftReset` 只做有序线程退出，不执行完整进程内内存重置和重启。
- `RegisterRamReset` 不清理作为独立宿主全局区存在的 EWRAM/IWRAM。
- Android 和可选显示设置仍未纳入当前启动路径。
- 3D 场景不产生碰撞、事件或可行走地图；这些仍必须由原有地图数据定义。

## 当前验证快照

| 指标 | 值 |
| --- | --- |
| C translation units | 394 |
| Data assembly units | 14 |
| MIDI sources | 530 |
| Game-only unresolved symbols | 0 |
| Windows architecture | PE32 Intel 80386 |

这些数值是当前源树快照。新增或删除合法源码后应更新 Wiki，而不是让构建因旧计数失败。

## 下一阶段候选

优先级由后续用户任务决定：

- 继续验证实际游戏流程中的 renderer/audio 边界
- 完善桌面显示选项
- 评估 link transport 的宿主协议实现
- 在 Windows 上扩大长时间运行和存档恢复测试

默认不安排 GBA 构建维护工作。

## Project-DP-1.2 Map Import

- Desktop `scene.json` files are host supplementary data and survive Project-DP
  map-directory synchronization. Map `0.2` (`MauvilleCity`) currently contains
  one `building_0212_tex_0007` instance at `[48, 0, 12]`.
- Imported 536 source maps, layouts, map groups, map events, block data, borders, and primary/secondary tilesets from `D:\DownLoad\Project-DP-1.2\Project-DP-1.2`.
- Source map JSON keeps its map names and configuration. Source `scripts.inc` files are present as label-preserving stubs containing only `.byte 0`.
- Existing Expansion-only maps and layouts remain in the merged indexes; source definitions win when a map/layout ID is shared.
- The source tree does not contain a standalone wild-encounter table, so the current Expansion wild-encounter data remains authoritative.
- Map-generated `.inc` files must be refreshed through the WSL/Makefile generation path before a host or ROM link; the Windows `mapjson` binary is not a supported generator.
- Triple-layer metatiles are enabled in `porymap.project.cfg`; migrated Emerald tilesets use 12 tile entries per metatile where the source data supports the conversion.
- `data/tilesets/triple_layer_converter.py` is included for repeatable conversion of legacy 8-tile Emerald tilesets.
- Porymap's C tileset tables are synchronized in `src/data/tilesets/{headers,graphics,metatiles}.h`; `.4bpp.png` compatibility copies mirror source `.4bpp.lz` graphics paths because Porymap resolves graphics paths by replacing only the final extension.
- Source layout `map.bin`/`border.bin` files replace stale partial binaries; for example, `Route101` now contains all `60x26` block entries instead of the previous truncated 800-byte file.
- Same-name tileset graphics, palettes, metatiles, attributes, and animation frames are source-authoritative; Porymap compatibility aliases are regenerated after the copy.
- Runtime third-layer drawing is enabled in `include/fieldmap.h` and `src/field_camera.c`: normal Emerald metatiles now consume all 12 tile entries across BG3/BG2/BG1, while FRLG layouts retain their 8-tile path and door graphics retain their dedicated two-layer path.
- Project-DP object-event IDs `0..469`, graphics, palettes, picture tables,
  graphics-info entries, and pointer entries remain first and source-authoritative.
  The 148 Expansion-only object IDs are appended from 470 onward. Expansion's
  current OAM, animation, movement, berry-tree, field-effect, and follower ABI
  tables remain in place; only missing image and palette definitions are appended.
- Project-DP's complete `spritesheet_rules.mk` is source-authoritative. Its
  per-frame `-mwidth`/`-mheight` geometry is required when generating horizontal
  32x32 object sheets such as Lucas, Dawn, and `people_new`; the generic PNG rule
  does not preserve the frame-contiguous tile layout expected by object events.
  The WSL build wrapper invalidates cached object `.4bpp` files whenever this
  rule file changes so stale generic conversions cannot enter the host EXE.
- Project-DP flag and variable values remain source-authoritative. Expansion-only
  names needed by retained C modules are appended as compatibility aliases without
  renumbering Project-DP definitions. Project-DP item flags use the source values
  (`0x40F`, `0x410`, and `0x41F`).
- Migrated map script labels remain empty stubs and missing DP music references are
  normalized to `0`.
- Project-DP owns `src/tileset_anims.c` and all tileset frame animation data. The
  six retained FRLG tileset callbacks that Project-DP does not implement remain
  static through external compatibility stubs.
- The desktop player avatar uses the Project-DP Lucas/Dawn object graphics for
  every available movement state.
