# Troubleshooting

## `-m32` 编译或链接失败

Linux/WSL 缺少 32 位 libc、libstdc++ 或 SDL2 开发文件。宿主不能临时改为 64 位，
因为游戏数据仍依赖 32 位指针布局。安装对应 i386/multilib 包后重试。

## MinGW 或 SDL2 路径缺失

确认以下工具和文件存在：

```text
i686-w64-mingw32-gcc
i686-w64-mingw32-ld
i686-w64-mingw32-as
i686-w64-mingw32-nm
/usr/i686-w64-mingw32/include/SDL2/SDL.h
/usr/i686-w64-mingw32/lib/libSDL2.dll.a
/usr/i686-w64-mingw32/bin/SDL2.dll
```

不要用 x86_64 MinGW 替代 i686 工具链。

## 缺少 generated header、map、asset、cry 或 sound bin

优先运行 `tools/build_wsl_fast.ps1`，让包装器检查并补齐宿主输入。若 WSL 镜像
曾被手工清理，使用 `-Clean`。资源准备过程中出现的 `.gba` 文件不是验收目标。

## 修改后仍运行旧逻辑

`Makefile_pc` 的宿主对象不完整跟踪所有 header 和生成资源依赖。修改 header、
Makefile、asset、data、`.inc.c` 或工具后执行：

```sh
make -f Makefile_pc clean
```

PowerShell 包装器会根据同步增量自动做这类失效判断。

## `game-unresolved.txt` 非空

`unresolved.txt` 中允许存在 SDL/libc 导入；只有
`build/native/link/game-unresolved.txt` 表示游戏符号缺失。检查：

- 新源码是否被 `HOST_C_SRCS` 收集
- data/song 对象是否进入 aggregate link
- `PORTABLE` fallback 是否提供了硬件函数
- Windows 下符号前导下划线是否已归一化

## EXE 无法启动

- 确认 `SDL2.dll` 和 EXE 同目录。
- 确认 EXE 为 PE32，而不是 PE32+。
- 从终端运行以读取 SDL 错误。
- 用 `SDL_VIDEODRIVER=dummy` 和 `SDL_AUDIODRIVER=dummy` 区分设备初始化与游戏逻辑问题。

## WSL 同步很慢

不要直接在 `/mnt/d` 完整编译，也不要删除 ext4 镜像。首次 bootstrap 会较慢，后续
应只同步 Git 增量。确保 `-WslRepo` 位于 `/home/...` 且没有被清理工具周期删除。

## WSL 目标被拒绝

目标必须是 `/home/<user>/<child>` 或 `/root/<child>` 下的安全子目录，不能包含
`.`/`..`。如果目录已存在，它必须具有包装器创建的仓库标记。

## Dummy startup 返回 124

这是成功状态：游戏主循环保持运行，随后被 `timeout` 主动结束。崩溃、提前退出或
sanitizer 报告才是失败。
