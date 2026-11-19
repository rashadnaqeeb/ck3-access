# Takes hold of the running game and says HOW it ended: its exit code, whether Paradox's crash reporter came up, and
# what Windows' event log recorded. Start it BEFORE the game is told to quit (`ck3.py --win quit` does): a process's
# exit code can only be asked for through a handle taken while it lived, and a crash at exit leaves no window (on
# 2026-11-19 the game died of heap corruption, 0xc0000374, and was first taken to have quit cleanly).
#   ended.ps1 [-Seconds 120]     waits that long for the game to end
# A crash reporter it finds is closed after it is reported, so the next start is not taken for a crash.
param([int]$Seconds = 120)
$p = Get-Process ck3 -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $p) { "the game is not running"; exit 1 }
$null = $p.Handle
if (-not $p.WaitForExit($Seconds * 1000)) { "STILL RUNNING after $Seconds s: pid $($p.Id), responding $($p.Responding)"; exit 2 }
"ended at {0}: exit code {1} (0x{1:x})" -f (Get-Date -Format HH:mm:ss), $p.ExitCode
Start-Sleep 5
$reporter = Get-Process CrashReporter -ErrorAction SilentlyContinue
"Paradox's crash reporter came up: " + [bool]$reporter
Get-WinEvent -FilterHashtable @{LogName='Application'; ProviderName='Application Error'; StartTime=(Get-Date).AddSeconds(-45)} -MaxEvents 3 -ErrorAction SilentlyContinue |
  Where-Object { $_.Message -like "*ck3.exe*" } |
  ForEach-Object { "event log, " + $_.TimeCreated.ToString("HH:mm:ss") + ": " + (($_.Message -split "`n" | Select-Object -First 4 | ForEach-Object { $_.Trim() }) -join " | ") }
if ($reporter) { $reporter | Stop-Process -Force }
exit $(if ($p.ExitCode -eq 0 -and -not $reporter) { 0 } else { 3 })
