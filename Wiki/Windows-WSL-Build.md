# Windows WSL Build

`tools/build_wsl_fast.ps1` 从 Windows 管理完整的 WSL2 交叉编译。它避免直接在
`/mnt/d` 上对数万个文件做密集编译，而是在 WSL ext4 目录维护一个可复用镜像。

## 参数

| 参数 | 默认值 | 用途 |
| --- | --- | --- |
| `-Jobs` | `4` | Make 并行任务数 |
| `-Distro` | `Ubuntu` | `wsl.exe -d` 使用的发行版 |
| `-WslRepo` | `/home/summer/maizang-engine-port` | WSL ext4 镜像目录 |
| `-Clean` | false | 清理宿主对象后重建 |

默认路径是 MaiZangEngine 专用的 `/home/summer/maizang-engine-port`。换机器时显式传入 `-Distro` 和 `-WslRepo`；不要与 Project-DP 的镜像混用。

## WSL 依赖

- `git`, `rsync`, `flock`, `bash`, `python3`, `g++`
- `i686-w64-mingw32-gcc`, `ld`, `as`, `nm`, `objcopy`
- i686 SDL2 header、import library 和 runtime DLL
- 当前生成资源流程所需的 devkitARM 工具目录

SDL2 的默认 MinGW 路径为：

```text
/usr/i686-w64-mingw32/include/SDL2/SDL.h
/usr/i686-w64-mingw32/lib/libSDL2.dll.a
/usr/i686-w64-mingw32/bin/SDL2.dll
```

## 同步与构建流程

1. 根据 Windows 仓库、发行版和 WSL 目标计算独立状态目录。
2. 首次由 Windows Git 生成 `HEAD` 归档，再在 ext4 建立受 Git 控制的基线；这也支持 `.git` 含 Windows 绝对路径的 linked worktree。归档镜像没有 `.git`，包装器会创建仅供生成宿主输入使用的 `.histignore`。
3. 用 Git 的 dirty/untracked 清单覆盖本地未提交内容。
4. 后续只同步当前 dirty、上次 dirty 和两个 HEAD 之间的增量；删除也会传播。
5. 对真正传输的文件更新时间，并按变化类型失效宿主对象缓存。
6. 检查宿主需要的 generated headers、maps、assets、cries 和 DirectSound bins。
7. 生成缺失的宿主输入，然后调用：

   ```sh
   make -jN -f Makefile_pc \
     WINDOWS=1 \
     HOST_EXECUTABLE=build/windows/pokeemerald.exe \
     WINDOWS_SDL_DLL=/usr/i686-w64-mingw32/bin/SDL2.dll \
     windows-executable
   ```

8. 确认 EXE/DLL 非空，通过临时文件和原子 rename 回传 Windows。
9. 只有产物回传成功后才推进同步状态。

镜像更新由 WSL `flock` 串行化，避免两个构建同时改写同一目录。

增量清单同时包含当前和上一次 dirty 文件。整棵未跟踪生成目录被删除时，
`rsync` 可能以 code 24 报告其子路径已经消失；包装器把这种删除迁移视为可继续，
但其他同步错误仍会终止，并且只有完整构建和产物回传成功后才更新同步状态。

## 缓存失效

以下变化会触发宿主 clean：

- 删除参与构建的源码
- header、Makefile、构建规则或工具变化
- data、asset、generated include 或 `.inc.c` 变化
- 生成资源目录不完整

普通 `.c` 修改只同步对应文件，保留增量对象缓存。

## 安全边界

- WSL 目标必须位于 `/home/<user>/<child>` 或 `/root/<child>` 下。
- 拒绝 `.`、`..` 段，并在 WSL 内用 `realpath -m` 再验证。
- 已存在但不是该仓库镜像的目录不会被接管或删除；只残留包装器自己的锁或同步标记时允许重新 bootstrap。
- 传入 WSL 的内嵌 Bash 脚本会先统一为 LF，避免 CRLF 检出污染 shell 语法。
- 状态文件位于 `%LOCALAPPDATA%\Codex\wsl-build\pokeemerald-expansion-windows\`。
## Automatic host dependency preparation

The Windows wrapper first builds the ignored tool binaries (including
`tools/mapjson/mapjson`) and initializes `.map_version`, then prepares mapjson
outputs, map event/header objects, and DirectSound sample inputs without
building a GBA ROM. During the host graph it also detects missing compressed
graphics or generated data files, invokes the matching root Makefile rule, and
retries without repeating the scene compiler. A fresh mirror can therefore be
bootstrapped with the same command as an incremental build.

Before the host graph starts, `tools/prepare_host_assets.py` scans every
`INCGFX_*` reference and generates its compressed output in batches. This keeps
normal incremental builds to one host compile/link pass. A small fallback loop
handles only dynamic references that cannot be found by the source scan.
The scanner ignores C/C++ line and block comments, so disabled asset examples
do not become nonexistent build targets.

When a previous build was interrupted before writing its sync marker, use
`-Incremental` to reuse the existing mirror without bootstrapping again:

```powershell
.\tools\build_wsl_fast.ps1 -Jobs 4 -Incremental
```

This mode requires the selected WSL directory to already contain
`Makefile_pc`; it only synchronizes the current working-tree changes and uses
normal rsync timestamp/size checks instead of hashing every asset.

The wrapper temporarily touches transferred files so reverted content cannot
evade dependency checks, then restores the Windows source timestamps on exit.
It also normalizes files dated later than the current WSL clock. Generated map,
trainer, and sound inputs use ordinary incremental Make rules; the wrapper does
not force them to rebuild with `make -B`.

## Incremental no-op builds

MaiZangEngine uses the dedicated WSL mirror `/home/summer/maizang-engine-port`.
Do not point it at another repository's mirror.

`Makefile_pc` uses generated scene tables as real prerequisites, while avoiding
the phony `map-scenes` target on individual renderer objects. The aggregate
host link and link audit are also timestamped from their real object inputs.
With an existing mirror, run:

```powershell
.\tools\build_wsl_fast.ps1 -Jobs 4 -Incremental
```

When no scene, generated-input, or host-source content changed, the wrapper
reuses the existing executable and skips compilation, linking, and auditing.
