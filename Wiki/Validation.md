# Validation

验证按改动风险选择，不把 GBA 构建加入宿主任务的默认检查。

## 选择矩阵

| 改动 | 最低验证 |
| --- | --- |
| Wiki / Skill | Markdown 链接检查、Skill validator、PowerShell setup 解析 |
| 单个硬件或算法模块 | 对应 `test/native/*_smoke.c` 目标 |
| renderer / SDL / audio / runtime 共享逻辑 | `make -j4 -f Makefile_pc check` |
| 模型目录或 `scene.json` | 场景 validate、compile、再次 validate |
| C、脚本、data 或 song 对象图 | `host-link-audit`，游戏未解析文件必须为空 |
| Windows ABI、链接或包装器 | PowerShell WSL 构建、PE32 检查、dummy SDL 启动 |
| sanitizer 修复 | 隔离的 `build/native-san` 构建和启动 |

## Focused smoke suite

```sh
make -j4 -f Makefile_pc check
```

默认 suite 覆盖：hardware、renderer、SDL、flash、random、decompress、RTC、
M4A、CGB audio、malloc、runtime boundary 和 text mask。

3D 场景数据验证：

```powershell
.\tools\validate_map_scenes.ps1
.\tools\compile_map_scenes.ps1
.\tools\validate_map_scenes.ps1
```

默认 generate 还应确认 `data/maps/` 下没有新增 `Platinum*` 目录、主模型目录只含
`building` 与 `tile`、terrain 仅存在于独立归档目录，且 runtime manifest 的 source scene
数与实际启用的 `scene.json` 数一致。

## 完整对象与链接审计

```sh
make -f Makefile_pc host-audit
make -f Makefile_pc host-objects
make -f Makefile_pc host-data
make -f Makefile_pc host-songs
make -f Makefile_pc host-link-audit
make -f Makefile_pc host-script-smoke
make -f Makefile_pc host-executable
```

链接审计写入：

```text
build/native/link/unresolved.txt
build/native/link/game-unresolved.txt
```

`unresolved.txt` 可以包含允许的 SDL/libc 导入；`game-unresolved.txt` 必须为空。

当前完整快照为 394 个 C translation units、14 个 data assembly units、530 个
MIDI sources，游戏侧未解析符号为 0。源文件数量变化时应更新这个快照，不能把它
硬编码成永久条件。

## 启动检查

```sh
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
  timeout 5s build/native/pokeemerald-host
```

长驻到 timeout 且无崩溃时通过。Windows 产物应在原生 Windows 进程中使用相同
dummy driver 环境保持运行数秒，再由测试脚本结束。

## Sanitizer

```sh
make -f Makefile_pc SANITIZE=1 HOST_SANITIZE=1 clean
make -j4 -f Makefile_pc SANITIZE=1 HOST_SANITIZE=1 check host-executable
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 \
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
  timeout 60s build/native-san/pokeemerald-host
```

sanitizer 对象必须留在 `build/native-san`，不能和普通宿主对象共用时间戳或链接输入。

## Windows 产物验收

- `build/windows/pokeemerald.exe` 非空且为 PE32 Intel 80386。
- `build/windows/SDL2.dll` 非空且位于 EXE 同目录。
- EXE 导入 SDL2 和常规 Windows runtime DLL。
- WSL staging 与 Windows 回传文件哈希一致。
- dummy SDL 启动保持运行且不输出崩溃或 sanitizer 报告。
