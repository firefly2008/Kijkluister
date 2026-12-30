Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$log = "$env:LOCALAPPDATA\Kijkluister\kijkluister.log"
$films = "$env:RUNNER_TEMP\media\Films"; $series = "$env:RUNNER_TEMP\media\Series"
New-Item -ItemType Directory -Force "$films\The.Matrix.1999.1080p.BluRay.x264", "$series\Westworld (2016)\Season 1", "$series\Breaking Bad\Seizoen 2" | Out-Null
foreach ($f in "$films\The.Matrix.1999.1080p.BluRay.x264\The.Matrix.1999.1080p.BluRay.x264.mkv", "$films\Inception (2010).mkv",
               "$films\Amelie.2001.DVDRip.XviD.avi", "$series\Westworld (2016)\Season 1\Westworld.S01E01.720p.mkv",
               "$series\Westworld (2016)\Season 1\Westworld.S01E02.720p.mkv", "$series\Breaking Bad\Seizoen 2\Breaking.Bad.2x03.mp4") {
  New-Item -ItemType File -Force $f | Out-Null
}
& build\ffmpeg\ffmpeg.exe -v error -y -f lavfi -i "testsrc2=size=1280x720:rate=25" -f lavfi -i "sine=frequency=440" -t 20 -c:v libx264 -pix_fmt yuv420p -c:a aac -shortest "$series\Breaking Bad\Seizoen 2\Breaking.Bad.2x03.mp4"
& build\ffmpeg\ffmpeg.exe -v error -y -f lavfi -i "smptebars=size=320x180:rate=5" -f lavfi -i "sine=frequency=660" -t 300 -c:v libx264 -pix_fmt yuv420p -c:a aac -shortest "$series\Breaking Bad\Seizoen 2\Breaking.Bad.2x04.mp4"
New-Item -ItemType Directory -Force "$env:LOCALAPPDATA\BigscreenHost" | Out-Null
$films2 = "$env:RUNNER_TEMP\media2\Meer films"; New-Item -ItemType Directory -Force $films2 | Out-Null
New-Item -ItemType File -Force "$films2\Blade.Runner.1982.Final.Cut.mkv" | Out-Null
"[library]`r`nmoviesFolder=$($films -replace '\\','/')`r`nshowsFolder=$($series -replace '\\','/')`r`nmoviesFolders=$($films -replace '\\','/'), $($films2 -replace '\\','/')`r`n" | Set-Content "$env:LOCALAPPDATA\BigscreenHost\settings.ini"
$tv = "$env:RUNNER_TEMP\tv"; New-Item -ItemType Directory -Force $tv | Out-Null
Invoke-WebRequest -UseBasicParsing https://iptv-org.github.io/iptv/countries/nl.m3u -OutFile "$tv\nl.m3u"
$lines = @(Get-Content -Encoding UTF8 "$tv\nl.m3u" | ForEach-Object { $_.Trim() })
$guideUrl = "file:///" + ("$tv\guide.xml.gz" -replace '\\','/')
$m3u = @("#EXTM3U url-tvg=`"$guideUrl`""); $n = 0
for ($i = 0; $i -lt $lines.Count -and $n -lt 40; $i++) {
  if ($lines[$i] -like '#EXTINF*') {
    $url = ($lines[($i+1)..($i+4)] | Where-Object { $_ -and -not $_.StartsWith('#') } | Select-Object -First 1)
    $n++; $m3u += ($lines[$i] -replace ' tvg-id="[^"]*"', '') -replace '^#EXTINF:-1', "#EXTINF:-1 tvg-id=`"ch$n`""; $m3u += $url
  }
}
$m3u -join "`r`n" | Set-Content -Encoding UTF8 "$tv\test.m3u"
$now = [DateTime]::UtcNow; $start = $now.Date.AddHours($now.Hour - 1)
$titles = 'Journaal', 'Het Weer', 'Natuur in Nederland', 'Koken met Kim', 'De Avondshow', 'Documentaire: De Noordzee', 'Sportnieuws', 'Filmavond'
$descs = @{
  'Journaal' = 'Het laatste nieuws uit binnen- en buitenland, met achtergronden en reportages van onze correspondenten.'
  'Het Weer' = 'De weersverwachting voor vandaag en de komende dagen, met uitleg over de buien en de temperatuur.'
  'Natuur in Nederland' = 'Een boswachter neemt je mee door de Veluwe in de herfst: edelherten in de bronst, paddenstoelen en trekvogels.'
  'Koken met Kim' = 'Kim maakt een stevige stamppot met boerenkool en een snelle appeltaart. Met tips om vooruit te koken.'
  'De Avondshow' = 'Talkshow met gasten uit de muziek, sport en cultuur, en een live optreden van een Nederlandse band.'
  'Documentaire: De Noordzee' = 'Onder water bij de Noordzee: van zeehonden bij de Waddeneilanden tot scheepswrakken vol leven.'
  'Sportnieuws' = 'Samenvattingen van de wedstrijden van vandaag, met reacties van spelers en trainers.'
  'Filmavond' = 'Een Nederlandse speelfilm over een familie die samen een oude boerderij opknapt, met alle verwikkelingen van dien.'
}
$x = @('<?xml version="1.0" encoding="UTF-8"?>', '<tv>')
for ($c = 1; $c -le $n; $c++) {
  $x += "<channel id=`"ch$c`"><display-name>Zender $c</display-name></channel>"
  for ($k = 0; $k -lt 16; $k++) {
    $s = $start.AddMinutes(30 * $k); $e = $s.AddMinutes(30); $t = $titles[($k + $c) % $titles.Count]
    $x += "<programme start=`"$($s.ToString('yyyyMMddHHmmss')) +0000`" stop=`"$($e.ToString('yyyyMMddHHmmss')) +0000`" channel=`"ch$c`"><title>$t</title><desc>$($descs[$t])</desc><category>Informatief</category></programme>"
  }
}
$x += '</tv>'
$bytes = [Text.Encoding]::UTF8.GetBytes($x -join "`n")
$fs = [IO.File]::Create("$tv\guide.xml.gz"); $gz = New-Object IO.Compression.GZipStream($fs, [IO.Compression.CompressionMode]::Compress)
$gz.Write($bytes, 0, $bytes.Length); $gz.Close(); $fs.Close()
$env:BIGSCREEN_TEST_M3U = "$tv\test.m3u"
$env:BIGSCREEN_TEST_RECORD_DIR = "$env:RUNNER_TEMP\opnames"
Get-Content "$tv\test.m3u"
$modes = 'home', 'podcasts', 'moveask', 'library', 'iptvbar', 'iptvepg', 'addtile', 'iptvfree', 'frame-chicago', 'frame-met', 'frame-nature', 'frame-unsplash', 'frame-lijst', 'frame-settings', 'frame-esc', 'frame-mouseesc', 'record', 'recordpanel', 'librarysetup', 'iptvsources', 'iptvfreeguide', 'mpcplay', 'resume', 'epgrecord', 'welcome', 'radio', 'radiohome', 'search', 'radioadd', 'sleep', 'weather', 'update', 'cec', 'radiobg', 'regional', 'nowplaying', 'sections', 'homekey', 'releaseinfo', 'news', 'photo', 'settingsmenu', 'usage', 'help', 'night', 'collapse', 'libraryesc', 'nowtv', 'guidegrid', 'reminder', 'series', 'prevchannel', 'ambient', 'audio', 'remote', 'backup', 'kidslimit', 'profiles', 'okkey', 'whoswatching', 'english', 'security', 'cleanup', 'parental', 'tabs', 'tabs-apps', 'tabs-tv', 'tabs-films', 'keys', 'settingsgroups', 'radiodrift', 'radioprogramme', 'nlchannels', 'libraryepisodes', 'radioidle', 'tilecolors', 'subtitles', 'continuefor', 'libraryfilter', 'logoopacity', 'voicesearch', 'rollback', 'volumeosd', 'recordlocal', 'timeshift', 'refreshrate', 'phonemedia', 'podcastfeed', 'voicecommand', 'wakeradio', 'recordingsrow', 'trailer', 'introskip', 'playback', 'tabs-teletext', 'subfind', 'podcastspeed', 'adskip', 'nieuw433', 'streaming', 'nlziet', 'youtube', 'recommend', 'watchlist', 'catchup', 'zapbar', 'reminderswitch', 'devices', 'margins', 'teletext', 'nosteletext', 'reserve', 'livebuffer', 'nieuw430', 'thema', 'menus', 'living', 'vod', 'nieuw429', 'nieuw432', 'download', 'manage', 'quiet433', 'films433', 'landen'
$manual = $env:GH_REF -like 'refs/heads/screenshots/*'
if ($manual) {
  $modes = 'm-home', 'm-channels', 'm-search', 'm-favorites', 'm-sources', 'm-xtream', 'm-bar', 'm-guide', 'm-guide2', 'm-guidelist'
  if ($env:GH_REF -like 'refs/heads/screenshots/verbeteringen*') {
    $modes = 'u-library', 'u-home', 'u-header', 'u-quit', 'u-personalize', 'u-bigtext', 'u-welcome', 'u-sources', 'u-error', 'u-guiderecord', 'u-badge', 'u-recordpanel', 'u-libsetup'
  }
  Add-Type @"
using System; using System.Runtime.InteropServices;
public class Disp {
  [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Ansi)] public struct DEVMODE {
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst=32)] public string dmDeviceName; public short dmSpecVersion, dmDriverVersion, dmSize, dmDriverExtra; public int dmFields, dmPositionX, dmPositionY, dmDisplayOrientation, dmDisplayFixedOutput; public short dmColor, dmDuplex, dmYResolution, dmTTOption, dmCollate;
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst=32)] public string dmFormName; public short dmLogPixels; public int dmBitsPerPel, dmPelsWidth, dmPelsHeight, dmDisplayFlags, dmDisplayFrequency, dmICMMethod, dmICMIntent, dmMediaType, dmDitherType, dmReserved1, dmReserved2, dmPanningWidth, dmPanningHeight; }
  [DllImport("user32.dll")] public static extern bool EnumDisplaySettings(string d, int m, ref DEVMODE dm);
  [DllImport("user32.dll")] public static extern int ChangeDisplaySettings(ref DEVMODE dm, int f);
  public static int Set(int w, int h) { var dm = new DEVMODE(); dm.dmSize = (short)Marshal.SizeOf(dm); EnumDisplaySettings(null, -1, ref dm); dm.dmPelsWidth = w; dm.dmPelsHeight = h; dm.dmFields = 0x80000 | 0x100000; return ChangeDisplaySettings(ref dm, 0); }
}
"@
  "Resolutie: " + [Disp]::Set(1920, 1080)
  New-Item -ItemType Directory -Force shots | Out-Null
}
# 4.26: echt Alt+F4 en sluiten via Windows, met de waakhond erbij. Geen herstart, geen crash bij het opruimen, alles weg.
# Vooraan in een eigen lege gegevensmap (is snel klaar), en aan het eind nog eens met alles wat de tests hebben achtergelaten.
function Test-Sluiten($folder) {
  Add-Type -Namespace Sluit -Name Win -ErrorAction SilentlyContinue -MemberDefinition '[DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h); [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);'
  $cdb = "${env:ProgramFiles(x86)}\Windows Kits\10\Debuggers\x64\cdb.exe"
  $symbols = "`"$PWD\build;srv*$env:RUNNER_TEMP\sym*https://msdl.microsoft.com/download/symbols`""
  $wlog = "$folder\Kijkluister\watchdog.log"; $clog = "$folder\Kijkluister\kijkluister.log"
  # Crasht hij, dan bewaart Windows het geheugen, om te laten zien waar
  $dumps = "$env:RUNNER_TEMP\dumps"; New-Item -ItemType Directory -Force $dumps | Out-Null
  $wer = 'HKLM:\SOFTWARE\Microsoft\Windows\Windows Error Reporting\LocalDumps\Kijkluister.exe'
  New-Item -Force $wer | Out-Null
  New-ItemProperty -Force $wer -Name DumpFolder -PropertyType ExpandString -Value $dumps | Out-Null
  New-ItemProperty -Force $wer -Name DumpType -PropertyType DWord -Value 2 | Out-Null
  function Show-Cdb($title, $arguments) {
    if (-not (Test-Path $cdb)) { return }
    $trace = "$env:RUNNER_TEMP\cdb.txt"
    $d = Start-Process $cdb -PassThru -RedirectStandardOutput $trace -ArgumentList (@('-lines', '-y', $symbols) + $arguments)
    $d | Wait-Process -Timeout 120 -ErrorAction SilentlyContinue; if (-not $d.HasExited) { Stop-Process -Id $d.Id -Force }
    "--- $title ---"; Get-Content $trace -ErrorAction SilentlyContinue | Where-Object { $_ -notmatch '^ModLoad|NatVis' } | Select-Object -Last 400
  }
  $wrong = @()
  foreach ($how in 'Alt+F4', 'sluiten') {
    Remove-Item $wlog -ErrorAction SilentlyContinue
    $p = Start-Process dist\Kijkluister.exe -ArgumentList '--profile-chosen' -PassThru
    Start-Sleep 21
    $app = Get-Process Kijkluister -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
    if ($how -eq 'Alt+F4') {
      # Losse Alt-tik: anders laat Windows een ander programma het venster niet naar voren halen
      [Sluit.Win]::keybd_event(0x12, 0, 0, [UIntPtr]::Zero); [Sluit.Win]::SetForegroundWindow($app.MainWindowHandle) | Out-Null; [Sluit.Win]::keybd_event(0x12, 0, 2, [UIntPtr]::Zero)
      Start-Sleep 1
      [Sluit.Win]::keybd_event(0x12, 0, 0, [UIntPtr]::Zero); [Sluit.Win]::keybd_event(0x73, 0, 0, [UIntPtr]::Zero)
      [Sluit.Win]::keybd_event(0x73, 0, 2, [UIntPtr]::Zero); [Sluit.Win]::keybd_event(0x12, 0, 2, [UIntPtr]::Zero)
    } else { $app.CloseMainWindow() | Out-Null }
    Start-Sleep 12
    $left = @(Get-Process Kijkluister -ErrorAction SilentlyContinue).Count
    "--- $how ---"; if (Test-Path $wlog) { Get-Content $wlog }
    Get-Content $clog | Select-Object -Last 25
    # Blijft hij hangen, dan laat de debugger zien waarop
    if ($left -ne 0) { Show-Cdb 'hangt op' @('-p', $app.Id, '-c', '"~*kn 40; qd"') }
    Get-Process Kijkluister -ErrorAction SilentlyContinue | Stop-Process -Force
    foreach ($dump in Get-ChildItem $dumps -Filter *.dmp) {
      Show-Cdb "crash $($dump.Name)" @('-z', $dump.FullName, '-c', '".ecxr; kn 60; ~*kn 30; q"'); Remove-Item $dump.FullName
    }
    if ($left -ne 0) { $wrong += "na $how draait Kijkluister nog of weer ($left processen)" }
    elseif (-not (Select-String -Path $wlog -Pattern 'gewoon afgesloten (code 0x00000000)' -SimpleMatch -Quiet -ErrorAction SilentlyContinue)) { $wrong += "$how wordt niet als gewoon afsluiten gezien, of het opruimen liep vast" }
  }
  if ($wrong -and (Test-Path $cdb)) {
    # Nog eens met strenge geheugencontrole: dan stopt hij op de regel die het geheugen beschadigt
    $ifeo = 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Image File Execution Options\Kijkluister.exe'
    New-Item -Force $ifeo | Out-Null
    New-ItemProperty -Force $ifeo -Name GlobalFlag -PropertyType DWord -Value 0x02000000 | Out-Null
    New-ItemProperty -Force $ifeo -Name PageHeapFlags -PropertyType DWord -Value 3 | Out-Null
    $env:KIJKLUISTER_WATCHED = '1'   # zonder waakhond
    Remove-Item $clog -ErrorAction SilentlyContinue
    Start-Process dist\Kijkluister.exe -ArgumentList '--profile-chosen'
    for ($w = 0; $w -lt 90 -and -not (Select-String -Path $clog -Pattern 'Window shown' -SimpleMatch -Quiet -ErrorAction SilentlyContinue); $w++) { Start-Sleep 1 }
    Start-Sleep 20
    Get-Process Kijkluister -ErrorAction SilentlyContinue | ForEach-Object { $_.CloseMainWindow() | Out-Null }
    Start-Sleep 25
    Get-Process Kijkluister -ErrorAction SilentlyContinue | Stop-Process -Force
    foreach ($dump in Get-ChildItem $dumps -Filter *.dmp) {
      Show-Cdb 'crash met geheugencontrole' @('-z', $dump.FullName, '-c', '".ecxr; kn 60; !heap -p -a @rcx; !heap -p -a @rax; ~*kn 30; q"'); Remove-Item $dump.FullName
    }
    Remove-Item Env:KIJKLUISTER_WATCHED; Remove-Item -Recurse -Force $ifeo
  }
  Remove-Item -Recurse -Force $wer
  $script:closeFailed += $wrong
}
$closeFailed = @()
if (-not $manual) {
  $localAppDataEerst = $env:LOCALAPPDATA
  $env:LOCALAPPDATA = "$env:RUNNER_TEMP\sluiten"; New-Item -ItemType Directory -Force "$env:LOCALAPPDATA\BigscreenHost" | Out-Null
  Copy-Item "$localAppDataEerst\BigscreenHost\settings.ini" "$env:LOCALAPPDATA\BigscreenHost\settings.ini"   # films en series
  Test-Sluiten $env:LOCALAPPDATA
  $env:LOCALAPPDATA = $localAppDataEerst
  if ($closeFailed) { throw "Rooktest mislukt: $($closeFailed -join '; ')" }
}

