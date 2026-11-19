# Lists the libraries the game maps as it starts, in order, with their paths, then ends the game: which copy of a
# library it took, and what had loaded it by then (tools/win/loads.cpp says what this was written to find out).
# From the Mac: `vmps tools/win/loads.ps1`. The game is started directly, silent, and killed after -Seconds.
#   loads.ps1 [-Seconds 25] [-Filter "version|winmm|apphelp|AcGenral"]     -Filter "" prints every library
param([int]$Seconds = 25, [string]$Filter = "")
if (Get-Process ck3 -ErrorAction SilentlyContinue) { "the game is already running"; exit 1 }
$work = Join-Path $env:LOCALAPPDATA "CK3Access\build"
New-Item -ItemType Directory -Force $work | Out-Null
$ErrorActionPreference = "Continue"
$out = & clang-cl --target=x86_64-pc-windows-msvc /nologo /EHsc /O1 /Fe:"$work\loads.exe" /Fo:"$work\loads.obj" (Join-Path $PSScriptRoot "loads.cpp") 2>&1
if ($LASTEXITCODE -ne 0) { $out | Out-String; exit 1 }
$steam = (Get-ItemProperty "HKLM:\SOFTWARE\WOW6432Node\Valve\Steam" -ErrorAction SilentlyContinue).InstallPath
if (-not $steam) { $steam = "C:\Program Files (x86)\Steam" }
$bin = Join-Path $steam "steamapps\common\Crusader Kings III\binaries"
$env:CK3ACCESS_MUTE = "1"
# Every line is read to the end before any is dropped: cutting the output short ends loads.exe, and the game with it.
$lines = @(& "$work\loads.exe" $Seconds (Join-Path $bin "ck3.exe") -gdpr-compliant -dx11)
if ($Filter) { $lines | Where-Object { $_ -match $Filter -or $_ -notmatch " LOAD " } } else { $lines }
