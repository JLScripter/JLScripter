; Instalador oficial Windows da JLScript.
; Gere build\jls.exe e execute scripts\Build-WindowsInstaller.ps1.
; A versao vem exclusivamente de version.json por generated-version.iss.

#include "generated-version.iss"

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
SetupIconFile=icons\jlscript.ico
UninstallDisplayIcon={app}\bin\{#AppExeName}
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
ArchitecturesInstallIn64BitMode=x64compatible

[Languages]
Name: "portuguese"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"

[Tasks]
Name: "addpath"; Description: "Adicionar JLScript ao PATH (recomendado)"
Name: "associate"; Description: "Registrar arquivos .jls como codigo-fonte JLScript (recomendado)"
Name: "desktopicon"; Description: "Criar atalho na area de trabalho"
Name: "terminal"; Description: "Abrir terminal apos a instalacao"; Flags: unchecked

[Files]
Source: "..\build\jls.exe"; DestDir: "{app}\bin"; Flags: ignoreversion
Source: "..\build\*.dll"; DestDir: "{app}\bin"; Flags: ignoreversion
Source: "..\libs\*"; DestDir: "{app}\lib"; Flags: ignoreversion recursesubdirs createallsubdirs; Excludes: ".jls-cache\*"
Source: "..\JLS_AI\*"; DestDir: "{app}\tools\JLS_AI"; Flags: ignoreversion recursesubdirs createallsubdirs; Excludes: ".pytest_cache\*,tests\*,*.pyc,*\__pycache__\*"
Source: "jlsai.bat"; DestDir: "{app}\bin"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}\licenses"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}\docs"; Flags: ignoreversion
Source: "version.json"; DestDir: "{app}"; DestName: "VERSION.json"; Flags: ignoreversion
Source: "icons\jlscript.ico"; DestDir: "{app}\assets"; Flags: ignoreversion

[InstallDelete]
Type: filesandordirs; Name: "{app}\JLS_AI"
Type: files; Name: "{app}\jls.exe"
Type: files; Name: "{app}\*.dll"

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
Name: "{group}\Terminal JLScript"; Filename: "{cmd}"; Parameters: "/K ""{app}\bin\{#AppExeName}"""; IconFilename: "{app}\assets\jlscript.ico"
Name: "{group}\Desinstalar JLScript"; Filename: "{uninstallexe}"
Name: "{autodesktop}\JLScript"; Filename: "{cmd}"; Parameters: "/K ""{app}\bin\{#AppExeName}"""; IconFilename: "{app}\assets\jlscript.ico"; Tasks: desktopicon

[Run]
Filename: "{app}\bin\{#AppExeName}"; Parameters: "version"; Description: "Verificar instalacao da JLScript"; Flags: nowait postinstall skipifsilent
Filename: "{cmd}"; Parameters: "/K ""{app}\bin\{#AppExeName}"""; Description: "Abrir terminal JLScript"; Flags: nowait postinstall skipifsilent; Tasks: terminal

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
    RegWriteStringValue(HKCU, EnvironmentKey, 'Path', ExistingPath + InstallDirectory);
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
  if UpdatedPath <> ExistingPath then RegWriteStringValue(HKCU, EnvironmentKey, 'Path', UpdatedPath);
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then begin
    DeleteFile(ExpandConstant('{app}\main.py'));
    if WizardIsTaskSelected('addpath') then AddJlScriptToPath;
  end;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then begin
    RemoveJlScriptFromPath;
  end;
end;
