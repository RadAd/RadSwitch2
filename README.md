# <img src="RadSwitch2/Assets/RadSwitch2.png" alt="" width="48" height="48" align="top"> RadSwitch2

[![Build](https://github.com/RadAd/RadSwitch2/actions/workflows/build.yml/badge.svg?branch=master)](https://github.com/RadAd/RadSwitch2/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/RadAd/RadSwitch2)](https://github.com/RadAd/RadSwitch2/releases/latest)
![GitHub Downloads](https://img.shields.io/github/downloads/RadAd/RadSwitch2/total)
![GitHub Commits Since Latest](https://img.shields.io/github/commits-since/RadAd/RadSwitch2/latest)
![Platform](https://img.shields.io/badge/platform-Windows%2010%20%7C%2011-0078D4?logo=windows&logoColor=white)
![Architectures](https://img.shields.io/badge/arch-x64%20%7C%20x86%20%7C%20ARM64-2F5C8F)
[![Visual Studio 2026](https://img.shields.io/badge/Visual%20Studio-2026-5C2D91)](#requirements)
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)
![WinUI 3](https://img.shields.io/badge/WinUI%203-Windows%20App%20SDK%202.7-5B7CFA)

An Alt+Tab replacement for Windows 10/11, written in C++/WinRT with WinUI 3 (Windows App SDK).
Instead of thumbnails, it shows open windows as a simple vertical list with each window's icon and title.

## Using it

Start `RadSwitch2.exe`. It runs in the background with an icon in the notification area (tray). No main window opens.

| Key / action | What it does |
| --- | --- |
| **Alt+Tab** | Opens the list, centred on the monitor of the active window and listing only that monitor's windows, with the previous window selected. If the active window is the only one on its monitor, the list opens on the monitor of the window used before it instead, so a quick Alt+Tab still switches back |
| **Alt+Shift+Tab** | Opens the list with the last window selected |
| **Ctrl+Alt+Tab** | Opens the list and keeps it open once the keys are released, until Enter, a click or Esc |
| **Tab / Shift+Tab** (Alt held) | Moves the selection down / up (wraps around) |
| **Up / Down** | Move the selection |
| **Left / Right** | Moves the list to the next monitor to the left / right that has windows (wrapping around) and lists that monitor's windows. Minimised windows belong to the monitor they'll be restored on. With one monitor, these move the selection like Up / Down |
| **Release Alt** | Switches to the selected window (minimised windows are restored) |
| **Type letters** (Alt can stay held) | Filters the list to windows whose title contains the text, ignoring case, and selects the first match |
| **Backspace** | Deletes the last filter character |
| **Enter** or **click** an item | Switches to that window |
| **Esc** | Clears the filter if one is typed; otherwise closes the list without switching |
| Click elsewhere | Closes the list without switching |
| Tray icon → right-click → **About RadSwitch2...** | Shows the version, platform and a link to the project page |
| Tray icon → right-click → **Exit RadSwitch2** | Quits the app and gives Alt+Tab back to Windows |

Windows are listed most recently used first. Hidden windows, tool windows and windows on other virtual desktops are left out.

**Filtering:** for example, press Alt+Tab, keep holding Alt, type `stic`, and release Alt to switch to Sticky Notes. What you've typed appears in the bar at the top of the list. The window keeps its size while you type.

**Minimized windows** are shown with a dimmed icon and title and a minimize mark (—) at the right of the row. Narrator reads them as "*title*, minimized". Windows moves a window to the bottom of the stacking order when it's minimized, so minimized windows tend to appear near the end of the list.

**Windows that aren't responding** (Windows' own test: the app hasn't handled its messages for about 5 seconds) are marked with a yellow warning sign (⚠) at the right of the row. Narrator reads them as "*title*, not responding". You can still switch to them; RadSwitch2 doesn't wait for the app to respond.

Only one copy runs at a time. Starting it again does nothing unless you use `--show` (see below).

## Command-line options

| Option | Description |
| --- | --- |
| `--show` (also `/show` or `-show`) | Opens the list immediately, without pressing Alt+Tab. It stays open until you press Enter, click an item, press Esc or click elsewhere. Tab, Shift+Tab, Up and Down move the selection and Left / Right switch monitor; Alt isn't needed. If RadSwitch2 is already running, the running copy opens its list and the new process exits. |
| `--exit` | Asks a RadSwitch2 running from the **same path** to quit, waits until it has (up to 10 seconds), then exits without starting. Does nothing if none is running from that path. Copies elsewhere, such as a development build, are left alone. The installer uses it before upgrading or uninstalling. |
| `--test-crash` | Fails on purpose at startup, to check that crash logging (below) works on a PC. |

`--show` is mainly for testing. In the **Debug** configuration the project passes it automatically, so pressing **F5** in Visual Studio opens the list straight away.

## Installing

Run `RadSwitch2-<platform>-full-setup.exe` (`x64` for most PCs, `ARM64` for Arm PCs). It installs for your user account only by default, so no admin rights are needed; it can also install for all users. It offers:

- **Start RadSwitch2 when I sign in to Windows** (ticked by default). Adds RadSwitch2 to your sign-in startup apps. You can also turn this off later in **Settings → Apps → Startup**.
- **Launch RadSwitch2** on the last page (ticked by default).

It adds a Start menu shortcut and an entry in **Apps & features**, which is where you uninstall it. Installing a newer version over an old one first closes the running RadSwitch2. Uninstalling closes it and removes the startup entry.

There are two installers per platform:

| Installer | Size | Windows App Runtime |
| --- | --- | --- |
| `RadSwitch2-<platform>-full-setup.exe` | ~13 MB | Included (self-contained) |
| `RadSwitch2-<platform>-setup.exe` | ~2.5 MB | Uses the shared Windows App Runtime 2.7+. If it isn't installed, setup adds a ticked **"Download and install the Windows App Runtime 2.7"** option. It downloads Microsoft's runtime installer (about 120 MB, pinned to version 2.7.0) and runs it quietly before installing RadSwitch2. If you untick it, RadSwitch2 offers the download when it first starts. |

Both install the same app, with its own copy of the Visual C++ runtime, so the Visual C++ Redistributable isn't needed. Installing one replaces the other; when switching between them, setup first silently uninstalls the other so its files don't remain.

Alternatively, use one of the zips (see [Distribution zip](#distribution-zip)): extract the `RadSwitch2` folder anywhere and run `RadSwitch2.exe`.

## Crash log

If RadSwitch2 hits an unexpected error, it adds a report to:

```
%LOCALAPPDATA%\RadSwitch2\crash.log
```

and shows a message box with the error and the log's location before closing. Each report records:
- the time, error message and HRESULT;
- the exe path, version, build type and compile time, and the command line;
- the Windows version;
- the Windows App SDK version the app was built with and the runtime version it's using;
- where `Microsoft.UI.Xaml.dll` was loaded from: the app folder for self-contained builds, the shared runtime for `ReleaseShared`.

This is the first thing to look at when it fails on another PC. Run `RadSwitch2.exe --test-crash` to check that logging works there.

- When a debugger is attached, it breaks into the debugger instead of showing the message box. The report is still written.
- Set the environment variable `RADSWITCH2_NO_CRASH_DIALOG=1` to skip the message box, for example in automated tests.
- Some failures can't be caught: Windows ends the process before the app can react. For example, when the Windows App Runtime can't be loaded at all, the runtime's own download prompt or error appears instead.

## Requirements
- Visual Studio 2026 with **Desktop development with C++** and **WinUI application development** (including *C++ WinUI app development tools*)
- Windows 10 1809 or later

## Building

Requirements:

- Visual Studio 2026 with the **Desktop development with C++** workload (MSVC v145 toolset)
- Windows 10/11 SDK (10.0.22621 or later)

Steps:

1. Open `RadSwitch2.sln`.
2. Pick a platform: **x64**, **x86** or **ARM64**.
3. Build. Visual Studio restores the NuGet packages into `packages\` the first time. The first build takes several minutes because the C++/WinRT headers are generated then.

The program is written to `Bin\<Platform><Configuration>\RadSwitch2.exe` at the root of the repository, for example `Bin\x64Debug\RadSwitch2.exe` or `Bin\ARM64ReleaseShared\RadSwitch2.exe`. x86 builds use `Win32` as the platform (`Bin\Win32Release\`). The folder is set by `OutDir` in `RadSwitch2.vcxproj`.

### Distribution zip

**Release** and **ReleaseShared** builds also create a zip of just the files needed to run, in the `dist` folder at the root of the repository:

| Build | Zip |
| --- | --- |
| Release x64 | `dist\RadSwitch2-x64-full.zip` (self-contained) |
| ReleaseShared x64 | `dist\RadSwitch2-x64.zip` (needs the Windows App Runtime 2.7+) |

x86 and ARM64 work the same way (`RadSwitch2-x86-full.zip`, `RadSwitch2-ARM64.zip` and so on). Each platform and configuration has its own file name, so they all share `dist`.

Everything in the zip is inside a `RadSwitch2\` folder, so extracting it always gives a complete folder. **Copy that whole folder**; the exe alone won't run. The layout files (`App.xbf`, `SwitcherWindow.xbf`) and the resource index (`RadSwitch2.pri`) must sit next to `RadSwitch2.exe`. Without them it fails with "Cannot locate resource from 'ms-appx:///SwitcherWindow.xaml'".

**Release** and **ReleaseShared** builds also create an installer from the same files: `dist\RadSwitch2-<platform>-full-setup.exe` for Release, and `dist\RadSwitch2-<platform>-setup.exe` for ReleaseShared. For the framework-dependent installer, the build reads the Windows App Runtime version to check for and download from the Windows App SDK's `WindowsAppSDK-VersionInfo.h` (`RuntimeVersionHeader` in `RadSwitch2.vcxproj`). This uses [Inno Setup](https://jrsoftware.org/isinfo.php) 6.3 or later (`winget install JRSoftware.InnoSetup`), with the script in `Installer\RadSwitch2.iss`. The build looks for `ISCC.exe` in Inno Setup's usual per-user and all-users install folders, or uses the `ISCC` environment variable if you set it. If Inno Setup isn't installed, the build shows a warning and skips the installer. The installer takes its version from the built exe (see [Versioning](#versioning)).

The zip and the installer leave out debug symbols (`.pdb`), linker leftovers (`.exp`, `.lib`, `.ilk`), RadSwitch2's `.winmd`, the icon file (it's embedded in the exe), WebView2 and the map control's page, and the parts of the Windows App SDK for features RadSwitch2 doesn't use: text editing (`WinUIEdit.dll`), the date/time pickers (`Microsoft.UI.Xaml.Phone.dll` and its translations), the XAML designer, app restart, push notifications, and in the self-contained build the runtime bootstrapper. They're listed in `DistExclude`; if a change starts using one of those features, take its files off the list (and out of `[InstallDelete]` in the installer). The files that went into the zip are also left in `dist\`, in a folder named after the zip, for example `dist\RadSwitch2-x64-full\RadSwitch2\`. This step is the `CreateDistZip` target in `RadSwitch2.vcxproj`. Both include the Visual C++ runtime DLLs (`msvcp140.dll`, `vcruntime140*.dll`), copied from Visual Studio by the `CopyVCRuntime` target, so the Visual C++ Redistributable isn't needed.

From a command line:

```
msbuild RadSwitch2.sln -t:restore -p:RestorePackagesConfig=true
msbuild RadSwitch2.sln -p:Configuration=Release -p:Platform=x64
```

The app is **unpackaged**: it runs straight from the build folder, with no MSIX install.

### Self-contained vs. shared runtime

There are two kinds of build. They come from separate builds because the setting changes the startup code compiled into the exe.

| Configuration | Windows App SDK runtime | Output size | Needs on the target PC |
| --- | --- | --- | --- |
| `Debug`, `Release` | **Self-contained**: the runtime DLLs are copied next to the `.exe` | ~60 MB | Nothing |
| `ReleaseShared` | **Framework-dependent**: uses the shared Windows App Runtime installed on the PC | a few MB | Windows App Runtime **2.7 or a later 2.x** |

The `ReleaseShared` build finds the installed runtime at startup. If no suitable version is installed, it shows a prompt offering to download it. The runtime is shared by all apps that use it and is updated independently of RadSwitch2. Users can install it with Microsoft's Windows App Runtime installer (from the Windows App SDK downloads page), and many PCs already have it.

Pick **ReleaseShared** in Visual Studio's configuration drop-down, or from a command line:

```
msbuild RadSwitch2.sln -p:Configuration=ReleaseShared -p:Platform=x64
```

### Continuous integration (GitHub Actions)

`.github/workflows/build.yml` builds the solution on GitHub's hosted `windows-2025` runner, which has Visual Studio 2026 and the C++ tools. It runs on every push and pull request, and on demand from the repository's **Actions** tab (**Build** → **Run workflow**).

| Job | Artifact |
| --- | --- |
| Release, x64 / x86 / ARM64 | `RadSwitch2-<platform>-full.zip`: self-contained, runs anywhere (~19 MB); and `RadSwitch2-<platform>-full-setup.exe`: the installer |
| ReleaseShared, x64 / x86 / ARM64 | `RadSwitch2-<platform>.zip`: needs the Windows App Runtime 2.7+ (~0.5 MB); and `RadSwitch2-<platform>-setup.exe`: the installer, which offers to install the runtime |
| Debug, x64 | None; builds only, to check the Debug configuration still compiles |

Each artifact is the build's distribution zip, uploaded as-is with `actions/upload-artifact@v7` and `archive: false`, so the download is the zip itself rather than a zip inside a zip.

NuGet packages are cached between runs, keyed on `RadSwitch2/packages.config`. The jobs run independently, so one failing platform doesn't cancel the others. To download a build, open the workflow run on the **Actions** tab and scroll to **Artifacts**.

**Releases:** pushing a tag publishes a GitHub release. Once every build job has succeeded, the **GitHub release** job creates a release named after the tag, with release notes generated from the commits since the previous release, and attaches all six zips and six installers. For example:

```
git tag v1.2.0
git push origin v1.2.0
```

- The **Check tag** job checks the tag first, before anything is built. A tag that starts with a digit, or `v` and a digit, must be a version: `v1.2.3` or `1.2.3`, optionally followed by a pre-release suffix such as `-beta` or `-rc.1`. It must match the version in `RadSwitch2\version.h`, including the pre-release suffix: `v1.1.0-beta` for a `-beta` build, and plain `v1.1.0` only once the suffix is removed (see [Versioning](#versioning)). If it isn't a version (`v1.2`, `v1.2.3.4`) or doesn't match, the workflow fails within seconds and nothing is built or released. Update `version.h` first, then tag that commit. Other tags, such as `nightly`, are released without this check.
- A tag with a hyphen, such as `v1.2.0-beta`, makes a pre-release.
- If any build fails, no release is made.
- Re-running the workflow for a tag that already has a release brings it up to date: its files are replaced, files the builds no longer make are removed, and the pre-release flag is set from the tag. Its title and notes are kept, since they may have been edited by hand.

### Versioning

The version is set in one place: `RADSWITCH2_VERSION_MAJOR`, `_MINOR` and `_PATCH` in `RadSwitch2\version.h`, plus `RADSWITCH2_VERSION_SUFFIX` for a pre-release, such as `"-beta"` (set it to `""` for a release). The full version, such as `1.1.0-beta`, is the product version; the file version is the numbers only. It is built into the exe's version resource (Explorer → Properties → Details) and shown in the About box and the crash log. The installer reads `ProductVersion` back from the built exe and uses it as the version shown in **Apps & features**, so the installer and the app always match. To override it when compiling the installer by hand, pass `/DAppVersion=1.2.3` to `ISCC.exe`. This changes the version in **Apps & features** and the setup file's text version, but the setup file's numeric version still comes from the exe.

### NuGet packages

`RadSwitch2\packages.config` lists the packages the project uses:

- **Microsoft.WindowsAppSDK.\*** (2.7.0): the individual Windows App SDK component packages (Base, Foundation, InteractiveExperiences, WinUI, Runtime). They're listed separately because C++ projects that use `packages.config` don't pull in dependencies automatically. The AI, ML, Search, Widgets and DWrite (DWriteCore) components aren't used, so they're left out.
- **Microsoft.Windows.CppWinRT**: the C++/WinRT headers and build support.
- **Microsoft.Windows.ImplementationLibrary**: WIL (RAII wrappers for handles and other Windows resources).
- **Microsoft.Windows.SDK.BuildTools**, **Microsoft.Windows.SDK.BuildTools.MSIX** and **Microsoft.Web.WebView2**: required by the Windows App SDK packages.

To update the Windows App SDK, change the version in `packages.config` *and* every matching path in `RadSwitch2.vcxproj`.

## Source overview

All source is in `RadSwitch2\`.

| File | Purpose |
| --- | --- |
| `App.xaml(.h/.cpp)` | App startup: single-instance check, `--show` handling, creates the switcher window |
| `SwitcherWindow.xaml(.h/.cpp/.idl)` | The list window: filling, sizing, positioning, selection and switching |
| `WindowItem(.h/.cpp/.idl)` | The data shown for each list entry (title, icon, window handle) |
| `KeyboardHook(.h/.cpp)` | Global low-level keyboard hook that intercepts Alt+Tab and the navigation keys |
| `WindowEnumerator(.h/.cpp)` | Decides which windows belong in the list and loads their titles and icons |
| `TrayIcon(.h/.cpp)` | Notification-area icon with the About box and Exit menu |
| `CrashLog(.h/.cpp)` | Writes unhandled-error reports to `crash.log` and shows the error message box |
| `Win32Helpers(.h/.cpp)` | Window activation, the Alt menu-bar suppression keystroke, DPI helpers |
| `app.manifest` | Per-monitor DPI awareness, Common Controls 6 (for the About box) and the Windows 10/11 compatibility entry |
| `RadSwitch2.rc`, `resource.h` | Embeds the application icon and version information in the `.exe` |
| `version.h` | The application version (see [Versioning](#versioning)) |
| `Assets\RadSwitch2.ico` | The app icon (16 to 256 px), used for the `.exe` and the tray icon |
| `..\Installer\RadSwitch2.iss` | Inno Setup script for the installer: startup option, launch-after-install option, Start menu shortcut, uninstaller |
| `Assets\make-icon.ps1` | Script that generates `RadSwitch2.ico`. Edit the colours or layout in it and re-run it to change the icon |

### The icon

The icon is a blue rounded square showing a window list, with the middle row highlighted as the selected window. It's drawn by `Assets\make-icon.ps1` rather than in an image editor. Sizes from 40 px up are scaled from one design. 16, 20, 24 and 32 px have hand-placed pixel layouts so they stay sharp in the tray and in Explorer. To regenerate it:

```
powershell -ExecutionPolicy Bypass -File RadSwitch2\Assets\make-icon.ps1
```

Then rebuild. The `.ico` is embedded through `RadSwitch2.rc`.

### How it works

- **Filtering:** while the list is open, the keyboard hook turns key presses into characters with `ToUnicodeEx`, using the current keyboard layout and Shift/Caps Lock but ignoring Alt. It swallows those keys and adds the characters to the filter. A text box can't be used because Alt is normally still held, so Windows would treat each key as an Alt shortcut rather than typed text. Matching uses `FindNLSStringEx` (a case-insensitive "contains" following the user's locale rules).
- **Intercepting Alt+Tab:** a `WH_KEYBOARD_LL` hook swallows Tab while Alt is held, so the Windows switcher never sees it. The hook only queues work onto the UI thread through the `DispatcherQueue`, because low-level hooks must return quickly. Simulated (injected) keystrokes are ignored.
- **Choosing windows:** `EnumWindows` (which returns windows in most-recently-used order) filtered to visible, titled, unowned windows. Tool windows (unless marked as app windows), cloaked windows (other virtual desktops, suspended Store apps), the desktop and the taskbar are left out.
- **Icons:**
  1. **Store (packaged) apps:** the app's ID (AppUserModelID) is looked up, and the Start-menu icon comes from the shell (`shell:AppsFolder\<AUMID>`). For apps hosted by `ApplicationFrameHost.exe`, such as Sticky Notes and Calculator, the ID comes from the real app process inside the frame window. These icons are cached per app.
  2. **Desktop apps:** the window's own icon (`WM_GETICON`, then the window-class icon).
  3. **Fallback:** the icon of the window's executable file.
- **Switching:** the switcher activates itself while Alt is still held, which Windows allows. Being the foreground window, it can then bring the chosen window to the front. A harmless unassigned keystroke is sent when the list opens, so releasing Alt doesn't open the previous app's menu bar.

## Known limitations

- When a window running **as administrator** is in front, Windows doesn't pass key presses to a non-elevated app, so the normal Alt+Tab appears. Run RadSwitch2 as administrator if you need it to work over elevated windows.
- When debugging, Visual Studio's Output window shows a `WinRT originate error - 0x80070002` from `Microsoft.ui.xaml.dll` at startup. It comes from WinUI calling the Windows `LimitedAccessFeatures` API, which can't find what it's looking for because the app isn't installed as a package. WinUI handles the error and it does no harm.
