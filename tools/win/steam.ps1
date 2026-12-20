# The VM's Steam offline or online. The Mac and the VM share one Steam account, and Steam lets an account play on one
# machine at a time: a game started in the VM while its Steam is online can log the Mac's client off ("Logged In
# Elsewhere", 2026-11-18). With the VM's network cut and its Steam in offline mode, the VM game ran beside the Mac's
# and the Mac's Steam never noticed (2026-12-20). `uv run tools/ck3.py --win offline | online` does both halves (the
# network card is switched from the Mac with prlctl); this script is the Steam half.
#   steam.ps1            prints "offline" or "online" (what Steam is set to start in) and whether it runs
#   steam.ps1 offline    Steam shut down, set to start offline without asking, started again
#   steam.ps1 online     the same, set to start online (the network must be connected for it to sign in)
# Steam must have signed in once with its password remembered (loginusers.vdf: RememberPassword 1). Steam rewrites
# loginusers.vdf when it exits, so the file is changed only while Steam is down. Offline Steam never patches the game:
# go online only while no CK3 runs on either machine, let it update, then offline again.
param([string]$Mode = "")
$ErrorActionPreference = "Stop"
$steam = (Get-ItemProperty "HKLM:\SOFTWARE\WOW6432Node\Valve\Steam" -ErrorAction SilentlyContinue).InstallPath
if (-not $steam) { $steam = "C:\Program Files (x86)\Steam" }
$exe = Join-Path $steam "steam.exe"
$vdf = Join-Path $steam "config\loginusers.vdf"
function Current { if ((Get-Content -Raw $vdf) -match '"WantsOfflineMode"\s+"1"') { "offline" } else { "online" } }
function Running { [bool](Get-Process steam -ErrorAction SilentlyContinue) }

if ($Mode -eq "") { "{0}; Steam {1}" -f (Current), $(if (Running) { "running" } else { "not running" }); exit 0 }
if ($Mode -notin "offline", "online") { "usage: steam.ps1 [offline | online]"; exit 2 }
if (Get-Process ck3 -ErrorAction SilentlyContinue) { "the game is running: quit it first"; exit 1 }
if ((Get-Content -Raw $vdf) -notmatch '"RememberPassword"\s+"1"') { "Steam has no remembered sign-in: sign in once by hand with Remember my password"; exit 1 }

if (Running) {
  & $exe -shutdown
  $deadline = (Get-Date).AddSeconds(60)
  while ((Running) -and (Get-Date) -lt $deadline) { Start-Sleep 1 }
  if (Running) { "Steam did not shut down within a minute"; exit 1 }
}
$value = if ($Mode -eq "offline") { "1" } else { "0" }
$text = Get-Content -Raw $vdf
$text = $text -replace '("WantsOfflineMode"\s+)"\d"', "`${1}`"$value`"" -replace '("SkipOfflineModeWarning"\s+)"\d"', "`${1}`"$value`""
[IO.File]::WriteAllText($vdf, $text)
Start-Process -FilePath $exe
"Steam set to $(Current) and started"
