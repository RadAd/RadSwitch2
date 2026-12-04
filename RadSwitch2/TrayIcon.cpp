#include "pch.h"
#include "TrayIcon.h"
#include "resource.h"

namespace
{
    constexpr UINT TrayCallbackMessage = WM_APP + 1;
    constexpr UINT IconId = 1;
    constexpr UINT_PTR SubclassId = 0x5253; // "RS"
    constexpr UINT ExitCommand = 1;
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
    AddIcon();
}

TrayIcon::~TrayIcon()
{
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
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    data.uCallbackMessage = TrayCallbackMessage;
    data.hIcon = m_icon ? m_icon.get() : LoadIconW(nullptr, IDI_APPLICATION);
    wcsncpy_s(data.szTip, m_tooltip.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_ADD, &data);
}

LRESULT CALLBACK TrayIcon::SubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                        UINT_PTR, DWORD_PTR refData)
{
    auto* self = reinterpret_cast<TrayIcon*>(refData);

    if (msg == TrayCallbackMessage)
    {
        UINT evt = LOWORD(lParam);
        if (evt == WM_RBUTTONUP || evt == WM_CONTEXTMENU)
            self->ShowMenu();
        return 0;
    }

    if (msg == self->m_taskbarCreatedMessage)
        self->AddIcon(); // Explorer restarted

    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

void TrayIcon::ShowMenu()
{
    wil::unique_hmenu menu{ CreatePopupMenu() };
    AppendMenuW(menu.get(), MF_STRING, ExitCommand, L"Exit RadSwitch2");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(m_hwnd); // required so the menu closes when clicking elsewhere

    UINT cmd = static_cast<UINT>(TrackPopupMenu(menu.get(), TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY,
                                                pt.x, pt.y, 0, m_hwnd, nullptr));
    menu.reset();

    if (cmd == ExitCommand && m_onExit)
        m_onExit();
}
