[CmdletBinding()]
param(
    [ValidateRange(1, 128)]
    [int] $Jobs = 4,

    [string] $Distro = 'Ubuntu',

    # Keep the build tree on WSL's ext4 filesystem. Compiling under /mnt is
    # substantially slower for this project.
    [string] $WslRepo = '/home/summer/project-dp-port',

    [switch] $Clean,

    # Reuse an existing WSL mirror without rebuilding its Git archive.
    [switch] $Incremental
)

$ErrorActionPreference = 'Stop'

function ConvertTo-Base64([string] $Value) {
    [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($Value))
}

$repoRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path.TrimEnd('\')
$driveRoot = [IO.Path]::GetPathRoot($repoRoot)
if (-not $driveRoot -or $driveRoot.Length -lt 2 -or $driveRoot[1] -ne ':') {
    throw "The repository must be on a Windows drive: $repoRoot"
}

$drive = $driveRoot.Substring(0, 1).ToLowerInvariant()
$relative = $repoRoot.Substring($driveRoot.Length).Replace('\', '/')
$wslSource = "/mnt/$drive/$relative"
$exePath = Join-Path $repoRoot 'build\windows\pokeemerald.exe'
$dllPath = Join-Path $repoRoot 'build\windows\SDL2.dll'
$speedOverlayPath = Join-Path $repoRoot 'build\windows\resources\ui\speed_indicator.bmp'

if (-not (Get-Command wsl.exe -ErrorAction SilentlyContinue)) {
    throw 'wsl.exe was not found on PATH.'
}

if (-not (Get-Command git.exe -ErrorAction SilentlyContinue)) {
    throw 'git.exe was not found on PATH.'
}
if ($WslRepo -notmatch '^/(?:home/[^/]+/[^/]+(?:/.+)?|root/[^/]+(?:/.+)?)$') {
    throw "The WSL build directory must be below a user's home directory: $WslRepo"
}
if ($WslRepo.Split('/') | Where-Object { $_ -eq '.' -or $_ -eq '..' }) {
    throw "The WSL build directory cannot contain '.' or '..' segments: $WslRepo"
}

# Native Windows Git is much faster than asking WSL to walk a mounted drive.
# Keep enough state to include files that were reverted, deleted, or changed
# by a later commit, while leaving ignored generated files intact in WSL.
$stateIdentity = "$repoRoot|$Distro|$WslRepo"
$sha256 = [Security.Cryptography.SHA256]::Create()
try {
    $stateHash = $sha256.ComputeHash([Text.Encoding]::UTF8.GetBytes($stateIdentity))
} finally {
    $sha256.Dispose()
}
$stateKey = (([BitConverter]::ToString($stateHash) -replace '-', '').Substring(0, 16)).ToLowerInvariant()
$stateRoot = Join-Path $env:LOCALAPPDATA "Codex\wsl-build\pokeemerald-expansion-windows\$stateKey"
New-Item -ItemType Directory -Force -Path $stateRoot | Out-Null
$headFile = Join-Path $stateRoot 'head.txt'
$dirtyFile = Join-Path $stateRoot 'dirty.txt'
$syncFile = Join-Path $stateRoot "sync-$PID-$([guid]::NewGuid().ToString('N')).txt"

$currentHead = (& git.exe -c core.quotePath=false -C $repoRoot rev-parse HEAD).Trim()
if ($LASTEXITCODE -ne 0 -or -not $currentHead) {
    throw 'Could not read the Git HEAD used for WSL synchronization.'
}
$currentDirty = @(
    & git.exe -c core.quotePath=false -C $repoRoot diff --no-renames --name-only HEAD
    & git.exe -c core.quotePath=false -C $repoRoot ls-files --others --exclude-standard
) | Where-Object { $_ } | Sort-Object -Unique

$null = & wsl.exe -d $Distro -- test -f "$WslRepo/.windows-sync-marker"
$markerPresent = $LASTEXITCODE -eq 0
$hasSyncState = (Test-Path -LiteralPath $headFile) -and $markerPresent
if ($Incremental) {
    $null = & wsl.exe -d $Distro -- test -f "$WslRepo/Makefile_pc"
    if ($LASTEXITCODE -ne 0) {
        throw "Cannot use -Incremental because the WSL mirror does not exist: $WslRepo"
    }
    if (-not (Test-Path -LiteralPath $headFile)) {
        [IO.File]::WriteAllText($headFile, "$currentHead`n", [Text.UTF8Encoding]::new($false))
    }
    $hasSyncState = $true
}
if ($hasSyncState) {
    $previousHead = (Get-Content -Raw -LiteralPath $headFile).Trim()
    $previousDirty = if (Test-Path -LiteralPath $dirtyFile) {
        @(Get-Content -LiteralPath $dirtyFile)
    } else {
        @()
    }
    if ($previousHead -and $previousHead -ne $currentHead) {
        $headChanges = @(& git.exe -c core.quotePath=false -C $repoRoot diff --no-renames --name-only $previousHead $currentHead)
        if ($LASTEXITCODE -ne 0) {
            # The previous commit may have been removed by a rebase or GC.
            # Re-bootstrap instead of risking an incomplete delta.
            $hasSyncState = $false
        }
    } else {
        $headChanges = @()
    }
    if ($hasSyncState) {
        $syncPaths = @($currentDirty + $previousDirty + $headChanges) |
            Where-Object { $_ } | Sort-Object -Unique
    } else {
        $syncPaths = $currentDirty
    }
} else {
    # A bootstrap extracts the current HEAD as one tar stream, then overlays
    # only working-tree changes. This avoids 30,000 slow /mnt file lookups.
    $syncPaths = $currentDirty
}

[IO.File]::WriteAllLines($syncFile, [string[]] $syncPaths, [Text.UTF8Encoding]::new($false))
$stateDriveRoot = [IO.Path]::GetPathRoot($syncFile)
$stateDrive = $stateDriveRoot.Substring(0, 1).ToLowerInvariant()
$stateRelative = $syncFile.Substring($stateDriveRoot.Length).Replace('\', '/')
$wslSyncFile = "/mnt/$stateDrive/$stateRelative"
$archiveFile = $null
$wslArchiveFile = ''
if (-not $hasSyncState) {
    # Windows Git understands linked-worktree .git files containing Windows
    # absolute paths; WSL Git cannot resolve those paths through /mnt.
    $archiveFile = Join-Path $stateRoot "head-$PID-$([guid]::NewGuid().ToString('N')).tar"
    $archiveArg = "--output=$archiveFile"
    & git.exe -C $repoRoot archive --format=tar $archiveArg $currentHead
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $archiveFile -PathType Leaf)) {
        Remove-Item -LiteralPath $syncFile -Force -ErrorAction SilentlyContinue
        Remove-Item -LiteralPath $archiveFile -Force -ErrorAction SilentlyContinue
        throw 'Could not create the Git archive used to bootstrap the WSL mirror.'
    }
    $archiveRelative = $archiveFile.Substring($stateDriveRoot.Length).Replace('\', '/')
    $wslArchiveFile = "/mnt/$stateDrive/$archiveRelative"
}

# Keep the shell logic in one quoted payload. This avoids PowerShell and bash
# both trying to interpret paths or make variables before they reach WSL.
$bashScript = @'
set -euo pipefail

decode() {
    printf '%s' "$1" | base64 --decode
}

src="$(decode "$1")"
dst="$(decode "$2")"
sync_file="$(decode "$3")"
jobs="$4"
clean="$5"
checksum="$6"
bootstrap="$7"
archive_file="$(decode "$8")"
incremental="$9"

case "$dst" in
    /home/*|/root/*) ;;
    *)
        printf 'Refusing unsafe WSL build destination: %s\n' "$dst" >&2
        exit 2
        ;;
esac

for tool in base64 flock rsync make find grep realpath sed tar git g++ python3 \
    i686-w64-mingw32-gcc i686-w64-mingw32-cpp \
    i686-w64-mingw32-as i686-w64-mingw32-ld \
    i686-w64-mingw32-objcopy i686-w64-mingw32-nm; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        printf 'Missing WSL build dependency: %s\n' "$tool" >&2
        exit 2
    fi
done

test -f /usr/i686-w64-mingw32/lib/libSDL2.dll.a || {
    printf 'Missing MinGW SDL2 import library.\n' >&2
    exit 2
}
test -f /usr/i686-w64-mingw32/include/SDL2/SDL.h || {
    printf 'Missing MinGW SDL2 development headers.\n' >&2
    exit 2
}
test -s /usr/i686-w64-mingw32/bin/SDL2.dll || {
    printf 'Missing MinGW SDL2.dll runtime.\n' >&2
    exit 2
}
test -d "$src" || {
    printf 'Windows source path is not visible in WSL: %s\n' "$src" >&2
    exit 2
}
test -f "$sync_file" || {
    printf 'Windows sync list is not visible in WSL: %s\n' "$sync_file" >&2
    exit 2
}

resolved_dst="$(realpath -m "$dst")"
case "$resolved_dst" in
    /home/*/*|/root/*) ;;
    *)
        printf 'Resolved WSL destination escaped the allowed home directory: %s\n' "$resolved_dst" >&2
        exit 2
        ;;
esac
dst="$resolved_dst"

if [[ -e "$dst" && ! -f "$dst/Makefile_pc" ]]; then
    if find "$dst" -mindepth 1 -maxdepth 1 \
        ! -name '.windows-build.lock' \
        ! -name '.windows-sync-marker' \
        -print -quit 2>/dev/null | grep -q .; then
        printf 'Refusing non-repository WSL build destination: %s\n' "$dst" >&2
        exit 2
    fi
fi

mkdir -p "$dst"
exec 9>"$dst/.windows-build.lock"
flock 9
sync_log="$(mktemp)"
restore_synced_timestamps() {
    while IFS='|' read -r change path; do
        [[ -n "$path" ]] || continue
        [[ "$change" == '>'* ]] || continue
        if [[ -f "$src/$path" && -f "$dst/$path" ]]; then
            touch -r "$src/$path" "$dst/$path" || true
        fi
    done < "$sync_log"
}
cleanup() {
    restore_synced_timestamps
    rm -f "$sync_log"
}
trap cleanup EXIT

if [[ "$bootstrap" == 1 ]]; then
    printf 'Bootstrapping WSL mirror from Git HEAD...\n'
    test -f "$archive_file" || {
        printf 'Windows Git bootstrap archive is not visible in WSL: %s\n' "$archive_file" >&2
        exit 2
    }
    find "$dst" -mindepth 1 -maxdepth 1 \
        ! -name '.windows-build.lock' -exec rm -rf -- {} +
    tar -xf "$archive_file" -C "$dst"
    # Archive mirrors intentionally have no .git directory. Permit the root
    # Makefile to prepare generated host inputs without requiring Git history.
    touch "$dst/.histignore"
fi

printf 'Syncing %s -> %s\n' "$src" "$dst"
rsync_args=(
    -a --ignore-missing-args --delete-missing-args
    --no-owner --no-group --omit-dir-times
    --itemize-changes --out-format='%i|%n%L'
    --files-from="$sync_file"
)
if [[ "$checksum" == 1 ]]; then
    rsync_args+=(--checksum)
elif [[ "$incremental" == 1 ]]; then
    # Check content for the narrowed dirty-file list; size-only can miss
    # same-size scene or catalog edits while Windows mtimes are noisy.
    rsync_args+=(--checksum --no-times)
fi
set +e
rsync "${rsync_args[@]}" \
    "$src/" "$dst/" | tee "$sync_log"
sync_status="${PIPESTATUS[0]}"
set -e
if [[ "$sync_status" == 24 ]]; then
    # The incremental list includes the previous dirty set so deletions reach
    # the mirror. If a whole generated tree was removed, rsync reports its
    # now-missing descendants as vanished even though this is the intended
    # transition. The successful build below remains the completion gate.
    printf 'Source paths were removed since the previous sync; continuing after rsync code 24.\n'
elif [[ "$sync_status" != 0 ]]; then
    exit "$sync_status"
fi

clock_reference="$(mktemp)"
touch "$clock_reference"
future_count="$(find "$dst" -type f -newer "$clock_reference" -print | wc -l)"
if [[ "$future_count" != 0 ]]; then
    printf 'Normalizing %s future-dated WSL mirror files...\n' "$future_count"
    find "$dst" -type f -newer "$clock_reference" -exec touch -r "$clock_reference" -- {} +
fi
rm -f "$clock_reference"

# rsync deliberately preserves source timestamps. A reverted file can then
# be older than an object already in the WSL cache even though its contents
# changed. Touch only files reported by rsync so normal builds remain fast.
while IFS='|' read -r change path; do
    [[ -n "$path" ]] || continue
    [[ "$change" == *deleting* ]] && continue
    [[ "$change" == '>f..t'* ]] && continue
    if [[ "$change" == '>'* && -f "$dst/$path" ]]; then
        touch "$dst/$path"
    fi
done < "$sync_log"

scene_changed=0
while IFS='|' read -r change path; do
    [[ -n "$path" ]] || continue
    [[ "$change" == '>f..t'* ]] && continue
    [[ "$change" == '>'* || "$change" == *deleting* ]] || continue
    case "$path" in
        data/maps/*/scene.json|resources/map_models/model_catalog.json|tools/compile_map_scenes.py|tools/validate_map_scenes.py)
            scene_changed=1
            ;;
    esac
done < "$sync_log"

# Host object rules intentionally stay lightweight and do not enumerate every
# included header.  Invalidate the object cache when a header, build rule,
# asset, or generated-data input changed.
needs_clean="$clean"
if [[ "$bootstrap" == 1 ]]; then
    needs_clean=1
fi
while IFS='|' read -r change path; do
    [[ -n "$path" ]] || continue
    [[ "$change" == '>'* || "$change" == *deleting* ]] || continue
    [[ "$change" == '>f..t'* ]] && continue
    if [[ "$change" == *deleting* ]]; then
        needs_clean=1
        continue
    fi
    case "$path" in
        tools/build_wsl_fast.ps1|tools/test_*.py|tools/compile_map_scenes.py|tools/validate_map_scenes.py|tools/import_pdsms_tiles.py|Wiki/*)
            ;;
        Makefile*|*.mk|*.h|*.inc|*.inc.c|charmap.txt|graphics/*|src/data/*|tools/*|sound/*|data/*)
            needs_clean=1
            ;;
    esac
done < "$sync_log"

cd "$dst"

# Refresh only the 3D model runtime graph. This consumes scene.json and model
# catalog inputs; it intentionally does not generate map.bin, layouts, or maps.
if [[ "$scene_changed" == 1 || ! -s resources/maps/runtime/manifest.json ]]; then
    printf 'Validating and compiling 3D map scenes...\n'
    python3 tools/validate_map_scenes.py --project-root "$dst" --source-only
    python3 tools/compile_map_scenes.py --project-root "$dst"
    python3 tools/validate_map_scenes.py --project-root "$dst"
else
    printf '3D map scenes unchanged; reusing generated runtime graph.\n'
fi

# The Windows host preprocessor shares generated maps, learnsets, and graphics
# with the game data cache. Keep that cache across Windows builds; compiling a
# desktop executable must not implicitly build a GBA ROM.
if false; then
printf 'Checking generated Windows host inputs...\n'
generated_were_missing=0
for generated in \
    build/assets/graphics/crash_screen/assertf.pal.gbapal \
    data/maps/PetalburgCity/events.inc \
    src/data/tutor_moves.h \
    sound/direct_sound_samples/cries/bulbasaur.bin; do
    if [[ ! -s "$generated" ]]; then
        generated_were_missing=1
    fi
done
if [[ "$generated_were_missing" == 1 ]]; then
    printf 'Generated host inputs are incomplete in the WSL build mirror.\n' >&2
    printf 'Restore the persistent WSL cache before compiling the Windows host.\n' >&2
    exit 2
fi
for generated in \
    build/assets/graphics/crash_screen/assertf.pal.gbapal \
    data/maps/PetalburgCity/events.inc \
    data/maps/PetalburgCity/header.inc \
    src/data/tutor_moves.h \
    src/data/pokemon/teachable_learnsets.h \
    sound/direct_sound_samples/cries/bulbasaur.bin; do
    if [[ ! -s "$generated" ]]; then
        printf 'Required generated build input is missing: %s\n' "$generated" >&2
        exit 2
    fi
done
while IFS= read -r sample_bin; do
    if [[ ! -s "$sample_bin" ]]; then
        printf 'Referenced generated sound sample is missing: %s\n' "$sample_bin" >&2
        exit 2
    fi
done < <(sed -n 's/^[[:space:]]*\.incbin[[:space:]]*"\([^"]*\.bin\)".*/\1/p' sound/direct_sound_data.inc)

fi

host_inputs_changed=0
while IFS='|' read -r change path; do
    [[ -n "$path" ]] || continue
    [[ "$change" == '>f..t'* ]] && continue
    [[ "$change" == '>'* || "$change" == *deleting* ]] || continue
    case "$path" in
        data/maps/*/scene.json|resources/map_models/model_catalog.json|tools/compile_map_scenes.py|tools/validate_map_scenes.py)
            ;;
        tools/build_wsl_fast.ps1|tools/test_*.py|tools/compile_map_scenes.py|tools/validate_map_scenes.py|tools/import_pdsms_tiles.py|Wiki/*)
            ;;
        data/*|src/data/*|graphics/*|sound/*|Makefile*|*.mk|*.h|*.inc|tools/*)
            host_inputs_changed=1
            ;;
    esac
done < "$sync_log"
if [[ ! -x tools/mapjson/mapjson || ! -s build/emerald/data/map_events.o ||
      ! -s build/emerald/data/maps.o || ! -s build/emerald/data/sound_data.o ]]; then
    host_inputs_changed=1
fi

if [[ "$host_inputs_changed" == 1 ]]; then
    printf 'Preparing generated host inputs...\n'
    make -j1 -f Makefile generated
    make -j1 -f Makefile build/emerald/data/map_events.o build/emerald/data/maps.o build/emerald/data/sound_data.o
else
    printf 'Generated host inputs unchanged; reusing prepared cache.\n'
fi

build_host_with_generated_inputs() {
    local pass host_log status missing
    for pass in $(seq 1 64); do
        host_log="$(mktemp)"
        if make -j"$jobs" -f Makefile_pc WINDOWS=1 \
            HOST_EXECUTABLE=build/windows/pokeemerald.exe \
            WINDOWS_SDL_DLL=/usr/i686-w64-mingw32/bin/SDL2.dll \
            windows-executable >"$host_log" 2>&1; then
            cat "$host_log"
            rm -f "$host_log"
            return 0
        else
            status=$?
        fi
        missing="$(sed -n 's/.*Failed to open "\([^"]*\)" for reading.*/\1/p' "$host_log" | tail -1)"
        if [[ -z "$missing" ]]; then
            missing="$(sed -n 's/.*file not found: \([^[:space:]]*\).*/\1/p' "$host_log" | tail -1)"
        fi
        if [[ -z "$missing" ]]; then
            cat "$host_log"
            rm -f "$host_log"
            return "$status"
        fi
        printf 'Generating host dependency: %s\n' "$missing"
        rm -f "$host_log"
        make -j1 -f Makefile "$missing" || return $?
    done
    printf 'Too many generated host dependency passes.\n' >&2
    return 2
}

