# Desktop Host Agent Contract

These instructions apply to the entire repository.

## Before Editing

1. Read `.codex/skills/pokeemerald-expansion-multiplatform/SKILL.md`.
2. Read only the relevant pages under `Wiki/`.
3. Inspect the current Git status before touching files with existing changes.

## Project Scope

- Maintain the 32-bit SDL2 desktop host and the Windows `pokeemerald.exe`
  cross-build.
- Do not build, test, or report the GBA ROM unless the user explicitly asks.
- A root Makefile command run internally by the Windows wrapper is only a way to
  prepare generated host inputs; the ROM output is not a project deliverable.
- Keep `Makefile_pc` and the current Expansion source/data graph authoritative.

## Change Protocol

1. Implement the smallest coherent host-side change in this workspace.
2. Run the narrowest native or Windows test that exercises it.
3. Update the relevant Wiki page when behavior, architecture, commands,
   controls, limitations, or baselines change.
4. Preserve unrelated local and staged changes; never reset them.
5. Stage, commit, or push only when the user explicitly requests it.

## Runtime Invariants

- Host pointers and game data remain 32-bit.
- Windows builds use i686 MinGW and stage `SDL2.dll` beside
  `build/windows/pokeemerald.exe`.
- SDL owns desktop input, presentation, audio queuing, and frame pacing.
- The game loop and SDL launcher remain separate threads with an explicit frame
  handshake.
- Unsupported GBA-only transports fail explicitly on the host instead of
  entering hardware polling loops.
