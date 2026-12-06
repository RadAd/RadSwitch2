#include "pch.h"
#include "KeyboardHook.h"
#include "CrashLog.h"

KeyboardHook* KeyboardHook::s_instance = nullptr;

void KeyboardHook::Install()
{
    if (m_thread.joinable())
        return;

    s_instance = this;
    std::promise<DWORD> installed;
    std::future<DWORD> result = installed.get_future();
    m_thread = std::thread([this, &installed] { ThreadMain(installed); });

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

    HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, &KeyboardHook::HookProc, GetModuleHandleW(nullptr), 0);
    installed.set_value(hook ? ERROR_SUCCESS : GetLastError()); // after this, `installed` is gone (see Install)
    if (!hook)
        return;

    // Windows calls HookProc from inside GetMessage, on this thread.
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    UnhookWindowsHookEx(hook);
}

LRESULT CALLBACK KeyboardHook::HookProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode >= 0 && s_instance)
    {
        auto const* info = reinterpret_cast<KBDLLHOOKSTRUCT const*>(lParam);
        bool injected = (info->flags & LLKHF_INJECTED) != 0;

        if (!injected)
        {
            bool down = wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN;
            bool up = wParam == WM_KEYUP || wParam == WM_SYSKEYUP;

            try
            {
                if (s_instance->HandleKey(*info, down, up))
                    return 1; // swallow the key
            }
            catch (...)
            {
                // Not the UI thread, so XAML's UnhandledException (see App) won't see this: report it the same
                // way and end the app, rather than carry on with the hook in an unknown state.
                CrashLog::Report(winrt::to_message(), winrt::to_hresult());
                TerminateProcess(GetCurrentProcess(), static_cast<UINT>(winrt::to_hresult()));
            }
        }
    }

    return CallNextHookEx(nullptr, nCode, wParam, lParam);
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
}

// Called with m_mutex held, when the list opens: starts a new session.
void KeyboardHook::BeginSession()
{
    ++m_session;
    m_filterLength = 0;
    HWND foreground = GetForegroundWindow();
    m_layout = foreground ? GetKeyboardLayout(GetWindowThreadProcessId(foreground, nullptr)) : nullptr;
}

// Converts a key press to the character it types with the layout noted by BeginSession and Shift/Caps Lock,
// ignoring Alt (which is usually held while the list is open). Returns false for non-printing keys.
bool KeyboardHook::TranslateToChar(DWORD vk, DWORD scanCode, wchar_t& ch) const
{
    BYTE state[256]{};
    if (GetAsyncKeyState(VK_SHIFT) & 0x8000)
        state[VK_SHIFT] = 0x80;
    if (GetKeyState(VK_CAPITAL) & 0x0001)
        state[VK_CAPITAL] = 0x01;

    HKL layout = m_layout ? m_layout : GetKeyboardLayout(0);

    wchar_t buffer[4]{};
    // Flag 0x4: don't change the system's keyboard state (e.g. pending dead keys).
    int count = ToUnicodeEx(vk, scanCode, state, buffer, ARRAYSIZE(buffer), 0x4, layout);
    if (count != 1 || buffer[0] < 0x20 || buffer[0] == 0x7F)
        return false;

    ch = buffer[0];
    return true;
}

// Returns true if the key should be swallowed. Runs on the hook thread.
bool KeyboardHook::HandleKey(KBDLLHOOKSTRUCT const& info, bool down, bool up)
{
    DWORD vk = info.vkCode;
    // Held only while deciding: the UI thread takes it just as briefly (StartSticky, Stop), and the callbacks
    // only queue work, so it's never held for long.
    std::lock_guard lock{ m_mutex };

    if (up)
    {
        // The key-up of a key-down that was swallowed is swallowed too, whether or not the list is still open.
        if (vk < 256 && m_swallowedDown.test(vk))
        {
            m_swallowedDown.reset(vk);
            return true;
        }

        // Releasing Alt picks the selected window (unless the list was opened without Alt, e.g. by --show).
        if ((vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU) && m_active && !m_sticky)
        {
            m_active = false;
            if (OnCommit) OnCommit();
        }
        return false; // always let Windows see Alt so its key state stays correct
    }

    if (!down)
        return false;

    bool swallow = HandleKeyDown(info);
    // A key-down that isn't swallowed also forgets an earlier swallowed one of the same key, whose key-up the
    // hook may have missed: its key-up now belongs to this key-down and must get through.
    if (vk < 256)
        m_swallowedDown.set(vk, swallow);
    return swallow;
}

// Returns true if the key-down should be swallowed.
bool KeyboardHook::HandleKeyDown(KBDLLHOOKSTRUCT const& info)
{
    auto invoke = [](auto const& fn, auto... args) { if (fn) fn(args...); };

    DWORD vk = info.vkCode;
    bool altDown = (info.flags & LLKHF_ALTDOWN) != 0;

    switch (vk)
    {
    case VK_TAB:
        if (altDown || (m_active && m_sticky))
        {
            bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
            if (!m_active)
            {
                m_active = true;
                BeginSession();
                invoke(OnShow, shift, m_session);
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
        if (m_filterLength > 0)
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
        if (m_filterLength > 0)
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
    case VK_LEFT:
        if (!m_active) return false;
        invoke(OnMove, -1);
        return true;

    case VK_DOWN:
    case VK_RIGHT:
        if (!m_active) return false;
        invoke(OnMove, 1);
        return true;
    }

    // Any other printable key typed while the list is open goes into the filter.
    if (m_active)
    {
        bool ctrlOrWin = (GetAsyncKeyState(VK_CONTROL) & 0x8000) || (GetAsyncKeyState(VK_LWIN) & 0x8000) ||
                         (GetAsyncKeyState(VK_RWIN) & 0x8000);
        wchar_t ch = 0;
        if (!ctrlOrWin && TranslateToChar(vk, info.scanCode, ch))
        {
            ++m_filterLength;
            invoke(OnChar, ch);
            return true;
        }
    }

    return false;
}
