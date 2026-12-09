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

        // Opens the list without Alt held (--show). It stays open until Enter, a click or Escape.
        void ShowStickyList();

        enum class InstanceRequest { ShowList, Exit };

        // Asks an already-running RadSwitch2 to open its list, or to exit (waiting until it has).
        // Returns false if no running instance was found.
        static bool SignalRunningInstance(InstanceRequest request);

    private:
        static UINT ShowListMessage();
        static UINT ExitMessage();
        static LRESULT CALLBACK WindowSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                                   UINT_PTR id, DWORD_PTR refData);

        void ConfigureAppWindow();
        // sticky: the list stays open until Enter, a click or Escape (see KeyboardHook::StartSticky).
        // session: the hook session that Alt+Tab started, or 0 to start a sticky one here (--show).
        void ShowSwitcher(bool backward, bool sticky, uint64_t session);
        void PositionWindow(HMONITOR monitor, uint32_t itemCount);
        void ShowMonitor();
        void SwitchMonitor(int delta);
        uint32_t CountOnMonitor(HMONITOR monitor) const;
        void ApplyFilter();
        void MoveSelection(int delta);
        void Commit();
        void HideSwitcher();
        void ExitApp();
        void OnActivated(Windows::Foundation::IInspectable const& sender,
                         Microsoft::UI::Xaml::WindowActivatedEventArgs const& args);

        HWND m_hwnd{};
        Microsoft::UI::Dispatching::DispatcherQueue m_dispatcher{ nullptr };
        Windows::Foundation::Collections::IObservableVector<Windows::Foundation::IInspectable> m_items{ nullptr }; // shown (filtered)
        std::vector<RadSwitch2::WindowItem> m_allItems;   // every switchable window, in Z-order
        std::vector<HMONITOR> m_itemMonitors;             // the monitor of each of m_allItems
        std::vector<HMONITOR> m_monitors;                 // every monitor, left to right
        size_t m_monitorIndex{ 0 };                       // the monitor (in m_monitors) whose windows are listed
        size_t m_startMonitorIndex{ 0 };                  // the monitor the list opened on
        HWND m_startForeground{};                         // the window that was active when the list opened
        std::wstring m_filter;                            // text typed while the list is open
        bool m_openedBackward{ false };
        KeyboardHook m_hook;
        std::unique_ptr<TrayIcon> m_tray;
        bool m_visible{ false };
        bool m_exiting{ false };
        uint64_t m_hookSession{ 0 };        // the keyboard hook's session for the list shown (see KeyboardHook::Stop)
    };
}

namespace winrt::RadSwitch2::factory_implementation
{
    struct SwitcherWindow : SwitcherWindowT<SwitcherWindow, implementation::SwitcherWindow>
    {
    };
}
