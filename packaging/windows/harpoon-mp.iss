; Inno Setup script. build.sh collects the files in {#Stage}.
[Setup]
AppId={{6E0B5C3E-6B1B-4C0B-9C55-2B7C4F0E25A1}
AppName=Harpoon MP
AppVersion=2.6
; For one user, without administrator rights: the game writes its logs and the folder player beside itself. Uninstalling leaves that folder.
PrivilegesRequired=lowest
DefaultDirName={localappdata}\Programs\Harpoon MP
DefaultGroupName=Harpoon MP
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.18362
OutputBaseFilename=HarpoonMP-2.6-Setup
Compression=lzma2
SolidCompression=yes
UninstallDisplayIcon={app}\sim_client.exe

[InstallDelete]
; Scenarios of older versions that are no longer in the game. The player's own are in player\scenarios.
Type: files; Name: "{app}\scenarios\*.json"

[Files]
Source: "{#Stage}\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion

[Tasks]
Name: desktopicon; Description: "Create a desktop shortcut"

[Icons]
Name: "{group}\Play Harpoon MP"; Filename: "{app}\Play Harpoon MP.exe"; WorkingDir: "{app}"
Name: "{userdesktop}\Play Harpoon MP"; Filename: "{app}\Play Harpoon MP.exe"; WorkingDir: "{app}"; Tasks: desktopicon
Name: "{group}\Database Editor"; Filename: "{app}\sim_client.exe"; Parameters: "--database"; WorkingDir: "{app}"

[Run]
Filename: "{app}\Play Harpoon MP.exe"; Description: "Play now"; Flags: postinstall skipifsilent nowait

[UninstallDelete]
Type: filesandordirs; Name: "{app}\logs"
