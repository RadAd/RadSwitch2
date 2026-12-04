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
    constexpr UINT_PTR ShowListSubclassId = 0x5254;
    constexpr wchar_t WindowTitle[] = L"RadSwitch2";

    std::wstring ProcessFileName(DWORD pid)
    {
        wil::unique_handle process{ OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) };
        if (!process)
            return {};
        wchar_t path[MAX_PATH * 2]{};
        DWORD size = ARRAYSIZE(path);
        if (!QueryFullProcessImageNameW(process.get(), 0, path, &size))
            return {};
        std::wstring full = path;
        return full.substr(full.find_last_of(L'\\') + 1);
    }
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

        m_tray = std::make_unique<TrayIcon>(m_hwnd, L"RadSwitch2", [this] { ExitApp(); });

        // Lets a second "RadSwitch2.exe --show" ask this instance to open its list.
        SetWindowSubclass(m_hwnd, &SwitcherWindow::WindowSubclassProc, ShowListSubclassId, reinterpret_cast<DWORD_PTR>(this));
    }

    UINT SwitcherWindow::ShowListMessage()
    {
        static UINT const message = RegisterWindowMessageW(L"RadSwitch2.ShowList");
        return message;
    }

    LRESULT CALLBACK SwitcherWindow::WindowSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                                        UINT_PTR, DWORD_PTR refData)
    {
        if (msg == ShowListMessage())
        {
            reinterpret_cast<SwitcherWindow*>(refData)->ShowStickyList();
            return 0;
        }
        return DefSubclassProc(hwnd, msg, wParam, lParam);
    }

    void SwitcherWindow::ShowStickyList()
    {
        // Queue it so it also works when called during startup, before the window is fully set up.
        m_dispatcher.TryEnqueue([this] { ShowSwitcher(false, true); });
    }

    bool SwitcherWindow::SignalRunningInstance()
    {
        // Find the running instance's (hidden) switcher window: titled "RadSwitch2" and owned by
        // a process with the same executable name as this one.
        wchar_t selfPath[MAX_PATH * 2]{};
        GetModuleFileNameW(nullptr, selfPath, ARRAYSIZE(selfPath));
        std::wstring selfName = selfPath;
        selfName = selfName.substr(selfName.find_last_of(L'\\') + 1);

        struct Search { std::wstring const* exeName; HWND found; } search{ &selfName, nullptr };
        EnumWindows([](HWND hwnd, LPARAM lParam) -> BOOL
        {
            auto* s = reinterpret_cast<Search*>(lParam);
            wchar_t title[64]{};
            GetWindowTextW(hwnd, title, ARRAYSIZE(title));
            if (wcscmp(title, WindowTitle) != 0)
                return TRUE;

            DWORD pid = 0;
            GetWindowThreadProcessId(hwnd, &pid);
            if (pid == GetCurrentProcessId() || _wcsicmp(ProcessFileName(pid).c_str(), s->exeName->c_str()) != 0)
                return TRUE;

            s->found = hwnd;
            return FALSE;
        }, reinterpret_cast<LPARAM>(&search));

        if (!search.found)
            return false;

        // This process was just started by the user, so it may hand foreground rights to the other one.
        DWORD pid = 0;
        GetWindowThreadProcessId(search.found, &pid);
        AllowSetForegroundWindow(pid);
        PostMessageW(search.found, ShowListMessage(), 0, 0);
        return true;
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

    void SwitcherWindow::ShowSwitcher(bool backward, bool sticky)
    {
        if (m_visible)
        {
            if (!sticky)
                MoveSelection(backward ? -1 : 1);
            return;
        }

        if (sticky)
        {
            // No Alt key involved: let the hook handle Tab/arrows/Enter/Escape until the list closes.
            m_hook.Active = true;
            m_hook.Sticky = true;
        }
        else
        {
            // Stops the eventual Alt key-up from opening the menu bar of the app that had focus.
            Win32::SendDummyKey();
        }

        HWND foreground = GetForegroundWindow();

        m_items.Clear();
        for (HWND hwnd : WindowEnumerator::GetSwitchableWindows(m_hwnd))
        {
            m_items.Append(make<WindowItem>(hwnd, WindowEnumerator::GetTitle(hwnd), WindowEnumerator::GetIcon(hwnd),
                                            IsIconic(hwnd) != FALSE));
        }

        uint32_t count = m_items.Size();
        if (count == 0)
        {
            m_hook.Active = false;
            m_hook.Sticky = false;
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
        m_hook.Sticky = false;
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
        RemoveWindowSubclass(m_hwnd, &SwitcherWindow::WindowSubclassProc, ShowListSubclassId);
        m_hook.Uninstall();
        m_tray.reset();
        Application::Current().Exit();
    }
}
