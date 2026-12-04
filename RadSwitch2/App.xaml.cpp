#include "pch.h"
#include "App.xaml.h"
#include "SwitcherWindow.xaml.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;

namespace winrt::RadSwitch2::implementation
{
    App::App()
    {
#if defined _DEBUG && !defined DISABLE_XAML_GENERATED_BREAK_ON_UNHANDLED_EXCEPTION
        UnhandledException([](IInspectable const&, UnhandledExceptionEventArgs const& e)
        {
            if (IsDebuggerPresent())
            {
                auto errorMessage = e.Message();
                __debugbreak();
            }
        });
#endif
    }

    // True if the command line contains --show (or /show, -show): open the list straight away.
    static bool HasShowSwitch()
    {
        int argc = 0;
        wil::unique_hlocal_ptr<LPWSTR> argv{ CommandLineToArgvW(GetCommandLineW(), &argc) };
        for (int i = 1; argv && i < argc; ++i)
        {
            std::wstring_view arg = argv.get()[i];
            while (!arg.empty() && (arg.front() == L'-' || arg.front() == L'/'))
                arg.remove_prefix(1);
            if (_wcsicmp(std::wstring(arg).c_str(), L"show") == 0)
                return true;
        }
        return false;
    }

    void App::OnLaunched(LaunchActivatedEventArgs const&)
    {
        bool showList = HasShowSwitch();

        // Only one instance should own the Alt+Tab keyboard hook.
        m_singleInstanceMutex.reset(CreateMutexW(nullptr, TRUE, L"Local\\RadSwitch2.SingleInstance"));
        if (GetLastError() == ERROR_ALREADY_EXISTS)
        {
            // Already running: "RadSwitch2.exe --show" asks that instance to open its list.
            if (showList)
                SwitcherWindow::SignalRunningInstance();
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
