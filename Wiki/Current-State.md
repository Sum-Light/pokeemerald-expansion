# Current State

## 已实现

| 领域 | 当前能力 |
| --- | --- |
| Host hardware | 进程内 registers、palette、VRAM、OAM、BIOS、DMA 和 cycle timing |
| Video | SDL2 window、240x160 integer scaling、forced blank、BG/OBJ/window/affine modes 0/1/2 |
| 3D maps | GLB/TGA 软件渲染、深度缓冲、地图连接邻域缓存、保留原生 BG/OBJ 优先级的覆盖合成与滚轮俯仰 |
| 3D data | 主目录与 porymap 显示 222 个 building 和 30 个 PDSMS tileset 中的 5567 个 Tile；176 个 terrain 独立归档且暂不编辑；当前未白镇为 1 个建筑实例 |
| 3D model metadata | 无限场景 Layer 的排序/显隐编辑，以及 16x16 单格碰撞、行为、elevation、多模型三态遮挡数据的编辑、校验与编译 |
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
- 模型网格的 collision 覆盖已接入桌面端 `MapGridGetCollisionAt`；behavior 和 elevation 仍按地图 tile 回退，暂不覆盖运行时逻辑。
- 模型 16x16 遮挡字节已接入桌面渲染：`0` 继承地图 tile，`1` 对象在前，`2` 模型在前并补画对应模型像素；同格不同 Layer 的模型会分别判定，玩家、NPC 及其影子按各自对象脚下格独立判定。Layer 只在真实深度相同时决定模型显示先后，Porymap 显隐不会禁用运行时数据。GBA 仍保持原生 map-bin 行为。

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
