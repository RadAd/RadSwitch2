#pragma once

// Global low-level keyboard hook that intercepts Alt+Tab before Windows' own switcher sees it.
// The callback runs on the thread that installed the hook (the UI thread) and must return
// quickly, so it only invokes callbacks; the owner queues the real work on the DispatcherQueue.
class KeyboardHook
{
public:
    KeyboardHook() = default;
    ~KeyboardHook() { Uninstall(); }
    KeyboardHook(const KeyboardHook&) = delete;
    KeyboardHook& operator=(const KeyboardHook&) = delete;

    void Install();
    void Uninstall();

    std::function<void(bool backward)> OnShow;  // first Alt+Tab (true for Alt+Shift+Tab)
    std::function<void(int delta)> OnMove;      // Tab / arrows while open
    std::function<void()> OnCommit;             // Alt released or Enter
    std::function<void()> OnCancel;             // Escape

    // True while the switcher is open and the hook is consuming navigation keys.
    bool Active = false;

    // True when the list was opened without Alt held (e.g. via --show): plain Tab navigates
    // and releasing Alt does not pick a window - only Enter, a click or Escape close it.
    bool Sticky = false;

private:
    static LRESULT CALLBACK HookProc(int nCode, WPARAM wParam, LPARAM lParam);
    bool HandleKey(DWORD vk, bool down, bool up, bool altDown);

    HHOOK m_hook = nullptr;
    static KeyboardHook* s_instance;
};
