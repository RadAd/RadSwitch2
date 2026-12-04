; RadSwitch2 installer (Inno Setup 6.3 or later).
;
; One script builds both variants:
;   Self-contained   (Release build):        RadSwitch2-<Platform>-setup.exe
;   Framework-dependent (ReleaseShared build): RadSwitch2-<Platform>-framework-setup.exe
;     - needs the Windows App Runtime 2.7+; if it's missing, setup offers to download and install it.
;
; Normally built automatically after a Release / ReleaseShared build (see CreateInstaller in RadSwitch2.vcxproj).
; To build by hand:
;   ISCC.exe Installer\RadSwitch2.iss /DSourceDir=<folder with RadSwitch2.exe> /DPlatform=x64 [/DFramework=1] /DOutputDir=<folder>
;
; Defines (all can be overridden with /D on the ISCC command line):
;   SourceDir  - the staged app folder (dist\stage\RadSwitch2 of a Release or ReleaseShared build)
;   Platform   - x64, x86 or ARM64: picks the allowed architectures, runtime download and output name
;   Framework  - 1 for the framework-dependent (ReleaseShared) build, 0 (default) for self-contained
;   OutputDir  - where the setup .exe is written
;   AppVersion - version shown in Apps & features (default: the ProductVersion of SourceDir\RadSwitch2.exe)

#ifndef SourceDir
  #error SourceDir must be defined, e.g. /DSourceDir=..\x64\Release\dist\stage\RadSwitch2
#endif
#ifndef Platform
  #define Platform "x64"
#endif
#ifndef Framework
  #define Framework "0"
#endif
#ifndef OutputDir
  #define OutputDir "."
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

; Windows App Runtime required by the framework-dependent build (must match the Windows App SDK
; version in packages.config). Official installers from the Windows App SDK downloads page.
#ifndef RuntimeMajor
  #define RuntimeMajor 2
#endif
#ifndef RuntimeMinor
  #define RuntimeMinor 7
#endif
#ifndef RuntimeVersion
  #define RuntimeVersion "2.7.0"
#endif
#if Platform == "x86"
  #define RuntimeArch "x86"
#elif Platform == "ARM64"
  #define RuntimeArch "arm64"
#else
  #define RuntimeArch "x64"
