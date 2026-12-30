# Kijkluister automatisch bijwerken (draait via de geplande taak "Kijkluister bijwerken",
# met hoogste rechten, zodat er geen Windows-melding (UAC) komt).
# 1. Haalt de nieuwste installer op uit de openbare repo firefly2008/kijkluister-releases
#    (vaste bron; niets van buitenaf bepaalt wat hier wordt uitgevoerd).
# 2. Meldt Kijkluister "ready" (update-status.txt in %LOCALAPPDATA%\Mirasono).
# 3. Wacht tot Kijkluister zegt "nu" (update-now) en afgesloten is, installeert stil
#    en start Kijkluister weer als gewone gebruiker.
# SPDX-License-Identifier: GPL-2.0-or-later
$ErrorActionPreference = 'Stop'
$app = Split-Path -Parent $MyInvocation.MyCommand.Path
$work = Join-Path $app 'update'
$data = Join-Path $env:LOCALAPPDATA 'Mirasono'
$oldData = Join-Path $env:LOCALAPPDATA 'Kijkluister'   # tot 4.36; de app verhuist die map zelf
if (-not (Test-Path $data) -and (Test-Path $oldData)) { $data = $oldData }
$status = Join-Path $data 'update-status.txt'
$now = Join-Path $data 'update-now'
$log = Join-Path $work 'update.log'
New-Item -ItemType Directory -Force $work | Out-Null
# Downloadmap alleen schrijfbaar voor beheerders en SYSTEM (de installer wordt met hoogste rechten gestart)
try {
    $acl = New-Object System.Security.AccessControl.DirectorySecurity
    $acl.SetAccessRuleProtection($true, $false)
    foreach ($sid in 'S-1-5-18', 'S-1-5-32-544') {
        $id = New-Object System.Security.Principal.SecurityIdentifier $sid
        $acl.AddAccessRule((New-Object System.Security.AccessControl.FileSystemAccessRule $id, 'FullControl', 'ContainerInherit,ObjectInherit', 'None', 'Allow'))
    }
    $users = New-Object System.Security.Principal.SecurityIdentifier 'S-1-5-32-545'
    $acl.AddAccessRule((New-Object System.Security.AccessControl.FileSystemAccessRule $users, 'ReadAndExecute', 'ContainerInherit,ObjectInherit', 'None', 'Allow'))
    Set-Acl -Path $work -AclObject $acl
} catch { }
New-Item -ItemType Directory -Force $data | Out-Null
# Publieke sleutel van Kijkluister (installer/update-signing-public.pem). De bijbehorende privésleutel staat
# alleen als geheim UPDATE_SIGNING_KEY in GitHub; de workflow ondertekent elke release-installer daarmee.
# Zo kan een gelekt RELEASES_TOKEN of een gekaapte downloadrepo geen eigen installer laten draaien.
$signingModulus = 'uaD/Cd0pnHjuOQXu+5fMWW7F7q3CJC/7lJ4w66rs3iartZAM1ujqIFS9JWz1D/yUvpuMQ7vrulvUi+OA7HBDQpN9oKJhbvI2wJsPqpl+wQ95rR0qQmmDLbzxvuWvy0T7l+sBe07XJYk8hhSsscSgXPad4CRQstc6oAZx7hwaeJRUb/HkG+9qG/z+cRHpKzgEBefxQlH54fjsaD20AsLzT3ruYb4wdyIFlFEPR91iFm8NnMUANHeGPUZlwxdc4PhJzhDUnQ94diCvnhZkNcq+ryMSNeUHiVkZePfZgBH+J1X2pef4l48pXCBrNXpXYOQyTbBEVe+GV+u66/T40LYBlGw9gJZD1Iejbilvt9ye6KBOzChjIcalZ2JNch2zSg1ghcT0VY51NLRYGB1t2eCOsTEEu72gE5iokEmS458uY1Mgyp16xNT8Wun6Mcl/v+Me3Y7nSsK/shUtAXAL328R7yUyo1Z3c4WVoDTQIjcv0VCQaebYRw8PHILyutK79IiF'
$signingExponent = 'AQAB'
function Test-Signature([string]$file, [string]$sigFile) {
    $rsa = New-Object System.Security.Cryptography.RSACng
    $p = New-Object System.Security.Cryptography.RSAParameters
    $p.Modulus = [Convert]::FromBase64String($signingModulus)
    $p.Exponent = [Convert]::FromBase64String($signingExponent)
    $rsa.ImportParameters($p)
    $sha = [System.Security.Cryptography.SHA256]::Create()
    $stream = [IO.File]::OpenRead($file)
    try { $hash = $sha.ComputeHash($stream) } finally { $stream.Dispose() }
    $sig = [IO.File]::ReadAllBytes($sigFile)
    return $rsa.VerifyHash($hash, $sig, [System.Security.Cryptography.HashAlgorithmName]::SHA256, [System.Security.Cryptography.RSASignaturePadding]::Pkcs1)
}
function Log($text) { "$(Get-Date -Format s) $text" | Add-Content $log }
function Status($text) { Set-Content -Path $status -Value $text -Encoding UTF8 }

