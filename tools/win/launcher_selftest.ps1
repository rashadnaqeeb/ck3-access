# The launcher's self-test, the Windows half: runs CK3Access.exe --selftest in a made-up world and prints the
# transcript into -Transcript. Called by `uv run tools/launcher_selftest.py --win` on the Mac, which made the world and checks the
# result; not meant to be run by hand.
param([string]$Game, [string]$User, [string]$Workshop, [string]$Install, [string]$Locale, [string]$Steps,
      [string]$Transcript, [string]$Exe, [switch]$Live)
$ErrorActionPreference = "Stop"
if (-not $Exe) { $Exe = Join-Path (Join-Path $env:LOCALAPPDATA "CK3Access") "dev\CK3Access.exe" }
if (-not (Test-Path $Exe)) { throw "$Exe is not built: tools/win/build.ps1" }
# The transcript is UTF-8 in a file the Mac reads (the console between the two does not carry every character).
$transcript = $Transcript
Remove-Item -Force $transcript -ErrorAction SilentlyContinue
$env:CK3ACCESS_LAUNCHER_GAME_DIR = $Game
$env:CK3ACCESS_LAUNCHER_USER_DIR = $User
$env:CK3ACCESS_LAUNCHER_WORKSHOP_DIR = $Workshop
$env:CK3ACCESS_DIR = $Install
$env:CK3ACCESS_LOCALE_DIR = $Locale
$env:CK3ACCESS_LAUNCHER_TRANSCRIPT = $transcript
# -Live: Play really starts the game, a developer's run of it (muted, the dev server on, -dx11 for this VM).
if ($Live) {
  $env:CK3ACCESS_LAUNCHER_START = "1"; $env:CK3ACCESS_DEV = "1"; $env:CK3ACCESS_MUTE = "1"
  $env:CK3ACCESS_LAUNCHER_GAME_ARGS = "-dx11"
}
$p = Start-Process -FilePath $Exe -ArgumentList "--selftest", $Steps -PassThru
if (-not $p.WaitForExit(150000)) { $p.Kill(); "TIMED OUT" }
exit $p.ExitCode
