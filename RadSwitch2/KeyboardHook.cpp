#include "pch.h"
#include "KeyboardHook.h"
#include "CrashLog.h"
#include "Win32Helpers.h"

KeyboardHook* KeyboardHook::s_instance = nullptr;

// Posted to the hook thread to re-read Caps Lock (see BeginSession).
constexpr UINT RefreshCapsLockMessage = WM_APP;

void KeyboardHook::Install()
{
    if (m_thread.joinable())
        return;

    s_instance = this;
    std::promise<DWORD> installed;
    std::future<DWORD> result = installed.get_future();
    // The promise moves into the thread: it may still be inside set_value when result.get() returns here.
    m_thread = std::thread([this, installed = std::move(installed)]() mutable { ThreadMain(installed); });

    // Wait until the hook is in place (or has failed), so Install still reports a failure by throwing.
    DWORD error = result.get();
    if (error != ERROR_SUCCESS)
    {
        m_thread.join();
        s_instance = nullptr;
        winrt::throw_hresult(HRESULT_FROM_WIN32(error));
    }
}

void KeyboardHook::Uninstall()
{
    if (m_thread.joinable())
    {
        PostThreadMessageW(m_threadId, WM_QUIT, 0, 0);
        m_thread.join();
    }
    if (s_instance == this)
        s_instance = nullptr;
}

void KeyboardHook::ThreadMain(std::promise<DWORD>& installed)
{
    SetThreadDescription(GetCurrentThread(), L"RadSwitch2 keyboard hook");
    // Keys are handled as they come, ahead of ordinary work elsewhere on the PC.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);

    m_threadId = GetCurrentThreadId();
    MSG msg;
    PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE); // creates the message queue, for Uninstall's WM_QUIT

    m_capsLock = ReadCapsLock().value_or((GetKeyState(VK_CAPITAL) & 0x0001) != 0);

    HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, &KeyboardHook::HookProc, GetModuleHandleW(nullptr), 0);
    installed.set_value(hook ? ERROR_SUCCESS : GetLastError());
    if (!hook)
        return;

    // Windows calls HookProc from inside GetMessage, on this thread.
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        if (msg.hwnd == nullptr && msg.message == RefreshCapsLockMessage)
        {
            // Not under m_mutex: AttachThreadInput can deliver messages to this thread, including HookProc calls,
            // which take it.
            if (auto capsLock = ReadCapsLock())
            {
                std::lock_guard lock{ m_mutex };
                m_capsLock = *capsLock;
            }
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    UnhookWindowsHookEx(hook);
}

LRESULT CALLBACK KeyboardHook::HookProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (KeyboardHook* self = s_instance; nCode >= 0 && self)
    {
        auto const* info = reinterpret_cast<KBDLLHOOKSTRUCT const*>(lParam);
        bool down = wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN;
        bool up = wParam == WM_KEYUP || wParam == WM_SYSKEYUP;

        try
        {
            if (self->HandleKey(*info, down, up))
                return 1; // swallow the key
        }
        catch (...)
        {
            self->Fail(winrt::to_message(), winrt::to_hresult());
        }
    }

    return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

// Handling a key failed (on the hook thread, so XAML's UnhandledException in App won't see it). Stops taking keys
// at once, then has the owner report the error and close the app; if that can't be done, reports it here and ends.
void KeyboardHook::Fail(winrt::hstring const& message, winrt::hresult code) noexcept
{
    // Every key now goes straight through, and the hook is removed when this thread's message loop ends - before
    // any error dialog is up, so the dialog can be closed with Enter or Escape.
    s_instance = nullptr;
    PostQuitMessage(0);

    bool handled = false;
    try
    {
        handled = OnError && OnError(message, code);
    }
    catch (...)
    {
    }
    if (!handled)
    {
        CrashLog::Report(message, code);
        TerminateProcess(GetCurrentProcess(), static_cast<UINT>(static_cast<int32_t>(code)));
    }
}


uint64_t KeyboardHook::StartSticky()
{
    std::lock_guard lock{ m_mutex };
    m_active = true;
    m_sticky = true;
    BeginSession();
    return m_session;
}

void KeyboardHook::Stop(uint64_t session)
{
    std::lock_guard lock{ m_mutex };
    if (session != m_session)
        return; // a newer session has started since
    m_active = false;
    m_sticky = false;
    m_filterLength = 0;
    m_deadKey.reset();
}

// Called with m_mutex held, when the list opens: starts a new session.
void KeyboardHook::BeginSession()
{
    ++m_session;
    m_filterLength = 0;
    m_deadKey.reset();
    HWND foreground = GetForegroundWindow();
    m_layout = foreground ? GetKeyboardLayout(GetWindowThreadProcessId(foreground, nullptr)) : nullptr;
    // Corrects the Caps Lock that HandleKey follows, in case a change was missed (e.g. turned off with Shift, on
    // keyboards set up that way). Done by the hook thread's message loop, after m_mutex is released: reading it
    // (AttachThreadInput) can deliver messages to the calling thread, whose handlers may take m_mutex again -
    // e.g. HookProc on the hook thread, or the window's deactivation (Stop) on the UI thread.
    PostThreadMessageW(m_threadId, RefreshCapsLockMessage, 0, 0);
}

