# pokeemerald-expansion Desktop Host Wiki

本 Wiki 记录 `multiplatform` 分支的桌面宿主移植。当前交付目标是通过
SDL2 运行 Expansion 游戏核心，并从 Windows PowerShell 驱动 WSL/MinGW
生成可直接启动的 32 位 `pokeemerald.exe`。

## 项目策略

- 默认只维护桌面宿主和 Windows 可执行文件。
- 后续任务不构建、不测试，也不验收 `pokeemerald.gba`。
- 当前 Expansion 的 C、脚本、数据和资源结构仍是游戏逻辑来源；宿主层只在
  必要边界提供平台实现。
- Windows 发布物始终包含同目录的 `pokeemerald.exe` 与 `SDL2.dll`。

## 快速开始

在 Windows 仓库根目录执行：

```powershell
.\tools\build_wsl_fast.ps1
```

需要清理宿主缓存并提高并行度时：

```powershell
.\tools\build_wsl_fast.ps1 -Clean -Jobs 8
```

产物位于：

```text
build/windows/pokeemerald.exe
build/windows/SDL2.dll
```

## 当前里程碑

| 领域 | 状态 |
| --- | --- |
| 32 位 SDL2 宿主进程 | 可执行 |
| Windows i686 PE 构建 | 完成 |
| 输入、窗口、帧同步与加速 | 完成 |
| 存档与 RTC | 完成 |
| M4A、DirectSound 与 CGB 音频游戏路径 | 完成 |
| 2D 显示模式 0/1/2 | 完成 |
| 未白镇 3D 建筑与模型管线 | 完成 |
| RFU/link 传输 | 未实现 |
| 显示模式 3/4/5 | 未实现 |
| Android 与可选显示设置 | 待办 |

详细边界见 [Current State](Current-State.md)。

## 导航

- [Architecture](Architecture.md)：宿主边界、线程和模块职责
- [Project Map](Project-Map.md)：代码、测试与文档所有权
- [Build and Run](Build-and-Run.md)：构建、启动和操作方式
- [3D Map Pipeline](Map-3D-Pipeline.md)：模型导入、摆放、编译与运行时数据边界
- [Windows WSL Build](Windows-WSL-Build.md)：PowerShell 增量镜像与交叉编译
- [Validation](Validation.md)：测试矩阵和预期结果
- [Development Workflow](Development-Workflow.md)：日常修改协议
- [Current State](Current-State.md)：已实现能力与限制
- [Troubleshooting](Troubleshooting.md)：常见故障恢复
- [Change Log](Change-Log.md)：项目知识变更记录

## 事实来源

代码和测试优先于 Wiki。发生不一致时，按以下顺序确认并同步文档：

1. `Makefile_pc`、`include/platform.h`、`src/platform/`
2. `test/native/` 和实际宿主构建结果
3. `tools/build_wsl_fast.ps1`
4. 本 Wiki
5. `docs/multiplatform-porting.md` 中的历史实现记录
