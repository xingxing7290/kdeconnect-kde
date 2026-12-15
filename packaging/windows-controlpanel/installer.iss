; SPDX-License-Identifier: GPL-2.0-or-later
; Build with ISCC /DPackageRoot=... /DOutputRoot=... installer.iss
#ifndef PackageRoot
  #error PackageRoot is required
#endif
#ifndef OutputRoot
  #error OutputRoot is required
#endif
#ifndef AppVersionName
  #define AppVersionName "0.1.0-alpha.4"
#endif
#ifndef OutputFilename
  #define OutputFilename "kdeconnect-controlpanel-0.1.0-alpha.4-windows-x64-setup"
#endif
[Setup]
AppId={{F693D92D-5F77-45BB-AB7F-2E77564305EE}
AppName=KDE Control Panel (personal fork)
AppVersion={#AppVersionName}
AppPublisher=xingxing7290 (unofficial personal fork)
AppPublisherURL=https://github.com/xingxing7290/kdeconnect-kde
DefaultDirName=D:\Apps\KDE-ControlPanel
DefaultGroupName=KDE Control Panel (personal fork)
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
OutputDir={#OutputRoot}
OutputBaseFilename={#OutputFilename}
LicenseFile={#PackageRoot}\licenses\kdeconnect\GPL-3.0-only.txt
InfoBeforeFile={#PackageRoot}\THIRD-PARTY-NOTICES.txt
Compression=lzma2/fast
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\bin\kdeconnect-app.exe
CloseApplications=yes
RestartApplications=no
DisableProgramGroupPage=yes
[Files]
Source: "{#PackageRoot}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs; Excludes: "profile\*,*.pdb"
[Icons]
Name: "{group}\KDE Control Panel"; Filename: "{app}\Start-ControlPanel.cmd"; WorkingDir: "{app}"; IconFilename: "{app}\bin\kdeconnect-app.exe"
Name: "{group}\Uninstall KDE Control Panel"; Filename: "{uninstallexe}"
Name: "{group}\Third-party licenses and source"; Filename: "{app}\THIRD-PARTY-NOTICES.txt"
[Run]
Filename: "{app}\Start-ControlPanel.cmd"; Description: "Start KDE Control Panel"; Flags: postinstall shellexec skipifsilent unchecked
; No UninstallDelete: user identities, pairings and settings must survive uninstall.

#if FileExists(PackageRoot + "\bin\avcodec-63.dll")
[Code]
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  BinDir: String;
begin
  Result := '';
  BinDir := ExpandConstant('{app}\bin\');
  if FileExists(BinDir + 'avcodec-62.dll') or
     FileExists(BinDir + 'avdevice-62.dll') or
     FileExists(BinDir + 'avfilter-11.dll') or
     FileExists(BinDir + 'avformat-62.dll') or
     FileExists(BinDir + 'avutil-60.dll') or
     FileExists(BinDir + 'swresample-6.dll') or
     FileExists(BinDir + 'swscale-9.dll') then
  begin
    NeedsRestart := False;
    Log('Blocked installation over the previous FFmpeg 8 runtime. No files were removed.');
    Result := 'This folder contains an older FFmpeg 8 runtime. Close KDE Control Panel, uninstall the old version from Windows Settings, then run this installer again and select the same folder. The KDE Control Panel uninstaller keeps your profile folder; do not delete it.';
  end;
end;
#endif
