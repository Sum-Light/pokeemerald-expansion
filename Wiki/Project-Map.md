# Project Map

| 路径 | 所有权与用途 |
| --- | --- |
| `Makefile_pc` | Linux/Windows 宿主编译、测试、对象审计、最终链接和 DLL staging |
| `include/platform.h` | 通用宿主生命周期、输入、帧、存档、RTC、计时和音频 API |
| `include/platform/` | DMA、CGB 音频和帧绘制的内部接口 |
| `src/platform/` | SDL2 及所有宿主硬件替代实现 |
| `include/platform/map_3d_renderer.h`、`src/platform/map_3d_renderer.c` | 3D 地图场景宿主接口与软件 renderer |
| `resources/map_models/`、`data/maps/*/scene.json` | 模型目录与地图摆放编辑源 |
| `resources/maps/runtime/`、`src/data/map_scenes.inc.c` | 生成的运行时模型批次与查找表 |
| `tools/generate_platinum_data.ps1` | 默认安全的模型目录与当前场景 runtime 总入口 |
| `tools/generate_platinum_maps.ps1` | 仅由显式 `-ExportMaps` 调用的白金地图导出器 |
| `tools/*map_scenes*`、`tools/*platinum*` | 场景校验/编译与白金源模型同步管线 |
| `test/native/` | hardware、renderer、SDL、save、RTC、audio、runtime 等 focused smoke |
| `tools/build_wsl_fast.ps1` | Windows 到 WSL ext4 的增量镜像、MinGW 构建和产物回传 |
| `tools/setup_repository.ps1` | 安装或验证版本化 Codex Skill junction |
| `.codex/skills/pokeemerald-expansion-multiplatform/` | 项目专属 Codex 工作流 |
| `Wiki/` | 当前项目知识、命令、边界和决策 |
| `docs/multiplatform-porting.md` | 移植实现的详细历史记录和验证快照 |
| `build/native/` | 普通 Linux 32 位宿主对象与 ELF |
| `build/native-san/` | ASan/UBSan 隔离对象和 ELF |
| `build/windows/` | 回传 Windows EXE、SDL2.dll 和 Windows 宿主对象 |

## 修改归属

平台 API 新增应先落到 `include/platform.h` 或聚焦的 `include/platform/` 头文件，
再由 `src/platform/` 实现。只有游戏核心确实需要选择宿主行为时，才在现有
`src/*.c` 中增加窄的 `PORTABLE` 分支。

测试文件按行为归属：

| 行为 | 主要测试 |
| --- | --- |
| MMIO、DMA 和时钟 | `hardware_smoke.c` |
| BG/OBJ/窗口/扫描线 | `renderer_smoke.c` |
| GBA 基础层与 3D 覆盖层拆分 | `renderer_smoke.c` 的 layered frame 用例 |
| SDL 输入、帧、退出和加速 | `sdl_smoke.c` |
| flash 原子保存 | `flash_smoke.c` |
| RTC | `rtc_smoke.c` |
| M4A/DirectSound | `m4a_smoke.c` |
| CGB 四声道 | `cgb_audio_smoke.c` |
| 脚本指针标记 | `script_pointer_smoke.c` |
| malloc、random、decompress、text | 对应同名 smoke 文件 |
