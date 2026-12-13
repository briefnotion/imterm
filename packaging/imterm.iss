; Inno Setup script for the Windows installer.  Built by .github/workflows/release.yml, or by hand from the repository folder:
;   build\package.bat                                  (makes build\imterm-windows\)
;   iscc /DAppVersion=0.2.0-alpha packaging\imterm.iss  (makes build\imterm-<version>-windows-setup.exe)
; It installs for the current user (no administrator needed) into %LOCALAPPDATA%\Programs\imterm, with a Start menu entry and, if asked,
; a desktop icon.  The folder it installs is the same one the portable zip holds (imterm.exe beside OpenConsole.exe).

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif

[Setup]
AppId={{41BB24E7-3716-4AB7-B6F2-C7D25DCCCB61}
AppName=imterm
AppVersion={#AppVersion}
AppPublisher=imterm
AppPublisherURL=https://github.com/briefnotion/imterm
AppSupportURL=https://github.com/briefnotion/imterm/issues
DefaultDirName={autopf}\imterm
DefaultGroupName=imterm
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
SetupIconFile=..\source\imterm.ico
UninstallDisplayIcon={app}\imterm.exe
LicenseFile=..\LICENSE
OutputDir=..\build
OutputBaseFilename=imterm-{#AppVersion}-windows-setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Tasks]
Name: "desktopicon"; Description: "A &desktop icon"; GroupDescription: "Shortcuts:"; Flags: unchecked

[Files]
Source: "..\build\imterm-windows\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{group}\imterm"; Filename: "{app}\imterm.exe"
Name: "{autodesktop}\imterm"; Filename: "{app}\imterm.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\imterm.exe"; Description: "Start imterm"; Flags: nowait postinstall skipifsilent
