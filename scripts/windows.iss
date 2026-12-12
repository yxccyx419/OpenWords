#define AppName "OpenWords"
#define ProjectUrl "https://github.com/yxccyx419/" + AppName

[Setup]
AppId=yxccyx419.{#AppName}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=yxccyx419
AppPublisherURL={#ProjectUrl}
AppSupportURL={#ProjectUrl}/issues
AppUpdatesURL={#ProjectUrl}/releases/latest
DefaultDirName={localappdata}\Programs\{#AppName}
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
UninstallDisplayIcon={app}\{#AppName}.exe
SetupIconFile=..\openwords.ico
VersionInfoVersion={#AppVersion}.0
OutputBaseFilename={#AppName}-{#AppVersion}-Windows-x64-Setup
WizardStyle=modern
DisableProgramGroupPage=yes
DisableWelcomePage=no
InfoBeforeFile={#Stage}\NOTICE.txt
Compression=lzma2/max
SolidCompression=yes
RestartApplications=no

[Files]
Source: "{#Stage}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{userprograms}\{#AppName}"; Filename: "{app}\{#AppName}.exe"; WorkingDir: "{app}"

[Run]
Filename: "https://www.libreoffice.org/download/download-libreoffice/"; Description: "Open the LibreOffice download page for DOCX support"; Flags: postinstall shellexec unchecked skipifsilent nowait; Check: not FileExists(ExpandConstant('{commonpf64}\LibreOffice\program\soffice.exe'))
Filename: "{app}\{#AppName}.exe"; Description: "Launch {#AppName}"; Flags: nowait postinstall skipifsilent
