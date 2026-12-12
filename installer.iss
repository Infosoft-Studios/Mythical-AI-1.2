; ================================================================
; Mythical AI 1.2
; Windows Installer
; Infosoft
; ================================================================


#define MyAppName "Mythical AI"
#define MyAppVersion "1.2"
#define MyAppPublisher "Infosoft"
#define MyAppExeName "MythicalAI.exe"


; ================================================================
; SETUP
; ================================================================

[Setup]

; IMPORTANT:
; Keep this AppId unchanged after publishing Mythical AI.
AppId={{69E150CA-9127-47A5-9C90-4F86D2098431}

AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}

AppPublisher={#MyAppPublisher}

DefaultDirName={autopf}\Infosoft\Mythical AI

DefaultGroupName=Mythical AI

DisableProgramGroupPage=yes

UninstallDisplayName={#MyAppName}
UninstallDisplayIcon={app}\{#MyAppExeName}

; ------------------------------------------------
; Architecture
; ------------------------------------------------

ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible


; ------------------------------------------------
; Installer output
; ------------------------------------------------

OutputDir=release

OutputBaseFilename=MythicalAI-Setup

Compression=lzma2

SolidCompression=yes

WizardStyle=modern


; ------------------------------------------------
; Permissions
; ------------------------------------------------

PrivilegesRequired=lowest

PrivilegesRequiredOverridesAllowed=dialog


; ------------------------------------------------
; Misc
; ------------------------------------------------

SetupLogging=yes

CloseApplications=yes

RestartApplications=no


; ================================================================
; LANGUAGES
; ================================================================

[Languages]

Name: "english"; MessagesFile: "compiler:Default.isl"


; ================================================================
; OPTIONAL INSTALLATION TASKS
; ================================================================

[Tasks]

Name: "desktopicon"; \
Description: "Create a desktop shortcut"; \
GroupDescription: "Additional shortcuts:"; \
Flags: unchecked


; ================================================================
; FILES
;
; GitHub Actions creates:
;
; build/
; └── MythicalAI/
;     ├── MythicalAI.exe
;     ├── mythicalbrg.exe
;     ├── interface/
;     ├── models/
;     ├── mcp/
;     ├── roblox/
;     ├── README.md
;     └── LICENSE
;
; We package the complete directory.
; ================================================================

[Files]

Source: "build\MythicalAI\*"; \
DestDir: "{app}"; \
Flags: ignoreversion recursesubdirs createallsubdirs


; ================================================================
; SHORTCUTS
; ================================================================

[Icons]

; Start Menu

Name: "{autoprograms}\Mythical AI"; \
Filename: "{app}\{#MyAppExeName}"; \
WorkingDir: "{app}"; \
Comment: "Launch Mythical AI"


; Optional desktop shortcut

Name: "{autodesktop}\Mythical AI"; \
Filename: "{app}\{#MyAppExeName}"; \
WorkingDir: "{app}"; \
Comment: "Launch Mythical AI"; \
Tasks: desktopicon


; ================================================================
; RUN AFTER INSTALL
; ================================================================

[Run]

Filename: "{app}\{#MyAppExeName}"; \
WorkingDir: "{app}"; \
Description: "Launch Mythical AI"; \
Flags: nowait postinstall skipifsilent


; ================================================================
; CLEANUP
; ================================================================

[UninstallDelete]

; Runtime/temp files can eventually be added here if Mythical
; creates its own cache directory.
;
; Do NOT delete user project data here.
