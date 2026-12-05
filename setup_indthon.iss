#define MyAppName "Indthon"
#define MyAppVersion "1.0.0"
#define MyAppPublisher "Tim Pengembang Indthon"
#define MyAppExeName "indthon.exe"

[Setup]
AppId={{8E4F2A10-9B3C-4D7E-A12F-6C8B9D0E1F2A}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
AllowNoIcons=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
OutputDir=Output
OutputBaseFilename=Indthon-{#MyAppVersion}-Setup
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
ChangesEnvironment=yes
ChangesAssociations=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "addtopath"; Description: "Tambahkan Indthon ke variabel lingkungan PATH (Direkomendasikan)"; GroupDescription: "Opsi Tambahan:"
Name: "associate"; Description: "Asosiasikan berkas berekstensi .indo dengan Indthon"; GroupDescription: "Opsi Tambahan:"

[Files]
Source: "dist_paket\indthon.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "dist_paket\BACA_SAYA.txt"; DestDir: "{app}"; Flags: ignoreversion isreadme
Source: "dist_paket\contoh\*"; DestDir: "{app}\contoh"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Indthon Interaktif (REPL)"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\Folder Contoh Program"; Filename: "{app}\contoh"
Name: "{group}\Panduan Singkat"; Filename: "{app}\BACA_SAYA.txt"
Name: "{group}\Hapus Instalasi Indthon"; Filename: "{uninstallexe}"

[Registry]
Root: HKA; Subkey: "Software\Classes\.indo"; ValueType: string; ValueName: ""; ValueData: "Indthon.Berkas"; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Indthon.Berkas"; ValueType: string; ValueName: ""; ValueData: "Program Sumber Indthon"; Flags: uninsdeletekey; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Indthon.Berkas\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\{#MyAppExeName},0"; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Indthon.Berkas\shell\open\command"; ValueType: string; ValueName: ""; ValueData: "cmd.exe /k """"{app}\{#MyAppExeName}"" ""%1"""""; Tasks: associate

[Code]
function GetEnvRootKey: Integer;
begin
  if IsAdminInstallMode then
    Result := HKEY_LOCAL_MACHINE
  else
    Result := HKEY_CURRENT_USER;
end;

function GetEnvSubKey: String;
begin
  if IsAdminInstallMode then
    Result := 'SYSTEM\CurrentControlSet\Control\Session Manager\Environment'
  else
    Result := 'Environment';
end;

procedure AddToPath(NewPath: String);
var
  OrigPath: String;
begin
  if not RegQueryStringValue(GetEnvRootKey, GetEnvSubKey, 'Path', OrigPath) then
    OrigPath := '';

  if Pos(';' + Uppercase(NewPath) + ';', ';' + Uppercase(OrigPath) + ';') > 0 then
    exit;

  if (OrigPath <> '') and (OrigPath[Length(OrigPath)] <> ';') then
    OrigPath := OrigPath + ';';

  OrigPath := OrigPath + NewPath;
  RegWriteExpandStringValue(GetEnvRootKey, GetEnvSubKey, 'Path', OrigPath);
end;

procedure RemoveFromPath(TargetPath: String);
var
  OrigPath, PaddedPath, TargetToken: String;
  P: Integer;
begin
  if not RegQueryStringValue(GetEnvRootKey, GetEnvSubKey, 'Path', OrigPath) then
    exit;

  PaddedPath := ';' + OrigPath + ';';
  TargetToken := ';' + TargetPath + ';';
  P := Pos(Uppercase(TargetToken), Uppercase(PaddedPath));
  if P > 0 then
  begin
    Delete(PaddedPath, P, Length(TargetToken) - 1);
    if (Length(PaddedPath) > 0) and (PaddedPath[1] = ';') then
      Delete(PaddedPath, 1, 1);
    if (Length(PaddedPath) > 0) and (PaddedPath[Length(PaddedPath)] = ';') then
      Delete(PaddedPath, Length(PaddedPath), 1);
    RegWriteExpandStringValue(GetEnvRootKey, GetEnvSubKey, 'Path', PaddedPath);
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if (CurStep = ssPostInstall) and WizardIsTaskSelected('addtopath') then
    AddToPath(ExpandConstant('{app}'));
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then
    RemoveFromPath(ExpandConstant('{app}'));
end;
