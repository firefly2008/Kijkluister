# Bijwerken vanaf de laatste openbare versie (Kijkluister, tot 4.34) naar deze installer (Mirasono):
# instellingen, snelkoppelingen, automatisch starten en de updater moeten het blijven doen.
param([string]$Setup)
$ErrorActionPreference = 'Stop'
$old = "$env:RUNNER_TEMP\vorige"; New-Item -ItemType Directory -Force $old | Out-Null
gh release download -R firefly2008/kijkluister-releases -p '*-x64-setup.exe' -D $old --clobber
if ($LASTEXITCODE -ne 0) { throw 'Vorige versie ophalen mislukt' }
$oldSetup = (Get-ChildItem $old\*-x64-setup.exe | Select-Object -First 1).FullName
$quiet = '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/CLOSEAPPLICATIONS'
$p = Start-Process $oldSetup -ArgumentList ($quiet + '/TASKS="desktopicon,autostart"') -Wait -PassThru
if ($p.ExitCode -ne 0) { throw "Vorige versie installeren mislukt ($($p.ExitCode))" }
$desk = [Environment]::GetFolderPath('CommonDesktopDirectory'); $own = [Environment]::GetFolderPath('Desktop')
$start = [Environment]::GetFolderPath('Startup'); $menu = [Environment]::GetFolderPath('CommonPrograms')
$exe = "$env:ProgramFiles\Kijkluister\Kijkluister.exe"
$before = (Test-Path "$desk\Kijkluister.lnk"), (Test-Path "$start\Kijkluister.lnk"), (Test-Path $exe)
"Vorige versie: $([IO.Path]::GetFileName($oldSetup)), snelkoppelingen en exe: $before"
# Een zelfgemaakte snelkoppeling op het eigen bureaublad, en instellingen
foreach ($n in 'Kijkluister', 'Mirasono') { if (Test-Path "$desk\$n.lnk") { Copy-Item "$desk\$n.lnk" "$own\$n.lnk" } }
$data = "$env:LOCALAPPDATA\Kijkluister"; New-Item -ItemType Directory -Force $data | Out-Null
"bijwerktest" | Set-Content "$data\bijwerktest.txt"
# Precies zoals kijkluister-update.ps1 van de vorige versie het doet
$p = Start-Process $Setup -ArgumentList $quiet -Wait -PassThru
if ($p.ExitCode -ne 0) { throw "Bijwerken mislukt ($($p.ExitCode))" }
$wrong = @()
if (-not (Test-Path $exe)) { $wrong += "$exe ontbreekt (de vorige updater start die)" }
# Is het echt het nieuwe bestand (en niet blijven staan omdat het in gebruik was)?
if (Test-Path dist\Kijkluister.exe) {
  "Naam in dist: '$((Get-Item dist\Kijkluister.exe).VersionInfo.FileDescription)'; geinstalleerd: '$((Get-Item $exe).VersionInfo.FileDescription)'"
  if ((Get-FileHash $exe).Hash -ne (Get-FileHash dist\Kijkluister.exe).Hash) { $wrong += 'exe is niet vervangen' }
}
if ((Get-Item $exe).VersionInfo.FileDescription -ne 'Mirasono') { $wrong += 'exe heet in Windows niet Mirasono' }
if (-not (Test-Path "$data\bijwerktest.txt")) { $wrong += 'instellingenmap weg' }
Remove-Item "$data\bijwerktest.txt" -ErrorAction SilentlyContinue
$shell = New-Object -ComObject WScript.Shell
foreach ($link in "$desk\Mirasono.lnk", "$own\Mirasono.lnk", "$start\Mirasono.lnk", "$menu\Mirasono\Mirasono.lnk") {
  if (-not (Test-Path $link)) { $wrong += "$link ontbreekt"; continue }
  $target = $shell.CreateShortcut($link).TargetPath
  if ($target -ne $exe) { $wrong += "$link wijst naar $target" }
}
foreach ($link in "$desk\Kijkluister.lnk", "$own\Kijkluister.lnk", "$start\Kijkluister.lnk", "$menu\Kijkluister") {
  if (Test-Path $link) { $wrong += "$link staat er nog" }
}
$entries = @(Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*' | Where-Object { $_.DisplayName -match 'Kijkluister|Mirasono' })
if ($entries.Count -ne 1 -or $entries[0].DisplayName -notlike 'Mirasono*') { $wrong += "Apps in Windows: $($entries.DisplayName -join ', ')" }
schtasks /Query /TN 'Kijkluister bijwerken' | Out-Null
if ($LASTEXITCODE -ne 0) { $wrong += 'taak voor bijwerken ontbreekt' }
# Opruimen: de rooktest hierna begint met een schone pc (zonder instellingenmap)
$un = Start-Process "$env:ProgramFiles\Kijkluister\unins000.exe" -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART' -Wait -PassThru
Start-Sleep 5
if ($un.ExitCode -ne 0 -or (Test-Path $exe)) { $wrong += "verwijderen mislukt ($($un.ExitCode))" }
foreach ($link in "$desk\Mirasono.lnk", "$own\Mirasono.lnk", "$start\Mirasono.lnk", "$menu\Mirasono\Mirasono.lnk") {
  if (Test-Path $link) { $wrong += "$link blijft achter na verwijderen" }
}
if ($env:GITHUB_ACTIONS) { Remove-Item -Recurse -Force $data -ErrorAction SilentlyContinue }
if ($wrong) { throw "Bijwerken vanaf Kijkluister: $($wrong -join '; ')" }
'Bijwerken van Kijkluister naar Mirasono: goed'
