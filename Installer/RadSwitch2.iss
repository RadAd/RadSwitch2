; RadSwitch2 installer (Inno Setup 6.3 or later).
;
; One script builds both variants:
;   Self-contained   (Release build):        RadSwitch2-<Platform>-setup.exe
;   Framework-dependent (ReleaseShared build): RadSwitch2-<Platform>-framework-setup.exe
;     - needs the Windows App Runtime; if it's missing, setup offers to download and install it.
;
; Normally built automatically after a Release / ReleaseShared build (see CreateInstaller in RadSwitch2.vcxproj).
; To build by hand:
;   ISCC.exe Installer\RadSwitch2.iss /DSourceDir=<folder with RadSwitch2.exe> /DPlatform=x64
; and for the framework-dependent variant also /DFramework=1 and the Runtime* defines described below.
;
; Defines (all can be overridden with /D on the ISCC command line):
;   SourceDir  - the staged app folder (RadSwitch2\<Platform>\<Configuration>\stage\RadSwitch2 after a Release or
;                ReleaseShared build; x86 builds have no <Platform> folder)
;   Platform   - x64, x86 or ARM64: picks the allowed architectures, runtime download and output name
;   Framework  - 1 for the framework-dependent (ReleaseShared) build, 0 (default) for self-contained
;   OutputDir  - where the setup .exe is written (default: dist\ at the root of the repository)
;   AppVersion - version shown in Apps & features (default: the ProductVersion of SourceDir\RadSwitch2.exe).
;                It also sets the setup .exe's text product version; the setup's numeric version fields always
;                come from RadSwitch2.exe, since AppVersion may not be numbers only (e.g. 1.1.0-beta).

#if Ver < EncodeVer(6, 3, 0)
  #error Inno Setup 6.3 or later is needed (for the x64compatible architecture identifier).
#endif
#ifndef SourceDir
  #error SourceDir must be defined, e.g. /DSourceDir=<repository>\RadSwitch2\Int\x64Release\stage\RadSwitch2
#endif
#ifndef Platform
  #define Platform "x64"
#endif
#ifndef Framework
  #define Framework "0"
#endif
#ifndef OutputDir
  #define OutputDir "..\dist"
#endif
#define AppName "RadSwitch2"
#define AppExe  "RadSwitch2.exe"

; The version comes from the exe's version resource (RadSwitch2\version.h), so it is set in one place.
#if !FileExists(SourceDir + "\" + AppExe)
  #error RadSwitch2.exe not found in SourceDir
#endif
#ifndef AppVersion
  #define AppVersion GetStringFileInfo(SourceDir + "\" + AppExe, "ProductVersion")
#endif
#if AppVersion == ""
  #error RadSwitch2.exe has no ProductVersion in its version resource
#endif

#if Framework == "1"
  #define Variant "framework"
  #define OutputName AppName + "-" + Platform + "-framework-setup"
#else
  #define Variant "self-contained"
  #define OutputName AppName + "-" + Platform + "-setup"
#endif

#if Framework == "1"
; The Windows App Runtime the framework-dependent build needs. The build reads these from the Windows App
; SDK's NuGet package (include\WindowsAppSDK-VersionInfo.h), so they always match the SDK it was built with:
;   RuntimeRelease    - the SDK release, e.g. 2.7.0: picks Microsoft's runtime installer to download
;   RuntimeMajorMinor - e.g. 2.7: also in the download link, and the name shown to the user
;   RuntimePackage    - the runtime's framework package name, e.g. Microsoft.WindowsAppRuntime.2
;   RuntimeMinVersion - the oldest package version that will do, e.g. 2.7.0.0
  #if !Defined(RuntimeRelease) || !Defined(RuntimeMajorMinor) || !Defined(RuntimePackage) || !Defined(RuntimeMinVersion)
    #error Framework=1 needs RuntimeRelease, RuntimeMajorMinor, RuntimePackage and RuntimeMinVersion (the ReleaseShared build passes them)
  #endif
  #if Platform == "x86"
    #define RuntimeArch "x86"
  #elif Platform == "ARM64"
    #define RuntimeArch "arm64"
  #else
    #define RuntimeArch "x64"
  #endif
  #define RuntimeUrl "https://aka.ms/windowsappsdk/" + RuntimeMajorMinor + "/" + RuntimeRelease + "/windowsappruntimeinstall-" + RuntimeArch + ".exe"
