---
name: pokeemerald-expansion-multiplatform
description: Maintain the desktop SDL2 and Windows host port in the local pokeemerald-expansion repository. Use when working in D:/pokeemerald-expansion or when changing Makefile_pc, PORTABLE platform code, native smoke tests, WSL/MinGW builds, pokeemerald.exe packaging, host runtime behavior, or the project Wiki. Do not use the GBA ROM build as a default validation path.
---

# pokeemerald-expansion Desktop Host

## Work In One Repository

- Work directly in `D:\pokeemerald-expansion` unless the user names another clone.
- Preserve unrelated local and staged changes. Do not reset, discard, or replace
  existing work.
- Do not create worktrees, extra clones, or task branches unless the user asks.
- Inspect `git status` before editing files that may already contain changes.

## Start Every Task

1. Read `AGENTS.md`.
2. Read only the relevant pages under `Wiki/`.
3. Inspect the source, build rules, and focused tests that own the requested
   behavior.
4. Treat `Makefile_pc`, `include/platform.h`, and `src/platform/` as the host
   port boundary. Keep the current Expansion source and data graph authoritative.

## Host-Only Scope

- Target the 32-bit SDL2 desktop runtime and the 32-bit Windows PE build.
- Do not build, test, inspect, or report `pokeemerald.gba` unless the user asks
  explicitly.
- Do not use the root ROM build as a completion gate. The PowerShell wrapper may
  invoke root Makefile rules solely to refresh generated inputs consumed by the
  host graph; ignore the resulting ROM artifact.
- Keep `pokeemerald.exe` and `SDL2.dll` together in `build/windows/`.

## Engineering Invariants

- Compile host game code with `PORTABLE`, `PLATFORM_SDL2`, and
  `RENDERER_EASY_DRAW` through `Makefile_pc`.
- Preserve the 32-bit pointer model and the target-compatible four-byte
  alignment/bitfield ABI. Windows uses the i686 MinGW toolchain.
- Put process-backed hardware, BIOS, DMA, save, RTC, renderer, input, pacing,
  and audio behavior behind `include/platform.h` or focused `include/platform/`
  headers.
- Keep SDL event and presentation ownership in the launcher thread and game
  logic in the game thread. Preserve the VBlank/frame handshake and the single
  59.7275 Hz pacing clock.
- Keep save replacement transactional. On unsupported host hardware paths,
  return an explicit unavailable result instead of entering GBA polling loops.
- Do not copy an older native source tree wholesale. Port only the behavior
  needed by the current Expansion core.

## Select Verification By Risk

- Documentation or Skill changes: validate links, Markdown structure, and the
  Skill package only.
- Focused platform logic: run the owning target under `test/native/` through
  `make -f Makefile_pc`.
- Shared renderer, audio, hardware, or runtime changes: run
  `make -j4 -f Makefile_pc check` in a prepared Linux/WSL mirror.
- Object graph or script/data changes: run `host-link-audit` and confirm
  `game-unresolved.txt` is empty.
- Windows packaging or cross-platform changes: run
  `tools/build_wsl_fast.ps1`; verify both staged files and perform a native
  Windows dummy-SDL startup when practical.
- Do not run a GBA build as additional reassurance.

## Change Workflow

1. Make the smallest coherent host-side change.
2. Run the narrowest verification that can fail for that change.
3. Update the relevant Wiki page when architecture, commands, controls,
   supported behavior, limitations, or expected counts change.
4. Update this Skill only when the recurring workflow or invariants change.
5. Report host artifacts and checks separately from generated-input preparation.

## Git Discipline

- Do not stage, commit, push, or synchronize a GitHub Wiki unless the user asks.
- When authorized, review the exact staged set and keep unrelated edits out of
  the commit.
- Never treat a clean working tree as a prerequisite for focused host work.

## Project Memory

- `Wiki/Home.md`: scope and navigation.
- `Wiki/Architecture.md`: host ownership and runtime flow.
- `Wiki/Project-Map.md`: source and test ownership.
- `Wiki/Build-and-Run.md`: supported host build and launch commands.
- `Wiki/Windows-WSL-Build.md`: PowerShell mirror and cross-build behavior.
- `Wiki/Validation.md`: focused checks and expected results.
- `Wiki/Current-State.md`: implemented features and explicit limitations.
- `Wiki/Troubleshooting.md`: common failures and recovery.
- `Wiki/Development-Workflow.md`: day-to-day change protocol.

## Incremental Windows Builds

- The default WSL mirror is `/home/summer/maizang-engine-port`; keep it
  separate from every other repository mirror.
- Use `tools/build_wsl_fast.ps1 -Jobs 4 -Incremental` when the persistent WSL
  mirror already exists. This skips Git archive bootstrap and uses rsync
  content checksums on the narrowed dirty-file list, avoiding timestamp-only
  transfers without missing same-size edits.
- The wrapper gates 3D scene compilation and generated host-input preparation
  on relevant source changes. It reuses the existing Windows executable when
  scenes, generated inputs, and host sources are unchanged.
- `Makefile_pc` must keep generated scene files as real prerequisites, but must
  not make `map-scenes` (a phony target) an object prerequisite. The host link
  audit uses a stamp target and links directly from object lists so phony helper
  targets cannot force `all.o` or the executable to rebuild.
- Only replace staged executables, DLLs, UI assets, generated tables, and
  runtime assets when their contents differ. This avoids timestamp churn on the
  Windows-mounted source tree.
- A no-op incremental build should print `3D map scenes unchanged`,
  `Generated host inputs unchanged`, and `Windows host unchanged`; report its
  elapsed time when tuning the workflow. Do not invoke the GBA ROM build as a
  speed or correctness check.
