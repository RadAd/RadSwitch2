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
    std::function<void()> OnCancel;             // Escape with no filter typed
    std::function<void(wchar_t)> OnChar;        // printable character typed while open (filter)
    std::function<void()> OnBackspace;          // Backspace while open with filter text
    std::function<void()> OnClearFilter;        // Escape while a filter is typed

    // Called when the list opens: forgets any typed filter, and notes the keyboard layout of the window that's
    // in front (the one the user was typing in), so the filter's characters use that layout rather than
    // RadSwitch2's own once the list has the focus.
    void BeginSession();

    // Forgets any typed filter (called when the list closes).
    void ResetFilter() { m_filterLength = 0; }

    // True while the switcher is open and the hook is consuming navigation keys.
    bool Active = false;

    // True when the list was opened without Alt held (e.g. via --show): plain Tab navigates
    // and releasing Alt does not pick a window - only Enter, a click or Escape close it.
    bool Sticky = false;

private:
    static LRESULT CALLBACK HookProc(int nCode, WPARAM wParam, LPARAM lParam);
    bool HandleKey(KBDLLHOOKSTRUCT const& info, bool down, bool up);
    bool HandleKeyDown(KBDLLHOOKSTRUCT const& info);
    bool TranslateToChar(DWORD vk, DWORD scanCode, wchar_t& ch) const;

    HHOOK m_hook = nullptr;
    int m_filterLength = 0;                 // characters typed into the filter, so Escape knows what to do
    HKL m_layout = nullptr;                 // keyboard layout for the filter (see BeginSession)
    // Keys whose last key-down was swallowed, so their key-up is swallowed too - even once the list has
    // closed (Enter, Escape) - and the window that's then in front doesn't get a key-up without a key-down.
    std::bitset<256> m_swallowedDown;
    static KeyboardHook* s_instance;
};