// Caps Lock as the app in front sees it, or nothing if that can't be read. GetKeyState on its own reports the
// calling thread's view of the keyboard, which only follows keys that thread receives - neither the hook thread nor
// the UI thread (while hidden) receives any - so it borrows the foreground thread's view for a moment.
std::optional<bool> KeyboardHook::ReadCapsLock()
{
    HWND foreground = GetForegroundWindow();
    DWORD self = GetCurrentThreadId();
    DWORD thread = foreground ? GetWindowThreadProcessId(foreground, nullptr) : 0;
    if (thread == self)
        return (GetKeyState(VK_CAPITAL) & 0x0001) != 0;
    if (!thread || !AttachThreadInput(self, thread, TRUE))
        return std::nullopt;
    bool on = (GetKeyState(VK_CAPITAL) & 0x0001) != 0;
    AttachThreadInput(self, thread, FALSE);
    return on;
}

// The text a key press types into the filter, with the layout noted by BeginSession, Shift, Caps Lock and AltGr,
// ignoring Alt (which is usually held while the list is open). Nothing for a key that doesn't type (it then isn't
// swallowed); an empty string for an accent key (dead key), which is kept to combine with the next key.
std::optional<std::wstring> KeyboardHook::TranslateKey(DWORD vk, DWORD scanCode, bool altGr)
{
    DeadKey key{ vk, scanCode, {} };
    if (GetAsyncKeyState(VK_SHIFT) & 0x8000)
        key.state[VK_SHIFT] = 0x80;
    // Not GetKeyState: that is this thread's view of the keyboard, which may not follow keys it never receives.
    if (m_capsLock)
        key.state[VK_CAPITAL] = 0x01;
    if (altGr)
        key.state[VK_CONTROL] = key.state[VK_LCONTROL] = key.state[VK_MENU] = key.state[VK_RMENU] = 0x80;

    HKL layout = m_layout ? m_layout : GetKeyboardLayout(0);
    auto toUnicode = [&](DeadKey const& k, UINT flags, wchar_t (&buffer)[8])
    {
        return ToUnicodeEx(k.vk, k.scanCode, k.state.data(), buffer, ARRAYSIZE(buffer), flags, layout);
    };

    // Flag 0x4: don't change the system's keyboard state (its pending accent, if any).
    wchar_t buffer[8]{};
    int count = toUnicode(key, 0x4, buffer);
    if (count < 0)
    {
        if (m_deadKey)
            m_deadKey.reset(); // a second accent: let it be typed as itself below
        else
        {
            m_deadKey = key;
            return std::wstring{};
        }
    }
    else if (count == 0)
    {
        return std::nullopt;
    }

    if (m_deadKey)
    {
        // Replays the accent and this key without flag 0x4, so Windows combines them ("´" then "e" makes "é", or
        // gives both if they don't combine). Both keys were swallowed, so the only pending accent this creates is
        // the one used up by the second call.
        wchar_t ignored[8]{};
        toUnicode(*m_deadKey, 0, ignored);
        count = toUnicode(key, 0, buffer);
        if (count < 0)
            toUnicode(DeadKey{ VK_SPACE, MapVirtualKeyExW(VK_SPACE, MAPVK_VK_TO_VSC, layout), {} }, 0, ignored); // clear it
        m_deadKey.reset();
    }
    else if (count < 0)
    {
        // An accent typed twice: the spacing accent itself.
        count = 1;
    }

    std::wstring text;
    for (int i = 0; i < std::min(count, static_cast<int>(ARRAYSIZE(buffer))); ++i)
    {
        if (buffer[i] >= 0x20 && buffer[i] != 0x7F)
            text.push_back(buffer[i]);
    }
    if (text.empty())
        return std::nullopt;
    return text;
}

