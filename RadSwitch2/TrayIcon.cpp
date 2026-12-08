#include "pch.h"
#include "TrayIcon.h"
#include "resource.h"
#include "version.h"

namespace
{
    constexpr UINT TrayCallbackMessage = WM_APP + 1;
    constexpr UINT IconId = 1;
    constexpr UINT_PTR SubclassId = 0x5253; // "RS"
    constexpr UINT ExitCommand = 1;
    constexpr UINT AboutCommand = 2;
    constexpr wchar_t ProjectUrl[] = L"https://github.com/RadAd/RadSwitch2";
}

TrayIcon::TrayIcon(HWND hwnd, std::wstring tooltip, std::function<void()> onExit)
    : m_hwnd(hwnd),
      // The app icon at the system's small-icon size (16 px at 100% scaling), so Windows
      // picks the hand-drawn 16/20/24/32 px image rather than shrinking a big one.
      m_icon(static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON,
                                           GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR))),
      m_tooltip(std::move(tooltip)),
      m_onExit(std::move(onExit)),
      m_taskbarCreatedMessage(RegisterWindowMessageW(L"TaskbarCreated"))
{
    SetWindowSubclass(m_hwnd, &TrayIcon::SubclassProc, SubclassId, reinterpret_cast<DWORD_PTR>(this));
    // If this app runs elevated, Windows blocks Explorer's TaskbarCreated (Explorer isn't elevated), and the icon
    // wouldn't come back after Explorer restarts.
    ChangeWindowMessageFilterEx(m_hwnd, m_taskbarCreatedMessage, MSGFLT_ALLOW, nullptr);
    AddIcon();
}

TrayIcon::~TrayIcon()
{
    // Exiting (e.g. by the installer's --exit, handled inside the menu's message loop) while the menu is open: close
    // it, and tell ShowMenu, still running further up the stack, not to touch this object when it returns.
    *m_alive = false;
    if (m_menuOpen)
        EndMenu();

    // Exiting (from the menu or the installer) while the About box is open: close it, and tell
    // ShowAbout, still running further up the stack, not to touch this object when it returns.
    if (m_about)
    {
        m_about->owner = nullptr;
        if (m_about->hwnd)
            PostMessageW(m_about->hwnd, TDM_CLICK_BUTTON, IDOK, 0);
    }

    auto data = CreateData();
    Shell_NotifyIconW(NIM_DELETE, &data);
    RemoveWindowSubclass(m_hwnd, &TrayIcon::SubclassProc, SubclassId);
}

NOTIFYICONDATAW TrayIcon::CreateData() const
{
    NOTIFYICONDATAW data{};
    data.cbSize = sizeof(data);
    data.hWnd = m_hwnd;
    data.uID = IconId;
    return data;
}

void TrayIcon::AddIcon()
{
    auto data = CreateData();
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP; // version 4 shows the tooltip only with NIF_SHOWTIP
    data.uCallbackMessage = TrayCallbackMessage;
    data.hIcon = m_icon ? m_icon.get() : LoadIconW(nullptr, IDI_APPLICATION);
    wcsncpy_s(data.szTip, m_tooltip.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_ADD, &data);

    // Version 4 sends WM_CONTEXTMENU for the menu key and Shift+F10 as well as a right-click, and NIN_KEYSELECT for
    // Enter and Space, so the menu can be reached from the keyboard (Win+B, then the arrow keys).
    data.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &data);
}

