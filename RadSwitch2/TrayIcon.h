#pragma once

// Notification-area icon with an "About" box and an "Exit" menu, so the background app can be closed.
// Messages are received by subclassing the (hidden) switcher window.
class TrayIcon
{
public:
    TrayIcon(HWND hwnd, std::wstring tooltip, std::function<void()> onExit);
    ~TrayIcon();
    TrayIcon(const TrayIcon&) = delete;
    TrayIcon& operator=(const TrayIcon&) = delete;

private:
    static LRESULT CALLBACK SubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                         UINT_PTR id, DWORD_PTR refData);
    void AddIcon();
    void ShowMenu(POINT pt);
    void ShowAbout();
    NOTIFYICONDATAW CreateData() const;

    HWND m_hwnd;
    wil::unique_hicon m_icon;
    std::wstring m_tooltip;
    std::function<void()> m_onExit;
    UINT m_taskbarCreatedMessage;
    bool m_menuOpen = false;
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true); // false once destroyed (see ShowMenu)

    // The open About box, if any.
    struct AboutState
    {
        TrayIcon* owner = nullptr; // cleared if this TrayIcon is destroyed while the dialog is open
        HWND hwnd = nullptr;
    };
    std::shared_ptr<AboutState> m_about;
};
