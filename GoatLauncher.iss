#define AppName "Launcher Goat"
#define AppVersion "2.0.2"
#define AppExeName "Goat Launcher.exe"
#define BuildDir "..\out\build\qt-mingw-release-win11"

[Setup]
AppId={{3E9B2E37-2E9C-4C0A-ABF9-B72147A9F2A1}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
DefaultDirName={localappdata}\Programs\Launcher Goat
DefaultGroupName=Launcher Goat
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
OutputDir=.
OutputBaseFilename=Launcher Goat Setup
SetupIconFile=..\recurses\photo\goat_launcher_icon.ico
UninstallDisplayIcon={app}\{#AppExeName}
InfoBeforeFile=Informacoes-de-Instalacao.txt
WizardStyle=modern
Compression=lzma2/ultra64
SolidCompression=yes
; O ícone do instalador não substitui uma assinatura Authenticode.

[Languages]
Name: "brazilianportuguese"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"

[Tasks]
Name: "desktopicon"; Description: "Criar atalho na Área de Trabalho"; GroupDescription: "Atalhos:"; Flags: unchecked

[Files]
Source: "{#BuildDir}\{#AppExeName}"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\*.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\generic\*"; DestDir: "{app}\generic"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#BuildDir}\iconengines\*"; DestDir: "{app}\iconengines"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#BuildDir}\imageformats\*"; DestDir: "{app}\imageformats"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#BuildDir}\networkinformation\*"; DestDir: "{app}\networkinformation"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#BuildDir}\platforms\*"; DestDir: "{app}\platforms"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#BuildDir}\styles\*"; DestDir: "{app}\styles"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#BuildDir}\tls\*"; DestDir: "{app}\tls"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#BuildDir}\translations\*"; DestDir: "{app}\translations"; Flags: ignoreversion recursesubdirs createallsubdirs
; Distribui somente os avisos/fontes das dependências ainda usadas pelo launcher.
Source: "..\LICENSING\Qt-Sources\*"; DestDir: "{app}\Licenses\Qt-Sources"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\LICENSING\Qt-SBOM\*"; DestDir: "{app}\Licenses\Qt-SBOM"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\LICENSING\MinGW-Licenses\*"; DestDir: "{app}\Licenses\MinGW-Licenses"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\LICENSING\GPL-3.0.txt"; DestDir: "{app}\Licenses"; Flags: ignoreversion
Source: "..\LICENSING\LGPL-3.0.txt"; DestDir: "{app}\Licenses"; Flags: ignoreversion
Source: "..\LICENSING\THIRD-PARTY-NOTICES.md"; DestDir: "{app}\Licenses"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion
Source: "..\recurses\photo\goat_launcher_icon.ico"; DestDir: "{app}"; DestName: "GoatLauncher.ico"; Flags: ignoreversion
Source: "..\modpacks.json"; DestDir: "{app}"; Flags: onlyifdoesntexist uninsneveruninstall
Source: "..\update-config.json"; DestDir: "{app}"; Flags: uninsneveruninstall
Source: "DadosIniciais\skins.json"; DestDir: "{app}"; Flags: onlyifdoesntexist uninsneveruninstall
Source: "DadosIniciais\usuarios.json"; DestDir: "{app}"; Flags: onlyifdoesntexist uninsneveruninstall
Source: "DadosIniciais\hospital_records.json"; DestDir: "{app}"; Flags: onlyifdoesntexist uninsneveruninstall

[Icons]
Name: "{group}\Launcher Goat"; Filename: "{app}\{#AppExeName}"; WorkingDir: "{app}"
Name: "{autodesktop}\Launcher Goat"; Filename: "{app}\{#AppExeName}"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppExeName}"; Description: "Abrir Launcher Goat"; WorkingDir: "{app}"; Flags: postinstall nowait skipifsilent

