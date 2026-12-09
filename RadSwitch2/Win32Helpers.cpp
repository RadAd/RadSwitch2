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

    // Everything here must return straight away even if the target app has stopped responding: the calls that wait
    // for the window's thread (ShowWindow, BringWindowToTop) would block the UI thread, and with it Alt+Tab, until
    // the app recovers. The async versions (ShowWindowAsync, SetWindowPos with SWP_ASYNCWINDOWPOS) queue the change
    // on the window's own thread instead.
    void ActivateWindow(HWND hwnd)
    {
        if (IsIconic(hwnd))
            ShowWindowAsync(hwnd, SW_RESTORE);

        ForceForeground(hwnd);
    }

    void ForceForeground(HWND hwnd)
    {
        if (SetForegroundWindow(hwnd))
            return;

        // Raise it before attaching: SWP_ASYNCWINDOWPOS only queues the change while this thread's input isn't
        // attached to the window's thread. Attached (when the window's own app is in the foreground), it waits like
        // BringWindowToTop, which blocks while that app isn't responding.
        SetWindowPos(hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_ASYNCWINDOWPOS);

        DWORD foregroundThread = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
        DWORD currentThread = GetCurrentThreadId();

        if (foregroundThread != 0 && foregroundThread != currentThread)
        {
            AttachThreadInput(currentThread, foregroundThread, TRUE);
            SetForegroundWindow(hwnd);
            AttachThreadInput(currentThread, foregroundThread, FALSE);
        }
        else
        {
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