# Oude programmamap (tot 4.36) opruimen zodra Mirasono op de nieuwe plek staat en er niets meer uit de oude draait
$oldApp = Join-Path $env:ProgramFiles 'Kijkluister'
if ((Test-Path $oldApp) -and $app -ne $oldApp -and (Test-Path (Join-Path $app 'Mirasono.exe'))) {
    for ($i = 0; $i -lt 12 -and (Test-Path $oldApp); $i++) {
        if ($i -gt 0) { Start-Sleep -Seconds 5 }
        if (Get-Process | Where-Object { $_.Path -like "$oldApp\*" }) { continue }
        Remove-Item $oldApp -Recurse -Force -ErrorAction SilentlyContinue
    }
    Log "Oude programmamap weg: $(-not (Test-Path $oldApp))"
}
# Alleen voor het opruimen gestart (door de app, na de verhuizing)
$only = Join-Path $data 'opruimen'
if (Test-Path $only) { Remove-Item $only -Force -ErrorAction SilentlyContinue; exit 0 }

try {
    Remove-Item $now -ErrorAction SilentlyContinue
    $key = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\{6B0D5C1E-8E0B-4D53-9A61-B16C5C3EE2A7}_is1'
    $installed = (Get-ItemProperty $key -ErrorAction SilentlyContinue).DisplayVersion
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    $release = Invoke-RestMethod -Uri 'https://api.github.com/repos/firefly2008/kijkluister-releases/releases/latest' `
        -Headers @{ 'User-Agent' = 'Kijkluister-updater' } -TimeoutSec 60
    $latest = $release.tag_name.TrimStart('v')
    Log "Installed $installed, latest $latest"
    if ($installed -and ([version]$latest -le [version]$installed)) {
        Status "current $installed"
        exit 0
    }
    $asset = $release.assets | Where-Object { $_.name -like '*-x64-setup.exe' } | Select-Object -First 1
    if (-not $asset) { throw 'Geen installer in de release' }
    $setup = Join-Path $work 'Kijkluister-setup.exe'
    Status "downloading $latest"
    Invoke-WebRequest -Uri $asset.browser_download_url -OutFile $setup -UseBasicParsing -TimeoutSec 1800
    if ((Get-Item $setup).Length -lt 1MB) { throw 'Download te klein' }
    # Controle met de SHA-256 die GitHub bij de release bewaart: verplicht (zonder controlegetal niet installeren)
    if (-not ($asset.digest -and $asset.digest.StartsWith('sha256:'))) { Remove-Item $setup -Force; throw 'Geen controlegetal bij de release' }
    $expected = $asset.digest.Substring(7).ToLower()
    if ((Get-FileHash $setup -Algorithm SHA256).Hash.ToLower() -ne $expected) { Remove-Item $setup -Force; throw 'Controlegetal klopt niet' }
    # Handtekening verplicht (sinds 4.23.1): <installer>.sig in dezelfde release
    $sigAsset = $release.assets | Where-Object { $_.name -eq ($asset.name + '.sig') } | Select-Object -First 1
    if (-not $sigAsset) { Remove-Item $setup -Force; throw 'Geen handtekening bij de release' }
    $sigFile = Join-Path $work 'Kijkluister-setup.exe.sig'
    Invoke-WebRequest -Uri $sigAsset.browser_download_url -OutFile $sigFile -UseBasicParsing -TimeoutSec 120
    if (-not (Test-Signature $setup $sigFile)) { Remove-Item $setup, $sigFile -Force; throw 'Handtekening klopt niet' }
    Log "Downloaded $latest (handtekening ok)"
    Status "ready $latest"

    # Wachten (maximaal 12 uur) tot Kijkluister zegt dat er niets speelt en afsluit
    $deadline = (Get-Date).AddHours(12)
    while (-not (Test-Path $now)) {
        if ((Get-Date) -gt $deadline) { Log 'Timeout, later opnieuw'; exit 0 }
        Start-Sleep -Seconds 5
    }
    Status "installing $latest"
    for ($i = 0; $i -lt 30 -and (Get-Process Mirasono, Kijkluister -ErrorAction SilentlyContinue); $i++) { Start-Sleep -Seconds 1 }
    Get-Process Mirasono, Kijkluister -ErrorAction SilentlyContinue | Stop-Process -Force
    # Vlak voor het installeren nog een keer controleren (het bestand heeft uren kunnen wachten)
    if ((Get-FileHash $setup -Algorithm SHA256).Hash.ToLower() -ne $expected -or -not (Test-Signature $setup $sigFile)) { Remove-Item $setup -Force; throw 'Installer gewijzigd na download' }
    Log "Installing $latest"
    $p = Start-Process -FilePath $setup -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/CLOSEAPPLICATIONS' -Wait -PassThru
    Log "Installer exit $($p.ExitCode)"
    Remove-Item $now -ErrorAction SilentlyContinue
    Remove-Item $setup, $sigFile -ErrorAction SilentlyContinue
    Status "installed $latest"
    # Weer starten als gewone gebruiker (via Verkenner, niet met hoogste rechten)
    Start-Process explorer.exe -ArgumentList "`"$(Join-Path $app 'Mirasono.exe')`""
} catch {
    Log "Fout: $_"
    Status "error $_"
}
