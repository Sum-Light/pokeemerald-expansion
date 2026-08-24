# Multiplatform Porting Notes

This branch ports the native backend by comparing three source trees directly:

| Role | Source tree |
| --- | --- |
| Original Emerald baseline | `D:/DownLoad/pokeemerald-master/pokeemerald-master` |
| Existing native implementation | `D:/DownLoad/pokeemerald-multiplatform-main/pokeemerald-multiplatform-main` |
| Target game core | this repository at `42ae6005` |

The two source archives are implementation references only. Their Git history and
objects are not part of this repository.

## Porting boundary

The old native implementation is not an isolated SDL wrapper. Its `PORTABLE`
configuration changes GBA memory mapping, BIOS calls, DMA, flash, RTC, input,
frame pacing, rendering, audio, RFU/link behavior, and several ARM-only code
paths. Its `Makefile_pc` also assumes the old `gflib` layout, GNU99, and an old
set of generated assets. Copying that makefile or the old `src` tree would
replace newer Expansion behavior.

The port therefore keeps the current Expansion source and build graph as the
authority, with narrowly scoped host implementations selected by `PORTABLE`.
The regular GBA build remains the default `Makefile` target.

## Milestones

| Milestone | State | Scope |
| --- | --- | --- |
| Host hardware foundation | Complete | Process-backed registers, palette, VRAM, OAM, BIOS primitives, 14/16-bit immediate/deferred/repeating DMA counts with one-shot completion and destination reload state, monotonic TM1/TM2 Trainer ID timing, host cycle timing for debug AI measurements, and 32-bit ordinary/sanitized smoke tests |
| Classic video and main loop | Host executable | SDL2 window/input/frame pacing, keyboard and hot-plug controller input, nearest-neighbor 240x160 scaling, forced-blank white scanout, easy 2D renderer for text/affine display modes 0/1/2, host launcher, VBlank/GPU-register handshake, effect-tagged script dispatch, thread-safe quit/reset signaling, and a complete 32-bit host link; dummy SDL startup reaches the main loop |
| Save and clock | Host complete | Expansion flash sectors persist through a temp-file replacement transaction (`rename` on POSIX, `MoveFileExA` with replacement on Windows); the host RTC exposes reset, status, date, and time operations with BCD/date validation |
| Portable audio | Host game path complete, hardware edges pending | Expansion-compatible M4A commands, including bounded `ply_port` writes to the process-backed sound-register image, note allocation, track sequencing, timing, target-phase DirectSound interpolation, DPCM compressed/reverse playback, envelopes, master gain, ring-buffer reverb, and `SOUNDCNT_H` A/B routing and half/full gain run on the host. M4A-managed CGB square, wave, noise, channel-1 sweep, and length counters mix into the same SDL queued-audio stream; FIFO/timer/DMA-special consumption remains hardware-level pending |
| ARM-only fallbacks | Core C paths complete, transport pending | `random.c` and the decompression fast paths have PORTABLE C paths; BIOS, generic multiboot, serial, and GameCube multiboot report unavailable without touching hardware state, while RFU/link transport remains |
| Windows classic host | Complete | 32-bit PE executable, SDL2.dll staging, native Windows dummy-driver startup |
| Additional targets | Pending | Android and optional display settings |

SDL input uses physical scancodes (including keypad Enter), falls back to the
translated keycode for unknown scancodes, polls held keys on Windows, and clears
the state when the window loses focus. This keeps short confirmation presses and
focus changes consistent with the Project-Oras host behavior.

The SDL host also provides a desktop-only speed control. Press `+` (main
keyboard or keypad) to cycle the pacing multiplier from 1x through 9x and back
to 1x; hold Space for uncapped fast-forward, which temporarily overrides the
selected multiplier. When acceleration is active, a small white `2x`, `3x`, or
`MAX` indicator is drawn in the top-right corner after the GBA frame has been
converted to SDL pixels. It reuses the generated `latin_small` font asset and
does not consume GBA window, sprite, palette, or VRAM resources. The normal 1x
view has no overlay.

