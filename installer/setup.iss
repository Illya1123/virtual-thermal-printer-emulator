; Built by "build.bat setup" into dist\setup-<version>.exe
#define Version Trim(FileRead(FileOpen("..\VERSION")))

[Setup]
AppId={{7C0B6E0B-5B0E-4B52-9B1C-3B1F5D1E9A10}
AppName=Virtual Bill Printer
AppVersion={#Version}
AppPublisher=Illya1123
AppPublisherURL=https://github.com/Illya1123/virtual-thermal-printer-emulator
DefaultDirName={autopf}\Virtual Bill Printer
DisableProgramGroupPage=yes
LicenseFile=..\LICENSE.md
OutputDir=..\dist
OutputBaseFilename=setup-{#Version}
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
PrivilegesRequired=admin
CloseApplications=yes
WizardStyle=modern
UninstallDisplayIcon={app}\virtual-bill.exe

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a &desktop shortcut"
Name: "firewall"; Description: "Allow printing from other computers on the &LAN (Windows Firewall)"

[Files]
Source: "..\virtual-bill.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\THIRD_PARTY.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\Virtual Bill Printer"; Filename: "{app}\virtual-bill.exe"
Name: "{autodesktop}\Virtual Bill Printer"; Filename: "{app}\virtual-bill.exe"; Tasks: desktopicon

[Run]
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""Virtual Bill Printer"""; Flags: runhidden
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall add rule name=""Virtual Bill Printer"" dir=in action=allow protocol=TCP program=""{app}\virtual-bill.exe"" remoteip=localsubnet profile=any"; Flags: runhidden; Tasks: firewall
Filename: "{app}\virtual-bill.exe"; Description: "Start Virtual Bill Printer"; Flags: nowait postinstall skipifsilent runasoriginaluser

[UninstallRun]
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""Virtual Bill Printer"""; Flags: runhidden; RunOnceId: "Firewall"
