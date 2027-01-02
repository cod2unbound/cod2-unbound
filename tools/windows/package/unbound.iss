#include "release.iss"

#define Launcher "CoD2Unbound.Windows.exe"
#define PublicLauncherId "CoD2Unbound.Launcher"
#define TestLauncherId "CoD2Unbound.Launcher.Fixture"
#define PublicToastActivator "69ACDCFD-2F69-4474-B721-7E235B7E784F"
#define TestToastActivator "21BB89EE-DB3A-407B-A149-B51C19E4E5E4"
#if FileExists(Payload + "\launcher\" + Launcher)
  #define HasLauncher
#endif

#ifdef FixtureIdentity
  #define Product "CoD2 Unbound Test"
  #define ProductId "CoD2UnboundTest"
  #define LauncherId TestLauncherId
  #define OtherLauncherId PublicLauncherId
  #define ToastActivator TestToastActivator
  #define DemoExtension ".cod2-unbound-test-demo"
  #define ConfigExtension ".cod2-unbound-test-config"
  #define OriginalScheme "cod2-test"
  #define Cod2xScheme "cod2x-test"
  #define SetupScheme "cod2unbound-test"
#else
  #define Product "CoD2 Unbound"
  #define ProductId "CoD2Unbound"
  #define LauncherId PublicLauncherId
  #define OtherLauncherId TestLauncherId
  #define ToastActivator PublicToastActivator
  #define DemoExtension ".dm_1"
  #define ConfigExtension ".cfg"
  #define OriginalScheme "cod2"
  #define Cod2xScheme "cod2x"
  #define SetupScheme "cod2unbound"
#endif
#define InstallDir "{autopf}\" + Product

