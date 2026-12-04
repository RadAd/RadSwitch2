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
            bool altDown = (info->flags & LLKHF_ALTDOWN) != 0;

            if (s_instance->HandleKey(info->vkCode, down, up, altDown))
                return 1; // swallow the key
        }
    }

    return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

// Returns true if the key should be swallowed.
bool KeyboardHook::HandleKey(DWORD vk, bool down, bool up, bool altDown)
{
    auto invoke = [](auto const& fn, auto... args) { if (fn) fn(args...); };

    switch (vk)
    {
    case VK_TAB:
        if (down && (altDown || (Active && Sticky)))
        {
            bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
            if (!Active)
            {
                Active = true;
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
            Active = false;
            invoke(OnCancel);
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

    return false;
}
