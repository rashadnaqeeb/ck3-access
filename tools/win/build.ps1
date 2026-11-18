# Builds the Windows core and loader with clang-cl for x64 (the game is x64, whatever this machine is) and puts them
# where the game loads them from. Run inside Windows, from the repo's folder; from the Mac: `vmps tools/win/build.ps1`.
#   build.ps1            the core, the locale files, and the loader when the game is not running
# The build folder and the install folder are on Windows' own disk (%LOCALAPPDATA%\CK3Access): the repo is on a
# shared folder, which is slow to build in and which the game should not load code from.
# The loader goes into the install folder as ck3access_loader.dll, with ck3access_launch.exe, which starts the game
# with it (tools/win/run.ps1): the game's own folder is not touched.
#   build.ps1 -Proxy     ALSO installs the loader as a proxy version.dll beside ck3.exe, with System32's own
#                        version.dll beside it as version_orig.dll: the way a player's install is meant to work, and
#                        one that did NOT take on this project's Windows-on-ARM machine (src/win/launch.cpp says why)
#   build.ps1 -Remove    deletes those two files from the game's folder
param([switch]$Proxy, [switch]$Remove)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$base = Join-Path $env:LOCALAPPDATA "CK3Access"
$build = Join-Path $base "build"
$dest = if ($env:CK3ACCESS_DIR) { $env:CK3ACCESS_DIR } else { Join-Path $base "dev" }
$steam = (Get-ItemProperty "HKLM:\SOFTWARE\WOW6432Node\Valve\Steam" -ErrorAction SilentlyContinue).InstallPath
if (-not $steam) { $steam = "C:\Program Files (x86)\Steam" }
$bin = Join-Path $steam "steamapps\common\Crusader Kings III\binaries"
if (-not (Test-Path (Join-Path $bin "ck3.exe"))) { throw "ck3.exe not found in $bin" }
$running = [bool](Get-Process ck3 -ErrorAction SilentlyContinue)
if ($Remove) {
  if ($running) { throw "the game is running" }
  Remove-Item -Force -ErrorAction SilentlyContinue (Join-Path $bin "version.dll"), (Join-Path $bin "version_orig.dll")
  "removed the loader from $bin"
  exit 0
}
New-Item -ItemType Directory -Force $build, $dest, (Join-Path $dest "probes") | Out-Null
if (-not (Test-Path (Join-Path $build "build.ninja"))) {
  cmake -S $root -B $build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl `
    -DCMAKE_C_COMPILER_TARGET=x86_64-pc-windows-msvc -DCMAKE_CXX_COMPILER_TARGET=x86_64-pc-windows-msvc | Out-Null
  if ($LASTEXITCODE -ne 0) { throw "cmake could not configure" }
}
$out = cmake --build $build --target ck3access_core ck3access_loader ck3access_launch 2>&1
if ($LASTEXITCODE -ne 0) { $out | Select-String -Pattern "error|warning" -Context 0,4 | Select-Object -First 40; throw "BUILD FAILED" }
$out | Select-String -Pattern "warning" -Context 0,3 | Select-Object -First 20
# Copied to a temporary name and renamed, so the game never sees half a file.
Copy-Item -Force (Join-Path $build "ck3access_core.dll") (Join-Path $dest "ck3access_core.dll.new")
Move-Item -Force (Join-Path $dest "ck3access_core.dll.new") (Join-Path $dest "ck3access_core.dll")
if (Test-Path (Join-Path $dest "locale")) { Remove-Item -Recurse -Force (Join-Path $dest "locale") }
Copy-Item -Recurse (Join-Path $root "locale") (Join-Path $dest "locale")
"built $dest\ck3access_core.dll and locale\"
if ($running) { "loader: the game is running, not replaced (a loaded library cannot be)" }
else {
  Copy-Item -Force (Join-Path $build "version.dll") (Join-Path $dest "ck3access_loader.dll")
  Copy-Item -Force (Join-Path $build "ck3access_launch.exe") (Join-Path $dest "ck3access_launch.exe")
  "built $dest\ck3access_loader.dll and ck3access_launch.exe"
  if ($Proxy) {
    Copy-Item -Force (Join-Path $env:SystemRoot "System32\version.dll") (Join-Path $bin "version_orig.dll")
    Copy-Item -Force (Join-Path $build "version.dll") (Join-Path $bin "version.dll")
    "installed the proxy: $bin\version.dll"
  }
}
