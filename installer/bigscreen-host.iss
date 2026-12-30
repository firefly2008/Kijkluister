; Inno Setup 6 script -- Mirasono (tot 4.34 Kijkluister) voor Windows 10/11 (x64)
; Zelfde AppId als "Bigscreen Host" (tot 3.7), zodat over de oude versie heen wordt geinstalleerd
; Bouwen: iscc /DAppVersion=6.8.2 installer\bigscreen-host.iss   (na scripts\build-installer.ps1 stap 1-3)
#ifndef AppVersion
  #define AppVersion "6.8.2"
#endif
; Sinds 4.38 heten ook de programmamap en de exe Mirasono. De updater van oudere versies start na het bijwerken
; nog Kijkluister\Kijkluister.exe: daar komt een klein startprogramma (src\starter.cpp). De app ruimt de oude map
; daarna op via de geplande taak (zie src\relocate.h en kijkluister-update.ps1)
#define AppName "Mirasono"
#define OldName "Kijkluister"
#define AppExe "Mirasono.exe"

[Setup]
AppId={{6B0D5C1E-8E0B-4D53-9A61-B16C5C3EE2A7}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=Mirasono (gebaseerd op KDE Plasma Bigscreen)
DefaultDirName={autopf}\{#AppName}
; Niet de oude map (Kijkluister, Bigscreen Host) hergebruiken
UsePreviousAppDir=no
DefaultGroupName={#AppName}
; Niet de oude startmenumap "Kijkluister" hergebruiken
UsePreviousGroup=no
DisableProgramGroupPage=yes
LicenseFile=..\LICENSE-GPL-2.0.txt
OutputDir=..\out
OutputBaseFilename=Mirasono-{#AppVersion}-x64-setup
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
WizardStyle=modern
SetupIconFile=..\assets\mirasono.ico
UninstallDisplayIcon={app}\{#AppExe}

[Languages]
Name: "dutch"; MessagesFile: "compiler:Languages\Dutch.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Snelkoppeling op het bureaublad"; Flags: unchecked
Name: "autostart"; Description: "Mirasono automatisch starten bij aanmelden (tv-/mediacenter-pc)"; Flags: unchecked

[InstallDelete]
; Tot en met 3.8.8 zaten MPC-HC en ffmpeg in de installer; nu haalt Kijkluister ze zelf op
Type: filesandordirs; Name: "{app}\mpc-hc"
Type: filesandordirs; Name: "{app}\ffmpeg"
; Overblijfselen van de oude naam "Bigscreen Host"
Type: files; Name: "{app}\bigscreen-host.exe"
Type: filesandordirs; Name: "{autopf}\Bigscreen Host"
Type: files; Name: "{userstartup}\Bigscreen Host.lnk"
Type: files; Name: "{autodesktop}\Bigscreen Host.lnk"
Type: filesandordirs; Name: "{autoprograms}\Bigscreen Host"
Type: files; Name: "{autoprograms}\Bigscreen Host.lnk"
; Startmenu van voor de nieuwe naam (bureaublad en Opstarten: zie RenameShortcut)
Type: files; Name: "{autoprograms}\{#OldName}\{#OldName}.lnk"
Type: dirifempty; Name: "{autoprograms}\{#OldName}"

[Files]
Source: "..\dist\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion
; Automatisch bijwerken zonder Windows-melding (geplande taak met hoogste rechten)
Source: "kijkluister-update.ps1"; DestDir: "{app}"; Flags: ignoreversion
Source: "register-update-task.ps1"; DestDir: "{app}"; Flags: ignoreversion
; Als laatste: pas als al het andere er staat
Source: "..\build\starter\{#OldName}.exe"; DestDir: "{autopf}\{#OldName}"; Flags: ignoreversion uninsneveruninstall; Check: HasOldProgram

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\{#AppExe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon
Name: "{userstartup}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: autostart

[Run]
Filename: "powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File ""{app}\register-update-task.ps1"" -AppDir ""{app}"""; StatusMsg: "Automatisch bijwerken instellen..."; Flags: runhidden waituntilterminated
; Telefoon als afstandsbediening (staat standaard uit, werkt alleen met de code): binnenkomend toestaan zonder Windows-melding
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""Kijkluister afstandsbediening"""; Flags: runhidden waituntilterminated
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall add rule name=""Kijkluister afstandsbediening"" dir=in action=allow protocol=TCP localport=8642-8651 program=""{app}\{#AppExe}"" profile=private,domain"; Flags: runhidden waituntilterminated
; Casten vanaf de telefoon (staat standaard uit, alleen thuisnetwerk): vinden (UDP 1900) en besturen
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""Kijkluister casten"""; Flags: runhidden waituntilterminated
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall add rule name=""Kijkluister casten"" dir=in action=allow protocol=TCP localport=8652-8661 program=""{app}\{#AppExe}"" remoteip=localsubnet profile=private,domain"; Flags: runhidden waituntilterminated
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall add rule name=""Kijkluister casten"" dir=in action=allow protocol=UDP localport=1900 program=""{app}\{#AppExe}"" remoteip=localsubnet profile=private,domain"; Flags: runhidden waituntilterminated
Filename: "{app}\vc_redist.x64.exe"; Parameters: "/install /quiet /norestart"; StatusMsg: "Microsoft Visual C++ runtime installeren..."; Flags: waituntilterminated skipifdoesntexist
Filename: "{app}\{#AppExe}"; Description: "{#AppName} nu starten"; Flags: nowait postinstall skipifsilent unchecked
; Bijwerken vanuit Kijkluister zelf: na de stille installatie meteen weer starten
Filename: "{app}\{#AppExe}"; Flags: nowait runasoriginaluser; Check: IsRelaunch

[UninstallRun]
Filename: "powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File ""{app}\register-update-task.ps1"" -Remove"; Flags: runhidden waituntilterminated; RunOnceId: "KijkluisterUpdateTask"
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""Kijkluister afstandsbediening"""; Flags: runhidden waituntilterminated; RunOnceId: "KijkluisterFirewall"
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""Kijkluister casten"""; Flags: runhidden waituntilterminated; RunOnceId: "KijkluisterCastFirewall"
Filename: "{sys}\reg.exe"; Parameters: "delete HKCU\Software\Microsoft\Windows\CurrentVersion\Run /v Kijkluister /f"; Flags: runhidden waituntilterminated; RunOnceId: "KijkluisterAutostart"

[UninstallDelete]
Type: filesandordirs; Name: "{app}\update"
Type: filesandordirs; Name: "{autopf}\{#OldName}"

[Code]
function IsRelaunch: Boolean;
begin
  Result := ExpandConstant('{param:relaunch|0}') = '1';
end;

function HasOldProgram: Boolean;
begin
  Result := FileExists(ExpandConstant('{autopf}\{#OldName}\{#OldName}.exe'))
    and (CompareText(ExpandConstant('{app}'), ExpandConstant('{autopf}\{#OldName}')) <> 0);
end;

// Draait de oude versie nog (uit de oude map), dan ook die eerst sluiten
procedure RegisterExtraCloseApplicationsResources;
begin
  if HasOldProgram then
    RegisterExtraCloseApplicationsResource(False, ExpandConstant('{autopf}\{#OldName}\{#OldName}.exe'));
end;

// Snelkoppelingen met de oude naam hernoemen in plaats van wissen: ook een zelfgemaakte blijft zo bestaan
procedure RenameShortcut(const Folder: String);
var
  OldLink, NewLink: String;
begin
  OldLink := ExpandConstant(Folder + '\{#OldName}.lnk');
  NewLink := ExpandConstant(Folder + '\{#AppName}.lnk');
  if FileExists(OldLink) then
  begin
    if FileExists(NewLink) then
      DeleteFile(OldLink)
    else
      RenameFile(OldLink, NewLink);
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssInstall then
  begin
    RenameShortcut('{commondesktop}');
    RenameShortcut('{userdesktop}');
    RenameShortcut('{userstartup}');
  end;
end;

// Hernoemde snelkoppelingen kent de installer niet altijd: bij verwijderen zelf opruimen
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usPostUninstall then
  begin
    DeleteFile(ExpandConstant('{commondesktop}\{#AppName}.lnk'));
    DeleteFile(ExpandConstant('{userdesktop}\{#AppName}.lnk'));
    DeleteFile(ExpandConstant('{userstartup}\{#AppName}.lnk'));
  end;
end;
