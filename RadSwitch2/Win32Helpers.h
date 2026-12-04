#pragma once

namespace Win32
{
    // Sends a press/release of an unassigned virtual key so that releasing Alt
    // doesn't activate the focused app's menu bar.
    void SendDummyKey();

    // Brings a window to the foreground, restoring it first if minimized.
    void ActivateWindow(HWND hwnd);

    // SetForegroundWindow with a fallback for when the foreground lock refuses it.
    void ForceForeground(HWND hwnd);

    // DPI scale (1.0 = 96 DPI) of the monitor containing the rectangle.
    double GetScaleForRect(winrt::Windows::Graphics::RectInt32 const& rect);
}
