#pragma once

#include "SwitcherWindow.g.h"
#include "KeyboardHook.h"
#include "TrayIcon.h"

namespace winrt::RadSwitch2::implementation
{
    // The Alt+Tab popup. It stays hidden for the life of the app and is filled,
    // positioned and shown each time the keyboard hook sees Alt+Tab.
    struct SwitcherWindow : SwitcherWindowT<SwitcherWindow>
    {
        SwitcherWindow() = default;

        // XAML elements are only available after InitializeComponent, so setup happens here.
        void InitializeComponent();

        void WindowList_ItemClick(Windows::Foundation::IInspectable const& sender,
                                  Microsoft::UI::Xaml::Controls::ItemClickEventArgs const& e);

    private:
        void ConfigureAppWindow();
        void ShowSwitcher(bool backward);
        void PositionWindow(HWND foreground, uint32_t itemCount);
        void MoveSelection(int delta);
        void Commit();
        void HideSwitcher();
        void ExitApp();
        void OnActivated(Windows::Foundation::IInspectable const& sender,
                         Microsoft::UI::Xaml::WindowActivatedEventArgs const& args);

        HWND m_hwnd{};
        Microsoft::UI::Dispatching::DispatcherQueue m_dispatcher{ nullptr };
        Windows::Foundation::Collections::IObservableVector<Windows::Foundation::IInspectable> m_items{ nullptr };
        KeyboardHook m_hook;
        std::unique_ptr<TrayIcon> m_tray;
        bool m_visible{ false };
        bool m_exiting{ false };
    };
}

namespace winrt::RadSwitch2::factory_implementation
{
    struct SwitcherWindow : SwitcherWindowT<SwitcherWindow, implementation::SwitcherWindow>
    {
    };
}