#endif
#define RuntimeUrl "https://aka.ms/windowsappsdk/2.7/" + RuntimeVersion + "/windowsappruntimeinstall-" + RuntimeArch + ".exe"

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
VersionInfoProductVersion={#AppVersion}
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
Name: "runtime"; Description: "Download and install the Windows App Runtime {#RuntimeMajor}.{#RuntimeMinor} (required, about 60 MB from Microsoft)"; \
    GroupDescription: "Required component:"; Check: not IsRuntimeInstalled
#endif

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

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

// True if the Windows App Runtime {#RuntimeMajor}.{#RuntimeMinor} or a later {#RuntimeMajor}.x is registered
// for this user, for the right architecture. Registered framework packages are listed as
//   Microsoft.WindowsAppRuntime.2_<major>.<minor>.<build>.<rev>_<arch>__8wekyb3d8bbwe
function IsRuntimeInstalled: Boolean;
var
  Names: TArrayOfString;
  I, P, Major, Minor: Integer;
  Prefix, Rest, Version, Arch: String;
begin
  Result := False;
  Prefix := 'Microsoft.WindowsAppRuntime.{#RuntimeMajor}_';
  if not RegGetSubkeyNames(HKCU, 'Software\Classes\Local Settings\Software\Microsoft\Windows\CurrentVersion\AppModel\Repository\Packages', Names) then
    exit;
  for I := 0 to GetArrayLength(Names) - 1 do
  begin
    if CompareText(Copy(Names[I], 1, Length(Prefix)), Prefix) <> 0 then
      continue;
    Rest := Copy(Names[I], Length(Prefix) + 1, MaxInt);          // 2.7.0.0_x64__8wekyb3d8bbwe
    P := Pos('_', Rest);
    if P = 0 then continue;
    Version := Copy(Rest, 1, P - 1);                             // 2.7.0.0
    Arch := Copy(Rest, P + 1, MaxInt);
    P := Pos('_', Arch);
    if P > 0 then Arch := Copy(Arch, 1, P - 1);                  // x64
    if CompareText(Arch, '{#RuntimeArch}') <> 0 then continue;

    P := Pos('.', Version);
    if P = 0 then continue;
    Major := StrToIntDef(Copy(Version, 1, P - 1), -1);
    Rest := Copy(Version, P + 1, MaxInt);
    P := Pos('.', Rest);
    if P > 0 then Rest := Copy(Rest, 1, P - 1);
    Minor := StrToIntDef(Rest, -1);

    if (Major = {#RuntimeMajor}) and (Minor >= {#RuntimeMinor}) then
    begin
      Result := True;
      exit;
    end;
  end;
end;

procedure InitializeWizard;
begin
  DownloadPage := CreateDownloadPage(SetupMessage(msgWizardPreparing), SetupMessage(msgPreparingDesc), nil);
end;

// After "Install" is clicked (also called for silent installs): download and install the runtime if
// that task is selected.
function NextButtonClick(CurPageID: Integer): Boolean;
var
  ResultCode: Integer;
  Installer: String;
begin
  Result := True;
  if (CurPageID <> wpReady) or not WizardIsTaskSelected('runtime') then
    exit;

  DownloadPage.Clear;
  DownloadPage.Add('{#RuntimeUrl}', 'windowsappruntimeinstall-{#RuntimeArch}.exe', '');
  DownloadPage.Show;
  try
    try
      DownloadPage.Download;
    except
      if SuppressibleMsgBox('The Windows App Runtime could not be downloaded:' + #13#10 + GetExceptionMessage + #13#10#13#10 +
                            'Continue installing {#AppName} anyway? It will offer to download the runtime when you start it.',
                            mbError, MB_YESNO, IDYES) <> IDYES then
        Result := False;
      exit;
    end;

    DownloadPage.SetText('Installing the Windows App Runtime {#RuntimeVersion}...', '');
    DownloadPage.SetProgress(0, 0);
    Installer := ExpandConstant('{tmp}\windowsappruntimeinstall-{#RuntimeArch}.exe');
    if not Exec(Installer, '--quiet', '', SW_HIDE, ewWaitUntilTerminated, ResultCode) or (ResultCode <> 0) then
    begin
      if SuppressibleMsgBox(Format('The Windows App Runtime installer failed (code 0x%.8x).', [ResultCode]) + #13#10#13#10 +
                            'Continue installing {#AppName} anyway?', mbError, MB_YESNO, IDYES) <> IDYES then
        Result := False;
    end;
  finally
    DownloadPage.Hide;
  end;
end;
#endif

// Before installing:
//  - if the other variant (self-contained / framework) is installed, uninstall it silently first, so its
//    files - e.g. the self-contained runtime DLLs - don't linger in the install folder;
//  - otherwise ask a running copy to exit so its files aren't in use ("--exit" waits until it has quit,
//    and does nothing if none is running).
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  ExistingExe, InstalledVariant, Uninstaller: String;
  ResultCode, I: Integer;
begin
  Result := '';
  ExistingExe := ExpandConstant('{app}\{#AppExe}');
  if FileExists(ExistingExe) then
    Exec(ExistingExe, '--exit', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);

  if RegQueryStringValue(HKA, 'Software\{#AppName}', 'InstalledVariant', InstalledVariant) and
     (CompareText(InstalledVariant, '{#Variant}') <> 0) and
     RegQueryStringValue(HKA, 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{7BE827C8-87BF-47F1-9AA3-DACA13F461FC}_is1',
                         'UninstallString', Uninstaller) then
  begin
    Uninstaller := RemoveQuotes(Uninstaller);
    Exec(Uninstaller, '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
    // The uninstaller hands off to a copy of itself and returns before it has finished; it deletes
    // its own unins*.exe last. Wait for that (up to 30 s) so it can't remove files we're about to install.
    for I := 1 to 60 do
    begin
      if not FileExists(Uninstaller) then
        break;
      Sleep(500);
    end;
  end;
end;