LRESULT CALLBACK TrayIcon::SubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                        UINT_PTR, DWORD_PTR refData)
{
    auto* self = reinterpret_cast<TrayIcon*>(refData);

    if (msg == TrayCallbackMessage)
    {
        // Version 4: the event is in lParam's low word and the point to show a menu at (the cursor, or the icon
        // when the keyboard was used) in wParam. A right-click sends WM_RBUTTONUP then WM_CONTEXTMENU, so only
        // the latter opens the menu.
        UINT evt = LOWORD(lParam);
        if (evt == WM_CONTEXTMENU || evt == NIN_KEYSELECT)
            self->ShowMenu(POINT{ static_cast<short>(LOWORD(wParam)), static_cast<short>(HIWORD(wParam)) });
        return 0;
    }

    if (msg == self->m_taskbarCreatedMessage)
        self->AddIcon(); // Explorer restarted

    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

void TrayIcon::ShowMenu(POINT pt)
{
    // Enter can send NIN_KEYSELECT twice, and the second arrives while the menu is already open.
    if (m_menuOpen)
        return;
    m_menuOpen = true;

    wil::unique_hmenu menu{ CreatePopupMenu() };
    AppendMenuW(menu.get(), MF_STRING | (m_about ? MF_GRAYED : 0), AboutCommand, L"About RadSwitch2...");
    AppendMenuW(menu.get(), MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu.get(), MF_STRING, ExitCommand, L"Exit RadSwitch2");

    SetForegroundWindow(m_hwnd); // required so the menu closes when clicking elsewhere

    // The menu runs its own message loop, in which this TrayIcon can be destroyed (see ~TrayIcon).
    std::shared_ptr<bool> alive = m_alive;
    HWND hwnd = m_hwnd;
    UINT cmd = static_cast<UINT>(TrackPopupMenu(menu.get(), TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY,
                                                pt.x, pt.y, 0, hwnd, nullptr));
    // As the documentation for notification-area menus asks: lets the menu work properly the next time it's opened.
    PostMessageW(hwnd, WM_NULL, 0, 0);
    menu.reset();
    if (!*alive)
        return;
    m_menuOpen = false; // before ShowAbout, which keeps running if this TrayIcon is destroyed

    if (cmd == AboutCommand)
        ShowAbout();
    else if (cmd == ExitCommand && m_onExit)
        m_onExit();
}

void TrayIcon::ShowAbout()
{
    // The dialog is modal but the tray icon still gets clicks, so only allow one at a time.
    if (m_about)
        return;
    // Kept alive by this frame even if this TrayIcon is destroyed while the dialog is open.
    auto about = std::make_shared<AboutState>();
    about->owner = this;
    m_about = about;

#if defined(_M_ARM64)
    constexpr wchar_t arch[] = L"ARM64";
#elif defined(_M_X64)
    constexpr wchar_t arch[] = L"x64";
#else
    constexpr wchar_t arch[] = L"x86";
#endif
    std::wstring content = std::wstring(L"Version ") + RADSWITCH2_VERSION_WSTRING + L" (" + arch + L")\n\n"
        L"An Alt+Tab replacement for Windows 10/11.\n\n"
        L"<a href=\"" + ProjectUrl + L"\">" + ProjectUrl + L"</a>";

    TASKDIALOGCONFIG config{};
    config.cbSize = sizeof(config);
    // No owner: the switcher window is hidden, and an unowned dialog gets its own taskbar button.
    config.hInstance = GetModuleHandleW(nullptr);
    config.dwFlags = TDF_ENABLE_HYPERLINKS | TDF_ALLOW_DIALOG_CANCELLATION;
    config.dwCommonButtons = TDCBF_OK_BUTTON;
    config.pszWindowTitle = L"About RadSwitch2";
    config.pszMainIcon = MAKEINTRESOURCEW(IDI_APPICON);
    config.pszMainInstruction = L"RadSwitch2";
    config.pszContent = content.c_str();
    config.lpCallbackData = reinterpret_cast<LONG_PTR>(about.get());
    config.pfCallback = [](HWND hwnd, UINT msg, WPARAM, LPARAM lParam, LONG_PTR refData) -> HRESULT
    {
        auto* state = reinterpret_cast<AboutState*>(refData);
        if (msg == TDN_CREATED)
        {
            state->hwnd = hwnd;
            SetForegroundWindow(hwnd);
        }
        else if (msg == TDN_DESTROYED)
            state->hwnd = nullptr;
        else if (msg == TDN_HYPERLINK_CLICKED)
            ShellExecuteW(hwnd, L"open", reinterpret_cast<LPCWSTR>(lParam), nullptr, nullptr, SW_SHOWNORMAL);
        return S_OK;
    };
    TaskDialogIndirect(&config, nullptr, nullptr, nullptr);

    if (about->owner)
        about->owner->m_about.reset();
}