The old mods and voxel renderer are intentionally outside the initial boot path.
They can be evaluated after the classic 2D Expansion build is stable.
The easy renderer currently leaves bitmap display modes 3 through 5 as an
explicit unsupported boundary. Modes 0 and 1 cover the Expansion boot and
gameplay paths in this port; mode 2 shares the tested affine BG renderer.
On the host, `SoftReset` requests an orderly game-thread exit so the launcher
can flush state; it is not a full process-wide EWRAM reset or in-process game
restart. Likewise, `RegisterRamReset` only clears the process-backed MMIO
regions modeled by the portable BIOS; EWRAM/IWRAM remain ordinary independent
host globals, so `ReInitializeEWRAM` is intentionally a no-op. The only current
`ReloadSave` caller is the disabled portable link-error path.

The classic host also guards the high-risk screen transitions exercised by the
opening, wild-encounter, and Pokédex paths: an exhausted task table defers a
wild battle instead of locking field controls, transition VBlank/HBlank
callbacks are cleared or retired before their state is released, and Pokédex
list, cry-meter, sprite, evolution, and empty-list paths reject sentinels and
failed allocations. Field-effect spawn tables, naming-screen helper tasks,
and Berry Blender/slot/trainer-card callbacks use the same lifetime checks.
These are host safety guards; the normal GBA branches retain their original
data layout and timing.

Repeated encounters use the same resource boundary: grass and trainer field
effects use non-asserting sprite allocation and remove their active-list entry
when no OAM slot is available. Trainer transition icons and Poke Ball trails
therefore degrade without leaving a permanent wait state. Completed host
battle-transition state is retired rather than recycled while the SDL
presentation path may still be reading it; the structure is tiny, and this
avoids the second-battle allocator/UAF failure seen after a first encounter.
Pokedex move/pre-evolution walks are bounded so malformed custom evolution
cycles cannot spin the UI forever.

## Current verification

Run the host checks from a Linux environment with 32-bit libc support. The host
audit uses the system C preprocessor together with the repository's
`tools/preproc` asset/charmap path; it does not require devkitARM:

```sh
make -f Makefile_pc clean
make -j4 -f Makefile_pc check
make -f Makefile_pc host-audit
make -f Makefile_pc host-objects
make -f Makefile_pc host-data
make -f Makefile_pc host-songs
make -f Makefile_pc host-link-audit
make -f Makefile_pc host-script-smoke
make -f Makefile_pc host-executable
# The game loop is intentionally long-lived; timeout 124 is the expected result.
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 5s build/native/pokeemerald-host
# Optional clean sanitizer link and startup check:
make -f Makefile_pc SANITIZE=1 HOST_SANITIZE=1 clean
make -j4 -f Makefile_pc SANITIZE=1 HOST_SANITIZE=1 check host-executable
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 \
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
  timeout 60s build/native-san/pokeemerald-host
```

The native target is 32-bit because game data and several runtime structures
still encode pointers as 32-bit values.

The host audit covers every non-generated C translation unit, `host-data`
assembles the top-level Expansion script/data sources, and `host-songs` converts
all MIDI sources using their `midi.cfg` options before assembling them as 32-bit
x86 objects. The song conversion is confined to `build/native`; the generated
GBA song sources and the ARM build rules are unchanged.
`host-link-audit` then combines those objects and writes all undefined symbols to
`build/native/link/unresolved.txt`, with libc/SDL names removed in
`game-unresolved.txt`. A clean audit currently covers 392 C objects, 14 data
objects, and 530 song objects, with zero game-only unresolved symbols.
Expansion marks effect-instrumented script commands, specials, and native calls
by adding the GBA ROM-mirror offset to their function pointers. The host keeps
that metadata intact for script-effect analysis and removes the offset only at
the actual call boundary. `host-script-smoke` links the real generated
`event_scripts.o`, verifies the tagged command and special tables, and executes
a command plus tagged `callnative`, `gotonative`, and `special` bytecode through
`RunScriptCommand` so the Linux-incompatible mirror address cannot regress
unnoticed. `host-executable` runs this smoke before reporting success.
`host-executable` also checks the `setspeaker` host-image boundary so
malformed script words outside the linked image cannot become host string
pointers; ARM keeps the original `ROM_START..ROM_END` check.
`host-executable` links the same object set into a real 32-bit SDL2 executable;
with dummy SDL drivers it reaches the main loop and can be stopped by timeout.
When either sanitizer flag is enabled, `Makefile_pc` defaults every host
artifact to `build/native-san`; an explicit `NATIVE_BUILD_DIR` still overrides
that root and carries all object/data/song/link subdirectories with it. This
prevents ordinary and instrumented objects from sharing timestamps or link
inputs. The isolated `HOST_SANITIZE=1` build also links all 392 game C objects with
ASan/UBSan; a dummy-video/dummy-audio run reaches and remains in the game loop
until timeout without a sanitizer report. All twelve focused checks also pass from an
independent `SANITIZE=1` object directory.
The opening-scene animation path also tolerates an unallocated battle state, and
cry status queries treat an uninitialized cry player as not playing; this keeps
the host-only startup state from turning into a null dereference.
Host C/data/song objects, generated MIDI sources, aggregate link objects, and
ELFs are published through temporary files and atomic rename; empty objects are
removed and rejected before link audit, and `host-executable` deletes and
rebuilds an empty stale ELF before reporting success, so an interrupted WSL
build cannot be mistaken for a successful audit. The executable preparation is
an order-only Make dependency, so `host-link-audit` and `host-executable` can be
requested together under `-j` without racing the aggregate link. Host
`tools/preproc -H` also appends a guard
word to compressed `.smol` assets because the target GBA layout permits the
tANS decoder's final aligned refill to read adjacent ROM bytes.

