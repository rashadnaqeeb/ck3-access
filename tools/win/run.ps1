# Starts the game directly (not through Steam's launcher) with the mod's dev settings. Steam must be running. From
# the Mac: `vmps tools/win/run.ps1`.
#   run.ps1                 a dev run: the dev server on, the game's sound off and the mod muted; the loader is put
#                           into the game by ck3access_launch.exe (src/win/launch.cpp), the game's folder untouched
#   run.ps1 -Direct         starts ck3.exe itself, so the loader is in it only if the stand-in library is installed
#                           beside it (build.ps1 -Proxy): the test of a player's install
#   run.ps1 -Voice          the game's sound off, the mod SPEAKING (to the screen reader running there)
#   run.ps1 -Play           for a person: sound, and the mod speaking (the dev server still on: a developer's script)
#   run.ps1 -UnknownBuild   the mod is told the game's build is one it does not know (it must turn itself off)
# Every run is in the game's debug mode, as the Mac's are (tools/mac/run.sh): the console takes every command
# (`ck3.py --win probe console`).
param([switch]$Play, [switch]$Direct, [switch]$Voice, [switch]$UnknownBuild)
$ErrorActionPreference = "Stop"
if (Get-Process ck3 -ErrorAction SilentlyContinue) { "the game is already running"; exit 1 }
$steam = (Get-ItemProperty "HKLM:\SOFTWARE\WOW6432Node\Valve\Steam" -ErrorAction SilentlyContinue).InstallPath
if (-not $steam) { $steam = "C:\Program Files (x86)\Steam" }
$bin = Join-Path $steam "steamapps\common\Crusader Kings III\binaries"
$env:CK3ACCESS_DEV = "1"
if (-not $Play) { $env:CK3ACCESS_MUTE = "1" }
if ($Voice) { $env:CK3ACCESS_VOICE = "1" }
if ($UnknownBuild) { $env:CK3ACCESS_TEST_UNKNOWN_BUILD = "1" }
# -dx11: the game takes its renderer from pdx_settings.txt in the user folder, and on this machine that folder is
# shared with the Mac, whose game writes "Vulkan" there. The Windows game then asks for a Vulkan this VM does not
# have and crashes before its first frame (seen 2026-11-18). The command line overrides the file.
$dest = if ($env:CK3ACCESS_DIR) { $env:CK3ACCESS_DIR } else { Join-Path $env:LOCALAPPDATA "CK3Access\dev" }
if ($Direct) { Start-Process -FilePath (Join-Path $bin "ck3.exe") -ArgumentList "-gdpr-compliant", "-debug_mode", "-suppress_error_log", "-dx11" -WorkingDirectory $bin; "started ck3.exe directly" }
else { & (Join-Path $dest "ck3access_launch.exe") (Join-Path $bin "ck3.exe") (Join-Path $dest "ck3access_loader.dll") -gdpr-compliant -debug_mode -suppress_error_log -dx11 }
