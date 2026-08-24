# Architecture

## 构建边界

桌面版复用当前 Expansion 的游戏代码、事件脚本、数据表、图像和声音资源。
`Makefile_pc` 负责把这些输入预处理为 32 位宿主对象，再与 `src/platform/`
中的平台实现链接。旧的原生移植只能作为行为参考，不能整树替换当前代码。

```text
Expansion C / scripts / data / assets
                  |
          host preprocessor
                  |
      32-bit C + data + song objects
                  |
        relocatable link audit
                  |
          SDL2 host executable
                  |
       Linux ELF or Windows PE32
```

宿主编译的关键选择宏为：

| 宏 | 作用 |
| --- | --- |
| `PORTABLE` | 选择进程内存、C 回退和宿主安全路径 |
| `PLATFORM_SDL2` | 选择 SDL2 窗口、输入、音频和启动器 |
| `RENDERER_EASY_DRAW` | 选择软件 2D GBA 帧渲染器 |

## 平台模块

| 模块 | 职责 |
| --- | --- |
| `src/platform/native_main.c` | SDL 启动、游戏线程、退出、存档生命周期和 59.7275 Hz 帧时钟 |
| `src/platform/sdl2.c` | 窗口、键盘/手柄、事件、帧提交、音频队列和加速状态 |
| `src/platform/gba_easy_draw.c` | 调色板、BG、OBJ、窗口和仿射显示模式 0/1/2 |
| `src/platform/map_3d_renderer.c` | GLB/TGA 加载、3D 地图场景缓存、投影、深度缓冲和软件光栅化 |
| `src/platform/bios.c` | 进程内 MMIO 和常用 BIOS 原语 |
| `src/platform/dma.c` | immediate/HBlank、repeat、计数和 destination reload |
| `src/platform/flash.c` | 128 KiB flash 映像与事务式文件替换 |
| `src/platform/rtc.c` | BCD 日期、时间和状态操作 |
| `src/platform/m4a_host.c` | M4A 序列、DirectSound、包络、插值和混响 |
| `src/platform/cgb_audio.c` | 方波、波形、噪声、sweep、length 和声道混音 |
| `src/platform/gcn_multiboot.c` | 宿主不可用回退，不进入硬件传输循环 |

公共接口位于 `include/platform.h`；DMA、CGB 音频和帧绘制的窄接口位于
`include/platform/`。

## 线程与帧同步

SDL 启动器线程拥有窗口事件、显示和桌面生命周期。游戏逻辑在独立线程中运行。
两者通过待显示帧状态和 VBlank 信号交换帧，避免游戏线程直接操作 SDL 窗口。

`native_main.c` 是唯一帧时钟所有者。SDL renderer 不启用桌面 VSync，否则
桌面刷新率会与 GBA 的 59.7275 Hz 时钟叠加并造成音画漂移。显示保持
`240 x 160` 逻辑分辨率、整数缩放和 nearest-neighbor 采样。

存在当前地图的 3D 场景时，`gba_easy_draw.c` 将游戏画面拆为基础层与
BG0/OBJ 覆盖层；SDL 按“基础 GBA 层、3D 场景、覆盖层”的顺序合成。3D 加载和
SDL texture 操作仍由启动器线程执行，游戏线程只通过 `Platform_OnMapLoaded`
提交地图编号，因此不改变既有帧握手和 SDL 所有权。

## ABI 约束

- 宿主必须是 32 位，因为数据和部分运行时结构仍编码 32 位指针。
- Windows 使用 `i686-w64-mingw32`。
- Windows 编译关闭 MS bitfield 和 8 字节 `double` 对齐，维持目标侧四字节布局。
- 完整对象图不能为每个函数创建独立 PE/COFF section；链接规则使用普通 section。
- effect 标记的脚本指针保留 ROM mirror 元数据，只在真正调用边界移除偏移。

## 宿主语义差异

- `SoftReset` 是有序结束游戏线程并刷新状态，不是进程内完整重启。
- `RegisterRamReset` 只清理已建模的进程内 MMIO；EWRAM/IWRAM 是独立宿主全局区。
- RFU、串口和 multiboot 传输在宿主端显式返回不可用。
- 显示模式 3/4/5 仍是明确的未支持边界。
