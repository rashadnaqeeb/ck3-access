# Builds the Windows core and loader with clang-cl for x64 (the game is x64, whatever this machine is) and puts them
# where the game loads them from. Run inside Windows, from the repo's folder; from the Mac: `vmps tools/win/build.ps1`.
#   build.ps1            the core, the locale files, the launcher (CK3Access.exe), and the loader when the game is
#                        not running
# The build folder and the install folder are on Windows' own disk (%LOCALAPPDATA%\CK3Access): the repo is on a
# shared folder, which is slow to build in and which the game should not load code from.
# The loader goes into the install folder as ck3access_loader.dll, with ck3access_launch.exe, which starts the game
# with it (tools/win/run.ps1): the game's own folder is not touched.
#   build.ps1 -Proxy     ALSO installs the loader beside ck3.exe as a stand-in winmm.dll, with System32's own
#                        winmm.dll beside it as winmm_orig.dll: a player's install, no launcher needed
#                        (src/win/proxy_exports.h says why winmm and not version)
#   build.ps1 -Remove    deletes those files from the game's folder (and a version.dll stand-in, if one is there)
# Speech: prism.dll goes into the install folder from PRISM_DLL when set, else from build\prism\prism.dll in the
# repo when that exists (x64; the Prism release's own file, never committed here). A screen reader that ships its
# own Prism plugin: put that plugin in the install folder's prism-plugins\.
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
  # Only what an install of ours put there: a stand-in always has its "_orig" twin beside it.
  foreach ($name in "winmm", "version") {
    if (Test-Path (Join-Path $bin "${name}_orig.dll")) { Remove-Item -Force (Join-Path $bin "$name.dll"), (Join-Path $bin "${name}_orig.dll") }
  }
  "removed the loader from $bin"
  exit 0
}
New-Item -ItemType Directory -Force $build, $dest, (Join-Path $dest "probes"), (Join-Path $dest "prism-plugins") | Out-Null
$prism = if ($env:PRISM_DLL) { $env:PRISM_DLL } else { Join-Path $root "build\prism\prism.dll" }
if ((Test-Path $prism) -and -not $running) { Copy-Item -Force $prism (Join-Path $dest "prism.dll") }
if (-not (Test-Path (Join-Path $build "build.ninja"))) {
  cmake -S $root -B $build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl `
    -DCMAKE_C_COMPILER_TARGET=x86_64-pc-windows-msvc -DCMAKE_CXX_COMPILER_TARGET=x86_64-pc-windows-msvc | Out-Null
  if ($LASTEXITCODE -ne 0) { throw "cmake could not configure" }
}
# CMake writes notes to stderr (a new source file gives "-- GLOB mismatch!" as it configures again); under "Stop"
# PowerShell takes the first such line for an error and ends the script, mid-build. The exit code decides.
$ErrorActionPreference = "Continue"
$out = cmake --build $build --target ck3access_core ck3access_loader ck3access_launch ck3access_launcher ck3probe_console 2>&1
$ErrorActionPreference = "Stop"
if ($LASTEXITCODE -ne 0) { $out | Select-String -Pattern "error|warning" -Context 0,4 | Select-Object -First 40; throw "BUILD FAILED" }
$out | Select-String -Pattern "warning" -Context 0,3 | Select-Object -First 20
# Copied to a temporary name and renamed, so the game never sees half a file.
Copy-Item -Force (Join-Path $build "ck3access_core.dll") (Join-Path $dest "ck3access_core.dll.new")
Move-Item -Force (Join-Path $dest "ck3access_core.dll.new") (Join-Path $dest "ck3access_core.dll")
Copy-Item -Force (Join-Path $build "ck3probe_console.dll") (Join-Path $dest "probes\console.dll")
if (Test-Path (Join-Path $dest "locale")) { Remove-Item -Recurse -Force (Join-Path $dest "locale") }
Copy-Item -Recurse (Join-Path $root "locale") (Join-Path $dest "locale")
"built $dest\ck3access_core.dll and locale\" + $(if (Test-Path (Join-Path $dest "prism.dll")) { "; prism.dll is there" } else { "; NO prism.dll: the mod cannot speak" })
if ($running) { "loader: the game is running, not replaced (a loaded library cannot be)" }
else {
  Copy-Item -Force (Join-Path $build "ck3access_loader.dll") (Join-Path $dest "ck3access_loader.dll")
  Copy-Item -Force (Join-Path $build "ck3access_launch.exe") (Join-Path $dest "ck3access_launch.exe")
  "built $dest\ck3access_loader.dll and ck3access_launch.exe"
  # The launcher, beside the loader it starts the game with (it looks for the loader in the folder it is in).
  if (-not (Get-Process CK3Access -ErrorAction SilentlyContinue)) {
    Copy-Item -Force (Join-Path $build "CK3Access.exe") (Join-Path $dest "CK3Access.exe")
    "built $dest\CK3Access.exe"
  } else { "launcher: CK3Access.exe is running, not replaced" }
  if ($Proxy) {
    if ((Test-Path (Join-Path $bin "winmm.dll")) -and -not (Test-Path (Join-Path $bin "winmm_orig.dll"))) { throw "the game's folder has a winmm.dll that is not ours" }
    Copy-Item -Force (Join-Path $env:SystemRoot "System32\winmm.dll") (Join-Path $bin "winmm_orig.dll")
    Copy-Item -Force (Join-Path $build "ck3access_loader.dll") (Join-Path $bin "winmm.dll")
    "installed the stand-in: $bin\winmm.dll"
  }
}
