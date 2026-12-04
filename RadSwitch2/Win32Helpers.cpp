#include "pch.h"
#include "Win32Helpers.h"

namespace Win32
{
    void SendDummyKey()
    {
        constexpr WORD VK_UNASSIGNED = 0xE8;

        INPUT inputs[2]{};
        inputs[0].type = INPUT_KEYBOARD;
        inputs[0].ki.wVk = VK_UNASSIGNED;
        inputs[1].type = INPUT_KEYBOARD;
        inputs[1].ki.wVk = VK_UNASSIGNED;
        inputs[1].ki.dwFlags = KEYEVENTF_KEYUP;
        SendInput(ARRAYSIZE(inputs), inputs, sizeof(INPUT));
    }

    void ActivateWindow(HWND hwnd)
    {
        if (IsIconic(hwnd))
            ShowWindow(hwnd, SW_RESTORE);

        ForceForeground(hwnd);
    }

    void ForceForeground(HWND hwnd)
    {
        if (SetForegroundWindow(hwnd))
            return;

        DWORD foregroundThread = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
        DWORD currentThread = GetCurrentThreadId();

        if (foregroundThread != 0 && foregroundThread != currentThread)
        {
            AttachThreadInput(currentThread, foregroundThread, TRUE);
            BringWindowToTop(hwnd);
            SetForegroundWindow(hwnd);
            AttachThreadInput(currentThread, foregroundThread, FALSE);
        }
        else
        {
            BringWindowToTop(hwnd);
            SetForegroundWindow(hwnd);
        }
    }

    double GetScaleForRect(winrt::Windows::Graphics::RectInt32 const& rect)
    {
        RECT r{ rect.X, rect.Y, rect.X + rect.Width, rect.Y + rect.Height };
        HMONITOR monitor = MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST);

        UINT dpiX = 96, dpiY = 96;
        if (SUCCEEDED(GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpiX, &dpiY)))
            return dpiX / 96.0;
        return 1.0;
    }
}