#endif

[Setup]
; AppId identifies the app for upgrades and uninstall - never change it. Both variants share it,
; so installing one replaces the other.
AppId={{7BE827C8-87BF-47F1-9AA3-DACA13F461FC}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=RadAd
AppPublisherURL=https://github.com/RadAd/RadSwitch2
; Version resource of the setup .exe itself.
VersionInfoVersion={#GetVersionNumbersString(SourceDir + "\" + AppExe)}
; Numbers only here; the full version (which may have a pre-release label such as -beta) goes in the text field.
VersionInfoProductVersion={#GetVersionNumbersString(SourceDir + "\" + AppExe)}
VersionInfoProductTextVersion={#AppVersion}
VersionInfoDescription={#AppName} Setup
AppSupportURL=https://github.com/RadAd/RadSwitch2/issues

; Per-user install by default (no admin prompt); the user can choose "all users" instead.
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes

#if Platform == "x64"
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
#elif Platform == "ARM64"
ArchitecturesAllowed=arm64
ArchitecturesInstallIn64BitMode=arm64
#endif
MinVersion=10.0.17763

OutputDir={#OutputDir}
OutputBaseFilename={#OutputName}
SetupIconFile=..\RadSwitch2\Assets\RadSwitch2.ico
UninstallDisplayIcon={app}\{#AppExe}
UninstallDisplayName={#AppName}
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes

; Files in use are handled by asking RadSwitch2 to exit (see [Code]); this is the fallback.
CloseApplications=yes
RestartApplications=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "startup"; Description: "Start {#AppName} when I sign in to Windows"; GroupDescription: "Startup:"
#if Framework == "1"
; Only shown when a suitable Windows App Runtime isn't installed.
Name: "runtime"; Description: "Download and install the Windows App Runtime {#RuntimeMajorMinor} (required, about 120 MB from Microsoft)"; \
    GroupDescription: "Required component:"; Check: RuntimeMissing
#endif

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[InstallDelete]
; Files that earlier versions installed but RadSwitch2 doesn't need (see DistExclude in RadSwitch2.vcxproj).
; The translations of Microsoft.UI.Xaml.Phone.dll are in language folders, removed in [Code] (DeleteUnusedFiles).
Type: files; Name: "{app}\WinUIEdit.dll"
Type: files; Name: "{app}\Microsoft.UI.Xaml.Phone.dll"
Type: files; Name: "{app}\Microsoft.UI.Designer.dll"
Type: files; Name: "{app}\Microsoft.UI.Xaml\Assets\map.html"
Type: files; Name: "{app}\RestartAgent.exe"
Type: files; Name: "{app}\Microsoft.Windows.PushNotifications.winmd"
Type: files; Name: "{app}\PushNotificationsLongRunningTask.ProxyStub.dll"
Type: files; Name: "{app}\Microsoft.Windows.AppNotifications.winmd"
Type: files; Name: "{app}\Microsoft.Windows.AppNotifications.Builder.winmd"
Type: files; Name: "{app}\Microsoft.Windows.BadgeNotifications.winmd"
Type: files; Name: "{app}\Microsoft.Windows.ApplicationModel.Background.winmd"
Type: files; Name: "{app}\Microsoft.Windows.ApplicationModel.Background.UniversalBGTask.winmd"
Type: files; Name: "{app}\Microsoft.Windows.AppLifecycle.winmd"
Type: files; Name: "{app}\Microsoft.Windows.Media.Capture.winmd"
Type: files; Name: "{app}\Microsoft.Windows.Storage.Pickers.winmd"
Type: files; Name: "{app}\Microsoft.Windows.System.Power.winmd"
Type: files; Name: "{app}\Microsoft.Security.Authentication.OAuth.winmd"
Type: files; Name: "{app}\Microsoft.Windows.Security.AccessControl.winmd"
Type: files; Name: "{app}\Microsoft.Windows.Management.Deployment.winmd"
Type: files; Name: "{app}\Microsoft.Windows.Storage.winmd"
Type: files; Name: "{app}\Microsoft.Windows.System.winmd"
; From the Windows App SDK DWrite package, which RadSwitch2 no longer references (nothing used DWriteCore).
Type: files; Name: "{app}\DWriteCore.dll"
#if Framework == "0"
Type: files; Name: "{app}\Microsoft.WindowsAppRuntime.Bootstrap.dll"
#endif

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"

[Registry]
; Start at sign-in (HKA = current user for a per-user install, all users for an all-users install).
Root: HKA; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "{#AppName}"; \
    ValueData: """{app}\{#AppExe}"""; Flags: uninsdeletevalue; Tasks: startup
; Reinstalling with the option unticked removes an earlier startup entry.
Root: HKA; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueName: "{#AppName}"; \
    Flags: deletevalue; Tasks: not startup
; Which variant is installed, so switching variants can remove the other one first.
Root: HKA; Subkey: "Software\{#AppName}"; ValueType: string; ValueName: "InstalledVariant"; ValueData: "{#Variant}"; \
    Flags: uninsdeletekey

[Run]
; "Launch RadSwitch2" checkbox on the last page (ticked by default; skipped for silent installs).
Filename: "{app}\{#AppExe}"; Description: "Launch {#AppName}"; Flags: nowait postinstall skipifsilent

[UninstallRun]
; Stop a running RadSwitch2 before its files are removed.
Filename: "{app}\{#AppExe}"; Parameters: "--exit"; RunOnceId: "ExitRadSwitch2"; Flags: waituntilterminated skipifdoesntexist

[Code]
#if Framework == "1"
var
  DownloadPage: TDownloadWizardPage;
  RuntimeState: Integer;      // 0 not checked yet, 1 installed, 2 missing
  RuntimeDownloaded: Boolean; // so going Back and clicking Install again doesn't download it twice

const
  RuntimeInstalled = 0;
  RuntimeNotInstalled = 1;
  RuntimeUnknown = 2;

// Whether Windows itself can add the runtime to an unpackaged app (Dynamic Dependencies, in Windows 11 24H2,
// build 26100, and later). The bootstrapper (Microsoft.WindowsAppRuntime.Bootstrap.dll) then uses that and doesn't
// need the DDLM package. It checks for kernelbase.dll's TryCreatePackageDependency2 export, which arrived in
// that build (see MddWin11.h and IsWindowsVersion.h in the Windows App SDK source).
function OsHasDynamicDependencies: Boolean;
var
  Version: TWindowsVersion;
begin
  GetWindowsVersionEx(Version);
  Result := Version.Build >= 26100;
end;

// Whether the Windows App Runtime {#RuntimeMajorMinor} is installed for this user and architecture: its framework
// package ({#RuntimePackage}) and, before Windows 11 24H2, the package that lets unpackaged apps such as
// {#AppName} use it (Microsoft.WinAppRuntime.DDLM.*), at version {#RuntimeMinVersion} or later within the same
// major version. (Microsoft's runtime installer always installs both.) Asks PowerShell, as Get-AppxPackage is the
// reliable way to list packages; the 64-bit one on 64-bit Windows, since Get-AppxPackage doesn't work in the 32-bit one.
function CheckRuntime: Integer;
var
  Script, NeedDdlm: String;
  ResultCode: Integer;
begin
  if OsHasDynamicDependencies then
    NeedDdlm := '$false'
  else
    NeedDdlm := '$true';
  Script :=
    'try { ' +
      '$min = [version]''{#RuntimeMinVersion}''; ' +
      '$found = { param($name) [bool](Get-AppxPackage -Name $name | Where-Object { ' +
        '$v = [version]$_.Version; $_.Architecture -eq ''{#RuntimeArch}'' -and $v.Major -eq $min.Major -and $v -ge $min }) }; ' +
      'if (-not (& $found ''{#RuntimePackage}'')) { exit 11 }; ' +
      'if (' + NeedDdlm + ' -and -not (& $found ''Microsoft.WinAppRuntime.DDLM.*'')) { exit 11 }; ' +
      'exit 10 ' +
    '} catch { exit 12 }';
  // Distinct exit codes, so a PowerShell that fails to start or run isn't taken as "not installed".
  if not Exec(ExpandConstant('{sysnative}\WindowsPowerShell\v1.0\powershell.exe'),
              '-NoProfile -NonInteractive -ExecutionPolicy Bypass -Command "' + Script + '"',
              '', SW_HIDE, ewWaitUntilTerminated, ResultCode) then
    Result := RuntimeUnknown
  else if ResultCode = 10 then
    Result := RuntimeInstalled
  else if ResultCode = 11 then
    Result := RuntimeNotInstalled
  else
    Result := RuntimeUnknown;
  Log(Format('Windows App Runtime {#RuntimeMajorMinor} >= {#RuntimeMinVersion} ({#RuntimeArch}) check, DDLM needed: %s: %d (0 installed, 1 missing, 2 unknown)', [NeedDdlm, Result]));
end;

// The Check for the "runtime" task. Checked once, as Setup evaluates it several times. When it can't be
// told, it's assumed to be installed: {#AppName} offers the download itself when it starts without it.
function RuntimeMissing: Boolean;
begin
  if RuntimeState = 0 then
  begin
    if CheckRuntime = RuntimeNotInstalled then
      RuntimeState := 2
    else
      RuntimeState := 1;
  end;
  Result := RuntimeState = 2;
end;

procedure InitializeWizard;
begin
  DownloadPage := CreateDownloadPage(SetupMessage(msgWizardPreparing),
                                     'Downloading the Windows App Runtime {#RuntimeMajorMinor}, which {#AppName} needs...', nil);
end;

// After "Install" is clicked (also called for silent installs): download and install the runtime if
// that task is selected. Silent installs take the default answer to the questions: install anyway.
function NextButtonClick(CurPageID: Integer): Boolean;
var
  ResultCode: Integer;
begin
  Result := True;
  if (CurPageID <> wpReady) or not WizardIsTaskSelected('runtime') or not RuntimeMissing then
    exit;

  DownloadPage.Clear;
  DownloadPage.Add('{#RuntimeUrl}', 'windowsappruntimeinstall-{#RuntimeArch}.exe', '');
  DownloadPage.Show;
  try
    if not RuntimeDownloaded then
    begin
      try
        DownloadPage.Download;
        RuntimeDownloaded := True;
      except
        // Cancelled: stay on the Ready page, from where Back leads to the task, to untick it.
        if DownloadPage.AbortedByUser then
          Result := False
        else
        begin
          Log('Downloading the Windows App Runtime failed: ' + GetExceptionMessage);
          Result := SuppressibleMsgBox('The Windows App Runtime {#RuntimeMajorMinor} could not be downloaded:' + #13#10 +
                                       AddPeriod(GetExceptionMessage) + #13#10#13#10 +
                                       'Install {#AppName} anyway? It will offer to download the runtime when you start it.',
                                       mbError, MB_YESNO, IDYES) = IDYES;
        end;
        exit;
      end;
    end;

    DownloadPage.SetText('Installing the Windows App Runtime {#RuntimeMajorMinor}...', '');
    DownloadPage.SetProgress(0, 0);
    if Exec(ExpandConstant('{tmp}\windowsappruntimeinstall-{#RuntimeArch}.exe'), '--quiet', '', SW_HIDE, ewWaitUntilTerminated, ResultCode) then
      Log(Format('Windows App Runtime installer exit code: 0x%.8x', [ResultCode]))
    else
      Log('Windows App Runtime installer could not be started: ' + SysErrorMessage(ResultCode));

    // Judged by whether it's installed now rather than by the exit code: an all-users install can fail
    // and fall back to the current user, which is enough.
    if CheckRuntime = RuntimeNotInstalled then
      Result := SuppressibleMsgBox('The Windows App Runtime {#RuntimeMajorMinor} could not be installed.' + #13#10#13#10 +
                                   'Install {#AppName} anyway? It will offer to download the runtime when you start it.',
                                   mbError, MB_YESNO, IDYES) = IDYES
    else
      RuntimeState := 1;
  finally
    DownloadPage.Hide;
  end;
end;
#endif

const
  UninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{7BE827C8-87BF-47F1-9AA3-DACA13F461FC}_is1';

// Silently uninstalls the copy of {#AppName} registered under RootKey (HKLM: for all users, HKCU: for the current
// user), if there is one. Returns '' when there's none or it was removed, otherwise a message saying it wasn't.
// The uninstaller asks for administrator rights itself (a Windows prompt) when the copy is installed for all users.
function UninstallCopy(RootKey: Integer; Description: String): String;
var
  Uninstaller: String;
  ResultCode, I: Integer;
begin
  Result := '';
  if not RegQueryStringValue(RootKey, UninstallKey, 'UninstallString', Uninstaller) then
    exit;
  Uninstaller := RemoveQuotes(Uninstaller);
  Log('Uninstalling ' + Description + ' first: ' + Uninstaller);
  // ShellExec rather than Exec, so it works if the uninstaller needs to be started with administrator rights.
  if ShellExec('', Uninstaller, '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART', '', SW_HIDE, ewWaitUntilTerminated, ResultCode) then
  begin
    // The uninstaller hands off to a copy of itself and returns before it has finished; it deletes
    // its own unins*.exe last. Wait for that (up to 30 s) so it can't remove files we're about to install.
    for I := 1 to 60 do
    begin
      if not FileExists(Uninstaller) then
        break;
      Sleep(500);
    end;
  end
  else
    Log('The uninstaller could not be started: ' + SysErrorMessage(ResultCode));

  if RegKeyExists(RootKey, UninstallKey) then
    Result := '{#AppName} is already installed ' + Description + ', and it could not be removed. ' +
              'Uninstall it from Settings > Apps > Installed apps, then run this setup again.';
end;

// Before installing, so only one copy of {#AppName} is ever installed (two would both start at sign-in and
// compete for Alt+Tab):
//  - a copy installed for the other scope (all users / current user only) is uninstalled silently first;
//  - so is the other variant (self-contained / framework) in this scope, so its files - e.g. the self-contained
//    runtime DLLs - don't linger in the install folder;
//  - otherwise ask a running copy to exit so its files aren't in use ("--exit" waits until it has quit,
//    and does nothing if none is running). The uninstallers close their own copies the same way.
// If a copy can't be removed (e.g. the administrator prompt was declined), setup stops and says so.
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  ExistingExe, InstalledVariant: String;
  ResultCode: Integer;
begin
  ExistingExe := ExpandConstant('{app}\{#AppExe}');
  if FileExists(ExistingExe) then
    Exec(ExistingExe, '--exit', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);

  // HKA is this install's scope: HKLM when installing for all users, HKCU when for the current user only.
  if IsAdminInstallMode then
    Result := UninstallCopy(HKCU, 'for the current user only')
  else
    Result := UninstallCopy(HKLM, 'for all users');
  if Result <> '' then
    exit;

  if RegQueryStringValue(HKA, 'Software\{#AppName}', 'InstalledVariant', InstalledVariant) and
     (CompareText(InstalledVariant, '{#Variant}') <> 0) then
    Result := UninstallCopy(HKA, '(the ' + InstalledVariant + ' version)');
end;

// Deletes Microsoft.UI.Xaml.Phone.dll's translations, which earlier versions installed into the language
// folders ({app}\de-DE and so on), and then any language folder left empty. See [InstallDelete].
procedure DeleteUnusedFiles;
var
  Dir: TFindRec;
  Folder: String;
begin
  if not FindFirst(ExpandConstant('{app}\*'), Dir) then
    exit;
  try
    repeat
      if (Dir.Attributes and FILE_ATTRIBUTE_DIRECTORY <> 0) and (Dir.Name <> '.') and (Dir.Name <> '..') then
      begin
        Folder := ExpandConstant('{app}\') + Dir.Name;
        if FileExists(Folder + '\Microsoft.UI.Xaml.Phone.dll.mui') then
        begin
          DeleteFile(Folder + '\Microsoft.UI.Xaml.Phone.dll.mui');
          RemoveDir(Folder); // only succeeds if it's now empty
        end;
      end;
    until not FindNext(Dir);
  finally
    FindClose(Dir);
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssInstall then
    DeleteUnusedFiles;
end;
