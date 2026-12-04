#include "pch.h"
#include "SwitcherWindow.xaml.h"
#if __has_include("SwitcherWindow.g.cpp")
#include "SwitcherWindow.g.cpp"
#endif

#include "WindowItem.h"
#include "WindowEnumerator.h"
#include "Win32Helpers.h"

using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Graphics;
using namespace winrt::Microsoft::UI;
using namespace winrt::Microsoft::UI::Dispatching;
using namespace winrt::Microsoft::UI::Windowing;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;

namespace
{
    constexpr int WidthDip = 640;
    constexpr int RowHeightDip = 44;
    constexpr int ChromeDip = 24;          // grid padding + list margins
    constexpr double MaxScreenFraction = 0.8;
}

namespace winrt::RadSwitch2::implementation
{
    void SwitcherWindow::InitializeComponent()
    {
        SwitcherWindowT::InitializeComponent();

        m_hwnd = GetWindowFromWindowId(AppWindow().Id());
        m_dispatcher = DispatcherQueue::GetForCurrentThread();
        m_items = single_threaded_observable_vector<IInspectable>();
        WindowList().ItemsSource(m_items);

        ConfigureAppWindow();
        Activated({ this, &SwitcherWindow::OnActivated });

        // The hook callback must return quickly, so it only queues work onto the UI thread.
        m_hook.OnShow = [this](bool backward) { m_dispatcher.TryEnqueue([this, backward] { ShowSwitcher(backward); }); };
        m_hook.OnMove = [this](int delta) { m_dispatcher.TryEnqueue([this, delta] { MoveSelection(delta); }); };
        m_hook.OnCommit = [this] { m_dispatcher.TryEnqueue([this] { Commit(); }); };
        m_hook.OnCancel = [this] { m_dispatcher.TryEnqueue([this] { HideSwitcher(); }); };
        m_hook.Install();

        m_tray = std::make_unique<TrayIcon>(m_hwnd, L"RadSwitch2 - Alt+Tab replacement", [this] { ExitApp(); });
    }

    void SwitcherWindow::ConfigureAppWindow()
    {
        auto presenter = OverlappedPresenter::Create();
        presenter.IsResizable(false);
        presenter.IsMaximizable(false);
        presenter.IsMinimizable(false);
        presenter.IsAlwaysOnTop(true);
        presenter.SetBorderAndTitleBar(true, false);

        auto appWindow = AppWindow();
        appWindow.SetPresenter(presenter);

        // Keep the switcher itself out of the taskbar and out of its own list.
        appWindow.IsShownInSwitchers(false);

        // Alt+F4 while the switcher is up should only dismiss it.
        appWindow.Closing([this](auto&&, AppWindowClosingEventArgs const& e)
        {
            if (!m_exiting)
            {
                e.Cancel(true);
                HideSwitcher();
            }
        });
    }

    void SwitcherWindow::ShowSwitcher(bool backward)
    {
        if (m_visible)
        {
            MoveSelection(backward ? -1 : 1);
            return;
        }

        // Stops the eventual Alt key-up from opening the menu bar of the app that had focus.
        Win32::SendDummyKey();

        HWND foreground = GetForegroundWindow();

        m_items.Clear();
        for (HWND hwnd : WindowEnumerator::GetSwitchableWindows(m_hwnd))
        {
            m_items.Append(make<WindowItem>(hwnd, WindowEnumerator::GetTitle(hwnd), WindowEnumerator::GetIcon(hwnd)));
        }

        uint32_t count = m_items.Size();
        if (count == 0)
        {
            m_hook.Active = false;
            return;
        }

        PositionWindow(foreground, count);

        uint32_t index = backward ? count - 1 : std::min<uint32_t>(1, count - 1);
        WindowList().SelectedIndex(static_cast<int32_t>(index));
        WindowList().ScrollIntoView(m_items.GetAt(index));

        m_visible = true;
        Activate();
        Win32::ForceForeground(m_hwnd);
    }

    void SwitcherWindow::PositionWindow(HWND foreground, uint32_t itemCount)
    {
        // Show on the monitor that holds the currently active window.
        DisplayArea display = foreground
            ? DisplayArea::GetFromWindowId(GetWindowIdFromWindow(foreground), DisplayAreaFallback::Primary)
            : DisplayArea::Primary();

        RectInt32 work = display.WorkArea();
        double scale = Win32::GetScaleForRect(work);

        int width = std::min(static_cast<int>(WidthDip * scale), work.Width);
        int desiredHeight = static_cast<int>((itemCount * RowHeightDip + ChromeDip) * scale);
        int height = std::min(desiredHeight, static_cast<int>(work.Height * MaxScreenFraction));

        int x = work.X + (work.Width - width) / 2;
        int y = work.Y + (work.Height - height) / 2;
        AppWindow().MoveAndResize(RectInt32{ x, y, width, height });
    }

    void SwitcherWindow::MoveSelection(int delta)
    {
        int count = static_cast<int>(m_items.Size());
        if (!m_visible || count == 0)
            return;

        int index = ((WindowList().SelectedIndex() + delta) % count + count) % count;
        WindowList().SelectedIndex(index);
        WindowList().ScrollIntoView(m_items.GetAt(static_cast<uint32_t>(index)));
    }

    void SwitcherWindow::Commit()
    {
        if (!m_visible)
            return;

        auto target = WindowList().SelectedItem().try_as<RadSwitch2::WindowItem>();
        HideSwitcher();

        if (target)
            Win32::ActivateWindow(reinterpret_cast<HWND>(target.Handle()));
    }

    void SwitcherWindow::HideSwitcher()
    {
        m_hook.Active = false;
        if (!m_visible)
            return;

        m_visible = false;
        AppWindow().Hide();
        m_items.Clear();
    }

    void SwitcherWindow::WindowList_ItemClick(IInspectable const&, ItemClickEventArgs const& e)
    {
        if (auto item = e.ClickedItem().try_as<RadSwitch2::WindowItem>())
        {
            WindowList().SelectedItem(item);
            Commit();
        }
    }

    void SwitcherWindow::OnActivated(IInspectable const&, WindowActivatedEventArgs const& args)
    {
        // Clicking somewhere else dismisses the switcher.
        if (args.WindowActivationState() == WindowActivationState::Deactivated && m_visible)
            HideSwitcher();
    }

    void SwitcherWindow::ExitApp()
    {
        m_exiting = true;
        m_hook.Uninstall();
        m_tray.reset();
        Application::Current().Exit();
    }
}