[Setup]
AppId={#ProductId}
AppName={#Product}
AppVersion={#ReleaseVersion}
AppPublisher={#Company}
VersionInfoCompany={#Company}
VersionInfoProductName={#Product}
#ifdef HasLauncher
VersionInfoDescription={#Product} Setup with recovery
#endif
VersionInfoProductVersion={#ReleaseVersion}
VersionInfoProductTextVersion={#ReleaseVersion}
VersionInfoVersion={#ReleaseVersion}
VersionInfoTextVersion={#ReleaseVersion}
DefaultDirName={#InstallDir}
DefaultGroupName={#Product}
DisableDirPage=yes
DisableProgramGroupPage=yes
UsePreviousAppDir=no
#ifdef FixtureIdentity
UsePreviousGroup=no
#endif
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
SetupArchitecture=x64
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.19041
OutputDir={#Artifacts}
#ifdef CampaignFixture
  #ifndef FixtureIdentity
    #error Campaign checks require the separate fixture application
  #endif
  #ifndef HasLauncher
    #error Campaign checks require the fixture launcher
  #endif
OutputBaseFilename=CoD2-Unbound-Test-{#ReleaseVersion}-campaign-setup
#else
OutputBaseFilename=CoD2-Unbound-{#ReleaseVersion}-windows-x64-setup
SignedUninstaller=yes
SignedUninstallerDir={#Uninstallers}
#endif
Compression=lzma2
SolidCompression=yes
LZMANumBlockThreads=1
CloseApplications=no
RestartApplications=no
SetupMutex={#ProductId}Setup
UninstallFilesDir={app}
SetupLogging=yes
#ifdef HasLauncher
ChangesAssociations=yes
UninstallDisplayIcon={app}\launcher\{#Launcher}
#endif

[Messages]
WinVersionTooLowError=CoD2 Unbound requires Windows 10 (build 19041 or later) or Windows 11.
WindowsVersionNotSupported=CoD2 Unbound Setup needs an x64-compatible PC running Windows 10 (build 19041 or later) or Windows 11.
#ifdef HasLauncher
ConfirmUninstall=Remove %1 and its installed files?
#else
ConfirmUninstall=Remove %1 and its installed files? Your loadouts, settings, screenshots, demos and CD key will stay in place.
#endif

[Files]
Source: "{#Payload}\original\cod2_win32.exe"; DestDir: "{app}\original"; Flags: ignoreversion
Source: "{#Payload}\original\cod2_win32_ded.exe"; DestDir: "{app}\original"; Flags: ignoreversion
Source: "{#Payload}\cod2x\cod2_win32.exe"; DestDir: "{app}\cod2x"; Flags: ignoreversion
Source: "{#Payload}\cod2x\cod2_win32_ded.exe"; DestDir: "{app}\cod2x"; Flags: ignoreversion
Source: "{#Payload}\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\NOTICE.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\CREDITS.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\THIRD-PARTY.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\RELEASE_VERSION"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\SHA256SUMS"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\README-server.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\server.cfg"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\licenses\*.txt"; DestDir: "{app}\licenses"; Flags: ignoreversion
#ifdef HasLauncher
#ifndef CampaignFixture
Source: "{#Payload}\payload.cat"; DestDir: "{app}"; Flags: ignoreversion
#endif
Source: "{#Payload}\launcher\*"; DestDir: "{app}\launcher"; Flags: ignoreversion recursesubdirs createallsubdirs
#endif

[Icons]
#ifdef HasLauncher
Name: "{group}\{#Product}"; Filename: "{app}\launcher\{#Launcher}"; WorkingDir: "{sys}"; AppUserModelID: "{#LauncherId}"; AppUserModelToastActivatorCLSID: "{#ToastActivator}"
#else
Name: "{group}\{#Product} (Original 1.3)"; Filename: "{app}\original\cod2_win32.exe"; WorkingDir: "{sys}"
Name: "{group}\{#Product} (CoD2x)"; Filename: "{app}\cod2x\cod2_win32.exe"; WorkingDir: "{sys}"
#endif
Name: "{group}\Dedicated Server Guide"; Filename: "{app}\README-server.txt"; WorkingDir: "{sys}"

#ifdef HasLauncher
[InstallDelete]
Type: files; Name: "{group}\{#Product} (Original 1.3).lnk"
Type: files; Name: "{group}\{#Product} (CoD2x).lnk"

[Tasks]
Name: "links"; Description: "Handle server and player setup links when no other app handles them"; Flags: unchecked

[Registry]
; Register() uses the existing per-user activator when its LocalServer32 is present.
Root: HKCU64; Subkey: "Software\Classes\AppUserModelId\{#LauncherId}"; ValueType: string; ValueName: "CustomActivator"; ValueData: "{{{#ToastActivator}}"; Flags: uninsdeletekey
Root: HKCU64; Subkey: "Software\Classes\AppUserModelId\{#LauncherId}"; ValueType: string; ValueName: "DisplayName"; ValueData: "{#Product}"
Root: HKCU64; Subkey: "Software\Classes\AppUserModelId\{#LauncherId}"; ValueType: expandsz; ValueName: "IconUri"; ValueData: "{app}\launcher\Assets\mark-48.png"
Root: HKCU64; Subkey: "Software\Classes\CLSID\{{{#ToastActivator}}"; ValueType: none; Flags: uninsdeletekey
Root: HKCU64; Subkey: "Software\Classes\CLSID\{{{#ToastActivator}}\LocalServer32"; ValueType: string; ValueData: """{app}\launcher\{#Launcher}"" ----AppNotificationActivated:"
Root: HKA; Subkey: "Software\Classes\{#ProductId}.Demo"; ValueType: string; ValueData: "Call of Duty 2 demo"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\{#ProductId}.Demo\shell\open\command"; ValueType: string; ValueData: """{app}\launcher\{#Launcher}"" ""%1"""
Root: HKA; Subkey: "Software\Classes\{#DemoExtension}\OpenWithProgids"; ValueType: string; ValueName: "{#ProductId}.Demo"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKA; Subkey: "Software\Classes\{#ProductId}.Config"; ValueType: string; ValueData: "Call of Duty 2 config"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\{#ProductId}.Config\shell\open\command"; ValueType: string; ValueData: """{app}\launcher\{#Launcher}"" ""%1"""
Root: HKA; Subkey: "Software\Classes\{#ConfigExtension}\OpenWithProgids"; ValueType: string; ValueName: "{#ProductId}.Config"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKA; Subkey: "Software\Classes\{#Cod2xScheme}"; ValueType: string; ValueData: "URL:CoD2x server link"; Tasks: links; Check: CanRegisterLink('{#Cod2xScheme}')
Root: HKA; Subkey: "Software\Classes\{#Cod2xScheme}"; ValueType: string; ValueName: "URL Protocol"; Tasks: links; Check: CanRegisterLink('{#Cod2xScheme}')
Root: HKA; Subkey: "Software\Classes\{#Cod2xScheme}\shell\open\command"; ValueType: string; ValueData: """{app}\launcher\{#Launcher}"" ""%1"""; Tasks: links; Check: CanRegisterLink('{#Cod2xScheme}')
Root: HKA; Subkey: "Software\Classes\{#OriginalScheme}"; ValueType: string; ValueData: "URL:CoD2x server link"; Tasks: links; Check: CanRegisterLink('{#OriginalScheme}')
Root: HKA; Subkey: "Software\Classes\{#OriginalScheme}"; ValueType: string; ValueName: "URL Protocol"; Tasks: links; Check: CanRegisterLink('{#OriginalScheme}')
Root: HKA; Subkey: "Software\Classes\{#OriginalScheme}\shell\open\command"; ValueType: string; ValueData: """{app}\launcher\{#Launcher}"" ""%1"""; Tasks: links; Check: CanRegisterLink('{#OriginalScheme}')
Root: HKCU64; Subkey: "Software\Classes\{#SetupScheme}"; ValueType: string; ValueData: "URL:CoD2 Unbound player setup link"; Tasks: links; Check: CanRegisterLink('{#SetupScheme}')
Root: HKCU64; Subkey: "Software\Classes\{#SetupScheme}"; ValueType: string; ValueName: "URL Protocol"; Tasks: links; Check: CanRegisterLink('{#SetupScheme}')
Root: HKCU64; Subkey: "Software\Classes\{#SetupScheme}\shell\open\command"; ValueType: string; ValueData: """{app}\launcher\{#Launcher}"" ""%1"""; Tasks: links; Check: CanRegisterLink('{#SetupScheme}')

[Run]
Filename: "{app}\launcher\{#Launcher}"; WorkingDir: "{sys}"; Description: "Launch {#Product}"; Flags: postinstall nowait skipifsilent unchecked runasoriginaluser
#endif

[Code]
const
#ifdef HasLauncher
  TransactionKey = 'Software\{#ProductId}\InstallTransaction';
  RetryWindowMs = 15000;
  RetryIntervalMs = 250;
  ErrorAccessDenied = 5;
  ErrorSharingViolation = 32;
  MoveFileWriteThrough = 8;
#endif
  ArmEmulationNotice = 'CoD2 Unbound has not been tested on Arm PCs. It runs here through Windows'' x64 emulation and may not work as well as on an x64 PC.';

var
  ArmNotice: TOutputMsgWizardPage;
#ifdef HasLauncher
  TransactionRoot: String;
  TransactionLock: NativeInt;
  UpdateCommitted: Boolean;
  LauncherHandoff: Boolean;
#endif

procedure InitializeWizard;
begin
  if IsArm64 then begin
    Log(ArmEmulationNotice);
    if not WizardSilent then
      ArmNotice := CreateOutputMsgPage(wpWelcome, 'Windows on Arm',
        'CoD2 Unbound runs through x64 emulation on this PC.',
        ArmEmulationNotice);
  end;
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if ArmNotice = nil then Exit;
  if CurPageID = ArmNotice.ID then
    WizardForm.NextButton.Caption := '&Continue';
end;

function CreateFileW(FileName: String; Access, ShareMode: DWORD; Security: NativeUInt;
  Creation, Flags: DWORD; Template: NativeUInt): NativeInt;
  external 'CreateFileW@kernel32.dll stdcall';

function CloseHandle(Handle: NativeInt): Boolean;
  external 'CloseHandle@kernel32.dll stdcall';

function GetFileAttributesW(FileName: String): DWORD;
  external 'GetFileAttributesW@kernel32.dll stdcall';

function MoveFileExW(ExistingFile, NewFile: String; Flags: DWORD): Boolean;
  external 'MoveFileExW@kernel32.dll stdcall';

function CreateMutexW(Attributes: NativeUInt; InitialOwner: Boolean; Name: String): NativeInt;
  external 'CreateMutexW@kernel32.dll stdcall';

function WaitForSingleObject(Handle: NativeInt; Milliseconds: DWORD): DWORD;
  external 'WaitForSingleObject@kernel32.dll stdcall';

function ReleaseMutex(Handle: NativeInt): Boolean;
  external 'ReleaseMutex@kernel32.dll stdcall';

function OpenProcess(Access: DWORD; InheritHandle: Boolean; ProcessId: DWORD): NativeInt;
  external 'OpenProcess@kernel32.dll stdcall';

function GetProcessTimes(Handle: NativeInt; var Created, Exited, Kernel, User: Int64): Boolean;
  external 'GetProcessTimes@kernel32.dll stdcall';

function IsReparsePoint(const Path: String): Boolean;
var
  Attributes: DWORD;
begin
  Attributes := GetFileAttributesW(Path);
  Result := (Attributes <> $FFFFFFFF) and ((Attributes and $400) <> 0);
end;

function Busy(const FileName: String): Boolean;
var
  Handle: NativeInt;
begin
  Result := False;
  if FileExists(FileName) then begin
    { GENERIC_WRITE, no sharing, OPEN_EXISTING. Check without changing the file. }
    Handle := CreateFileW(FileName, $40000000, 0, 0, 3, 0, 0);
    Result := Handle = -1;
    if not Result then CloseHandle(Handle);
  end;
end;

function InstalledServersBusy(const Root: String): Boolean;
begin
  Result := Busy(Root + '\original\cod2_win32_ded.exe') or Busy(Root + '\cod2x\cod2_win32_ded.exe');
end;

function InstalledClientsBusy(const Root: String): Boolean;
begin
  Result := Busy(Root + '\original\cod2_win32.exe') or
    Busy(Root + '\cod2x\cod2_win32.exe') or
    Busy(Root + '\launcher\Campaign\campaign_client.exe') or
    Busy(Root + '\launcher\Campaign\campaign\campaign.exe') or
    Busy(Root + '\launcher\{#Launcher}') or
    Busy(Root + '\launcher\CoD2Unbound.exe');
end;

function InstalledFilesBusy(const Root: String): Boolean;
begin
  Result := InstalledClientsBusy(Root) or InstalledServersBusy(Root);
end;

function PromptToStopInstalledServers(const Root: String; Silent: Boolean): Boolean;
var
  Code: Integer;
  Path, Script: String;
begin
  Result := not InstalledServersBusy(Root);
  if Result or Silent then Exit;
  if IsReparsePoint(Root) or IsReparsePoint(Root + '\original') or IsReparsePoint(Root + '\cod2x') then Exit;
  if MsgBox('CoD2 Unbound needs its dedicated server files. Stop any installed servers and continue? Players will be disconnected.',
    mbConfirmation, MB_YESNO or MB_DEFBUTTON2) <> IDYES then Exit;

  Path := Root;
  StringChangeEx(Path, '''', '''''', True);
  { Hold the process handle from before the image-path query through exit.
    Select only this installation's two dedicated images, including on an Arm PC. }
  Script := '$root=''' + Path + '''; ' +
    '$paths=@((Join-Path $root ''original\cod2_win32_ded.exe''),(Join-Path $root ''cod2x\cod2_win32_ded.exe'')); ' +
    'foreach($p in [Diagnostics.Process]::GetProcessesByName(''cod2_win32_ded'')) { try { ' +
    '$null=$p.Handle; $id=$p.Id; ' +
    '$image=(Get-CimInstance -ClassName Win32_Process -Filter (''ProcessId=''+$id) -ErrorAction Stop).ExecutablePath; ' +
    'if ($image -in $paths -and !$p.HasExited) { $p.Kill(); $null=$p.WaitForExit(8000) } ' +
    '} catch {} finally { $p.Dispose() } }';
  if not Exec(ExpandConstant('{sys}\WindowsPowerShell\v1.0\powershell.exe'),
    '-NoProfile -NonInteractive -Command "' + Script + '"', ExpandConstant('{sys}'), SW_HIDE, ewWaitUntilTerminated, Code) then
    Log('Could not start the dedicated-server shutdown helper.')
  else
    Log(Format('Dedicated-server shutdown helper exited with %d.', [Code]));
  Result := not InstalledServersBusy(Root);
end;

#ifdef HasLauncher
function GetTickCount64(): Int64;
  external 'GetTickCount64@kernel32.dll stdcall';

function IsLauncherUpdate(): Boolean;
begin
  Result := (not IsAdminInstallMode) and (ExpandConstant('{param:UNBOUNDUPDATE|0}') = '1');
end;

function WaitForLauncher(): Boolean;
var
  Handle: NativeInt;
  ProcessId: Integer;
  Expected, Created, Exited, Kernel, User, Ended: Int64;
begin
  Result := True;
  ProcessId := StrToIntDef(ExpandConstant('{param:UNBOUNDLAUNCHERPID|0}'), 0);
  Expected := StrToInt64Def(ExpandConstant('{param:UNBOUNDLAUNCHERSTART|0}'), 0);
  if (ProcessId <= 0) or (Expected <= 0) then Exit;
  Handle := OpenProcess($101000, False, ProcessId);
  if Handle <> 0 then
  try
    if GetProcessTimes(Handle, Created, Exited, Kernel, User) and (Created = Expected) then
      Result := WaitForSingleObject(Handle, 45000) = 0;
  finally
    CloseHandle(Handle);
  end;
  { Windows can let go of the program file a moment after the process has ended. }
  Ended := GetTickCount64();
  while Result and Busy(ExpandConstant('{#InstallDir}\launcher\{#Launcher}')) and (GetTickCount64() - Ended < 5000) do
    Sleep(50);
end;

function MoveInstall(const Source, Target: String): Boolean;
var
  Started, Elapsed: Int64;
  ErrorCode, Delay: Integer;
  Retried: Boolean;
begin
  Started := GetTickCount64();
  Retried := False;
  repeat
    Result := MoveFileExW(Source, Target, MoveFileWriteThrough);
    if Result then begin
      if Retried then
        Log(Format('MoveFileExW succeeded from "%s" to "%s" after %d ms.', [
          Source, Target, GetTickCount64() - Started]));
      Exit;
    end;
    ErrorCode := DLLGetLastError;
    Elapsed := GetTickCount64() - Started;
    Log(Format('MoveFileExW failed from "%s" to "%s" (Win32 error %d, elapsed %d ms).', [
      Source, Target, ErrorCode, Elapsed]));
    if (ErrorCode <> ErrorAccessDenied) and (ErrorCode <> ErrorSharingViolation) then Exit;

    { A recently exited launcher or a scanner can still hold the directory. }
    Elapsed := GetTickCount64() - Started;
    if Elapsed >= RetryWindowMs then begin
      Log(Format('MoveFileExW retry window expired after %d ms.', [Elapsed]));
      Exit;
    end;
    Delay := RetryIntervalMs;
    if RetryWindowMs - Elapsed < Delay then Delay := RetryWindowMs - Elapsed;
    Sleep(Delay);
    Retried := True;
  until False;
end;

function CopyInstall(const Source, Target: String): Boolean;
var
  Entry: TFindRec;
  FromPath, ToPath: String;
begin
  Result := ForceDirectories(Target);
  if not Result then Exit;
  if FindFirst(Source + '\*', Entry) then begin
    try
      repeat
        if (Entry.Name <> '.') and (Entry.Name <> '..') then begin
          FromPath := Source + '\' + Entry.Name;
          ToPath := Target + '\' + Entry.Name;
          if (Entry.Attributes and $400) <> 0 then Result := False
          else if (Entry.Attributes and $10) <> 0 then Result := CopyInstall(FromPath, ToPath)
          else Result := FileCopy(FromPath, ToPath, True);
          if not Result then Exit;
        end;
      until not FindNext(Entry);
    finally
      FindClose(Entry);
    end;
  end;
end;

type
  TTokenUserBuffer = record
    Sid: NativeUInt;
    Attributes: DWORD;
    Storage: array [0..67] of Byte;
  end;

function GetTokenInformation(Token: NativeInt; Kind: DWORD; var Data: TTokenUserBuffer;
  Size: DWORD; var Required: DWORD): Boolean;
  external 'GetTokenInformation@advapi32.dll stdcall';

function ConvertSidToStringSidW(Sid: NativeUInt; var Text: NativeUInt): Boolean;
  external 'ConvertSidToStringSidW@advapi32.dll stdcall';

function LocalFree(Memory: NativeUInt): NativeUInt;
  external 'LocalFree@kernel32.dll stdcall';

function lstrlenW(Text: NativeUInt): Integer;
  external 'lstrlenW@kernel32.dll stdcall';

function lstrcpynW(Buffer: String; Text: NativeUInt; Length: Integer): NativeUInt;
  external 'lstrcpynW@kernel32.dll stdcall';

function CurrentUserSid(): String;
var
  TokenUser: TTokenUserBuffer;
  Required: DWORD;
  Text: NativeUInt;
  Count: Integer;
begin
  Result := '';
  { GetCurrentProcessToken pseudo-handle, TokenUser. The buffer includes SECURITY_MAX_SID_SIZE. }
  if not GetTokenInformation(-4, 1, TokenUser, SizeOf(TokenUser), Required) then Exit;
  if not ConvertSidToStringSidW(TokenUser.Sid, Text) then Exit;
  try
    Count := lstrlenW(Text);
    SetLength(Result, Count + 1);
    lstrcpynW(Result, Text, Count + 1);
    SetLength(Result, Count);
  finally
    LocalFree(Text);
  end;
end;

function AcquireTransaction(): Boolean;
var
  Wait: DWORD;
  Sid: String;
begin
  Result := TransactionLock <> 0;
  if Result then Exit;
  Sid := CurrentUserSid();
  if Sid = '' then Exit;
  TransactionLock := CreateMutexW(0, False, 'Local\{#ProductId}.InstallTransaction-' + Sid);
  if TransactionLock = 0 then Exit;
  Wait := WaitForSingleObject(TransactionLock, 0);
  Result := (Wait = 0) or (Wait = $80);
  if not Result then begin
    CloseHandle(TransactionLock);
    TransactionLock := 0;
  end;
end;

procedure ReleaseTransaction;
begin
  if TransactionLock <> 0 then begin
    ReleaseMutex(TransactionLock);
    CloseHandle(TransactionLock);
    TransactionLock := 0;
  end;
end;

procedure MarkRestoreFailed;
begin
  Log('Could not restore the previous installation. Run Setup again after closing CoD2 Unbound.');
  if not RegWriteStringValue(HKCU64, TransactionKey, 'RestoreFailed', '1') then
    Log('Could not record the restore failure for the launcher.');
end;

function ClearTransaction(): Boolean;
begin
  Result := not RegKeyExists(HKCU64, TransactionKey) or RegDeleteKeyIncludingSubkeys(HKCU64, TransactionKey);
end;

function IsInstallLink(const Root: String): Boolean;
begin
  Result := IsReparsePoint(Root) or IsReparsePoint(Root + '\original') or
    IsReparsePoint(Root + '\cod2x') or IsReparsePoint(Root + '\licenses') or
    IsReparsePoint(Root + '\launcher') or IsReparsePoint(Root + '\launcher\{#Launcher}');
end;

function UnusedIncompletePath(const Root: String): String;
begin
  Result := Root + '.incomplete-install-' +
    ExtractFileName(GenerateUniqueName(ExtractFileDir(Root), '.tmp'));
end;

procedure CleanIncomplete(const Root: String);
var
  Incomplete: String;
begin
  Incomplete := Root + '.incomplete-install';
  if DirExists(Incomplete) and not DelTree(Incomplete, True, True, True) then
    if MoveInstall(Incomplete, UnusedIncompletePath(Root)) then
      Log('Moved the incomplete installation aside for later cleanup.')
    else
      Log('Could not clear the incomplete installation; Setup will continue.');
  if not DelTree(Incomplete + '-*', False, True, True) then
    Log('Some incomplete installation files still need cleanup.');
end;

function RestorePrevious(const Root: String; var Restored: Boolean): Boolean;
var
  Backup, Incomplete: String;
  Version: AnsiString;
begin
  Restored := False;
  Backup := Root + '.previous-install';
  Result := not IsReparsePoint(ExtractFileDir(Root)) and not IsInstallLink(Root) and not IsInstallLink(Backup);
  if not Result or not DirExists(Backup) then Exit;

  Incomplete := '';
  if DirExists(Root) then begin
    Incomplete := UnusedIncompletePath(Root);
    Result := MoveInstall(Root, Incomplete);
    if not Result then Exit;
  end;
  Result := MoveInstall(Backup, Root);
  if not Result then begin
    if Incomplete <> '' then
      if not MoveInstall(Incomplete, Root) then
        Log('Could not move the interrupted installation back to its original path.');
    Exit;
  end;
  Restored := True;
  if LoadStringFromFile(Root + '\RELEASE_VERSION', Version) then
    RegWriteStringValue(HKCU64, 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{#ProductId}_is1',
      'DisplayVersion', Trim(Version));
  ClearTransaction();
  Log('Restored the previous installation after the update stopped.');
  CleanIncomplete(Root);
end;

procedure ReopenLauncher(const Root: String);
var
  Exe: String;
  ResultCode: Integer;
begin
  Exe := Root + '\launcher\{#Launcher}';
  if not IsInstallLink(Root) and FileExists(Exe) and
    not Exec(Exe, '', ExpandConstant('{sys}'), SW_SHOWNORMAL, ewNoWait, ResultCode) then
    Log('Could not reopen CoD2 Unbound after Setup.');
end;

function InitializeSetup(): Boolean;
var
  Root, Attempt: String;
  Restored, Success: Boolean;
begin
  Result := ExpandConstant('{param:UNBOUNDRESTORE|0}') <> '1';
  if Result then Exit;

  { Abort before the wizard, including when restore arguments or checks fail. }
  if not IsLauncherUpdate() or (StrToIntDef(ExpandConstant('{param:UNBOUNDLAUNCHERPID|0}'), 0) <= 0) or
    (StrToInt64Def(ExpandConstant('{param:UNBOUNDLAUNCHERSTART|0}'), 0) <= 0) or
    not WaitForLauncher() or not AcquireTransaction() then Exit;

  Root := ExpandConstant('{#InstallDir}');
  Success := False;
  try
    if RegQueryStringValue(HKCU64, TransactionKey, 'Attempt', Attempt) and (Attempt <> '') and
      (Attempt = ExpandConstant('{param:UNBOUNDATTEMPT|}')) then begin
      Success := not InstalledFilesBusy(Root) and RestorePrevious(Root, Restored);
      if not Success then MarkRestoreFailed;
      if Success and Restored then Log('Restore-only Setup completed without installing files.');
    end;
  finally
    ReleaseTransaction;
  end;
  if Success then ReopenLauncher(Root);
end;

procedure DeinitializeSetup;
var
  Root: String;
  CanReopen, Restored: Boolean;
begin
  Root := TransactionRoot;
  CanReopen := True;
  if (Root <> '') and not UpdateCommitted and not RestorePrevious(Root, Restored) then begin
    CanReopen := False;
    MarkRestoreFailed;
    SuppressibleMsgBox('CoD2 Unbound needs repair. Close the game and run Setup again.', mbError, MB_OK, IDOK);
  end;
  ReleaseTransaction;
  if LauncherHandoff and CanReopen and WaitForLauncher() then
    ReopenLauncher(ExpandConstant('{#InstallDir}'));
end;
#endif

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Root: String;
#ifdef HasLauncher
  Backup, Completed, Attempt: String;
  Restored: Boolean;
#endif
begin
  Root := ExpandConstant('{app}');
  Result := '';
  if (CompareText(RemoveBackslashUnlessRoot(Root), ExpandConstant('{#InstallDir}')) <> 0) or
    IsReparsePoint(ExtractFileDir(Root)) or IsReparsePoint(Root) or
    IsReparsePoint(Root + '\original') or IsReparsePoint(Root + '\cod2x') or
    IsReparsePoint(Root + '\licenses') or IsReparsePoint(Root + '\launcher') then begin
    Result := 'Install CoD2 Unbound in its standard Programs folder.';
    Exit;
  end;
#ifdef HasLauncher
  LauncherHandoff := IsLauncherUpdate() and (ExpandConstant('{param:UNBOUNDLAUNCHERPID|0}') <> '0');
  if LauncherHandoff and not WaitForLauncher() then begin
    LauncherHandoff := False;
    Result := 'Close CoD2 Unbound and run Setup again.';
    Exit;
  end;
#endif
  if InstalledClientsBusy(Root) or not PromptToStopInstalledServers(Root, WizardSilent) then begin
    Result := 'Close CoD2 Unbound, the game and any hosted servers, then run Setup again.';
    Exit;
  end;
#ifdef HasLauncher
  if IsAdminInstallMode then Exit;
  if not AcquireTransaction() then begin
    Result := 'Wait for CoD2 Unbound to finish repairing the installation, then run Setup again.';
    Exit;
  end;
  if not RestorePrevious(Root, Restored) then begin
    if DirExists(Root + '.previous-install') then MarkRestoreFailed;
    Result := 'The previous CoD2 Unbound installation could not be restored. Close the game and run Setup again.';
    Exit;
  end;
  if Restored then
    SuppressibleMsgBox('Setup restored the previous CoD2 Unbound installation.', mbInformation, MB_OK, IDOK);
  CleanIncomplete(Root);
  Completed := Root + '.completed-install';
  if IsReparsePoint(Completed) or (DirExists(Completed) and not DelTree(Completed, True, True, True)) then begin
    Result := 'Setup could not clear its previous repair files.';
    Exit;
  end;
  if not FileExists(Root + '\launcher\{#Launcher}') then Exit;
  if not ClearTransaction() then begin
    Result := 'Setup could not clear its previous installation record.';
    Exit;
  end;
  Attempt := ExpandConstant('{param:UNBOUNDATTEMPT|}');
  if LauncherHandoff and (Attempt <> '') and
    not RegWriteStringValue(HKCU64, TransactionKey, 'Attempt', Attempt) then begin
    Result := 'Setup could not record the installation attempt.';
    Exit;
  end;
  Backup := Root + '.previous-install';
  if not MoveInstall(Root, Backup) then begin
    Result := 'Setup could not move the previous installation. Close CoD2 Unbound and any programs using its installation folder, then try again.';
    Exit;
  end;
  TransactionRoot := Root;
  if not CopyInstall(Backup, Root) then
    Result := 'Setup could not prepare the installation. The previous copy will be restored.';
#endif
end;

#ifdef HasLauncher
var
  RemoveChoice, UninstallStayed, UninstallStayedPath: String;
  ShowStayed: Boolean;

{ The installed launcher looks at the player's files and removes them, so this script never touches them itself. }
function AskLauncher(const Command, Choice: String; var Answer: String): Boolean;
var
  Root, Arguments: String;
  Code: Integer;
begin
  Root := ExpandConstant('{app}');
  Answer := GenerateUniqueName(ExpandConstant('{tmp}'), '.ini');
  Arguments := Command + ' "' + Answer + '"';
  if Choice <> '' then Arguments := Arguments + ' ' + Choice;
  Result := not IsInstallLink(Root) and
    Exec(Root + '\launcher\{#Launcher}', Arguments, ExpandConstant('{sys}'), SW_HIDE, ewWaitUntilTerminated, Code) and
    (Code = 0) and FileExists(Answer);
  if not Result then Log('The launcher did not answer ' + Command + '.');
end;

{ A folder path without a space has no place to wrap and was cut at the edge. It gets one after a backslash. }
function WrapUninstallPath(Form: TSetupForm; const Text: String; Wide: Integer): String;
var
  Probe: TNewStaticText;
  Part: String;
  I, Cut: Integer;
begin
  Result := '';
  Part := '';
  Probe := TNewStaticText.Create(Form);
  try
    Probe.Visible := False;
    Probe.Parent := Form;
    Probe.ShowAccelChar := False;
    for I := 1 to Length(Text) do begin
      Part := Part + Text[I];
      if Text[I] = ' ' then begin
        Result := Result + Part;
        Part := '';
      end else begin
        Probe.Caption := Part;
        if (Probe.Width > Wide) and (Length(Part) > 1) then begin
          Cut := Length(Part) - 1;
          while (Cut > 0) and (Part[Cut] <> '\') do Cut := Cut - 1;
          if Cut = 0 then Cut := Length(Part) - 1;
          Result := Result + Copy(Part, 1, Cut) + #13#10;
          Part := Copy(Part, Cut + 1, Length(Part));
        end;
      end;
    end;
    Result := Result + Part;
  finally
    Probe.Free;
  end;
end;

function AddUninstallText(Form: TSetupForm; const Text: String; Left, Top: Integer): TNewStaticText;
begin
  Result := TNewStaticText.Create(Form);
  Result.Parent := Form;
  Result.AutoSize := False;
  Result.WordWrap := True;
  Result.ShowAccelChar := False;
  Result.Left := Left;
  Result.Top := Top;
  Result.Width := Form.ClientWidth - Left - ScaleX(24);
  Result.Caption := WrapUninstallPath(Form, Text, Result.Width);
  Result.AdjustHeight;
end;

{ The arrow keys go through everything that shares a parent, texts included, so the choices get one of their own.
  The texts are made after it and lie over it. }
function AddUninstallChoices(Form: TSetupForm; Left, Top: Integer): TPanel;
begin
  Result := TPanel.Create(Form);
  Result.Parent := Form;
  Result.ParentBackground := False;
  Result.BevelOuter := bvNone;
  Result.Color := Form.Color;
  Result.SetBounds(Left, Top, Form.ClientWidth - 2 * Left, ScaleY(18));
end;

{ Returns False when the player cancels. Keeping everything is what it opens with. }
function AskAboutFiles(const Answer: String): Boolean;
var
  Form: TSetupForm;
  Text: TNewStaticText;
  Keep, Move: TNewRadioButton;
  CdKey: TNewCheckBox;
  Line: TBevel;
  Choices, Footer: TPanel;
  Proceed, Cancel: TNewButton;
  Left, Inner, Top, Wide: Integer;
begin
  Form := CreateCustomForm(ScaleX(480), ScaleY(400), False, False);
  try
    Form.Caption := 'Uninstall {#Product}';
    Form.Color := clWindow;
    { The form scales the size it is made with once more. At 200 percent it was wider than the screen. }
    Form.ClientWidth := ScaleX(480);
    Left := ScaleX(24);
    Inner := Left + ScaleX(20);
    Wide := Form.ClientWidth - 2 * Left;

    Text := AddUninstallText(Form, 'What should happen to your files?', Left, ScaleY(20));
    Text.Font.Size := 12;
    Text.Font.Style := [fsBold];
    Text.AdjustHeight;
    Top := Text.Top + Text.Height + ScaleY(14);

    Keep := TNewRadioButton.Create(Form);
    Choices := AddUninstallChoices(Form, Left, Top);
    Keep.Parent := Choices;
    Keep.SetBounds(0, 0, Wide, ScaleY(18));
    Keep.Caption := '&Keep my files';
    Keep.Checked := True;
    Text := AddUninstallText(Form, GetIniString('facts', 'Keep', '', Answer), Inner, Top + ScaleY(20));
    Top := Text.Top + Text.Height + ScaleY(14);

    Move := TNewRadioButton.Create(Form);
    Move.Parent := Choices;
    Move.SetBounds(0, Top - Choices.Top, Wide, ScaleY(18));
    Choices.Height := Move.Top + Move.Height;
    Move.Caption := '&Move my files to the Recycle Bin';
    Move.Enabled := GetIniString('facts', 'Wait', '1', Answer) = '0';
    Text := AddUninstallText(Form, GetIniString('facts', 'Move', '', Answer), Inner, Top + ScaleY(20));
    if GetIniString('facts', 'Folder', '', Answer) = '' then Move.Enabled := False;
    Line := TBevel.Create(Form);
    Line.Parent := Form;
    Line.Shape := bsTopLine;
    Line.SetBounds(Left, Text.Top + Text.Height + ScaleY(14), Wide, ScaleY(2));
    Top := Line.Top + ScaleY(14);

    CdKey := TNewCheckBox.Create(Form);
    CdKey.Parent := AddUninstallChoices(Form, Left, Top);
    CdKey.SetBounds(0, 0, Wide, ScaleY(18));
    CdKey.Caption := '&Remove my CD key from this PC';
    Text := AddUninstallText(Form, 'It is deleted and can’t be put back. You need it to play online again.', Inner, Top + ScaleY(20));
    if GetIniString('facts', 'CdKey', '0', Answer) = '1' then
      Top := Text.Top + Text.Height + ScaleY(16)
    else begin
      CdKey.Visible := False;
      Text.Visible := False;
    end;

    if GetIniString('facts', 'Game', '', Answer) <> '' then begin
      Text := AddUninstallText(Form, GetIniString('facts', 'Game', '', Answer), Left, Top);
      Top := Text.Top + Text.Height + ScaleY(18);
    end;

    if GetIniString('facts', 'Copy', '', Answer) <> '' then begin
      Text := AddUninstallText(Form, GetIniString('facts', 'Copy', '', Answer), Left, Top);
      Top := Text.Top + Text.Height + ScaleY(18);
    end;

    Form.ClientHeight := Top + ScaleY(52);
    Footer := TPanel.Create(Form);
    Footer.Parent := Form;
    Footer.ParentBackground := False;
    Footer.BevelOuter := bvNone;
    Footer.Color := clBtnFace;
    Footer.SetBounds(0, Top, Form.ClientWidth, ScaleY(52));

    Cancel := TNewButton.Create(Form);
    Cancel.Parent := Footer;
    Cancel.SetBounds(Form.ClientWidth - ScaleX(16 + 88), ScaleY(13), ScaleX(88), ScaleY(26));
    Cancel.Caption := 'Cancel';
    Cancel.ModalResult := mrCancel;
    Cancel.Cancel := True;
    Proceed := TNewButton.Create(Form);
    Proceed.Parent := Footer;
    Proceed.SetBounds(Cancel.Left - ScaleX(8 + 88), Cancel.Top, ScaleX(88), Cancel.Height);
    Proceed.Caption := '&Continue';
    Proceed.ModalResult := mrOk;
    Proceed.Default := True;
    Proceed.TabOrder := 0;
    Form.ActiveControl := Keep;

    Result := Form.ShowModal = mrOk;
    RemoveChoice := '';
    if Result and Move.Checked and Move.Enabled then RemoveChoice := 'files';
    if Result and CdKey.Checked and CdKey.Visible then begin
      if RemoveChoice <> '' then RemoveChoice := RemoveChoice + ',';
      RemoveChoice := RemoveChoice + 'key';
    end;
  finally
    Form.Free;
  end;
end;

{ A silent uninstall keeps everything. So does one for all users: it may run as another account,
  and must not guess whose files to remove. }
function ChooseFiles(): Boolean;
var
  Answer: String;
begin
  Result := True;
  if UninstallSilent then Exit;
  if not IsAdminInstallMode and AskLauncher('--uninstall-look', '', Answer) then
    Result := AskAboutFiles(Answer)
  else
    Result := MsgBox('Your loadouts, settings, screenshots, demos and CD key stay on this PC.', mbInformation, MB_OKCANCEL) = IDOK;
end;

{ Runs while the launcher is still there, after the last question. What stayed is said at the end. }
procedure RemoveChosenFiles;
var
  Answer, Path, Reason: String;
  I, Count: Integer;
begin
  if RemoveChoice = '' then Exit;
  Log('Removing what the player chose: ' + RemoveChoice);
  if not AskLauncher('--uninstall-remove', RemoveChoice, Answer) then begin
    UninstallStayed := 'Windows didn’t let the uninstaller finish. What you chose may still be on this PC.';
    Exit;
  end;
  Count := StrToIntDef(GetIniString('result', 'Count', '0', Answer), 0);
  for I := 1 to Count do begin
    Path := GetIniString('result', 'Path' + IntToStr(I), '', Answer);
    Reason := GetIniString('result', 'Reason' + IntToStr(I), '', Answer);
    if (Path <> '') and (UninstallStayedPath = '') then UninstallStayedPath := Path;
    if I > 1 then UninstallStayed := UninstallStayed + #13#10#13#10;
    if I > 5 then begin
      UninstallStayed := UninstallStayed + Format('And %d more.', [Count - 5]);
      Break;
    end;
    if Path <> '' then UninstallStayed := UninstallStayed + Path + #13#10;
    UninstallStayed := UninstallStayed + Reason;
  end;
end;

procedure SayWhatStayed;
var
  Heading: String;
begin
  if UninstallStayed = '' then Exit;
  if UninstallStayedPath = '' then begin
    MsgBox('{#Product} was removed, but not everything you chose is gone:' + #13#10#13#10 + UninstallStayed, mbError, MB_OK);
    Exit;
  end;
  Heading := '{#Product} was removed, but some of your files couldn’t be moved to the Recycle Bin:';
  ShowStayed := TaskDialogMsgBox(Heading, UninstallStayed, mbError, MB_YESNO, ['Open Folder', 'OK'], 0) = IDYES;
end;

{ After the uninstaller's own last message, which would open behind the folder's window. }
procedure ShowWhatStayed;
var
  Code: Integer;
begin
  if ShowStayed then
    Exec(ExpandConstant('{win}\explorer.exe'), '/select,"' + UninstallStayedPath + '"', '', SW_SHOWNORMAL, ewNoWait, Code);
end;

{ An interrupted update can leave whole copies of the installation beside it. A folder is ours by what
  is in it, never by its name, and a link is left alone. }
function IsInstallCopy(const Path: String): Boolean;
var
  Version, Sums: AnsiString;
begin
  Result := DirExists(Path) and not IsInstallLink(Path) and
    LoadStringFromFile(Path + '\RELEASE_VERSION', Version) and (Trim(Version) <> '') and
    LoadStringFromFile(Path + '\SHA256SUMS', Sums) and (Pos('cod2_win32.exe', Sums) > 0) and
    FileExists(Path + '\launcher\{#Launcher}');
end;

procedure ClearInstallCopies;
var
  Root, Parent, Path: String;
  Entry: TFindRec;
  Copies: TArrayOfString;
  I: Integer;
begin
  Root := RemoveBackslashUnlessRoot(ExpandConstant('{app}'));
  Parent := ExtractFileDir(Root);
  if IsAdminInstallMode or IsReparsePoint(Parent) or not AcquireTransaction() then Exit;
  try
    if FindFirst(Root + '.*', Entry) then begin
      try
        repeat
          Path := Parent + '\' + Entry.Name;
          if (CompareText(Path, Root + '.previous-install') = 0) or (CompareText(Path, Root + '.completed-install') = 0) or
            (CompareText(Path, Root + '.incomplete-install') = 0) or
            (CompareText(Copy(Path, 1, Length(Root) + 20), Root + '.incomplete-install-') = 0) then begin
            SetArrayLength(Copies, GetArrayLength(Copies) + 1);
            Copies[GetArrayLength(Copies) - 1] := Path;
          end;
        until not FindNext(Entry);
      finally
        FindClose(Entry);
      end;
    end;
    for I := 0 to GetArrayLength(Copies) - 1 do
      if not IsInstallCopy(Copies[I]) then
        Log('Left a folder that is not a copy of the installation: ' + Copies[I])
      else if DelTree(Copies[I], True, True, True) then
        Log('Removed a copy an update left: ' + Copies[I])
      else
        Log('Could not remove a copy an update left: ' + Copies[I]);
    ClearTransaction();
    RegDeleteKeyIfEmpty(HKCU64, 'Software\{#ProductId}');
  finally
    ReleaseTransaction;
  end;
end;
#endif

function InitializeUninstall(): Boolean;
var
  Root: String;
begin
  Root := ExpandConstant('{app}');
  Result := not InstalledClientsBusy(Root) and PromptToStopInstalledServers(Root, UninstallSilent);
  if not Result then
    Log('Uninstall stopped because installed files are in use.');
  if not Result then
    SuppressibleMsgBox('Close CoD2 Unbound, the game and any hosted servers, then try again.',
      mbError, MB_OK, IDOK);
#ifdef HasLauncher
  if Result then Result := ChooseFiles();
#endif
end;

#ifdef HasLauncher
function LinkClassesRoot(const Scheme: String): HKEY;
begin
  if IsAdminInstallMode and (Scheme <> '{#SetupScheme}') then Result := HKLM64 else Result := HKCU64;
end;

function LinkCommand(): String;
begin
  Result := '"' + ExpandConstant('{app}\launcher\{#Launcher}') + '" "%1"';
end;

function OwnsLink(const Scheme: String): Boolean;
var
  Command: String;
begin
  Result := RegQueryStringValue(LinkClassesRoot(Scheme), 'Software\Classes\' + Scheme + '\shell\open\command',
    '', Command) and (CompareText(Command, LinkCommand()) = 0);
end;

function CanClaimLink(const Scheme: String): Boolean;
var
  Key: String;
begin
  Key := 'Software\Classes\' + Scheme;
  Result := OwnsLink(Scheme) or
    (not RegKeyExists(HKCU64, Key) and not RegKeyExists(HKLM64, Key));
end;

function LegacyToastActivator(): String;
var
  Activator: String;
  I: Integer;
begin
  Result := '';
  if not RegQueryStringValue(HKCU64, 'Software\Classes\AppUserModelId\{#LauncherId}',
    'CustomActivator', Activator) then Exit;
  if Length(Activator) <> 38 then Exit;
  if (Activator[1] <> '{') or (Activator[38] <> '}') then Exit;
  for I := 2 to 37 do begin
    if (I = 10) or (I = 15) or (I = 20) or (I = 25) then begin
      if Activator[I] <> '-' then Exit;
    end else if Pos(Activator[I], '0123456789ABCDEFabcdef') = 0 then Exit;
  end;
  if (CompareText(Activator, '{' + '{#PublicToastActivator}' + '}') <> 0) and
    (CompareText(Activator, '{' + '{#TestToastActivator}' + '}') <> 0) then
    Result := Activator;
end;

procedure DeleteLegacyToastClass(const Activator: String);
var
  ClassKey, ServerKey, OtherActivator, Exe, ServerExe, Command, QuotedExe: String;
begin
  if Activator = '' then Exit;
  if RegQueryStringValue(HKCU64, 'Software\Classes\AppUserModelId\{#OtherLauncherId}',
    'CustomActivator', OtherActivator) and (CompareText(OtherActivator, Activator) = 0) then Exit;
  ClassKey := 'Software\Classes\CLSID\' + Activator;
  ServerKey := ClassKey + '\LocalServer32';
  if RegValueExists(HKCU64, ClassKey, 'LocalService') or
    not RegQueryStringValue(HKCU64, ServerKey, '', Command) then Exit;

  Exe := ExpandConstant('{app}\launcher\{#Launcher}');
  if RegValueExists(HKCU64, ServerKey, 'ServerExecutable') and
    (not RegQueryStringValue(HKCU64, ServerKey, 'ServerExecutable', ServerExe) or
      (CompareText(ServerExe, Exe) <> 0)) then Exit;
  { The App SDK writes a quoted full path followed by its activation argument. }
  Command := Trim(Command);
  QuotedExe := '"' + Exe + '"';
  if (CompareText(Command, QuotedExe) <> 0) and
    (CompareText(Copy(Command, 1, Length(QuotedExe) + 1), QuotedExe + ' ') <> 0) and
    (CompareText(Copy(Command, 1, Length(QuotedExe) + 1), QuotedExe + #9) <> 0) then Exit;
  if RegDeleteKeyIncludingSubkeys(HKCU64, ClassKey) then
    Log('Removed the previous launcher notification class.')
  else
    Log('Could not remove the previous launcher notification class.');
end;

var
  AllowCod2x, AllowCod2, AllowSetupLinks: Boolean;
  PreviousToastActivator: String;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssInstall then begin
    PreviousToastActivator := LegacyToastActivator();
    AllowCod2x := CanClaimLink('{#Cod2xScheme}');
    AllowCod2 := CanClaimLink('{#OriginalScheme}');
    AllowSetupLinks := CanClaimLink('{#SetupScheme}');
  end;
  { The Finish page can launch the app before ssDone. Commit before offering
    that action so startup cannot mistake an active update for an interruption. }
  if (CurStep = ssPostInstall) and (TransactionRoot <> '') then begin
    UpdateCommitted := MoveInstall(TransactionRoot + '.previous-install', TransactionRoot + '.completed-install');
    if UpdateCommitted then begin
      ClearTransaction();
      Log('Completed the CoD2 Unbound installation.');
      if not DelTree(TransactionRoot + '.completed-install', True, True, True) then
        Log('Setup will clear the completed backup on the next run.');
    end else
      RaiseException('Setup could not finish the update. The previous copy will be restored.');
  end;
  if CurStep = ssPostInstall then
    DeleteLegacyToastClass(PreviousToastActivator);
end;

function CanRegisterLink(const Scheme: String): Boolean;
begin
  if Scheme = '{#Cod2xScheme}' then Result := AllowCod2x
  else if Scheme = '{#OriginalScheme}' then Result := AllowCod2
  else Result := AllowSetupLinks;
end;

procedure DeleteLink(const Scheme: String);
var
  Key: String;
  Root: HKEY;
begin
  if not OwnsLink(Scheme) then Exit;
  Root := LinkClassesRoot(Scheme);
  Key := 'Software\Classes\' + Scheme;
  RegDeleteValue(Root, Key + '\shell\open\command', '');
  RegDeleteKeyIfEmpty(Root, Key + '\shell\open\command');
  RegDeleteKeyIfEmpty(Root, Key + '\shell\open');
  RegDeleteKeyIfEmpty(Root, Key + '\shell');
  RegDeleteValue(Root, Key, 'URL Protocol');
  RegDeleteValue(Root, Key, '');
  RegDeleteKeyIfEmpty(Root, Key);
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then begin
    RemoveChosenFiles;
    DeleteLegacyToastClass(LegacyToastActivator());
    DeleteLink('{#Cod2xScheme}');
    DeleteLink('{#OriginalScheme}');
    DeleteLink('{#SetupScheme}');
  end;
  if CurUninstallStep = usPostUninstall then begin
    ClearInstallCopies;
    SayWhatStayed;
  end;
  if CurUninstallStep = usDone then ShowWhatStayed;
#ifdef FixtureIdentity
  if CurUninstallStep = usPostUninstall then begin
    RegDeleteKeyIfEmpty(LinkClassesRoot(''), 'Software\Classes\{#DemoExtension}');
    RegDeleteKeyIfEmpty(LinkClassesRoot(''), 'Software\Classes\{#ConfigExtension}');
    RegDeleteKeyIfEmpty(HKCU64, 'Software\{#ProductId}');
  end;
#endif
end;
#endif
