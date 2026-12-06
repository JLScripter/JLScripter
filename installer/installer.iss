; Instalador oficial Windows da JLScript.
; Gere build\jls.exe e execute scripts\Build-WindowsInstaller.ps1.
; A versao vem exclusivamente de version.json por generated-version.iss.

#include "generated-version.iss"
#ifndef JlsBuildDir
  #define JlsBuildDir "..\build"
#endif

[Setup]
AppId={{B2D5C146-2E80-4E12-AF29-A69185E2B6C9}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher={#AppPublisher}
AppPublisherURL={#AppURL}
AppSupportURL={#AppURL}/issues
AppUpdatesURL={#AppURL}/releases
VersionInfoVersion={#AppVersion}.{#AppBuild}
VersionInfoCompany={#AppPublisher}
VersionInfoDescription=Instalador oficial da JLScript
VersionInfoProductName=JLScript
VersionInfoProductVersion={#AppVersion}
SetupIconFile=icons\installer.ico
WizardImageFile=assets\wizard-large.bmp
WizardSmallImageFile=assets\wizard-small.bmp
UninstallDisplayIcon={app}\assets\jlscript.ico
DefaultDirName={localappdata}\Programs\JLScript
DefaultGroupName=JLScript
PrivilegesRequired=lowest
OutputDir=output
OutputBaseFilename={#SetupOutputBase}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName=JLScript
ChangesEnvironment=yes
ChangesAssociations=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible

[Languages]
Name: "portuguese"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"

[Tasks]
Name: "addpath"; Description: "Adicionar JLScript ao PATH (recomendado)"
Name: "associate"; Description: "Registrar arquivos .jls como codigo-fonte JLScript (recomendado)"
Name: "desktopicon"; Description: "Criar atalho na area de trabalho"
Name: "terminal"; Description: "Abrir terminal apos a instalacao"; Flags: unchecked

[Files]
Source: "{#JlsBuildDir}\jls.exe"; DestDir: "{app}\bin"; Flags: ignoreversion
#include "generated-runtime-files.iss"
Source: "..\libs\*"; DestDir: "{app}\lib"; Flags: ignoreversion recursesubdirs createallsubdirs; Excludes: ".jls-cache\*"
Source: "..\JLS_AI\*"; DestDir: "{app}\tools\JLS_AI"; Flags: ignoreversion recursesubdirs createallsubdirs; Excludes: ".pytest_cache\*,tests\*,studio\test\*,*.pyc,*\__pycache__\*,.env*,*.gguf"
Source: "..\JLS_AI\.env.example"; DestDir: "{app}\tools\JLS_AI"; Flags: ignoreversion
Source: "..\jls-registrer\cli\*.mjs"; DestDir: "{app}\tools\jls-registrer\cli"; Flags: ignoreversion
Source: "..\jls-registrer\cli\*.ps1"; DestDir: "{app}\tools\jls-registrer\cli"; Flags: ignoreversion
Source: "..\jls-registrer\shared\*.mjs"; DestDir: "{app}\tools\jls-registrer\shared"; Flags: ignoreversion
Source: "..\jls-registrer\docs\CLI.md"; DestDir: "{app}\docs"; DestName: "REGISTRY_CLI.md"; Flags: ignoreversion
Source: "jlsai.bat"; DestDir: "{app}\bin"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}\licenses"; Flags: ignoreversion
Source: "..\third_party\webview2\LICENSE.txt"; DestDir: "{app}\licenses"; DestName: "WebView2-LICENSE.txt"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}\docs"; Flags: ignoreversion
Source: "version.json"; DestDir: "{app}"; DestName: "VERSION.json"; Flags: ignoreversion
Source: "icons\jlscript.ico"; DestDir: "{app}\assets"; Flags: ignoreversion

[InstallDelete]
Type: files; Name: "{app}\jls.exe"

[Registry]
Root: HKCU; Subkey: "Software\Classes\.jls"; ValueType: string; ValueName: ""; ValueData: "JLScript.Source"; Flags: uninsdeletevalue; Tasks: associate
Root: HKCU; Subkey: "Software\Classes\.jls\OpenWithProgids"; ValueType: none; ValueName: "JLScript.Source"; Flags: uninsdeletevalue; Tasks: associate
Root: HKCU; Subkey: "Software\Classes\JLScript.Source"; ValueType: string; ValueName: ""; ValueData: "Arquivo-fonte JLScript"; Flags: uninsdeletekey; Tasks: associate
Root: HKCU; Subkey: "Software\Classes\JLScript.Source"; ValueType: string; ValueName: "FriendlyTypeName"; ValueData: "Arquivo-fonte JLScript"; Tasks: associate
Root: HKCU; Subkey: "Software\Classes\JLScript.Source\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\assets\jlscript.ico,0"; Tasks: associate
Root: HKCU; Subkey: "Software\Classes\JLScript.Source\shell\open"; ValueType: string; ValueName: ""; ValueData: "Abrir para editar"; Tasks: associate
Root: HKCU; Subkey: "Software\Classes\JLScript.Source\shell\open\command"; ValueType: string; ValueName: ""; ValueData: "{sys}\notepad.exe ""%1"""; Tasks: associate
Root: HKCU; Subkey: "Software\Classes\JLScript.Source\shell\run"; ValueType: string; ValueName: ""; ValueData: "Executar com JLScript"; Tasks: associate
Root: HKCU; Subkey: "Software\Classes\JLScript.Source\shell\run\command"; ValueType: string; ValueName: ""; ValueData: """{app}\bin\jls.exe"" run ""%1"""; Tasks: associate

[Icons]
Name: "{group}\Terminal JLScript"; Filename: "{app}\bin\{#AppExeName}"; IconFilename: "{app}\assets\jlscript.ico"
Name: "{group}\Desinstalar JLScript"; Filename: "{uninstallexe}"; IconFilename: "{app}\assets\jlscript.ico"
Name: "{autodesktop}\JLScript"; Filename: "{app}\bin\{#AppExeName}"; IconFilename: "{app}\assets\jlscript.ico"; Tasks: desktopicon

[Run]
Filename: "{app}\bin\{#AppExeName}"; Parameters: "version"; Description: "Verificar instalacao da JLScript"; Flags: nowait postinstall skipifsilent
Filename: "{app}\bin\{#AppExeName}"; Description: "Abrir terminal JLScript"; Flags: nowait postinstall skipifsilent; Tasks: terminal

[Code]
const EnvironmentKey = 'Environment';

function PathContains(const ExistingPath, Directory: string): Boolean;
begin
  Result := Pos(';' + Uppercase(Directory) + ';', ';' + Uppercase(ExistingPath) + ';') > 0;
end;

procedure AddJlScriptToPath;
var ExistingPath, InstallDirectory: string;
begin
  InstallDirectory := ExpandConstant('{app}\bin');
  if not RegQueryStringValue(HKCU, EnvironmentKey, 'Path', ExistingPath) then ExistingPath := '';
  if not PathContains(ExistingPath, InstallDirectory) then begin
    if ExistingPath <> '' then ExistingPath := ExistingPath + ';';
    RegWriteExpandStringValue(HKCU, EnvironmentKey, 'Path', ExistingPath + InstallDirectory);
  end;
end;

procedure RemoveJlScriptFromPath;
var ExistingPath, UpdatedPath, InstallDirectory: string;
begin
  InstallDirectory := ExpandConstant('{app}\bin');
  if not RegQueryStringValue(HKCU, EnvironmentKey, 'Path', ExistingPath) then Exit;
  UpdatedPath := ';' + ExistingPath + ';';
  StringChange(UpdatedPath, ';' + InstallDirectory + ';', ';');
  if Copy(UpdatedPath, 1, 1) = ';' then Delete(UpdatedPath, 1, 1);
  if (Length(UpdatedPath) > 0) and (UpdatedPath[Length(UpdatedPath)] = ';') then Delete(UpdatedPath, Length(UpdatedPath), 1);
  if UpdatedPath <> ExistingPath then RegWriteExpandStringValue(HKCU, EnvironmentKey, 'Path', UpdatedPath);
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then begin
    if WizardIsTaskSelected('addpath') then AddJlScriptToPath;
  end;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then begin
    RemoveJlScriptFromPath;
  end;
end;
