# Windows WSL Build

## Desktop-only build contract

`tools/build_wsl_fast.ps1` builds the Windows/SDL2 executable and does not
build or validate a GBA ROM. The persistent WSL mirror must retain the shared
generated data and graphics cache used by the host preprocessor. The wrapper
validates that cache, compiles the 3D scene graph, builds the Windows host, and
copies the executable plus its matching runtime assets back to
`build/windows/`.

Use:

```powershell
.\tools\build_wsl_fast.ps1 -Jobs 4
```

`tools/build_wsl_fast.ps1` 从 Windows 管理完整的 WSL2 交叉编译。它避免直接在
`/mnt/d` 上对数万个文件做密集编译，而是在 WSL ext4 目录维护一个可复用镜像。

## 参数

| 参数 | 默认值 | 用途 |
| --- | --- | --- |
| `-Jobs` | `4` | Make 并行任务数 |
| `-Distro` | `Ubuntu` | `wsl.exe -d` 使用的发行版 |
| `-WslRepo` | `/home/summer/project-dp-port` | WSL ext4 镜像目录 |
| `-Clean` | false | 清理宿主对象后重建 |

默认路径是 Project-DP 专用的 `/home/summer/project-dp-port`。换机器时显式传入 `-Distro` 和 `-WslRepo`；不要与 MaiZangEngine 的镜像混用。

## WSL 依赖

- `git`, `rsync`, `flock`, `bash`, `python3`, `g++`
- `i686-w64-mingw32-gcc`, `ld`, `as`, `nm`, `objcopy`
- i686 SDL2 header、import library 和 runtime DLL

SDL2 的默认 MinGW 路径为：

```text
/usr/i686-w64-mingw32/include/SDL2/SDL.h
/usr/i686-w64-mingw32/lib/libSDL2.dll.a
/usr/i686-w64-mingw32/bin/SDL2.dll
```

## 同步与构建流程

1. 根据 Windows 仓库、发行版和 WSL 目标计算独立状态目录。
2. 首次用 `git archive HEAD` 在 ext4 建立受 Git 控制的基线。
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
- 已存在但不是该仓库镜像的目录不会被接管或删除。
- 状态文件位于 `%LOCALAPPDATA%\Codex\wsl-build\pokeemerald-expansion-windows\`。
## Automatic host dependency preparation

The Windows wrapper prepares mapjson outputs, map event/header objects, and
DirectSound sample inputs without building a GBA ROM. During the host graph it
also detects missing compressed graphics or generated data files, invokes the
matching root Makefile rule, and retries. A fresh mirror can therefore be
bootstrapped with the same command as an incremental build.

## Incremental no-op builds

Project-DP uses the dedicated WSL mirror `/home/summer/project-dp-port`. Do not
point it at another repository's mirror.

`Makefile_pc` uses generated scene tables as real prerequisites, avoids the
phony `map-scenes` target on renderer objects, and timestamps the host link
audit from its real object inputs. With an existing WSL mirror, run:

```powershell
.\tools\build_wsl_fast.ps1 -Jobs 4 -Incremental
```

When no scene, generated-input, or host-source content changed, the wrapper
reuses the existing executable and skips compilation, linking, and auditing.
