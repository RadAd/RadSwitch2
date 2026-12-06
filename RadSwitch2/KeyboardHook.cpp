#include "pch.h"
#include "KeyboardHook.h"

KeyboardHook* KeyboardHook::s_instance = nullptr;

void KeyboardHook::Install()
{
    if (m_hook)
        return;

    s_instance = this;
    m_hook = SetWindowsHookExW(WH_KEYBOARD_LL, &KeyboardHook::HookProc, GetModuleHandleW(nullptr), 0);
    winrt::check_bool(m_hook != nullptr);
}

void KeyboardHook::Uninstall()
{
    if (m_hook)
    {
        UnhookWindowsHookEx(m_hook);
        m_hook = nullptr;
    }
    if (s_instance == this)
        s_instance = nullptr;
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

            if (s_instance->HandleKey(*info, down, up))
                return 1; // swallow the key
        }
    }

    return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

void KeyboardHook::BeginSession()
{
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

// Returns true if the key should be swallowed.
bool KeyboardHook::HandleKey(KBDLLHOOKSTRUCT const& info, bool down, bool up)
{
    DWORD vk = info.vkCode;

    if (up)
    {
        // The key-up of a key-down that was swallowed is swallowed too, whether or not the list is still open.
        if (vk < 256 && m_swallowedDown.test(vk))
        {
            m_swallowedDown.reset(vk);
            return true;
        }

        // Releasing Alt picks the selected window (unless the list was opened without Alt, e.g. by --show).
        if ((vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU) && Active && !Sticky)
        {
            Active = false;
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
        if (altDown || (Active && Sticky))
        {
            bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
            if (!Active)
            {
                Active = true;
                BeginSession();
                invoke(OnShow, shift);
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
        if (!Active) return false;
        if (m_filterLength > 0)
        {
            // First Escape clears the filter; the next one closes the list.
            m_filterLength = 0;
            invoke(OnClearFilter);
        }
        else
        {
            Active = false;
            invoke(OnCancel);
        }
        return true;

    case VK_BACK:
        if (!Active) return false;
        if (m_filterLength > 0)
        {
            --m_filterLength;
            invoke(OnBackspace);
        }
        return true;

    case VK_RETURN:
        if (!Active) return false;
        Active = false;
        invoke(OnCommit);
        return true;

    case VK_UP:
    case VK_LEFT:
        if (!Active) return false;
        invoke(OnMove, -1);
        return true;

    case VK_DOWN:
    case VK_RIGHT:
        if (!Active) return false;
        invoke(OnMove, 1);
        return true;
    }

    // Any other printable key typed while the list is open goes into the filter.
    if (Active)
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