$failed425 = @()
foreach ($mode in $modes) {
  $env:BIGSCREEN_SELFTEST = $mode
  if ($mode -eq 'english') { $env:BIGSCREEN_LANGUAGE = 'en' } else { Remove-Item Env:BIGSCREEN_LANGUAGE -ErrorAction SilentlyContinue }
  if ($mode -eq 'u-home' -or $mode -eq 'u-bigtext' -or $mode -like 'tabs*') {
    $ep = "$series\Breaking Bad\Seizoen 2\Breaking.Bad.2x04.mp4"
    New-Item -ItemType Directory -Force "$env:LOCALAPPDATA\Kijkluister\mpc-hc" | Out-Null
    "[MediaHistory\TESTRESUME]`r`nFilename=$ep`r`nFilePosition=120000`r`nLastOpened=2099-01-01T00:00:00`r`n" | Set-Content -Encoding UTF8 "$env:LOCALAPPDATA\Kijkluister\mpc-hc\mpc-hc64.ini"
    @{ $ep = 300000 } | ConvertTo-Json -Compress | Set-Content -Encoding UTF8 "$env:LOCALAPPDATA\Kijkluister\resume-durations.json"
  }
  if ($mode -eq 'resume') {
    $ini = "$env:LOCALAPPDATA\Kijkluister\mpc-hc\mpc-hc64.ini"
    "`r`n[MediaHistory\TESTRESUME]`r`nFilename=$series\Breaking Bad\Seizoen 2\Breaking.Bad.2x04.mp4`r`nFilePosition=120000`r`nLastOpened=2099-01-01T00:00:00`r`n" | Add-Content -Encoding UTF8 $ini
  }
  if ($mode -eq 'cleanup') {
    New-Item -ItemType Directory -Force $env:BIGSCREEN_TEST_RECORD_DIR | Out-Null
    foreach ($d in 40, 50, 1) {
      $f = "$env:BIGSCREEN_TEST_RECORD_DIR\NPO 1 - Journaal ($d dagen).mp4"
      [IO.File]::WriteAllBytes($f, (New-Object byte[] 2048))
      (Get-Item $f).LastWriteTime = (Get-Date).AddDays(-$d)
    }
  }
  if ($mode -eq 'recordingsrow') {
    New-Item -ItemType Directory -Force $env:BIGSCREEN_TEST_RECORD_DIR | Out-Null
    Copy-Item "$series\Breaking Bad\Seizoen 2\Breaking.Bad.2x03.mp4" "$env:BIGSCREEN_TEST_RECORD_DIR\NPO 1 - Journaal (test).mp4" -Force
  }
  if ($mode -eq 'podcastfeed') {
    # 4.24: podcast-feed als lokaal bestand, met de testaflevering als "aflevering"
    $ep = [Uri]::new("$series\Breaking Bad\Seizoen 2\Breaking.Bad.2x04.mp4").AbsoluteUri
    $rss = "<?xml version=`"1.0`" encoding=`"UTF-8`"?><rss version=`"2.0`" xmlns:itunes=`"http://www.itunes.com/dtds/podcast-1.0.dtd`"><channel><title>Testpodcast</title><itunes:author>Kijkluister</itunes:author>" +
           "<item><title>Aflevering 2</title><pubDate>Mon, 21 Dec 2026 07:00:00 +0100</pubDate><itunes:duration>5:00</itunes:duration><description>&lt;p&gt;Tweede&lt;/p&gt;</description><enclosure url=`"$ep`" type=`"video/mp4`"/></item>" +
           "<item><title>Aflevering 1</title><pubDate>Sun, 20 Dec 2026 07:00:00 +0100</pubDate><enclosure url=`"$ep`" type=`"video/mp4`"/></item></channel></rss>"
    $rss | Set-Content -Encoding UTF8 "$tv\podcast.xml"
    $env:BIGSCREEN_TEST_PODCAST_FEED = [Uri]::new("$tv\podcast.xml").AbsoluteUri
  }
  if ($mode -eq 'recordlocal' -or $mode -eq 'timeshift') {
    # Geplande opnames van eerdere tests weg: op het hele of halve uur begint er anders een, en dan wordt deze test niet opgenomen
    Remove-Item "$env:LOCALAPPDATA\Kijkluister\recordings-schedule.json" -ErrorAction SilentlyContinue
    # Ook de serie die de test 'series' laat opnemen: die plant bij het starten meteen weer een opname
    $ini = Join-Path $env:LOCALAPPDATA 'Kijkluister\settings.ini'
    $rules = '^series(_dpapi)?='
    "Series-regels gewist: $(@(Select-String -Path $ini -Pattern $rules).Count)"
    [IO.File]::WriteAllLines($ini, [string[]]@([IO.File]::ReadAllLines($ini) | Where-Object { $_ -notmatch $rules }))
    # 4.23: opnemen van een lokale stream (geen internet nodig): ffmpeg maakt een live HLS-stream
    # van de testaflevering, Python serveert die op 127.0.0.1 (meerdere verbindingen tegelijk)
    $live = "$env:RUNNER_TEMP\live"; New-Item -ItemType Directory -Force $live | Out-Null
    $hls = Start-Process build\ffmpeg\ffmpeg.exe -ArgumentList '-v', 'error', '-re', '-stream_loop', '-1', '-i', "`"$series\Breaking Bad\Seizoen 2\Breaking.Bad.2x04.mp4`"", '-c:v', 'libx264', '-preset', 'ultrafast', '-g', '10', '-c:a', 'aac', '-f', 'hls', '-hls_time', '2', '-hls_list_size', '6', '-hls_flags', 'delete_segments', "`"$live\live.m3u8`"" -PassThru -WindowStyle Hidden
    $web = Start-Process python -ArgumentList '-m', 'http.server', '18089', '--bind', '127.0.0.1', '--directory', "`"$live`"" -PassThru -WindowStyle Hidden
    for ($w = 0; $w -lt 20 -and -not (Test-Path "$live\live.m3u8"); $w++) { Start-Sleep 1 }
    "#EXTM3U`r`n#EXTINF:-1 tvg-id=`"local1`" group-title=`"Test`",Lokale testzender`r`nhttp://127.0.0.1:18089/live.m3u8`r`n" | Set-Content -Encoding UTF8 "$tv\local.m3u"
    $env:BIGSCREEN_TEST_M3U_LOCAL = "$tv\local.m3u"
    try { "Lokale stream: " + (Invoke-WebRequest -UseBasicParsing http://127.0.0.1:18089/live.m3u8 -TimeoutSec 5).StatusCode } catch { "Lokale stream niet bereikbaar: $_" }
  }
  if ($mode -eq 'introskip') {
    # 4.25: twee afleveringen met dezelfde intro, in een eigen map (telt niet mee in de bibliotheek)
    python scripts\testafleveringen.py build\ffmpeg\ffmpeg.exe "$env:RUNNER_TEMP\intro"
    # De tests tabs* en resume zetten een eigen ini neer; Kijkluister maakt zo de echte weer aan (zonder updatevraag)
    Remove-Item "$env:LOCALAPPDATA\Kijkluister\mpc-hc\mpc-hc64.ini" -ErrorAction SilentlyContinue
    $env:BIGSCREEN_TEST_INTRO = "$env:RUNNER_TEMP\intro" -replace '\\', '/'
  }
  # Idem na tabs-teletext: met een ini zonder UpdaterAutoCheck=0 blijft MPC-HC op zijn updatevraag staan
  if ($mode -eq 'adskip' -or $mode -eq 'nieuw433') { Remove-Item "$env:LOCALAPPDATA\Kijkluister\mpc-hc\mpc-hc64.ini" -ErrorAction SilentlyContinue }
  if (('subfind', 'podcastspeed', 'adskip', 'nieuw429', 'nieuw433') -contains $mode -and -not $test426) {
    # 4.26: opname met reclame, een podcast en een nagemaakte ondertiteldienst op 127.0.0.1
    $test426 = Start-Process python -ArgumentList 'scripts\test426.py', 'build\ffmpeg\ffmpeg.exe', "`"$env:RUNNER_TEMP\test426`"" -PassThru -WindowStyle Hidden
    for ($w = 0; $w -lt 90; $w++) { try { Invoke-WebRequest -UseBasicParsing 'http://127.0.0.1:18091/podcast.xml' -TimeoutSec 2 | Out-Null; break } catch { Start-Sleep 1 } }
    "Hulp voor 4.26 klaar na $w s"
    $env:BIGSCREEN_TEST_426 = "$env:RUNNER_TEMP\test426" -replace '\\', '/'
    $env:BIGSCREEN_TEST_SUBTITLES = 'http://127.0.0.1:18091/api/v1'
    $env:BIGSCREEN_TEST_OPENSUBTITLES = 'testsleutel'
  }
  if ($mode -eq 'streaming') {
    # 4.27: nagemaakte antwoorden van TMDB, Movie of the Night en Wikidata op 127.0.0.1; alleen in deze test
    $streaming = Start-Process python -ArgumentList 'scripts\teststreaming.py' -PassThru -WindowStyle Hidden
    for ($w = 0; $w -lt 40; $w++) { try { Invoke-WebRequest -UseBasicParsing 'http://127.0.0.1:18092/klaar' -TimeoutSec 2 | Out-Null; break } catch { Start-Sleep 1 } }
    "Nagemaakte streamingdiensten klaar na $w s"
    $tmdbToken = $env:BIGSCREEN_TEST_TMDB
    # De echte diensten alleen als waarschuwing: kloppen de vorm van de antwoorden en de adressen nog?
    try {
      $ask = @{ Uri = 'https://api.themoviedb.org/3/movie/27205?append_to_response=watch/providers,external_ids'; TimeoutSec = 15; Headers = @{} }
      if ("$tmdbToken".Length -gt 40) { $ask.Headers.Authorization = "Bearer $tmdbToken" } else { $ask.Uri += "&api_key=$tmdbToken" }
      $real = Invoke-RestMethod @ask
      $nl = $real.'watch/providers'.results.NL
      "TMDB echt: $($real.title), abonnement: $($nl.flatrate.provider_name -join ', '); huren: $($nl.rent.provider_name -join ', '); $($real.external_ids.wikidata_id)"
      if (-not $nl) { "::warning::TMDB gaf geen diensten in Nederland" }
      $claim = Invoke-RestMethod -UserAgent 'Kijkluister rooktest' -TimeoutSec 15 "https://www.wikidata.org/w/api.php?action=wbgetclaims&property=P1874&format=json&entity=$($real.external_ids.wikidata_id)"
      "Wikidata echt: Netflix-nummer $($claim.claims.P1874[0].mainsnak.datavalue.value)"
    } catch { "::warning::TMDB of Wikidata gaf vanaf de bouwmachine geen goed antwoord: $($_.Exception.Message)" }
    foreach ($path in 'shows/movie/27205?country=nl', 'countries/nl') {
      $code = try { (Invoke-WebRequest -UseBasicParsing -TimeoutSec 15 "https://api.movieofthenight.com/v4/$path").StatusCode } catch { $_.Exception.Response.StatusCode.value__ }
      "Movie of the Night zonder sleutel, ${path}: $code (401 of 403 verwacht)"
    }
    $env:BIGSCREEN_TEST_TMDB = 'testsleutel'
    $env:BIGSCREEN_TEST_STREAMING = 'http://127.0.0.1:18092'
  } elseif ($streaming) {
    if (-not $streaming.HasExited) { Stop-Process -Id $streaming.Id -Force }
    $streaming = $null
    $env:BIGSCREEN_TEST_TMDB = $tmdbToken
    $env:BIGSCREEN_TEST_STREAMING = $null
  }
  if ($mode -eq 'films433') {
    # 4.33: nagemaakte scores bij de nagemaakte tv-gids
    $films433 = Start-Process python -ArgumentList 'scripts\teststreaming.py' -PassThru -WindowStyle Hidden
    for ($w = 0; $w -lt 40; $w++) { try { Invoke-WebRequest -UseBasicParsing 'http://127.0.0.1:18092/klaar' -TimeoutSec 2 | Out-Null; break } catch { Start-Sleep 1 } }
    $env:BIGSCREEN_TEST_TMDB = 'testsleutel'
    $env:BIGSCREEN_TEST_STREAMING = 'http://127.0.0.1:18092'
  }
  if ($mode -eq 'weather') {
    # Regen uit een vast bestand: droog, bui vanaf 18:20. De echte dienst alleen als waarschuwing.
    $values = 0, 0, 0, 0, 0, 60, 77, 90, 109, 120, 131, 125, 109, 90, 77, 0, 0, 0, 0, 0, 0, 85, 95, 100
    $from = Get-Date -Year 2026 -Month 1 -Day 1 -Hour 17 -Minute 50
    $rainLines = for ($k = 0; $k -lt 24; $k++) { '{0:000}|{1}' -f $values[$k], $from.AddMinutes(5 * $k).ToString("HH':'mm") }
    $rainLines -join "`r`n" | Set-Content -Encoding ASCII "$tv\regen.txt"
    $env:BIGSCREEN_TEST_RAIN = [Uri]::new("$tv\regen.txt").AbsoluteUri
    try {
      $live = (Invoke-WebRequest -UseBasicParsing 'https://gpsgadget.buienradar.nl/data/raintext?lat=52.09&lon=5.12' -TimeoutSec 15).Content
      if ($live -is [byte[]]) { $live = [Text.Encoding]::ASCII.GetString($live) }
      "Buienradar: " + (($live -split "`n" | Select-Object -First 3) -join ' ')
      if ($live -notmatch '^\d{1,3}([.,]\d+)?\|\d\d:\d\d') { "::warning::Buienradar geeft een onverwacht antwoord" }
    } catch { "::warning::Buienradar niet bereikbaar vanaf de bouwmachine: $_" }
  }
  if ($mode -eq 'youtube') {
    # 4.28: nagemaakte lijst; de echte alleen als waarschuwing, voor als de vorm wijzigt
    $env:BIGSCREEN_TEST_YOUTUBE = [Uri]::new("$PWD\scripts\testyoutube.md").AbsoluteUri
    try {
      $live = (Invoke-WebRequest -UseBasicParsing 'https://raw.githubusercontent.com/SuperAB123/Free-Official-Youtube-Content/HEAD/README.md' -TimeoutSec 15).Content
      $found = [regex]::Matches($live, '(?m)^\[\*\*.+?\*\*\]\(https://(www\.)?youtube\.com/').Count
      "Lijst met YouTube-kanalen: $found kanalen"
      if ($found -lt 100 -or $live -notmatch '(?m)^### Movies') { "::warning::De lijst met gratis YouTube-kanalen heeft een andere vorm" }
    } catch { "::warning::De lijst met gratis YouTube-kanalen is niet bereikbaar vanaf de bouwmachine: $_" }
  }
  if ($mode -eq 'nosteletext') {
    # 4.25: nagemaakte pagina's; de echte dienst alleen als waarschuwing (met een stukje van het antwoord, voor als de vorm wijzigt)
    python scripts\testteletekst.py "$env:RUNNER_TEMP\teletekst"
    $env:BIGSCREEN_TEST_TELETEXT = [Uri]::new("$env:RUNNER_TEMP\teletekst").AbsoluteUri
    try {
      $live = Invoke-RestMethod -UseBasicParsing 'https://teletekst-data.nos.nl/json/100' -TimeoutSec 15
      "NOS Teletekst: $(($live.PSObject.Properties | ForEach-Object Name) -join ', '); $(@($live.fastTextLinks).Count) kleurknoppen, $(@($live.content -split "`n").Count) regels"
      $live.content.Substring(0, [Math]::Min(1500, $live.content.Length))
      if ($live.content -notmatch 'class=' -or -not $live.nextPage) { "::warning::NOS Teletekst geeft een onverwacht antwoord" }
    } catch { "::warning::NOS Teletekst niet bereikbaar vanaf de bouwmachine: $_" }
  }
  $tv425 = 'catchup', 'zapbar', 'teletext', 'nosteletext', 'devices', 'recommend', 'reminderswitch', 'margins', 'watchlist', 'reserve', 'livebuffer', 'nieuw430', 'thema', 'menus', 'living', 'vod', 'nieuw429', 'nieuw432', 'download', 'manage', 'quiet433', 'films433', 'landen'
  $new426 = 'playback', 'tabs-teletext', 'subfind', 'podcastspeed', 'adskip', 'nieuw433', 'streaming', 'nlziet', 'youtube'
  if ($tv425 -contains $mode -and -not $testtv) {
    # 4.25: nagebootste tv-aanbieder (archief, gids, twee audiotalen, teletekst 888) op 127.0.0.1
    $testtv = Start-Process python -ArgumentList 'scripts\testtv.py', 'build\ffmpeg\ffmpeg.exe', "`"$env:RUNNER_TEMP\testtv`"" -PassThru -WindowStyle Hidden
    $env:BIGSCREEN_TEST_TV = 'http://127.0.0.1:18090'
    $env:BIGSCREEN_TEST_GUIDES = 'http://127.0.0.1:18090/gidsen'
    for ($w = 0; $w -lt 40; $w++) { try { Invoke-WebRequest -UseBasicParsing "$env:BIGSCREEN_TEST_TV/lijst.m3u" -TimeoutSec 2 | Out-Null; break } catch { Start-Sleep 1 } }
    "Nagebootste aanbieder klaar na $w s"
    # Schone instellingen: de zenderlijsten van eerdere tests gebruiken dezelfde groepsnaam en hun gidsen
    # laden duurt op de runner een minuut. ffmpeg gaat mee, zodat hij niet opnieuw opgehaald wordt
    $localAppData = $env:LOCALAPPDATA
    $env:LOCALAPPDATA = "$env:RUNNER_TEMP\schoon"
    New-Item -ItemType Directory -Force "$env:LOCALAPPDATA\Kijkluister" | Out-Null
    Copy-Item -Recurse "$localAppData\Kijkluister\ffmpeg" "$env:LOCALAPPDATA\Kijkluister\ffmpeg"
    $log = "$env:LOCALAPPDATA\Kijkluister\kijkluister.log"
  }
  if ($mode -eq 'english') { $p = Start-Process dist\Kijkluister.exe -ArgumentList '--autostart', '--profile-chosen' -PassThru }
  else { $p = Start-Process dist\Kijkluister.exe -PassThru }
  # De allereerste start laadt Qt van een koude schijf: op een trage bouwmachine duurde dat meer dan 14 seconden
  # (22-12-2026, versie 4.25.0 op main). Eerst op het venster wachten, daarna pas de tijd voor de test laten lopen.
  for ($w = 0; $w -lt 60 -and -not (Select-String -Path $log -Pattern 'Window shown' -SimpleMatch -Quiet -ErrorAction SilentlyContinue); $w++) { Start-Sleep 1 }
  if ($w -gt 5) { "Venster na $w s" }
  Start-Sleep $(if ($mode -eq 'u-guiderecord') { 13 } elseif ($mode -eq 'u-library') { 30 } elseif ($manual -or $mode -like 'frame*') { 20 } elseif ($mode -eq 'record' -or $mode -eq 'recordlocal') { 75 } elseif ($mode -eq 'timeshift') { 55 } elseif ($tv425 -contains $mode -or $new426 -contains $mode -or $mode -eq 'introskip') { 5 } elseif ($mode -eq 'podcastfeed') { 25 } elseif ($mode -eq 'iptvfreeguide' -or $mode -eq 'mpcplay' -or $mode -eq 'nlchannels' -or $mode -eq 'libraryepisodes') { 45 } elseif ($mode -eq 'epgrecord') { 30 } elseif ($mode -eq 'radio') { 75 } elseif ($mode -eq 'radioadd' -or $mode -eq 'sleep') { 22 } elseif ($mode -eq 'weather' -or $mode -eq 'search') { 16 } elseif ($mode -eq 'regional') { 25 } elseif ($mode -eq 'photo') { 18 } elseif ($mode -like 'tabs*') { 28 } else { 14 })
  if ($tv425 -contains $mode -or $new426 -contains $mode -or $mode -eq 'introskip') {
    # Wachten op de laatste regel van de test in plaats van een vaste tijd
    $last = @{ 'menus' = 'Menu test done'; 'thema' = 'Theme standard ok'; 'catchup' = 'Catch-up from start ok'; 'zapbar' = 'Info bar ok'; 'teletext' = 'Teletext ok'; 'devices' = 'Devices ok'; 'recommend' = 'Recommend ok'; 'reminderswitch' = 'Reminder switch ok'; 'margins' = 'Margins ok'; 'watchlist' = 'Watchlist ok'; 'nosteletext' = 'NOS teletext over tv ok'; 'introskip' = 'Intro skip in player ok'; 'playback' = 'Subtitle look ok'; 'tabs-teletext' = 'Teletext tile ok'; 'subfind' = 'Subtitles once ok'; 'podcastspeed' = 'Podcast slow ok'; 'adskip' = 'Ads skip in player ok'; 'streaming' = 'Cast photos ok'; 'nieuw429' = 'New menus ok'; 'nieuw432' = 'Extra backup ok'; 'nieuw433' = 'Dutch subtitles done'; 'quiet433' = 'Quiet tv ok'; 'films433' = 'Films watch ok'; 'youtube' = 'YouTube screen ok'; 'reserve' = 'Reserve stall ok'; 'livebuffer' = 'Live buffer ok'; 'nieuw430' = 'Round 430 done'; 'living' = 'Living ok'; 'vod' = 'Vod series ok'; 'download' = 'Download series ok'; 'manage' = 'Manage edit ok'; 'landen' = 'Countries all ok' }[$mode]
    for ($w = 0; $w -lt 120 -and -not (Select-String -Path $log -Pattern $last -SimpleMatch -Quiet -ErrorAction SilentlyContinue); $w++) {
      Start-Sleep 1
      if (($mode -eq 'adskip' -or $mode -eq 'nieuw433') -and $w -eq 10) {
        # Beeld terwijl MPC-HC speelt (het beeld aan het eind is van na het sluiten)
        $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
        $bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height
        [System.Drawing.Graphics]::FromImage($bmp).CopyFromScreen(0, 0, 0, 0, $bmp.Size)
        $bmp.Save("$env:RUNNER_TEMP\shot.jpg", [System.Drawing.Imaging.ImageFormat]::Jpeg)
        "SHOT-BEGIN-$mode-speler"; [Convert]::ToBase64String([IO.File]::ReadAllBytes("$env:RUNNER_TEMP\shot.jpg"), 'InsertLineBreaks'); "SHOT-END"
      }
    }
    Start-Sleep 2
  }
  if ($mode -like 'frame*esc' -or $mode -eq 'libraryesc') {
    Add-Type -ErrorAction SilentlyContinue @"
using System; using System.Runtime.InteropServices;
public class Inp {
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void keybd_event(byte k, byte s, int f, IntPtr e);
}
"@
    $p.Refresh(); [Inp]::SetForegroundWindow($p.MainWindowHandle) | Out-Null; Start-Sleep 1
    if ($mode -eq 'frame-mouseesc') {
      for ($k = 0; $k -lt 12; $k++) { [Inp]::SetCursorPos(200 + 60 * $k, 300 + 20 * $k) | Out-Null; Start-Sleep -Milliseconds 120 }
    }
    [Inp]::keybd_event(0x1B, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 80; [Inp]::keybd_event(0x1B, 0, 2, [IntPtr]::Zero)
    Start-Sleep 3
  }
  $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
  $bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height
  [System.Drawing.Graphics]::FromImage($bmp).CopyFromScreen(0, 0, 0, 0, $bmp.Size)
  $bmp.Save("$env:RUNNER_TEMP\shot.png", [System.Drawing.Imaging.ImageFormat]::Png)
  $bmp.Save("$env:RUNNER_TEMP\shot.jpg", [System.Drawing.Imaging.ImageFormat]::Jpeg)
  "SHOT-BEGIN-$mode"; [Convert]::ToBase64String([IO.File]::ReadAllBytes($(if ($manual) { "$env:RUNNER_TEMP\shot.png" } else { "$env:RUNNER_TEMP\shot.jpg" })), 'InsertLineBreaks'); "SHOT-END"
  if ($manual) { Copy-Item "$env:RUNNER_TEMP\shot.png" "shots\$mode.png"; if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }; Start-Sleep 2; continue }
  if ($p.HasExited) { "RESULT: EXITED code {0} (0x{0:X8})" -f $p.ExitCode } else { "RESULT: RUNNING"; Stop-Process -Id $p.Id -Force }
  if (Test-Path $log) { "--- log ---"; Get-Content $log } else { "NO LOG FILE" }
  if (-not (Test-Path $log) -or -not (Select-String -Path $log -Pattern "Window shown" -Quiet)) { throw "Rooktest mislukt: venster niet getoond" }
  if ($mode -like 'frame*esc' -and -not (Select-String -Path $log -Pattern "Frame closed" -Quiet)) { throw "Rooktest mislukt: Esc stopt het schilderij niet ($mode)" }
  Get-Process ffmpeg -ErrorAction SilentlyContinue | Stop-Process -Force
  if ($mode -eq 'epgrecord') {
    Select-String -Path $log -Pattern "Recorder: (scheduled|start)" | ForEach-Object { $_.Line }
    if (-not (Select-String -Path $log -Pattern "Recorder: scheduled start" -Quiet)) { throw "Rooktest mislukt: opname vanuit de gids start niet" }
  }
  $checks = @{
    'search' = 'Search results'; 'radioadd' = 'Radio added'; 'sleep' = 'Sleep timer fired'; 'weather' = 'Weather:';
    'update' = 'Update check'; 'cec' = 'CEC key'; 'radiobg' = 'Radio in background'; 'radiodrift' = 'Radio drift true'; 'radioprogramme' = 'Radio programme ok'; 'nlchannels' = 'NL guide ok'; 'libraryepisodes' = 'Episode info ok'; 'radioidle' = 'Radio idle ok'; 'tilecolors' = 'Tile colors ok'; 'subtitles' = 'Subtitle pick ok'; 'continuefor' = 'Continue for ok'; 'libraryfilter' = 'Library filter ok'; 'cleanup' = 'Cleanup suggested';
    'parental' = 'Parental: unlocked'; 'regional' = 'IPTV playing:'; 'nowplaying' = 'Media first tile: Nu op de radio';
    'sections' = 'Section order moved:'; 'homekey' = 'Home screen'; 'releaseinfo' = 'Release info: '; 'photo' = 'Photo search';  'frame-unsplash' = 'Frame: Unsplash gave'; 'usage' = 'Usage count'; 'help' = 'Help opened'; 'night' = 'Night mode true';
    'collapse' = 'Collapsed Podcasts: true'; 'profiles' = 'Profiles count 2'; 'resume' = 'Resume screen: 1';
    'libraryesc' = 'Library back; visible false'; 'nowtv' = 'Now tv count ok true'; 'guidegrid' = 'Guide grid opened'; 'reminder' = 'Reminder due';
    'series' = 'Series: checked'; 'prevchannel' = 'Previous channel 0'; 'ambient' = 'Ambient mode'; 'audio' = 'Audio outputs';
    'remote' = 'Remote test down right code 200'; 'backup' = 'Autostart off: false'; 'kidslimit' = 'Kids lock shown true';
    'okkey' = 'Keyboard OK: Opslaan als'; 'whoswatching' = 'Who is watching:'; 'english' = 'English check: Settings / Now on TV'; 'security' = 'Remote test blocked 429'; 'tabs' = 'Tabs focus tabs-again ok true'; 'tabs-apps' = 'Tabs focus tabs-apps ok true'; 'keys' = 'Keys links ok true'; 'settingsgroups' = 'Settings group system'; 'tabs-tv' = 'Tabs focus tabs-tv ok true'; 'tabs-films' = 'Tabs focus tabs-films ok true';
    'logoopacity' = 'Logo opacity ok true'; 'voicesearch' = 'Voice search ok true'; 'rollback' = 'Rollback menu ok'; 'volumeosd' = 'Volume osd ok true';
    'timeshift' = 'Timeshift ok true'; 'refreshrate' = 'Refresh rate ok true'; 'phonemedia' = 'Phone media shown photo'; 'podcastfeed' = 'Podcast playing true';
    'catchup' = 'Catch-up replay ok true'; 'zapbar' = 'Zap bar ok true'; 'teletext' = 'Teletext ok true'; 'nosteletext' = 'NOS teletext parse ok true'; 'devices' = 'Devices ok true';
    'recommend' = 'Recommend ok true'; 'reminderswitch' = 'Reminder switch ok true'; 'margins' = 'Margins ok true';
    'watchlist' = 'Watchlist ok true'; 'trailer' = 'Trailer pick ok true'; 'introskip' = 'Intro found ok true';
    'playback' = 'Loudness ok true'; 'tabs-teletext' = 'Teletext button ok true'; 'subfind' = 'Subtitles found ok true'; 'podcastspeed' = 'Podcast speed ok true'; 'adskip' = 'Ads found ok true'; 'streaming' = 'Streaming prices ok true'; 'nlziet' = 'NLZIET ok true'; 'youtube' = 'YouTube list ok true';
    'reserve' = 'Reserve match ok true'; 'livebuffer' = 'Live buffer ok true'; 'nieuw430' = 'Private ok true'; 'thema' = 'Theme showcase ok true'; 'menus' = 'Menu tile ok true'; 'living' = 'Living ok true'; 'vod' = 'Vod parse ok true'; 'nieuw429' = 'New units ok true'; 'nieuw432' = 'Extra undo ok true'; 'nieuw433' = 'MPC-HC: Dutch subtitles on'; 'quiet433' = 'Quiet tv ok true'; 'films433' = 'Films list ok true'; 'download' = 'Download rules ok true'; 'manage' = 'Manage units ok true'; 'landen' = 'Countries units ok true';
    'voicecommand' = 'Voice command ok true'; 'wakeradio' = 'Wake radio planned'; 'recordingsrow' = 'Recordings row ok true'
  }
  if ($checks.ContainsKey($mode)) {
    Select-String -Path $log -Pattern "Countries |New |Extra |Films |Quiet|Auto backup|Backup |Menu |Player bar|Showcase|Theme|Private|Mouse|Connection info|Music|Cast|Pixabay|Video |Living|LiveBuffer|More like|Search|NLZIET|Direct|YouTube|Vod|Download|Manage|Channel test|Reserve|Streaming|Radio|Sleep|Weather|Update|CEC|Cleanup|Parental|Regional|IPTV play|Media first|Section order|Home|Usage|Help|Night|Collapsed|Profile|Library|Now tv|Guide|Reminder|Series|Previous|Ambient|Audio|Remote|Backup|Autostart|Kids|Keyboard|Who is|English|Translator|Security|SecureStore|blocked|Tabs|Timeshift|TimeShift|Podcast|Phone|Voice|Wake|Refresh|DisplayMode|Recordings|Catch-up|Replay|Zap|Channel|Teletext|teletext|NOS|Device|Recommend|Margins|Watchlist|Trailer|Intro|MPC-HC|Loudness|Playback|Ads|Subtitle|Rating|Tempo|Rain|Recorder|TypeError|ReferenceError" | ForEach-Object { $_.Line }
    if (-not (Select-String -Path $log -Pattern $checks[$mode] -SimpleMatch -Quiet)) {
      # De tests van 4.25 lopen allemaal door, zodat een run meteen alle fouten laat zien
      if ($tv425 -contains $mode -or $new426 -contains $mode) { $failed425 += "$mode ($($checks[$mode]))" } else { throw "Rooktest mislukt: $mode ($($checks[$mode]) niet in het log)" }
    }
    $more = @{ 'catchup' = 'Catch-up urls ok true', 'Catch-up seek ok true', 'Catch-up live ok true', 'Catch-up from start ok true'
               'zapbar' = @('Channel number ok true', 'Info bar ok true'); 'weather' = @('Weather week ok true', 'Date ok true', 'Rain ok true'); 'tabs' = @('Open button ok true'); 'trailer' = @('Trailer ok true'); 'introskip' = @('Intro neighbour ok true', 'Intro skip in player ok true'); 'teletext' = @('Teletext tracks ok true'); 'nosteletext' = @('NOS teletext pages ok true', 'NOS teletext over tv ok true'); 'devices' = @('Devices wrong code 403', 'address hidden true')
               'margins' = @('Recorder: margin cut short'); 'recommend' = @('Recommend thumbs ok true')
               'playback' = @('Playback ok true', 'Playback mute ok true', 'Ad blocks ok true', 'Subtitle finder ok true', 'Ratings ok true', 'Subtitle look ok true'); 'tabs-teletext' = @('Teletext tile ok true')
               'subfind' = @('Subtitles once ok true'); 'podcastspeed' = @('Podcast seek ok true', 'Podcast slow ok true')
               'adskip' = @('Ads button ok true', 'Recording speed ok true', 'Ads skip in player ok true')
               'streaming' = @('Streaming merge ok true', 'Streaming search ok true', 'Streaming direct ok true', 'More like ok true', 'Cast photos ok true'); 'youtube' = @('YouTube tile ok true', 'YouTube screen ok true', 'YouTube channel https://www.youtube.com/channel/UCkijkluistertest/videos'); 'nlziet' = @('Stream open home https://app.nlziet.nl/zoeken/bladeren/explore-series', 'Direct tiles ok true', 'Direct hide ok true', 'NLZIET logo ok true')
               'reserve' = @('Reserve headers ok true', 'Reserve error ok true', 'Reserve stall ok true')
               'vod' = @('Media browse ok true', 'Vod genre ok true', 'Vod list ok true', 'Vod film ok true', 'Vod Dutch ok true', 'Quiet film ok true', 'Vod resume ok true', 'Vod forget ok true', 'Vod trailer ok true', 'Vod refused player ok true', 'Vod series ok true')
               'thema' = @('Theme google ok true', 'Theme hero ok true', 'Theme google apps ok true', 'Theme google tiles ok true', 'Theme apple ok true', 'Theme apple apps ok true', 'Theme sidebar ok true', 'Theme apple tiles ok true', 'Theme apple tv ok true', 'Theme sky ok true', 'Theme sky off ok true', 'Theme open title ok true', 'Theme back ok true', 'Theme apple classic ok true', 'Theme google classic ok true', 'Theme fold ok true', 'Theme off ok true', 'Theme standard ok true')
               'menus' = @('Menu pin ok true', 'Menu steps ok true', 'Menu films tab ok true', 'Menu films together ok true', 'Menu films back ok true', 'Menu player bar ok true')
               'nieuw430' = @('Mouse mode ok true', 'Connection info ok true', 'Pixabay ok true', 'Music library ok true', 'Music play ok true', 'Cast ok true')
               'nieuw429' = @('New seen ok true', 'New thumbs ok true', 'New style ok true', 'New resume ok true', 'New subtitles ok true', 'New follow ok true', 'New alternatives ok true', 'New sleep ok true', 'New menus ok true')
               'nieuw433' = @('MPC-HC: subtitles switched ok true', 'MPC-HC: subtitles left as they are', 'MPC-HC: sound off, subtitle track 1', 'MPC-HC: subtitles now 1', 'MPC-HC: sound on, subtitles back to -1')
               'films433' = @('Films kind ok true', 'Films line ok true', 'Films menu ok true', 'Films watch ok true')
               'nieuw432' = @('Extra undo ignored ok true', 'Extra lock time ok true', 'Extra search ok true', 'Extra backup ok true')
               'download' = @('Auto backup restored', 'Download files ok true', 'Download offline ok true', 'Download series ok true')
               'manage' = @('Manage quality ok true', 'Manage groups ok true', 'Manage hold ok true', 'Manage test ok true', 'Manage off ok true', 'Manage guide ok true', 'Manage edit ok true')
               'landen' = @('Countries auto ok true', 'Countries match ok true', 'Countries choose ok true', 'Countries all ok true') }
    foreach ($line in $more[$mode]) {
      if ($line -and -not (Select-String -Path $log -Pattern $line -SimpleMatch -Quiet)) { $failed425 += "$mode ($line)" }
    }
    if ($mode -eq 'releaseinfo' -and (Select-String -Path $log -Pattern "Release info: 0 versions" -SimpleMatch -Quiet)) { throw "Rooktest mislukt: Release-info is leeg" }
    if ($mode -like 'tabs*' -and (Select-String -Path $log -Pattern "Tabs focus .* ok false" -Quiet)) { throw "Rooktest mislukt: focus op een onzichtbaar item in de tabbladen-layout ($mode)" }
    if ($mode -eq 'tabs') {
      foreach ($w in 'content', 'after-menu', 'classic', 'tabs-again') {
        if (-not (Select-String -Path $log -Pattern "Tabs focus $w ok true" -Quiet)) { throw "Rooktest mislukt: tabbladen-layout, focus-controle '$w' ontbreekt of mislukt" }
      }
      if (-not (Select-String -Path $log -Pattern "Tabs focus after-menu ok true grid true" -SimpleMatch -Quiet)) { throw "Rooktest mislukt: na een menu staat de focus niet terug op de tegel (tabbladen)" }
      if (-not (Select-String -Path $log -Pattern "Tabs focus classic ok true grid true tabs false" -SimpleMatch -Quiet) -and -not (Select-String -Path $log -Pattern "Tabs focus classic ok true" -SimpleMatch -Quiet)) { throw "Rooktest mislukt: na terug naar klassiek geen focus" }
    }
    if ($mode -eq 'parental' -and -not (Select-String -Path $log -Pattern "Parental: wrong pin" -Quiet)) { throw "Rooktest mislukt: verkeerde pincode werd geaccepteerd" }
    if ($mode -eq 'remote' -and -not (Select-String -Path $log -Pattern "Remote test up wrong code 403" -SimpleMatch -Quiet)) { throw "Rooktest mislukt: telefoon met verkeerde code werd geaccepteerd" }
    if ($mode -eq 'remote' -and -not (Select-String -Path $log -Pattern "Remote manifest 200 standalone" -SimpleMatch -Quiet)) { throw "Rooktest mislukt: app-manifest voor de telefoon ontbreekt" }
    if ($mode -eq 'security') {
      if (Select-String -Path $log -Pattern "geheimwachtwoord" -SimpleMatch -Quiet) { throw "Rooktest mislukt: wachtwoord staat in het logbestand" }
      if (-not (Select-String -Path $log -Pattern "8080/***/***/1332" -SimpleMatch -Quiet)) { throw "Rooktest mislukt: adres niet afgeschermd in het log" }
      $ini = Join-Path $env:LOCALAPPDATA 'Kijkluister\settings.ini'
      if (-not (Select-String -Path $ini -Pattern "sources_dpapi" -SimpleMatch -Quiet)) { throw "Rooktest mislukt: zenderbronnen niet versleuteld" }
      if (Select-String -Path $ini -Pattern "^sources=" -Quiet) { throw "Rooktest mislukt: zenderbronnen staan nog onversleuteld" }
    }
    if ($mode -eq 'remote' -and -not (Select-String -Path $log -Pattern "Remote icon 200 \d{4,}" -Quiet)) { throw "Rooktest mislukt: app-pictogram is leeg" }
    if ($mode -eq 'remote' -and -not (Select-String -Path $log -Pattern "Remote icon 200" -SimpleMatch -Quiet)) { throw "Rooktest mislukt: app-pictogram voor de telefoon ontbreekt" }
    if ($mode -eq 'backup' -and -not (Select-String -Path $log -Pattern "Autostart on: true" -SimpleMatch -Quiet)) { throw "Rooktest mislukt: starten met Windows gaat niet aan" }
    if ($mode -eq 'backup' -and -not (Select-String -Path $log -Pattern "Backup made: Mirasono-backup" -SimpleMatch -Quiet)) { throw "Rooktest mislukt: back-up niet gemaakt" }
    if ($mode -eq 'phonemedia') {
      if (-not (Select-String -Path $log -Pattern "Phone upload test foto.jpg wrong code 403" -SimpleMatch -Quiet)) { throw "Rooktest mislukt: upload met verkeerde code werd niet geweigerd" }
      if (-not (Select-String -Path $log -Pattern "Phone upload test script.exe right code 400" -SimpleMatch -Quiet)) { throw "Rooktest mislukt: upload van een programma werd niet geweigerd" }
    }
    if ($mode -eq 'recordingsrow' -and -not (Select-String -Path $log -Pattern "Recordings watched true" -SimpleMatch -Quiet)) { throw "Rooktest mislukt: opname niet als gezien gemarkeerd" }
  }
  if ($mode -eq 'radio') {
    Select-String -Path $log -Pattern "Radio (playing|stream failed|closed)" | ForEach-Object { $_.Line }
    $ok = @(Select-String -Path $log -Pattern "Radio playing (.+?) http" | ForEach-Object { $_.Matches[0].Groups[1].Value } | Sort-Object -Unique)
    "Radiozenders die spelen: $($ok.Count) ($($ok -join ', '))"
    if ($ok.Count -lt 7) { "::warning::Niet alle 7 radiozenders speelden in de test ($($ok.Count))" }
    if ($ok.Count -lt 6) { throw "Rooktest mislukt: minder dan 6 radiozenders spelen" }
  }
  if ($mode -eq 'resume') {
    Select-String -Path $log -Pattern "Resume:" | ForEach-Object { $_.Line }
    if (-not (Select-String -Path $log -Pattern "Resume: [1-9]" -Quiet)) { throw "Rooktest mislukt: Verder kijken is leeg" }
  }
  if ($mode -eq 'timeshift') {
    if ($hls -and -not $hls.HasExited) { Stop-Process -Id $hls.Id -Force }
    if ($web -and -not $web.HasExited) { Stop-Process -Id $web.Id -Force }
  }
  if ($mode -eq 'recordlocal') {
    if ($hls -and -not $hls.HasExited) { Stop-Process -Id $hls.Id -Force }
    if ($web -and -not $web.HasExited) { Stop-Process -Id $web.Id -Force }
    $rec = Get-ChildItem "$env:RUNNER_TEMP\opnames" -Filter '*Lokale testzender*.mp4' -ErrorAction SilentlyContinue
    "Lokale opnames: " + (($rec | ForEach-Object { "$($_.Name) $($_.Length) bytes" }) -join ', ')
    Select-String -Path $log -Pattern "Recorder:|IPTV playing" | ForEach-Object { $_.Line }
    if (-not $rec -or ($rec | Measure-Object Length -Sum).Sum -lt 200000) { throw "Rooktest mislukt: geen opname van de lokale stream" }
    & build\ffmpeg\ffmpeg.exe -v error -i $rec[0].FullName -f null - 2>&1 | Select-Object -First 5
    if ($LASTEXITCODE -ne 0) { throw "Rooktest mislukt: opname van de lokale stream is niet af te spelen" }
  }
  if ($mode -eq 'adskip') {
    # MPC-HC schrijft bij het sluiten zijn hele ini opnieuw: staat onze stijl er dan nog in, dan heeft hij hem begrepen
    Get-Process mpc-hc64 -ErrorAction SilentlyContinue | Wait-Process -Timeout 10 -ErrorAction SilentlyContinue
    $ini = "$env:LOCALAPPDATA\Kijkluister\mpc-hc\mpc-hc64.ini"
    $own = @(Select-String -Path $ini -Pattern '^(SPDefaultStyle|AudioNormalize\w*|EnableAudioSwitcher|AudioMaxNormFactor|InterfaceLanguage)=' -ErrorAction SilentlyContinue | ForEach-Object { $_.Line })
    $own
    if (-not ($own -match '^AudioNormalize=1') -or -not ($own -match '^SPDefaultStyle=.*;Arial;23\.4')) { $failed425 += 'adskip (instellingen van MPC-HC)' }
  }
  if ($mode -eq 'introskip' -or $mode -eq 'adskip' -or $mode -eq 'nieuw433') { Get-Process mpc-hc64 -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue }
  if ($mode -eq 'record' -or $mode -eq 'mpcplay') {
    Select-String -Path $log -Pattern "Components:" | ForEach-Object { $_.Line }
  }
  if ($mode -eq 'mpcplay') {
    $m = Get-Process mpc-hc64 -ErrorAction SilentlyContinue
    "MPC-HC processen: $(@($m).Count)"
    $ini = "$env:LOCALAPPDATA\Kijkluister\mpc-hc\mpc-hc64.ini"
    if (Test-Path $ini) { Get-Content $ini | Select-Object -First 12 }
    $m | Stop-Process -Force -ErrorAction SilentlyContinue
    if (-not (Select-String -Path $log -Pattern "MPC-HC: playing 2 file" -Quiet)) { throw "Rooktest mislukt: MPC-HC speelt de afleveringen niet" }
  }
  if ($mode -eq 'record') {
    $rec = Get-ChildItem "$env:RUNNER_TEMP\opnames" -Filter *.mp4 -ErrorAction SilentlyContinue
    "Opnames: " + (($rec | ForEach-Object { "$($_.Name) $($_.Length) bytes" }) -join ', ')
    # 4.24: deze test hangt af van een zender op internet (die soms hapert). Opnemen zelf wordt streng getest
    # met de lokale stream (recordlocal); hier alleen een waarschuwing, zodat een haperende zender geen versie tegenhoudt.
    if (-not $rec -or ($rec | Measure-Object Length -Sum).Sum -lt 200000) { "::warning::Opname van een internetzender was te klein (zender haperde?); recordlocal test opnemen streng" }
    elseif (-not (Select-String -Path $log -Pattern "IPTV playing: .*\(relay\)" -Quiet)) { "::warning::Speler speelde niet via de doorgifte tijdens opnemen van een internetzender" }
    else { & build\ffmpeg\ffmpeg.exe -v error -i $rec[0].FullName -f null - 2>&1 | Select-Object -First 5 }
  }
}

if ($films433) {
  if (-not $films433.HasExited) { Stop-Process -Id $films433.Id -Force }
  $env:BIGSCREEN_TEST_STREAMING = $null
}
if ($test426 -and -not $test426.HasExited) { Stop-Process -Id $test426.Id -Force }
if ($testtv) {
  if (-not $testtv.HasExited) { Stop-Process -Id $testtv.Id -Force }
  $env:LOCALAPPDATA = $localAppData
  $log = "$env:LOCALAPPDATA\Kijkluister\kijkluister.log"
  # Pas aan het eind stoppen, zodat ook de waakhond hieronder altijd getest is
  if ($failed425) { "::error::Rooktest mislukt: $($failed425 -join '; ')" }
}

# 4.23: waakhond. Zonder zelftest start Kijkluister zichzelf bewaakt; het eerste proces "crasht"
# na 8 s (KIJKLUISTER_TEST_CRASH) en de waakhond moet het opnieuw starten.
if (-not $manual) {
  Remove-Item Env:BIGSCREEN_SELFTEST -ErrorAction SilentlyContinue
  $wlog = "$env:LOCALAPPDATA\Kijkluister\watchdog.log"
  Remove-Item $wlog -ErrorAction SilentlyContinue
  $env:KIJKLUISTER_TEST_CRASH = '1'
  $p = Start-Process dist\Kijkluister.exe -ArgumentList '--profile-chosen' -PassThru
  Start-Sleep 30
  Remove-Item Env:KIJKLUISTER_TEST_CRASH
  "--- watchdog ---"; if (Test-Path $wlog) { Get-Content $wlog } else { "NO WATCHDOG LOG" }
  Select-String -Path $log -Pattern "main\(\) reached|Restarted after crash|Watchdog" | ForEach-Object { $_.Line }
  $alive = @(Get-Process Kijkluister -ErrorAction SilentlyContinue).Count
  "Kijkluister-processen: $alive"
  Get-Process Kijkluister -ErrorAction SilentlyContinue | Stop-Process -Force
  if (-not (Test-Path $wlog) -or -not (Select-String -Path $wlog -Pattern "opnieuw starten (1)" -SimpleMatch -Quiet)) { throw "Rooktest mislukt: waakhond start Kijkluister niet opnieuw" }
  if (-not (Select-String -Path $log -Pattern "restarts 1" -SimpleMatch -Quiet)) { throw "Rooktest mislukt: herstart na storing niet in het log" }
  if ($alive -lt 2) { throw "Rooktest mislukt: na de herstart draait Kijkluister niet (waakhond + app)" }

  Test-Sluiten $env:LOCALAPPDATA
  if ($closeFailed) { throw "Rooktest mislukt: $($closeFailed -join '; ')" }
}

if ($failed425) { throw "Rooktest mislukt: $($failed425 -join '; ')" }
