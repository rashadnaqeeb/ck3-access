# Starts the game directly (not through Steam's launcher) with the mod's dev settings. Steam must be running. From
# the Mac: `vmps tools/win/run.ps1`.
#   run.ps1                 a dev run: the dev server on, the game's sound off and the mod muted; the loader is put
#                           into the game by ck3access_launch.exe (src/win/launch.cpp), the game's folder untouched
#   run.ps1 -Direct         starts ck3.exe itself, so the loader is in it only if the stand-in library is installed
#                           beside it (build.ps1 -Proxy): the test of a player's install
#   run.ps1 -Voice          the game's sound off, the mod SPEAKING (to the screen reader running there)
#   run.ps1 -Play           for a person: sound, and the mod speaking (the dev server still on: a developer's script)
#   run.ps1 -UnknownBuild   the mod is told the game's build is one it does not know (it must turn itself off)
#   run.ps1 -AnyBuild       the mod runs on a build it has not verified (CK3ACCESS_ANY_BUILD; research after a patch)
# Every run is in the game's debug mode, as the Mac's are (tools/mac/run.sh): the console takes every command
# (`ck3.py --win probe console`).
# Every run has a user folder of its own on the VM's disk (-userdir; CK3ACCESS_USER_DIR overrides), never the
# Documents folder the VM shares with the Mac: there the two games would write over each other's logs, settings and
# saves. The walk's save (ck3access_walk, made on the Mac) is copied in from the shared folder when it is newer.
# Before a run beside the Mac's game: `uv run tools/ck3.py --win offline` (Steam allows one machine at a time).
param([switch]$Play, [switch]$Direct, [switch]$Voice, [switch]$UnknownBuild, [switch]$AnyBuild)
$ErrorActionPreference = "Stop"
if (Get-Process ck3 -ErrorAction SilentlyContinue) { "the game is already running"; exit 1 }
$steam = (Get-ItemProperty "HKLM:\SOFTWARE\WOW6432Node\Valve\Steam" -ErrorAction SilentlyContinue).InstallPath
if (-not $steam) { $steam = "C:\Program Files (x86)\Steam" }
$bin = Join-Path $steam "steamapps\common\Crusader Kings III\binaries"
$env:CK3ACCESS_DEV = "1"
if (-not $Play) { $env:CK3ACCESS_MUTE = "1" }
if ($Voice) { $env:CK3ACCESS_VOICE = "1" }
if ($UnknownBuild) { $env:CK3ACCESS_TEST_UNKNOWN_BUILD = "1" }
if ($AnyBuild) { $env:CK3ACCESS_ANY_BUILD = "1" }
# -dx11: the game takes its renderer from pdx_settings.txt in the user folder; when that folder was the one shared
# with the Mac, the Mac's "Vulkan" there crashed the Windows game before its first frame (2026-11-18), and a
# CK3ACCESS_USER_DIR may point there again. The command line overrides the file.
$user = if ($env:CK3ACCESS_USER_DIR) { $env:CK3ACCESS_USER_DIR } else { Join-Path $env:LOCALAPPDATA "CK3Access\userdir" }
$saves = Join-Path $user "save games"
New-Item -ItemType Directory -Force $saves | Out-Null
$walk = Join-Path $env:USERPROFILE "Documents\Paradox Interactive\Crusader Kings III\save games\ck3access_walk.ck3"
$copy = Join-Path $saves "ck3access_walk.ck3"
if ((Test-Path $walk) -and (-not (Test-Path $copy) -or (Get-Item $walk).LastWriteTime -gt (Get-Item $copy).LastWriteTime)) { Copy-Item -Force $walk $copy }
$gameArgs = "-gdpr-compliant", "-debug_mode", "-suppress_error_log", "-dx11", "-userdir=$user"
$dest = if ($env:CK3ACCESS_DIR) { $env:CK3ACCESS_DIR } else { Join-Path $env:LOCALAPPDATA "CK3Access\dev" }
if ($Direct) { Start-Process -FilePath (Join-Path $bin "ck3.exe") -ArgumentList $gameArgs -WorkingDirectory $bin; "started ck3.exe directly" }
else { & (Join-Path $dest "ck3access_launch.exe") (Join-Path $bin "ck3.exe") (Join-Path $dest "ck3access_loader.dll") @gameArgs }
