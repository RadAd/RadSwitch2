#pragma once

#include "App.xaml.g.h"

namespace winrt::RadSwitch2::implementation
{
    struct App : AppT<App>
    {
        App();

        void OnLaunched(Microsoft::UI::Xaml::LaunchActivatedEventArgs const&);

    private:
        wil::unique_handle m_singleInstanceMutex;
        winrt::RadSwitch2::SwitcherWindow m_switcher{ nullptr };
    };
}
