; Inno Setup 6 Script - VN Lunar Calendar v1.0.0.0
; Không yêu cầu quyền Administrator (PrivilegesRequired=lowest), tự đóng bản cũ, bảo toàn events.txt khi gỡ.

#define MyAppName "VN Lunar Calendar"
#define MyAppVersion "1.0.0.0"
#define MyAppPublisher "MuaSimSoDep.Com"
#define MyAppURL "https://muasimsodep.com"
#define MyAppExeName "VN_LunarCalendar.exe"

[Setup]
AppId={{9F6C4B12-7E8A-4D31-B204-8E3A5D91C402}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} v{#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
AppUpdatesURL={#MyAppURL}
DefaultDirName={localappdata}\VN_LunarCalendar
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
AppMutex=Local\VN_LunarCalendar_SingleInstance
CloseApplications=force
RestartApplications=no
OutputDir=..\release
OutputBaseFilename=VN_LunarCalendar_Setup_v{#MyAppVersion}
SetupIconFile=..\resources\vn_lunar.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
UninstallDisplayName={#MyAppName}
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
VersionInfoVersion={#MyAppVersion}
VersionInfoCompany={#MyAppPublisher}
VersionInfoDescription=Lịch Âm Việt Nam cho Taskbar Windows 10/11
VersionInfoCopyright=© 2027 MuaSimSoDep.Com. All rights reserved.

[Languages]
Name: "vietnamese"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "startmenu"; Description: "Tạo lối tắt trong Start Menu"; GroupDescription: "Tùy chọn cài đặt:"
Name: "desktopicon"; Description: "Tạo lối tắt ngoài màn hình Desktop"; GroupDescription: "Tùy chọn cài đặt:"; Flags: unchecked
Name: "autostart"; Description: "Tự động chạy cùng Windows (khuyên dùng)"; GroupDescription: "Tùy chọn hệ thống:"

[Files]
Source: "..\{#MyAppExeName}"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\README.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\CHANGELOG.md"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{userprograms}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: startmenu
Name: "{userdesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "VN_LunarCalendar"; ValueData: """{app}\{#MyAppExeName}"" --auto"; Tasks: autostart; Flags: uninsdeletevalue

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "Khởi chạy {#MyAppName} ngay bây giờ"; Flags: nowait postinstall skipifsilent

[Code]
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  AppEvents, AppDataDir, AppDataEvents: string;
  HasAppEvents, HasAppDataEvents: Boolean;
  KeepEvents: Boolean;
begin
  if CurUninstallStep = usPostUninstall then
  begin
    { Gỡ sạch khóa tự khởi động và cấu hình trong HKCU }
    RegDeleteValue(HKEY_CURRENT_USER, 'Software\Microsoft\Windows\CurrentVersion\Run', 'VN_LunarCalendar');
    RegDeleteKeyIncludingSubkeys(HKEY_CURRENT_USER, 'Software\VN_LunarCalendar');

    AppEvents := ExpandConstant('{app}\events.txt');
    AppDataDir := ExpandConstant('{userappdata}\VN_LunarCalendar');
    AppDataEvents := AppDataDir + '\events.txt';
    HasAppEvents := FileExists(AppEvents);
    HasAppDataEvents := FileExists(AppDataEvents);

    if HasAppEvents or HasAppDataEvents then
    begin
      if UninstallSilent then
      begin
        { Mặc định giữ lại dữ liệu sự kiện cá nhân khi gỡ im lặng (/SILENT) }
        KeepEvents := True;
      end
      else
      begin
        KeepEvents := (MsgBox(
          'Phát hiện file sự kiện cá nhân (events.txt).' + #13#10 +
          'Bạn có muốn GIỮ LẠI dữ liệu sự kiện này không?' + #13#10#13#10 +
          'Chọn Yes để giữ lại (khuyên dùng), chọn No để xóa vĩnh viễn.',
          mbConfirmation, MB_YESNO) = IDYES);
      end;

      if not KeepEvents then
      begin
        if HasAppEvents then DeleteFile(AppEvents);
        if HasAppDataEvents then DeleteFile(AppDataEvents);
        RemoveDir(AppDataDir);
      end;
    end;

    RemoveDir(ExpandConstant('{app}'));
  end;
end;