host_build_needed=1
if [[ "$scene_changed" != 1 && "$host_inputs_changed" != 1 && "$needs_clean" != 1 &&
      -s build/windows/pokeemerald.exe && -s build/windows/SDL2.dll ]]; then
    host_build_needed=0
    printf 'Windows host unchanged; reusing existing executable.\n'
fi
if [[ "$host_build_needed" == 1 ]]; then
    if [[ "$needs_clean" == 1 ]]; then
        make -f Makefile_pc WINDOWS=1 clean
    fi
    printf 'Building Windows host with %s jobs...\n' "$jobs"
    build_host_with_generated_inputs
fi

exe="$dst/build/windows/pokeemerald.exe"
dll="$dst/build/windows/SDL2.dll"
speed_overlay="$dst/build/windows/resources/ui/speed_indicator.bmp"
runtime_root="$dst/resources/maps/runtime"
scene_table="$dst/src/data/map_scenes.inc.c"
collision_table="$dst/src/data/map_3d_collision.inc.c"
test -s "$exe"
test -s "$dll"
test -s "$speed_overlay"
test -s "$runtime_root/manifest.json"
test -s "$scene_table"
test -s "$collision_table"

# Copy only the runnable Windows payload back to the source tree. The temp
# names keep an interrupted WSL build from leaving a truncated executable.
mkdir -p "$src/build/windows"
mkdir -p "$src/build/windows/resources/ui"
tmp_exe="$src/build/windows/.pokeemerald.exe.tmp.$$"
tmp_dll="$src/build/windows/.SDL2.dll.tmp.$$"
tmp_speed_overlay="$src/build/windows/resources/ui/.speed_indicator.bmp.tmp.$$"
tmp_scene_table="$src/src/data/.map_scenes.inc.c.tmp.$$"
tmp_collision_table="$src/src/data/.map_3d_collision.inc.c.tmp.$$"
rm -f "$tmp_exe" "$tmp_dll" "$tmp_speed_overlay" "$tmp_scene_table" "$tmp_collision_table"
cp -f "$exe" "$tmp_exe"
cp -f "$dll" "$tmp_dll"
cp -f "$speed_overlay" "$tmp_speed_overlay"
cp -f "$scene_table" "$tmp_scene_table"
cp -f "$collision_table" "$tmp_collision_table"
test -s "$tmp_exe"
test -s "$tmp_dll"
test -s "$tmp_speed_overlay"
test -s "$tmp_scene_table"
test -s "$tmp_collision_table"
if ! cmp -s "$tmp_exe" "$src/build/windows/pokeemerald.exe"; then mv -f "$tmp_exe" "$src/build/windows/pokeemerald.exe"; else rm -f "$tmp_exe"; fi
if ! cmp -s "$tmp_dll" "$src/build/windows/SDL2.dll"; then mv -f "$tmp_dll" "$src/build/windows/SDL2.dll"; else rm -f "$tmp_dll"; fi
if ! cmp -s "$tmp_speed_overlay" "$src/build/windows/resources/ui/speed_indicator.bmp"; then mv -f "$tmp_speed_overlay" "$src/build/windows/resources/ui/speed_indicator.bmp"; else rm -f "$tmp_speed_overlay"; fi
if ! cmp -s "$tmp_scene_table" "$src/src/data/map_scenes.inc.c"; then mv -f "$tmp_scene_table" "$src/src/data/map_scenes.inc.c"; else rm -f "$tmp_scene_table"; fi
if ! cmp -s "$tmp_collision_table" "$src/src/data/map_3d_collision.inc.c"; then mv -f "$tmp_collision_table" "$src/src/data/map_3d_collision.inc.c"; else rm -f "$tmp_collision_table"; fi
# The executable must carry the generated scene manifest, GLB batches, and
# textures it was linked against; a running game must not read mutable source
# assets that a scene rebuild can replace.
mkdir -p "$src/build/windows/resources/maps/runtime"
rsync -a --delete --omit-dir-times "$runtime_root/" "$src/build/windows/resources/maps/runtime/"
test -s "$src/build/windows/resources/maps/runtime/manifest.json"
touch "$dst/.windows-sync-marker"

