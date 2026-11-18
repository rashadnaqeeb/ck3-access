# Starts the game directly (no launcher) with the mod's dev settings. Steam must be running. From the Mac:
# `vmps tools/win/run.ps1`. The loader is put into the game by ck3access_launch.exe (src/win/launch.cpp).
#   run.ps1          a dev run: the dev server on, the game's sound off and the mod muted
#   run.ps1 -Play    for a person: sound, and the mod speaking (the dev server still on: this script is a developer's)
param([switch]$Play)
$ErrorActionPreference = "Stop"
if (Get-Process ck3 -ErrorAction SilentlyContinue) { "the game is already running"; exit 1 }
$steam = (Get-ItemProperty "HKLM:\SOFTWARE\WOW6432Node\Valve\Steam" -ErrorAction SilentlyContinue).InstallPath
if (-not $steam) { $steam = "C:\Program Files (x86)\Steam" }
$bin = Join-Path $steam "steamapps\common\Crusader Kings III\binaries"
$env:CK3ACCESS_DEV = "1"
if (-not $Play) { $env:CK3ACCESS_MUTE = "1" }
# -dx11: the game takes its renderer from pdx_settings.txt in the user folder, and on this machine that folder is
# shared with the Mac, whose game writes "Vulkan" there. The Windows game then asks for a Vulkan this VM does not
# have and crashes before its first frame (seen 2026-11-18). The command line overrides the file.
$dest = if ($env:CK3ACCESS_DIR) { $env:CK3ACCESS_DIR } else { Join-Path $env:LOCALAPPDATA "CK3Access\dev" }
& (Join-Path $dest "ck3access_launch.exe") (Join-Path $bin "ck3.exe") (Join-Path $dest "ck3access_loader.dll") -gdpr-compliant -dx11