The Windows classic host is cross-built from WSL with the MinGW i686 toolchain
and the repository's 32-bit SDL2 import/runtime files:

```sh
make -j4 -f Makefile_pc WINDOWS=1 windows-executable
```

This produces `build/windows/pokeemerald.exe` and stages `SDL2.dll` beside it.
The target uses ordinary PE/COFF sections (the COFF section table cannot hold
one section per function for the full Expansion graph) and applies the GBA
four-byte 64-bit alignment/bitfield ABI. `windows-executable` also runs the
Windows-normalized link audit; a successful final link means no game symbol is
left unresolved. WSL has no Wine dependency: run the staged executable from a
native Windows console or Explorer with `SDL2.dll` in the same directory.
The regular ARM build requires devkitARM and also completes with the expected
32 MiB `pokeemerald.gba`:

```sh
export PATH=/opt/devkitpro/devkitARM/bin:$PATH
make -j4 rom
```

The SDL renderer deliberately does not request `SDL_RENDERER_PRESENTVSYNC`.
`native_main.c` owns the single 59.7275 Hz GBA frame clock, so a second desktop
present clock cannot make video and the queued 13.379 kHz audio drift apart.
The executable still uses integer logical scaling and nearest-neighbor pixels;
the scale factor changes window size, not game speed.

The generated Expansion map headers can be rebuilt with `make tools` followed by
`make MAP_VERSION=emerald generated`. The M4A-managed native game audio path is
complete; `ply_port` preserves bounded writes in the host sound-register image,
and DirectSound applies `SOUNDCNT_H` A/B routing plus half/full gain before
CGB output is added. Hardware-level FIFO/timer/DMA-special consumption remains
outside the backend. The current
`check` target covers timing, sequencer behavior, the target-layout DirectSound
sidecar, exact target envelope/gain progression, target-phase linear
interpolation, DMA ring-buffer reverb, CGB square/wave/noise/sweep/length mixing,
channel-1 sweep overflow/retrigger and 64/256-step length expiry, NR43
divisors and pan/gain behavior, forced-blank white scanout with active
scanline timing, prohibited OBJ modes, host-transparent out-of-range BG/OBJ
tile reads, zero/max DMA counts, immediate/repeat and HBlank destination-reload
completion, crisp SDL logical scaling, and the SDL queue boundary. The sidecar writes
both target `SoundInfo.pcmBuffer` halves using loop metadata, channel gains, the
target DMA block offset, and the Expansion
`wav2agb --no-pad` 64-sample/33-byte DPCM format. Forward compressed samples
loop at `loopStart`; compressed and uncompressed reverse voices follow the
target's non-looping reverse cursor. The unsupported audio cases above remain
explicit rather than silently no-op. RFU/link transport is also explicitly
disabled on `PORTABLE` (wireless detection and link callbacks report
unavailable instead of entering hardware timer/SIO loops). The Berry Fix serial
multiboot workflow uses its existing failure scene on the host rather than
driving the GBA SIO protocol.
