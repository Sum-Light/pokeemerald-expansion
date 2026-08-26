# Build and Run

## Windows 推荐入口

在 `D:\pokeemerald-expansion` 中运行：

```powershell
.\tools\build_wsl_fast.ps1
```

常用变体：

```powershell
.\tools\build_wsl_fast.ps1 -Jobs 8
.\tools\build_wsl_fast.ps1 -Clean -Jobs 8
.\tools\build_wsl_fast.ps1 -Distro Ubuntu -WslRepo /home/summer/pokeemerald-expansion-port
```

成功后运行：

```powershell
.\build\windows\pokeemerald.exe
```

`SDL2.dll` 必须留在 EXE 同目录。完整包装器行为见
[Windows WSL Build](Windows-WSL-Build.md)。

## Linux/WSL 宿主构建

准备好 32 位 libc、C/C++ 工具链和 32 位 SDL2 开发包后：

```sh
make -j4 -f Makefile_pc check
make -j4 -f Makefile_pc host-executable
```

宿主 ELF 位于：

```text
build/native/pokeemerald-host
```

无图形环境启动检查：

```sh
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
  timeout 5s build/native/pokeemerald-host
```

进程进入长驻游戏循环后被 `timeout` 结束，退出码 `124` 是预期结果。

## 宿主专用原则

日常任务不调用 ROM 构建，也不检查 `.gba` 文件。PowerShell 包装器目前可能通过
根 Makefile 刷新宿主对象所引用的生成资源；这只是依赖准备，产生的 ROM 不参与
验证或发布。

## 输入

| GBA 按键/功能 | 键盘 |
| --- | --- |
| A | `Z` |
| B | `X` |
| Start | `Enter` 或小键盘 Enter |
| Select | `\` |
| L / R | `A` / `S` |
| 方向键 | Arrow keys |
| 速度 1x 到 9x 循环 | 主键盘 `=` / `+` 实体键，或小键盘 `+` |
| 速度降低一级（最低 1x） | 主键盘 `-`，或小键盘 `-` |
| 按住无限加速 | `Space` |
| 3D 地图俯仰角 | 鼠标滚轮（25-85 度） |

SDL game controller 支持 A/B、Start/Back、肩键、方向键和左摇杆。窗口失去焦点时
会清理按住状态，避免按键粘连。

F1 无碰撞和 F2 地图跳转见 [Host Debug Controls](Host-Debug-Controls.md)。

倍率提示由 SDL 直接加载 `resources/ui/speed_indicator.bmp`，不读取或解析 GBA
字体资源。Windows 构建会将该图片复制到 `build/windows/resources/ui/`。

## 3D 地图数据

源模型生成、可选地图导出、场景编译和数据边界见
[3D Map Pipeline](Map-3D-Pipeline.md)。Windows 构建前应确保
`validate_map_scenes.ps1` 与 `compile_map_scenes.ps1` 已成功；当前启用场景仅为
未白镇。
