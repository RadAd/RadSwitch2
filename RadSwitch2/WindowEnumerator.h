#pragma once

// Finds the windows that belong in an Alt+Tab list and loads their titles and icons.
namespace WindowEnumerator
{
    // Top-level switchable windows in Z-order (most recently used first).
    std::vector<HWND> GetSwitchableWindows(HWND exclude);

    winrt::hstring GetTitle(HWND hwnd);

    // The window's icon as a XAML image, or nullptr if none could be found. Must run on the UI thread.
    winrt::Microsoft::UI::Xaml::Media::ImageSource GetIcon(HWND hwnd);

    // Releases the cached icons. Call on the UI thread before XAML shuts down (the cache is static).
    void ClearIconCache();
}
