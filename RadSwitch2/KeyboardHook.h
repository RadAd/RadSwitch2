#pragma once

// Global low-level keyboard hook that intercepts Alt+Tab before Windows' own switcher sees it.
//
// The hook runs on its own thread, with its own message loop, not on the UI thread. Windows calls a low-level
// hook on the thread that installed it, and skips it if it doesn't return within LowLevelHooksTimeout; after
// repeated timeouts it removes the hook without telling the app. The UI thread can be busy for a while (building
// the list asks every window for its icon), so the hook has a thread that does nothing else.
//
// The callbacks (OnShow etc.) are called on the hook thread and must return quickly: the owner queues the real
// work on the UI thread's DispatcherQueue. The state shared with the UI thread (whether the list is open, the
// filter) is guarded by a mutex; the UI thread changes it only through StartSticky and Stop.
class KeyboardHook
{
public:
    KeyboardHook() = default;
    ~KeyboardHook() { Uninstall(); }
    KeyboardHook(const KeyboardHook&) = delete;
    KeyboardHook& operator=(const KeyboardHook&) = delete;

    // Starts the hook thread and installs the hook; throws if the hook can't be installed.
    // Set the callbacks first: they must not change while the hook is installed.
    void Install();
    // Removes the hook and waits for the hook thread to end. After this no callback is running or will run.
    void Uninstall();

    // First Alt+Tab (backward for Alt+Shift+Tab); sticky for Ctrl+Alt+Tab (see StartSticky); the new session.
    std::function<void(bool backward, bool sticky, uint64_t session)> OnShow;
    std::function<void(int delta)> OnMove;      // Tab / Up / Down while open
    std::function<void(int delta)> OnSwitchMonitor; // Left (-1) / Right (+1) while open
    std::function<void()> OnCommit;             // Alt released or Enter
    std::function<void()> OnCancel;             // Escape with no filter typed
    std::function<void(wchar_t)> OnChar;        // printable character typed while open (filter)
    std::function<void()> OnBackspace;          // Backspace while open with filter text
    std::function<void()> OnClearFilter;        // Escape while a filter is typed

    // Handling a key failed: called on the hook thread, which has already stopped taking keys (and will remove the
    // hook once this returns). Should report the error and close the app; returns false if it couldn't arrange
    // that, and the hook then reports the error itself and ends the process.
    std::function<bool(winrt::hstring const& message, winrt::hresult code)> OnError;

    // Each opening of the list is a session, numbered: Alt+Tab starts one in the hook (passed to OnShow),
    // StartSticky starts one from the UI thread. The UI thread passes the number to Stop, so a Stop that arrives
    // late (queued behind a new Alt+Tab) can't end the newer session.

    // The list was opened without Alt held (e.g. via --show): until Stop, the hook takes the navigation keys,
    // plain Tab navigates, and releasing Alt does not pick a window - only Enter, a click or Escape close it.
    // Returns the new session's number. (Ctrl+Alt+Tab opens a sticky list too, from the hook.)
    uint64_t StartSticky();

    // The list of that session has closed: if it's still the current session, the hook stops taking keys and
    // forgets any typed filter.
    void Stop(uint64_t session);

private:
    static LRESULT CALLBACK HookProc(int nCode, WPARAM wParam, LPARAM lParam);
    void ThreadMain(std::promise<DWORD>& installed);
    bool HandleKey(KBDLLHOOKSTRUCT const& info, bool down, bool up);
    bool HandleKeyDown(KBDLLHOOKSTRUCT const& info, bool& startedSession);
    void BeginSession();
    void Fail(winrt::hstring const& message, winrt::hresult code) noexcept;
    std::optional<std::wstring> TranslateKey(DWORD vk, DWORD scanCode, bool altGr);
    static std::optional<bool> ReadCapsLock();

    std::thread m_thread;
    DWORD m_threadId = 0;
    static KeyboardHook* s_instance;

    // Shared with the UI thread: guarded by m_mutex.
    std::mutex m_mutex;
    uint64_t m_session = 0;                 // the current session (see StartSticky)
    bool m_active = false;                  // the list is open and the hook is taking the navigation keys
    bool m_sticky = false;                  // see StartSticky
    int m_filterLength = 0;                 // characters typed into the filter, so Escape knows what to do
    HKL m_layout = nullptr;                 // keyboard layout for the filter (see BeginSession)
    struct DeadKey { DWORD vk; DWORD scanCode; std::array<BYTE, 256> state; };
    std::optional<DeadKey> m_deadKey;       // an accent key typed into the filter, waiting for the next key
    bool m_capsLock = false;                // Caps Lock is on (see ThreadMain, HandleKey and BeginSession)
    bool m_capsLockDown = false;            // Caps Lock is held, so auto-repeat doesn't toggle m_capsLock

    // Hook thread only.
    // Keys whose last key-down was swallowed, so their key-up is swallowed too - even once the list has closed
    // (Enter, Escape) - and the window that's then in front doesn't get a key-up without a key-down.
    std::bitset<256> m_swallowedDown;
};
