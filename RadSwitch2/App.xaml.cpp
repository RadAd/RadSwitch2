#include "pch.h"
#include "App.xaml.h"
#include "SwitcherWindow.xaml.h"
#include "CrashLog.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;

namespace winrt::RadSwitch2::implementation
{
    App::App()
    {
        // Any error WinUI reports as unhandled is logged to %LOCALAPPDATA%\RadSwitch2\crash.log and
        // shown in a message box (or breaks into the debugger). The app then closes as before.
        UnhandledException([](IInspectable const&, UnhandledExceptionEventArgs const& e)
        {
            auto errorMessage = e.Message();
            CrashLog::Report(errorMessage, e.Exception());
            if (IsDebuggerPresent())
                __debugbreak();
        });
    }

    // True if the command line contains the given switch, as --name, -name or /name.
    static bool HasSwitch(wchar_t const* name)
    {
        int argc = 0;
        wil::unique_hlocal_ptr<LPWSTR> argv{ CommandLineToArgvW(GetCommandLineW(), &argc) };
        for (int i = 1; argv && i < argc; ++i)
        {
            std::wstring_view arg = argv.get()[i];
            while (!arg.empty() && (arg.front() == L'-' || arg.front() == L'/'))
                arg.remove_prefix(1);
            if (_wcsicmp(std::wstring(arg).c_str(), name) == 0)
                return true;
        }
        return false;
    }

    void App::OnLaunched(LaunchActivatedEventArgs const&)
    {
        // --test-crash: fail on purpose to check that crash logging works on this PC.
        if (HasSwitch(L"test-crash"))
            throw hresult_error(E_FAIL, L"Test crash requested with --test-crash.");

        // --exit: ask a running RadSwitch2 to quit (used by the installer before upgrading or
        // uninstalling), then quit without starting. Does nothing if none is running.
        if (HasSwitch(L"exit"))
        {
            SwitcherWindow::SignalRunningInstance(SwitcherWindow::InstanceRequest::Exit);
            Exit();
            return;
        }

        bool showList = HasSwitch(L"show");

        // Only one instance should own the Alt+Tab keyboard hook.
        HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\RadSwitch2.SingleInstance");
        DWORD error = GetLastError();
        m_singleInstanceMutex.reset(mutex);
        // Access is denied when the running instance is elevated and this one isn't: it exists all the same.
        if (error == ERROR_ALREADY_EXISTS || (!mutex && error == ERROR_ACCESS_DENIED))
        {
            // Already running: "RadSwitch2.exe --show" asks that instance to open its list.
            if (showList)
                SwitcherWindow::SignalRunningInstance(SwitcherWindow::InstanceRequest::ShowList);
            Exit();
            return;
        }

        // The switcher window starts hidden. It installs the keyboard hook and the tray
        // icon, and only appears when Alt+Tab is pressed (or straight away with --show).
        m_switcher = make<SwitcherWindow>();
        if (showList)
            get_self<SwitcherWindow>(m_switcher)->ShowStickyList();
    }
}