printf 'Copied the Windows executable, SDL2 runtime, and host UI assets to %s/build/windows\n' "$src"
sha256sum "$src/build/windows/pokeemerald.exe" \
    "$src/build/windows/SDL2.dll" \
    "$src/build/windows/resources/ui/speed_indicator.bmp"
'@

# PowerShell here-strings inherit this file's CRLF checkout. Normalize the
# payload before Bash parses it inside WSL.
$script64 = ConvertTo-Base64 ($bashScript -replace "`r`n", "`n")
$source64 = ConvertTo-Base64 $wslSource
$repo64 = ConvertTo-Base64 $WslRepo
$sync64 = ConvertTo-Base64 $wslSyncFile
# Always provide the eighth positional argument. Bash runs with `set -u`, so
# an empty archive path would otherwise shift the argument list when an
# incremental build reuses the existing WSL mirror.
$archive64 = ConvertTo-Base64 $(if ($wslArchiveFile) { $wslArchiveFile } else { '-' })
$cleanFlag = if ($Clean) { 1 } else { 0 }
$checksumFlag = if ($hasSyncState -and -not $Incremental) { 1 } else { 0 }
$bootstrapFlag = if ($hasSyncState) { 0 } else { 1 }
$incrementalFlag = if ($Incremental) { 1 } else { 0 }
$wslCommand = "printf '%s' $script64 | base64 --decode | bash -s -- $source64 $repo64 $sync64 $Jobs $cleanFlag $checksumFlag $bootstrapFlag $archive64 $incrementalFlag"

& wsl.exe -d $Distro -- bash -lc $wslCommand
$buildExit = $LASTEXITCODE
Remove-Item -LiteralPath $syncFile -Force -ErrorAction SilentlyContinue
if ($archiveFile) {
    Remove-Item -LiteralPath $archiveFile -Force -ErrorAction SilentlyContinue
}
if ($buildExit -ne 0) {
    throw "WSL Windows host build failed with exit code $buildExit."
}

foreach ($artifact in @($exePath, $dllPath, $speedOverlayPath)) {
    if (-not (Test-Path -LiteralPath $artifact -PathType Leaf)) {
        throw "Expected build artifact was not copied back: $artifact"
    }
    $info = Get-Item -LiteralPath $artifact
    if ($info.Length -le 0) {
        throw "Build artifact is empty: $artifact"
    }
}

# Advance sync state only after both build artifacts reached Windows. A failed
# sync/build will therefore retry the same candidate set on the next run.
[IO.File]::WriteAllLines($dirtyFile, [string[]] $currentDirty, [Text.UTF8Encoding]::new($false))
[IO.File]::WriteAllText($headFile, "$currentHead`n", [Text.UTF8Encoding]::new($false))

Write-Host "Windows host build complete: $exePath"
exit 0
