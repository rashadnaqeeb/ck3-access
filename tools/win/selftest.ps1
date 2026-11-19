# Runs the real Windows loader and the real core WITHOUT the game (the twin of tools/mac/selftest.sh): they are put
# into a tiny stand-in program named ck3.exe that owns one window and pumps messages. Checks the start, the tick,
# a reload, a failing core restarted, the loader giving up, the dev server refusing a request without its header
# and staying off in a player's run, and a clean exit with the core loaded. Nothing is spoken: the scratch install
# folder has no Prism library. The stand-in is not a build of the game, so the core has no binding and reads
# nothing; what is tested is the loader and the core's own life.
# Run inside Windows from the repo's folder; from the Mac: `vmps tools/win/selftest.ps1`. Refuses while a ck3.exe runs.
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
if (Get-Process ck3 -ErrorAction SilentlyContinue) { "a process named ck3 is running; not starting the self-test"; exit 1 }
$work = Join-Path $env:TEMP ("ck3access-selftest-" + [Guid]::NewGuid().ToString("N").Substring(0, 8))
$install = Join-Path $work "install"
New-Item -ItemType Directory -Force $work | Out-Null
$fail = 0
try {
  $env:CK3ACCESS_DIR = $install
  $env:PRISM_DLL = Join-Path $work "no-such-prism.dll"      # no speech library in the scratch install
  $out = & (Join-Path $PSScriptRoot "build.ps1") 2>&1
  if ($LASTEXITCODE -ne 0 -or -not (Test-Path (Join-Path $install "ck3access_loader.dll"))) { $out; throw "the build failed" }
  Set-Content -Path (Join-Path $work "stand_in.cpp") -Value @'
#include <windows.h>
#include <cstring>
#pragma comment(lib, "user32.lib")
// One window, shown without taking the keyboard (a screen reader says nothing about it), and a message pump. It
// leaves through main's return, as a program that quits normally does, when the file named "quit" appears beside it.
// A WINDOWS program, as the game is, and not a console one: Windows hands a console program its starter's output
// pipe, and the script that started it then waits on that pipe for as long as the program lives.
#pragma comment(linker, "/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup")
static char g_quit[MAX_PATH];
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
  if (m == WM_TIMER && GetFileAttributesA(g_quit) != INVALID_FILE_ATTRIBUTES) { PostQuitMessage(0); return 0; }
  return DefWindowProcA(w, m, a, b);
}
int main() {
  GetModuleFileNameA(nullptr, g_quit, sizeof g_quit);
  *(strrchr(g_quit, '\\') + 1) = 0;
  strcat_s(g_quit, "quit");
  WNDCLASSA c{};
  c.lpfnWndProc = proc;
  c.hInstance = GetModuleHandleA(nullptr);
  c.lpszClassName = "ck3access_stand_in";
  RegisterClassA(&c);
  HWND w = CreateWindowExA(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, c.lpszClassName, "", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, c.hInstance, nullptr);
  ShowWindow(w, SW_SHOWNOACTIVATE);
  SetTimer(w, 1, 100, nullptr);
  MSG msg;
  while (GetMessageA(&msg, nullptr, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageA(&msg); }
  return 0;
}
'@
  $stand = Join-Path $work "ck3.exe"
  $ErrorActionPreference = "Continue"
  $out = & clang-cl --target=x86_64-pc-windows-msvc /nologo /EHsc /O1 /Fe:"$stand" /Fo:"$work\stand_in.obj" (Join-Path $work "stand_in.cpp") 2>&1
  $ErrorActionPreference = "Stop"
  if (-not (Test-Path $stand)) { $out | Out-String; throw "the stand-in did not compile" }

  function Get-Dev($path, [switch]$NoHeader) {
    $headers = if ($NoHeader) { @() } else { @("-H", "X-CK3Access: dev") }
    (& curl.exe -s --max-time 30 @headers "http://127.0.0.1:8772$path" 2>$null) -join "`n"
  }
  function Check($label, $text, $want) {
    if ("$text".Contains($want)) { "ok    $label" }
    else { "FAIL  $label`: wanted '$want', got:"; "$text" -split "`n" | ForEach-Object { "        $_" }; $script:fail = 1 }
  }
  # Asks until the answer has the wanted text, for as long as a slow machine may need.
  function Wait-For($path, $want, $seconds = 15) {
    $answer = ""
    for ($i = 0; $i -lt $seconds * 5; $i++) { $answer = Get-Dev $path; if ($answer.Contains($want)) { break }; Start-Sleep -Milliseconds 200 }
    $answer
  }
  function Start-StandIn([switch]$Dev) {
    Remove-Item -Force (Join-Path $work "quit") -ErrorAction SilentlyContinue
    if ($Dev) { $env:CK3ACCESS_DEV = "1" } else { Remove-Item Env:CK3ACCESS_DEV -ErrorAction SilentlyContinue }
    $env:CK3ACCESS_ANY_BUILD = "1"      # the stand-in is no build of the game the core knows: run anyway
    & (Join-Path $install "ck3access_launch.exe") $stand (Join-Path $install "ck3access_loader.dll") | Out-Null
    $started = Get-Process ck3
    $null = $started.Handle      # held from now on: without it the exit code cannot be asked for once the program is gone
    $started
  }
  function Stop-StandIn($process) {
    New-Item -ItemType File -Force (Join-Path $work "quit") | Out-Null
    if (-not $process.WaitForExit(15000)) { $process.Kill(); return "did not exit" }
    "exit code {0} (0x{0:x})" -f $process.ExitCode
  }
  $log = Join-Path $install "loader.log"

  $process = Start-StandIn -Dev
  Check "the loader is in and ticking"            (Wait-For "/health" "indexed 1") "indexed 1"
  Check "a request without the header is refused" (Get-Dev "/core?cmd=key&arg=enter" -NoHeader) "refused"
  Check "core started on the first tick"          (Wait-For "/core" "core running, load 1") "core running, load 1"
  $status = Get-Dev "/core?cmd=status"
  Check "no speech library, said so"              (Wait-For "/core?cmd=status" "no speech") "no speech"
  Check "start line recorded"                     (Get-Dev "/core?cmd=spoken") "0: CK3 Access loaded"
  $t1 = [int]((Get-Dev "/health") -split "`n" | Where-Object { $_ -like "ticks *" } | ForEach-Object { $_.Substring(6) })
  Start-Sleep -Milliseconds 1000
  $t2 = [int]((Get-Dev "/health") -split "`n" | Where-Object { $_ -like "ticks *" } | ForEach-Object { $_.Substring(6) })
  if ($t2 -gt $t1 + 10) { "ok    ticking ($($t2 - $t1) ticks in about a second)" } else { "FAIL  ticking: $t1 then $t2"; $fail = 1 }
  Check "reload replaces the core"                (Get-Dev "/reload") "core running, load 2"
  Check "the new core starts fresh"               (Get-Dev "/core?cmd=spoken") "cursor: 1"
  Check "an unknown command is refused"           (Get-Dev "/core?cmd=nonsense") "unknown command"
  # A core that fails in its tick is stopped at once, started afresh a moment later with a line that says so; the
  # third failure is the last, and only a reload starts it again.
  Get-Dev "/core?cmd=fail&arg=throw" | Out-Null
  Check "a throwing tick turns the core off"      (Wait-For "/core" "THREW" 5) "THREW: failing on request"
  Check "and the failed core was stopped"         (Get-Content $log -Raw) "core: stopped"
  Check "the loader restarted it"                 (Wait-For "/core" "core running, load 3") "core running, load 3 (restarted after: tick THREW"
  Check "and the new core says so"                (Get-Dev "/core?cmd=spoken") "0: CK3 Access ran into a problem"
  Get-Dev "/core?cmd=fail&arg=fault" | Out-Null
  Check "a faulting tick is contained"            (Wait-For "/core" "FAULTED" 5) "FAULTED"
  Check "restarted after a fault"                 (Wait-For "/core" "core running, load 4") "core running, load 4"
  Get-Dev "/core?cmd=fail&arg=throw" | Out-Null
  Check "the third failure: the loader gives up"  (Wait-For "/core?cmd=status" "THE LOADER GAVE UP") "THE LOADER GAVE UP"
  Check "and the last core says so"               (Get-Dev "/core?cmd=spoken") "0: CK3 Access has stopped"
  Check "a reload starts it again"                (Get-Dev "/reload") "core running, load 6"
  Check "as a working core"                       (Get-Dev "/core?cmd=spoken") "0: CK3 Access loaded"
  Check "the host is still alive"                 (Get-Dev "/health") "indexed 1"
  # Leaving with the core loaded and its threads running must be a clean exit.
  Check "a normal quit with the core loaded exits cleanly" (Stop-StandIn $process) "exit code 0 "

  # A player's run: no CK3ACCESS_DEV, so nothing listens, and the core is loaded and ticked all the same.
  Set-Content -Path $log -Value ""
  $process = Start-StandIn
  for ($i = 0; $i -lt 75 -and -not ((Get-Content $log -Raw) -match "core: running"); $i++) { Start-Sleep -Milliseconds 200 }
  $text = Get-Content $log -Raw
  Check "without CK3ACCESS_DEV the core still runs" $text "core: running, load 1"
  Check "and the dev server is off"               $text "server: off"
  if ((& curl.exe -s --max-time 3 -H "X-CK3Access: dev" "http://127.0.0.1:8772/health" 2>$null)) { "FAIL  something answers on the dev port"; $fail = 1 } else { "ok    nothing listens on the dev port" }
  Check "and it quits cleanly too"                (Stop-StandIn $process) "exit code 0 "
  if ($fail) { "--- loader.log"; Get-Content $log }
}
finally {
  Get-Process ck3 -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$work*" } | Stop-Process -Force
  Start-Sleep -Milliseconds 300
  Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
}
exit $fail
