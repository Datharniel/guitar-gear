; The Windows installer (milestone 12), built with Inno Setup 6 on GitHub Actions (.github/workflows/windows.yml).
; Run by hand: iscc /DAppVersion=0.1.0 /DPackageDir=<folder with DarkProwler.vst3 and DarkProwler.exe> installer\windows\DarkProwler.iss
;
; Installs the VST3 where every Windows host looks (C:\Program Files\Common Files\VST3) and the standalone app in
; Program Files, with a Start menu shortcut. Needs administrator rights (Program Files). Never touches
; %APPDATA%\DarkProwler (presets, settings, tones, drum kits): uninstalling leaves them.

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef PackageDir
  #define PackageDir "..\..\package"
#endif

[Setup]
; Never change AppId: Windows uses it to recognise an update of the same program.
AppId={{A8831250-45AA-460D-8744-273179045879}
AppName=Dark Prowler
AppVersion={#AppVersion}
AppVerName=Dark Prowler {#AppVersion}
AppPublisher=Datharniel
DefaultDirName={autopf}\DarkProwler
DefaultGroupName=Dark Prowler
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
LicenseFile=license.txt
InfoAfterFile=after-install.txt
OutputDir=..\..\installer-output
OutputBaseFilename=DarkProwler-{#AppVersion}-Windows-setup
UninstallDisplayName=Dark Prowler
UninstallDisplayIcon={app}\DarkProwler.exe
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes

[InstallDelete]
; The plugin was called DsGuitarGear until 13 Nov 2026: its old VST3 carries the same IDs (hosts would list it twice).
Type: filesandordirs; Name: "{commoncf64}\VST3\DsGuitarGear.vst3"
Type: filesandordirs; Name: "{autopf}\DsGuitarGear"
Type: filesandordirs; Name: "{autoprograms}\D's Guitar Gear"

[Types]
Name: "full"; Description: "VST3 plugin and standalone app"
Name: "custom"; Description: "Choose"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 plugin (REAPER and most hosts), in Common Files\VST3"; Types: full custom
Name: "app"; Description: "Standalone app"; Types: full custom

[Files]
Source: "{#PackageDir}\DarkProwler.vst3\*"; DestDir: "{commoncf64}\VST3\DarkProwler.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#PackageDir}\DarkProwler.exe"; DestDir: "{app}"; Components: app; Flags: ignoreversion
Source: "{#PackageDir}\README-Windows.md"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\Dark Prowler"; Filename: "{app}\DarkProwler.exe"; Components: app
Name: "{group}\Uninstall Dark Prowler"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\DarkProwler.exe"; Description: "Open Dark Prowler now (start at a low volume)"; Components: app; Flags: nowait postinstall skipifsilent unchecked
