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

    void App::OnLaunched(LaunchActivatedEventArgs const&)
    {
        // Only one instance should own the Alt+Tab keyboard hook.
        m_singleInstanceMutex.reset(CreateMutexW(nullptr, TRUE, L"Local\\RadSwitch2.SingleInstance"));
        if (GetLastError() == ERROR_ALREADY_EXISTS)
        {
            Exit();
            return;
        }

        // The switcher window starts hidden. It installs the keyboard hook and the tray
        // icon, and only appears when Alt+Tab is pressed.
        m_switcher = make<SwitcherWindow>();
    }
}
