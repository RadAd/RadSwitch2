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

// Converts a key press to the character it types with the current layout and Shift/Caps Lock,
// ignoring Alt (which is usually held while the list is open). Returns false for non-printing keys.
bool KeyboardHook::TranslateToChar(DWORD vk, DWORD scanCode, wchar_t& ch)
{
    BYTE state[256]{};
    if (GetAsyncKeyState(VK_SHIFT) & 0x8000)
        state[VK_SHIFT] = 0x80;
    if (GetKeyState(VK_CAPITAL) & 0x0001)
        state[VK_CAPITAL] = 0x01;

    HKL layout = GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(), nullptr));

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
    auto invoke = [](auto const& fn, auto... args) { if (fn) fn(args...); };

    DWORD vk = info.vkCode;
    bool altDown = (info.flags & LLKHF_ALTDOWN) != 0;

    switch (vk)
    {
    case VK_TAB:
        if (down && (altDown || (Active && Sticky)))
        {
            bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
            if (!Active)
            {
                Active = true;
                ResetFilter();
                invoke(OnShow, shift);
            }
            else
            {
                invoke(OnMove, shift ? -1 : 1);
            }
            return true;
        }
        return up && Active; // swallow the matching Tab key-up

    case VK_MENU:
    case VK_LMENU:
    case VK_RMENU:
        if (up && Active && !Sticky)
        {
            Active = false;
            invoke(OnCommit);
        }
        return false; // always let Windows see Alt so its key state stays correct

    case VK_ESCAPE:
        if (!Active) return false;
        if (down)
        {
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
        }
        return true;

    case VK_BACK:
        if (!Active) return false;
        if (down && m_filterLength > 0)
        {
            --m_filterLength;
            invoke(OnBackspace);
        }
        return true;

    case VK_RETURN:
        if (!Active) return false;
        if (down)
        {
            Active = false;
            invoke(OnCommit);
        }
        return true;

    case VK_UP:
    case VK_LEFT:
        if (!Active) return false;
        if (down) invoke(OnMove, -1);
        return true;

    case VK_DOWN:
    case VK_RIGHT:
        if (!Active) return false;
        if (down) invoke(OnMove, 1);
        return true;
    }

    // Any other printable key typed while the list is open goes into the filter.
    if (Active && vk < 256)
    {
        if (down)
        {
            bool ctrlOrWin = (GetAsyncKeyState(VK_CONTROL) & 0x8000) || (GetAsyncKeyState(VK_LWIN) & 0x8000) ||
                             (GetAsyncKeyState(VK_RWIN) & 0x8000);
            wchar_t ch = 0;
            if (!ctrlOrWin && TranslateToChar(vk, info.scanCode, ch))
            {
                ++m_filterLength;
                m_swallowedDown.set(vk);
                invoke(OnChar, ch);
                return true;
            }
        }
        else if (up && m_swallowedDown.test(vk))
        {
            m_swallowedDown.reset(vk);
            return true;
        }
    }

    return false;
}
