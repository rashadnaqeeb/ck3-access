# Copies the installed game's program file, and what identifies its build, out of the VM to the repo's
# build\windows-new\ (on the Mac: build/windows-new/), for the Mac's tools to read. After a game patch this is the
# first step; `uv run tools/win_rows.py port build/windows-new/ck3.exe --write` is the second, and it files the
# folders (the old build's goes to build/windows-<its Steam build>/, this one becomes build/windows/).
# From the Mac: `vmps tools/win/copy_exe.ps1`. Nothing of the game is changed; nothing here is ever committed.
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$steam = (Get-ItemProperty "HKLM:\SOFTWARE\WOW6432Node\Valve\Steam" -ErrorAction SilentlyContinue).InstallPath
if (-not $steam) { $steam = "C:\Program Files (x86)\Steam" }
$game = Join-Path $steam "steamapps\common\Crusader Kings III"
$dest = Join-Path $root "build\windows-new"
if (Test-Path $dest) { throw "$dest exists already: file it or remove it first" }
New-Item -ItemType Directory -Force $dest | Out-Null
Copy-Item -Force (Join-Path $game "binaries\ck3.exe"), (Join-Path $game "binaries\checksum.txt") $dest
foreach ($name in "titus_rev.txt", "clausewitz_rev.txt", "titus_branch.txt", "clausewitz_branch.txt") { Copy-Item -Force (Join-Path $game $name) $dest -ErrorAction SilentlyContinue }
$manifest = Get-Content (Join-Path $steam "steamapps\appmanifest_1158310.acf") -Raw
if ($manifest -match '"buildid"\s+"(\d+)"') { Set-Content -Path (Join-Path $dest "steam_build.txt") -Value $Matches[1] -NoNewline; "Steam build $($Matches[1])" }
if ($manifest -match '"StateFlags"\s+"(\d+)"' -and $Matches[1] -ne "4") { "NOTE: Steam says the install is not settled (StateFlags $($Matches[1])): an update may be waiting, and this exe may be about to be replaced" }
"copied to $dest"
