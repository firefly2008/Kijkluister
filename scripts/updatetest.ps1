# Bijwerken vanaf oudere openbare versies naar deze installer: programmamap en instellingen verhuizen van Kijkluister
# naar Mirasono (4.38), en instellingen, snelkoppelingen, automatisch starten en de updater moeten het blijven doen.
# Rondes: de laatste met de oude naam (4.32), daarna terug naar die versie en weer bijwerken, en de nieuwste openbare.
param([string]$Setup)
$ErrorActionPreference = 'Stop'
$quiet = '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/CLOSEAPPLICATIONS'
$desk = [Environment]::GetFolderPath('CommonDesktopDirectory'); $own = [Environment]::GetFolderPath('Desktop')
$start = [Environment]::GetFolderPath('Startup'); $menu = [Environment]::GetFolderPath('CommonPrograms')
$pins = "$env:APPDATA\Microsoft\Internet Explorer\Quick Launch\User Pinned\TaskBar"
$oldApp = "$env:ProgramFiles\Kijkluister"; $oldExe = "$oldApp\Kijkluister.exe"
$app = "$env:ProgramFiles\Mirasono"; $exe = "$app\Mirasono.exe"
$oldData = "$env:LOCALAPPDATA\Kijkluister"; $data = "$env:LOCALAPPDATA\Mirasono"
$run = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
$shell = New-Object -ComObject WScript.Shell
$script:wrong = @()
function Check($ok, $text) { if (-not $ok) { $script:wrong += "$script:round`: $text"; "FOUT $script:round`: $text" } }
function Install($file, $extra) {
  $p = Start-Process $file -ArgumentList ($quiet + $extra) -Wait -PassThru
  if ($p.ExitCode -ne 0) { throw "$([IO.Path]::GetFileName($file)) installeren mislukt ($($p.ExitCode))" }
}
function Get-Old($tag) {
  $dir = "$env:RUNNER_TEMP\vorige-$tag"; New-Item -ItemType Directory -Force $dir | Out-Null
  $which = @(); if ($tag -ne 'nieuwste') { $which += $tag }   # leeg = de nieuwste
  gh release download @which -R firefly2008/kijkluister-releases -p '*-x64-setup.exe' -D $dir --clobber
  if ($LASTEXITCODE -ne 0) { throw "Versie $tag ophalen mislukt" }
  (Get-ChildItem $dir\*-x64-setup.exe | Select-Object -First 1).FullName
}
function Stop-App { Get-Process Mirasono, Kijkluister -ErrorAction SilentlyContinue | Stop-Process -Force; Start-Sleep 2 }
function Is-Link($path) { $i = Get-Item $path -Force -ErrorAction SilentlyContinue; $i -and $i.LinkType -eq 'Junction' }
# Bijwerken zoals kijkluister-update.ps1 van de oude versie: installer vanuit de oude map, daarna het oude pad starten
function Update-App {
  $work = if (Test-Path $oldExe) { $oldApp } else { $app }
  $first = Join-Path $work ([IO.Path]::GetFileName($(if ($work -eq $oldApp) { $oldExe } else { $exe })))
  New-Item -ItemType Directory -Force "$work\update" | Out-Null
  Copy-Item $Setup "$work\update\Kijkluister-setup.exe" -Force
  Install "$work\update\Kijkluister-setup.exe" @()
  Check (Test-Path $first) "$first ontbreekt (de vorige updater start die)"
  Start-Process explorer.exe -ArgumentList "`"$first`""
  for ($i = 0; $i -lt 50; $i++) {
    Start-Sleep 1
    if ((Test-Path "$data\kijkluister.log") -and -not (Test-Path $oldApp)) { break }
  }
  "Na $i s: programma $(@(Get-Process Mirasono -ErrorAction SilentlyContinue).Count) processen, oude map weg $(-not (Test-Path $oldApp))"
  Check (@(Get-Process Mirasono -ErrorAction SilentlyContinue).Count -gt 0) 'Mirasono start niet na het bijwerken'
  Stop-App
  Get-Content "$data\kijkluister.log" -ErrorAction SilentlyContinue | Select-String 'main\(\) reached|Relocate|Update'
  if (Test-Path "$app\update\update.log") { Get-Content "$app\update\update.log" }
}
function Check-Moved {
  Check (Test-Path $exe) "$exe ontbreekt"
  if (Test-Path dist\Mirasono.exe) { Check ((Get-FileHash $exe).Hash -eq (Get-FileHash dist\Mirasono.exe).Hash) 'exe is niet vervangen' }
  Check ((Get-Item $exe -ErrorAction SilentlyContinue).VersionInfo.FileDescription -eq 'Mirasono') 'exe heet in Windows niet Mirasono'
  Check (-not (Test-Path $oldApp)) 'oude programmamap staat er nog'
  # Instellingen: verhuisd, compleet, en na een verhuizing werken de oude paden nog
  Check ((Test-Path $data) -and -not (Is-Link $data)) 'map Mirasono met instellingen ontbreekt'
  if ($folder -eq $oldData) {
    Check (Is-Link $oldData) 'koppeling op de oude plek ontbreekt'
    Check (Test-Path "$oldData\backgrounds\bijwerktest.txt") 'oud pad werkt niet meer'
  } else {
    # Vanaf 4.38 beginnen de instellingen al in de map Mirasono: er valt niets te verhuizen, en de oude map komt niet terug
    Check (-not (Test-Path $oldData)) 'oude map met instellingen is teruggekomen'
  }
  Check ((Get-Content "$data\backgrounds\bijwerktest.txt" -ErrorAction SilentlyContinue) -eq 'bijwerktest') 'bestand uit de instellingenmap weg'
  Check ([bool](Select-String -Path "$data\settings.ini" -Pattern 'bijwerktest=behouden' -SimpleMatch -Quiet -ErrorAction SilentlyContinue)) 'instelling kwijt'
  foreach ($link in "$desk\Mirasono.lnk", "$own\Mirasono.lnk", "$start\Mirasono.lnk", "$pins\Mijn tv.lnk", "$menu\Mirasono\Mirasono.lnk") {
    if (-not (Test-Path $link)) { Check $false "$link ontbreekt"; continue }
    $target = $shell.CreateShortcut($link).TargetPath
    Check ($target -eq $exe) "$link wijst naar $target"
  }
  foreach ($link in "$desk\Kijkluister.lnk", "$own\Kijkluister.lnk", "$start\Kijkluister.lnk", "$menu\Kijkluister") { Check (-not (Test-Path $link)) "$link staat er nog" }
  Check ((Get-ItemProperty $run -ErrorAction SilentlyContinue).Kijkluister -eq "`"$exe`" --autostart") "Starten met Windows: $((Get-ItemProperty $run -ErrorAction SilentlyContinue).Kijkluister)"
  $entries = @(Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*' | Where-Object { $_.DisplayName -match 'Kijkluister|Mirasono' })
  Check ($entries.Count -eq 1 -and $entries[0].DisplayName -like 'Mirasono*') "Apps in Windows: $($entries.DisplayName -join ', ')"
  $action = (Get-ScheduledTask 'Kijkluister bijwerken' -ErrorAction SilentlyContinue).Actions.Arguments
  Check ($action -like "*$app\kijkluister-update.ps1*") "taak voor bijwerken: $action"
}
function Remove-All {
  $un = Start-Process "$app\unins000.exe" -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART' -Wait -PassThru
  Start-Sleep 5
  Check ($un.ExitCode -eq 0 -and -not (Test-Path $exe)) "verwijderen mislukt ($($un.ExitCode))"
  foreach ($link in "$desk\Mirasono.lnk", "$own\Mirasono.lnk", "$start\Mirasono.lnk", "$menu\Mirasono\Mirasono.lnk") { Check (-not (Test-Path $link)) "$link blijft achter na verwijderen" }
  Check (Test-Path "$data\settings.ini") 'verwijderen wist de instellingen'
  # Opruimen: de rooktest hierna begint met een schone pc (alleen op de runner)
  if ($env:GITHUB_ACTIONS) {
    if (Is-Link $oldData) { cmd /c rmdir "$oldData" }
    Remove-Item -Recurse -Force $oldData, $data, "$pins\Mijn tv.lnk", "$env:RUNNER_TEMP\vorige-*" -ErrorAction SilentlyContinue
  }
}
foreach ($tag in 'v4.32.0', 'nieuwste') {
  $script:round = $tag
  $old = Get-Old $tag
  "=== $tag ($([IO.Path]::GetFileName($old)))"
  Install $old @('/TASKS="desktopicon,autostart"')
  $program = if (Test-Path $oldExe) { $oldExe } else { $exe }
  $folder = if ($program -eq $oldExe) { $oldData } else { $data }
  New-Item -ItemType Directory -Force "$folder\backgrounds", $pins | Out-Null
  'bijwerktest' | Set-Content "$folder\backgrounds\bijwerktest.txt"
  "[test]`r`nbijwerktest=behouden`r`n" | Set-Content "$folder\settings.ini"
  Set-ItemProperty $run Kijkluister "`"$program`" --autostart"
  # Een zelfgemaakte snelkoppeling op het eigen bureaublad, en een vastgezet pictogram met een eigen naam
  $made = Get-ChildItem "$desk\Kijkluister.lnk", "$desk\Mirasono.lnk" -ErrorAction SilentlyContinue | Select-Object -First 1
  Copy-Item $made.FullName $own; Copy-Item $made.FullName "$pins\Mijn tv.lnk"
  Update-App; Check-Moved
  if ($tag -eq 'v4.32.0') {
    $script:round = "terug naar $tag"
    Install $old @()
    Remove-Item "$data\kijkluister.log" -ErrorAction SilentlyContinue
    Start-Process $oldExe; Start-Sleep 12; Stop-App
    Check (Test-Path "$data\kijkluister.log") 'de oudere versie gebruikt de verhuisde instellingen niet'
    Check (Is-Link $oldData) 'koppeling weg'
    $script:round = "$tag, terug en weer bijgewerkt"
    Set-ItemProperty $run Kijkluister "`"$oldExe`" --autostart"
    Update-App; Check-Moved
  }
  Remove-All
  Remove-ItemProperty $run Kijkluister -ErrorAction SilentlyContinue
}
if ($script:wrong) { throw "Bijwerken: $($script:wrong -join '; ')" }
'Bijwerken en verhuizen van Kijkluister naar Mirasono: goed'
