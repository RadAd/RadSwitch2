#include "pch.h"
#include "SwitcherWindow.xaml.h"
#if __has_include("SwitcherWindow.g.cpp")
#include "SwitcherWindow.g.cpp"
#endif

#include "WindowItem.h"
#include "WindowEnumerator.h"
#include "Win32Helpers.h"
#include "CrashLog.h"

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
    constexpr int RowHeightDip = 40;       // ListViewItem height (matches the item template)
    constexpr int ChromeDip = 60;          // padding 16 + filter bar 32 + row spacing 4 + window frame 8
    constexpr double MaxScreenFraction = 0.8;
    constexpr UINT_PTR ShowListSubclassId = 0x5254;
    constexpr wchar_t WindowTitle[] = L"RadSwitch2";

    std::wstring ProcessImagePath(DWORD pid)
    {
        wil::unique_handle process{ OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) };
        if (!process)
            return {};
        wchar_t path[MAX_PATH * 2]{};
        DWORD size = ARRAYSIZE(path);
        if (!QueryFullProcessImageNameW(process.get(), 0, path, &size))
            return {};
        return path;
    }

    std::wstring FileNameOf(std::wstring const& path)
    {
        return path.substr(path.find_last_of(L'\\') + 1);
    }

    // The monitor a window is on; for a minimized window, the one it will be restored to.
    HMONITOR MonitorOfWindow(HWND hwnd)
    {
        WINDOWPLACEMENT placement{ sizeof(placement) };
        if (IsIconic(hwnd) && GetWindowPlacement(hwnd, &placement))
        {
            // rcNormalPosition is relative to the primary monitor's work area (except for tool windows), not the
            // screen: they differ when the taskbar is at the top or left.
            RECT rect = placement.rcNormalPosition;
            MONITORINFO primary{ sizeof(primary) };
            if (!(GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) &&
                GetMonitorInfoW(MonitorFromPoint(POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY), &primary))
            {
                OffsetRect(&rect, primary.rcWork.left - primary.rcMonitor.left, primary.rcWork.top - primary.rcMonitor.top);
            }
            return MonitorFromRect(&rect, MONITOR_DEFAULTTONEAREST);
        }
        return MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    }

    // Every monitor, left to right (and top to bottom where they're level), the order Left/Right go through them.
    std::vector<HMONITOR> MonitorsByPosition()
    {
        std::vector<std::pair<RECT, HMONITOR>> found;
        EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR monitor, HDC, LPRECT rect, LPARAM data) -> BOOL
        {
            reinterpret_cast<std::vector<std::pair<RECT, HMONITOR>>*>(data)->emplace_back(*rect, monitor);
            return TRUE;
        }, reinterpret_cast<LPARAM>(&found));

        std::sort(found.begin(), found.end(), [](auto const& a, auto const& b)
        {
            return a.first.left != b.first.left ? a.first.left < b.first.left : a.first.top < b.first.top;
        });

        std::vector<HMONITOR> monitors;
        for (auto const& [rect, monitor] : found)
            monitors.push_back(monitor);
        return monitors;
    }

    // True if the listed window `item` is the window that was active, `foreground`. An active dialog is listed as
    // the window that owns it, so that counts too.
    bool IsActiveWindow(HWND item, HWND foreground)
    {
        return foreground && (item == foreground || item == GetAncestor(foreground, GA_ROOTOWNER));
    }

    // Case-insensitive "contains", using the user's locale rules.
    bool ContainsIgnoreCase(std::wstring_view text, std::wstring_view part)
    {
        if (part.empty())
            return true;
        return FindNLSStringEx(LOCALE_NAME_USER_DEFAULT, FIND_FROMSTART | LINGUISTIC_IGNORECASE,
                               text.data(), static_cast<int>(text.size()),
                               part.data(), static_cast<int>(part.size()),
                               nullptr, nullptr, nullptr, 0) >= 0;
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

        // These are called on the hook's own thread and must return quickly, so they only queue the work onto the
        // UI thread. The queue keeps their order, so e.g. a quick Alt+Tab, Tab, release is shown, moved, then picked.
        m_hook.OnShow = [this](bool backward, bool sticky, uint64_t session) { m_dispatcher.TryEnqueue([this, backward, sticky, session] { ShowSwitcher(backward, sticky, session); }); };
        m_hook.OnMove = [this](int delta) { m_dispatcher.TryEnqueue([this, delta] { MoveSelection(delta); }); };
        m_hook.OnSwitchMonitor = [this](int delta) { m_dispatcher.TryEnqueue([this, delta] { SwitchMonitor(delta); }); };
        m_hook.OnCommit = [this] { m_dispatcher.TryEnqueue([this] { Commit(); }); };
        m_hook.OnCancel = [this] { m_dispatcher.TryEnqueue([this] { HideSwitcher(); }); };
        m_hook.OnChar = [this](wchar_t ch) { m_dispatcher.TryEnqueue([this, ch] { m_filter.push_back(ch); ApplyFilter(); }); };
        m_hook.OnBackspace = [this] { m_dispatcher.TryEnqueue([this] { if (!m_filter.empty()) m_filter.pop_back(); ApplyFilter(); }); };
        m_hook.OnClearFilter = [this] { m_dispatcher.TryEnqueue([this] { m_filter.clear(); ApplyFilter(); }); };
        // The hook has stopped taking keys by now. Closed the normal way (rather than ended on the spot), so the tray
        // icon is removed.
        m_hook.OnError = [this](hstring const& message, hresult code)
        {
            return m_dispatcher.TryEnqueue([this, message, code]
            {
                HideSwitcher();
                CrashLog::Report(message, code);
                ExitApp();
            });
        };
        m_hook.Install();

        // Exit is queued: ExitApp destroys the TrayIcon, which mustn't happen while its menu code (which calls
        // this) is still running.
        m_tray = std::make_unique<TrayIcon>(m_hwnd, L"RadSwitch2", [this] { m_dispatcher.TryEnqueue([this] { ExitApp(); }); });

        // Lets a second "RadSwitch2.exe --show" ask this instance to open its list.
        SetWindowSubclass(m_hwnd, &SwitcherWindow::WindowSubclassProc, ShowListSubclassId, reinterpret_cast<DWORD_PTR>(this));
        // ...even if this instance runs elevated (e.g. started by an installer running as admin) and the second one
        // doesn't: Windows otherwise blocks messages from a less-privileged process.
        ChangeWindowMessageFilterEx(m_hwnd, ShowListMessage(), MSGFLT_ALLOW, nullptr);
        ChangeWindowMessageFilterEx(m_hwnd, ExitMessage(), MSGFLT_ALLOW, nullptr);
    }

    UINT SwitcherWindow::ShowListMessage()
    {
        static UINT const message = RegisterWindowMessageW(L"RadSwitch2.ShowList");
        return message;
    }

    UINT SwitcherWindow::ExitMessage()
    {
        static UINT const message = RegisterWindowMessageW(L"RadSwitch2.Exit");
        return message;
    }

    LRESULT CALLBACK SwitcherWindow::WindowSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                                        UINT_PTR, DWORD_PTR refData)
    {
        auto* self = reinterpret_cast<SwitcherWindow*>(refData);
        if (msg == ShowListMessage())
        {
            self->ShowStickyList();
            return 0;
        }
        if (msg == ExitMessage())
        {
            // Sent by "RadSwitch2.exe --exit" (used by the installer). Queued so the subclass
            // isn't removed while this callback is still running.
            self->m_dispatcher.TryEnqueue([self] { self->ExitApp(); });
            return 0;
        }
        return DefSubclassProc(hwnd, msg, wParam, lParam);
    }

    void SwitcherWindow::ShowStickyList()
    {
        // Queue it so it also works when called during startup, before the window is fully set up.
        m_dispatcher.TryEnqueue([this] { ShowSwitcher(false, true, 0); });
    }

    bool SwitcherWindow::SignalRunningInstance(InstanceRequest request)
    {
        // Find the running instance's (hidden) switcher window: a WinUI window titled "RadSwitch2" and owned by a
        // process with the same executable name as this one. The class is checked too, because a crashed
        // instance's error message box (see CrashLog) has the same title. For Exit (used by the installer) it must
        // be the same executable path, so only the copy being upgraded/uninstalled is closed - not,
        // say, a development build running from elsewhere.
        std::wstring selfPath = ProcessImagePath(GetCurrentProcessId());
        struct Search { std::wstring const* selfPath; bool samePath; HWND found; }
            search{ &selfPath, request == InstanceRequest::Exit, nullptr };

        EnumWindows([](HWND hwnd, LPARAM lParam) -> BOOL
        {
            auto* s = reinterpret_cast<Search*>(lParam);
            wchar_t title[64]{};
            GetWindowTextW(hwnd, title, ARRAYSIZE(title));
            if (wcscmp(title, WindowTitle) != 0)
                return TRUE;
            wchar_t className[64]{};
            GetClassNameW(hwnd, className, ARRAYSIZE(className));
            if (wcscmp(className, L"WinUIDesktopWin32WindowClass") != 0)
                return TRUE;

            DWORD pid = 0;
            GetWindowThreadProcessId(hwnd, &pid);
            if (pid == GetCurrentProcessId())
                return TRUE;

            std::wstring otherPath = ProcessImagePath(pid);
            bool match = s->samePath
                ? _wcsicmp(otherPath.c_str(), s->selfPath->c_str()) == 0
                : _wcsicmp(FileNameOf(otherPath).c_str(), FileNameOf(*s->selfPath).c_str()) == 0;
            if (!match)
                return TRUE;

            s->found = hwnd;
            return FALSE;
        }, reinterpret_cast<LPARAM>(&search));

        if (!search.found)
            return false;

        DWORD pid = 0;
        GetWindowThreadProcessId(search.found, &pid);

        if (request == InstanceRequest::Exit)
        {
            // Ask it to quit and wait (up to 10 s) until it has, so its files are no longer in use.
            wil::unique_handle process{ OpenProcess(SYNCHRONIZE, FALSE, pid) };
            PostMessageW(search.found, ExitMessage(), 0, 0);
            if (process)
                WaitForSingleObject(process.get(), 10000);
            return true;
        }

        // This process was just started by the user, so it may hand foreground rights to the other one.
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

    void SwitcherWindow::ShowSwitcher(bool backward, bool sticky, uint64_t session)
    {
        if (m_visible)
        {
            if (!sticky)
                MoveSelection(backward ? -1 : 1);
            return;
        }

        // Opened by the hook (Alt+Tab), it has started a session for this list (and has already sent
        // Win32::SendDummyKey). Otherwise (--show) no Alt key is involved, so let the hook handle
        // Tab/arrows/Enter/Escape until the list closes.
        m_hookSession = session ? session : m_hook.StartSticky();

        HWND foreground = GetForegroundWindow();

        m_allItems.clear();
        m_itemMonitors.clear();
        for (HWND hwnd : WindowEnumerator::GetSwitchableWindows(m_hwnd))
        {
            m_allItems.push_back(make<WindowItem>(hwnd, WindowEnumerator::GetTitle(hwnd), WindowEnumerator::GetIcon(hwnd),
                                                  IsIconic(hwnd) != FALSE, IsHungAppWindow(hwnd) != FALSE));
            m_itemMonitors.push_back(MonitorOfWindow(hwnd));
        }

        if (m_allItems.empty())
        {
            m_hook.Stop(m_hookSession);
            return;
        }

        // Start on the monitor of the active window, or if it has no windows to list (e.g. the desktop is active),
        // on the monitor of the most recently used window.
        HMONITOR start = foreground ? MonitorOfWindow(foreground) : nullptr;
        if (CountOnMonitor(start) == 0)
            start = m_itemMonitors.front();
        // If the active window is the only one on its monitor, there's nothing there to switch to: start on the
        // monitor of the window used before it instead, so a quick Alt+Tab still goes back to the previous window.
        if (CountOnMonitor(start) == 1)
        {
            size_t only = static_cast<size_t>(std::find(m_itemMonitors.begin(), m_itemMonitors.end(), start) - m_itemMonitors.begin());
            if (IsActiveWindow(reinterpret_cast<HWND>(m_allItems[only].Handle()), foreground))
            {
                for (size_t i = 0; i < m_allItems.size(); ++i)
                {
                    if (i != only)
                    {
                        start = m_itemMonitors[i];
                        break;
                    }
                }
            }
        }
        m_monitors = MonitorsByPosition();
        // A display change while the list was being built can leave a window's monitor (read earlier) out of the
        // enumeration: add any such monitor at the end, so its windows can still be reached with Left/Right.
        for (HMONITOR monitor : m_itemMonitors)
        {
            if (std::find(m_monitors.begin(), m_monitors.end(), monitor) == m_monitors.end())
                m_monitors.push_back(monitor);
        }
        // (start is always found: it's the monitor of a listed window.)
        m_monitorIndex = static_cast<size_t>(std::find(m_monitors.begin(), m_monitors.end(), start) - m_monitors.begin());
        m_startMonitorIndex = m_monitorIndex;
        m_startForeground = foreground;

        m_filter.clear();
        m_openedBackward = backward;
        ShowMonitor();

        m_visible = true;
        Activate();
        Win32::ForceForeground(m_hwnd);

        // A sticky list (--show, Ctrl+Alt+Tab) takes every key until it closes, and it closes when it loses the
        // focus. If Windows didn't let it come to the front, it never had the focus to lose: it would sit there
        // unfocused, taking the keys meant for the window the user is typing in. So don't show it.
        // (With Alt held this can't happen: releasing Alt closes it.)
        if (sticky && GetForegroundWindow() != m_hwnd)
            HideSwitcher();
    }

    uint32_t SwitcherWindow::CountOnMonitor(HMONITOR monitor) const
    {
        return static_cast<uint32_t>(std::count(m_itemMonitors.begin(), m_itemMonitors.end(), monitor));
    }

    // Moves the list to the monitor m_monitorIndex names and lists that monitor's windows.
    void SwitcherWindow::ShowMonitor()
    {
        HMONITOR monitor = m_monitors[m_monitorIndex];

        // Size for the monitor's full list; the window keeps this size while a filter is typed.
        PositionWindow(monitor, CountOnMonitor(monitor));

        // Which monitor this is, when there's more than one (numbered left to right, the order of Left/Right).
        bool several = m_monitors.size() > 1;
        MonitorText().Text(several ? L"Monitor " + std::to_wstring(m_monitorIndex + 1) + L" of " +
                                         std::to_wstring(m_monitors.size())
                                   : L"");
        MonitorText().Visibility(several ? Visibility::Visible : Visibility::Collapsed);

        ApplyFilter();
    }

    void SwitcherWindow::SwitchMonitor(int delta)
    {
        if (!m_visible)
            return;

        // With one monitor, Left/Right move the selection as Up/Down do.
        size_t monitorCount = m_monitors.size();
        if (monitorCount < 2)
        {
            MoveSelection(delta);
            return;
        }

        // The next monitor that way with any windows on it, wrapping around (or this one again, if it's the only one).
        for (size_t step = 1; step <= monitorCount; ++step)
        {
            size_t index = (m_monitorIndex + monitorCount + (delta < 0 ? monitorCount - step : step)) % monitorCount;
            if (CountOnMonitor(m_monitors[index]) > 0)
            {
                if (index != m_monitorIndex)
                {
                    m_monitorIndex = index;
                    ShowMonitor();
                }
                return;
            }
        }
    }

    void SwitcherWindow::ApplyFilter()
    {
        // (Can run after the list has closed, from keys queued before it did: then nothing is listed.)
        HMONITOR monitor = m_monitorIndex < m_monitors.size() ? m_monitors[m_monitorIndex] : nullptr;
        m_items.Clear();
        for (size_t i = 0; i < m_allItems.size(); ++i)
        {
            if (m_itemMonitors[i] == monitor && ContainsIgnoreCase(m_allItems[i].Title(), m_filter))
                m_items.Append(m_allItems[i]);
        }

        bool filtering = !m_filter.empty();
        uint32_t count = m_items.Size();

        FilterText().Text(m_filter);
        FilterText().Visibility(filtering ? Visibility::Visible : Visibility::Collapsed);
        FilterPlaceholder().Visibility(filtering ? Visibility::Collapsed : Visibility::Visible);
        NoMatchesText().Visibility(filtering && count == 0 ? Visibility::Visible : Visibility::Collapsed);

        if (count == 0)
            return;

        // With a filter, select the best (first) match. Without one, on the monitor the list opened on, use the
        // normal Alt+Tab starting point: the previous window, or the last one for Alt+Shift+Tab. The previous window
        // is the second one if the first is the window that was active, but the first if the active window isn't
        // listed (the desktop, the taskbar...). On another monitor, select its most recently used window.
        bool altTabStart = !filtering && m_monitorIndex == m_startMonitorIndex;
        auto first = m_items.GetAt(0).as<RadSwitch2::WindowItem>();
        bool firstIsActive = IsActiveWindow(reinterpret_cast<HWND>(first.Handle()), m_startForeground);
        uint32_t index = !altTabStart     ? 0
                         : m_openedBackward ? count - 1
                         : firstIsActive    ? std::min<uint32_t>(1, count - 1)
                                            : 0;
        WindowList().SelectedIndex(static_cast<int32_t>(index));
        WindowList().ScrollIntoView(m_items.GetAt(index));
    }

    void SwitcherWindow::PositionWindow(HMONITOR monitor, uint32_t itemCount)
    {
        MONITORINFO info{ sizeof(info) };
        if (!GetMonitorInfoW(monitor, &info))
            GetMonitorInfoW(MonitorFromPoint(POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY), &info);
        RectInt32 work{ info.rcWork.left, info.rcWork.top, info.rcWork.right - info.rcWork.left,
                        info.rcWork.bottom - info.rcWork.top };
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
        m_hook.Stop(m_hookSession);
        if (!m_visible)
            return;

        m_visible = false;
        AppWindow().Hide();
        m_items.Clear();
        m_allItems.clear();
        m_itemMonitors.clear();
        m_filter.clear();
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
        // Can be queued twice, e.g. the tray menu's Exit and the installer's --exit together.
        if (m_exiting)
            return;
        m_exiting = true;
        RemoveWindowSubclass(m_hwnd, &SwitcherWindow::WindowSubclassProc, ShowListSubclassId);
        m_hook.Uninstall();
        m_tray.reset();
        // XAML images must be released while XAML is still running, not when static objects are destroyed.
        WindowEnumerator::ClearIconCache();
        Application::Current().Exit();
    }
}