// Returns true if the key should be swallowed. Runs on the hook thread.
bool KeyboardHook::HandleKey(KBDLLHOOKSTRUCT const& info, bool down, bool up)
{
    DWORD vk = info.vkCode;
    // Held only while deciding: the UI thread takes it just as briefly (StartSticky, Stop), and the callbacks
    // only queue work, so it's never held for long. Nothing called while it's held may deliver messages to this
    // thread (SendInput, AttachThreadInput, SendMessage...): a HookProc call delivered that way would lock it again.
    std::unique_lock lock{ m_mutex };

    // Caps Lock is followed even when pressed by other software (injected), since it toggles all the same.
    if (vk == VK_CAPITAL)
    {
        if (down && !m_capsLockDown)
            m_capsLock = !m_capsLock; // not on auto-repeat
        m_capsLockDown = down;
    }

    // Keys sent by software (including this app's own, e.g. Win32::SendDummyKey) are left alone.
    if (info.flags & LLKHF_INJECTED)
        return false;

    if (up)
    {
        // The key-up of a key-down that was swallowed is swallowed too, whether or not the list is still open.
        if (vk < 256 && m_swallowedDown.test(vk))
        {
            m_swallowedDown.reset(vk);
            return true;
        }

        // Releasing Alt picks the selected window (unless the list was opened without Alt, e.g. by --show) - once
        // neither Alt key is held, so the right Alt (AltGr) can be used to type into the filter while the left is held.
        bool isAlt = vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU;
        int otherAlt = vk == VK_LMENU ? VK_RMENU : vk == VK_RMENU ? VK_LMENU : 0;
        if (isAlt && m_active && !m_sticky && !(otherAlt && (GetAsyncKeyState(otherAlt) & 0x8000)))
        {
            m_active = false;
            if (OnCommit) OnCommit();
        }
        return false; // always let Windows see Alt so its key state stays correct
    }

    if (!down)
        return false;

    bool startedSession = false;
    bool swallow = HandleKeyDown(info, startedSession);
    // A key-down that isn't swallowed also forgets an earlier swallowed one of the same key, whose key-up the
    // hook may have missed: its key-up now belongs to this key-down and must get through.
    if (vk < 256)
        m_swallowedDown.set(vk, swallow);
    lock.unlock();

    if (startedSession)
    {
        // Stops the eventual Alt key-up from opening the menu bar of the app that has focus. Sent now, not by the
        // UI thread when it shows the list: Alt may be released before then. Injected keys go in the input queue
        // after this Tab, so the app sees one between Alt's down and up.
        Win32::SendDummyKey();
    }
    return swallow;
}

// Returns true if the key-down should be swallowed. Sets startedSession if Alt+Tab opened the list.
bool KeyboardHook::HandleKeyDown(KBDLLHOOKSTRUCT const& info, bool& startedSession)
{
    auto invoke = [](auto const& fn, auto... args) { if (fn) fn(args...); };

    DWORD vk = info.vkCode;
    // LLKHF_ALTDOWN isn't set while Ctrl is also held (Ctrl+Alt+key is an ordinary key, not a system key), so
    // Ctrl+Alt+Tab is recognised from Alt's own state.
    bool altDown = (info.flags & LLKHF_ALTDOWN) != 0 || (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;

    switch (vk)
    {
    case VK_TAB:
        if (altDown || (m_active && m_sticky))
        {
            bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
            if (!m_active)
            {
                startedSession = true;
                m_active = true;
                // Ctrl+Alt+Tab opens a list that stays open once the keys are released, as Windows' own does.
                m_sticky = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
                BeginSession();
                invoke(OnShow, shift, m_sticky, m_session);
            }
            else
            {
                invoke(OnMove, shift ? -1 : 1);
            }
            return true;
        }
        return false;

    case VK_MENU:
    case VK_LMENU:
    case VK_RMENU:
        return false;

    case VK_ESCAPE:
        if (!m_active) return false;
        if (m_deadKey)
        {
            m_deadKey.reset(); // drops an accent typed but not yet used
        }
        else if (m_filterLength > 0)
        {
            // First Escape clears the filter; the next one closes the list.
            m_filterLength = 0;
            invoke(OnClearFilter);
        }
        else
        {
            m_active = false;
            invoke(OnCancel);
        }
        return true;

    case VK_BACK:
        if (!m_active) return false;
        if (m_deadKey)
        {
            m_deadKey.reset();
        }
        else if (m_filterLength > 0)
        {
            --m_filterLength;
            invoke(OnBackspace);
        }
        return true;

    case VK_RETURN:
        if (!m_active) return false;
        m_active = false;
        invoke(OnCommit);
        return true;

    case VK_UP:
        if (!m_active) return false;
        invoke(OnMove, -1);
        return true;

    case VK_DOWN:
        if (!m_active) return false;
        invoke(OnMove, 1);
        return true;

    case VK_LEFT:
        if (!m_active) return false;
        invoke(OnSwitchMonitor, -1);
        return true;

    case VK_RIGHT:
        if (!m_active) return false;
        invoke(OnSwitchMonitor, 1);
        return true;
    }

    // Any other printable key typed while the list is open goes into the filter.
    if (m_active)
    {
        auto held = [](int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; };
        // AltGr is right Alt plus a left Ctrl that the layout adds; on layouts without AltGr right Alt is plain Alt.
        bool altGr = held(VK_RMENU) && held(VK_LCONTROL);
        bool ctrlOrWin = (held(VK_CONTROL) && !altGr) || held(VK_LWIN) || held(VK_RWIN);
        if (!ctrlOrWin)
        {
            if (auto text = TranslateKey(vk, info.scanCode, altGr))
            {
                for (wchar_t ch : *text)
                {
                    ++m_filterLength;
                    invoke(OnChar, ch);
                }
                return true;
            }
        }
    }

    return false;
}
