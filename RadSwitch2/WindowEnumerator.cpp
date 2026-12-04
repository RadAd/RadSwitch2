#include "pch.h"
#include "WindowEnumerator.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml::Media;
using namespace winrt::Microsoft::UI::Xaml::Media::Imaging;

namespace
{
    std::wstring GetClassNameString(HWND hwnd)
    {
        wchar_t buffer[256]{};
        GetClassNameW(hwnd, buffer, ARRAYSIZE(buffer));
        return buffer;
    }

    bool IsAltTabWindow(HWND hwnd)
    {
        if (!IsWindowVisible(hwnd) || GetWindowTextLengthW(hwnd) == 0)
            return false;

        LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        bool appWindow = (exStyle & WS_EX_APPWINDOW) != 0;

        if (!appWindow)
        {
            if ((exStyle & WS_EX_TOOLWINDOW) || (exStyle & WS_EX_NOACTIVATE))
                return false;
            if (GetWindow(hwnd, GW_OWNER) != nullptr)
                return false;
        }

        // Cloaked windows: suspended UWP apps, windows on other virtual desktops, etc.
        DWORD cloaked = 0;
        if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked)
            return false;

        std::wstring cls = GetClassNameString(hwnd);
        if (cls == L"Progman" || cls == L"Shell_TrayWnd" || cls == L"Shell_SecondaryTrayWnd")
            return false;

        return true;
    }

    // Icon owned by the window/class – must NOT be destroyed.
    HICON GetIconFromWindow(HWND hwnd)
    {
        for (WPARAM type : { ICON_BIG, ICON_SMALL2, ICON_SMALL })
        {
            DWORD_PTR result = 0;
            if (SendMessageTimeoutW(hwnd, WM_GETICON, type, 0, SMTO_ABORTIFHUNG, 100, &result) && result)
                return reinterpret_cast<HICON>(result);
        }

        if (auto icon = reinterpret_cast<HICON>(GetClassLongPtrW(hwnd, GCLP_HICON)))
            return icon;
        return reinterpret_cast<HICON>(GetClassLongPtrW(hwnd, GCLP_HICONSM));
    }

    // Icon of the window's executable – caller owns it.
    wil::unique_hicon GetIconFromProcess(HWND hwnd)
    {
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        wil::unique_handle process{ OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) };
        if (!process)
            return {};

        wchar_t path[MAX_PATH * 2]{};
        DWORD size = ARRAYSIZE(path);
        if (!QueryFullProcessImageNameW(process.get(), 0, path, &size))
            return {};

        SHFILEINFOW info{};
        SHGetFileInfoW(path, 0, &info, sizeof(info), SHGFI_ICON | SHGFI_LARGEICON);
        return wil::unique_hicon{ info.hIcon };
    }

    std::vector<uint8_t> ReadBits(HDC hdc, HBITMAP bitmap, int width, int height)
    {
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = width;
        bi.bmiHeader.biHeight = -height; // top-down
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;

        std::vector<uint8_t> bits(static_cast<size_t>(width) * height * 4);
        GetDIBits(hdc, bitmap, 0, height, bits.data(), &bi, DIB_RGB_COLORS);
        return bits;
    }

    // Converts an HICON to a premultiplied-BGRA WriteableBitmap.
    ImageSource IconToBitmap(HICON icon)
    {
        ICONINFO ii{};
        if (!GetIconInfo(icon, &ii))
            return nullptr;

        wil::unique_hbitmap color{ ii.hbmColor };
        wil::unique_hbitmap mask{ ii.hbmMask };
        if (!color)
            return nullptr; // monochrome icon – rare, skip

        BITMAP bmp{};
        GetObjectW(color.get(), sizeof(bmp), &bmp);
        int width = bmp.bmWidth, height = bmp.bmHeight;
        if (width <= 0 || height <= 0)
            return nullptr;

        wil::unique_hdc_window screen{ wil::window_dc(GetDC(nullptr)) };
        auto pixels = ReadBits(screen.get(), color.get(), width, height);

        bool hasAlpha = false;
        for (size_t i = 3; i < pixels.size(); i += 4)
        {
            if (pixels[i]) { hasAlpha = true; break; }
        }

        if (!hasAlpha)
        {
            // Old-style icon: transparency comes from the AND mask (white = transparent).
            auto maskBits = ReadBits(screen.get(), mask.get(), width, height);
            for (size_t i = 0; i < pixels.size(); i += 4)
                pixels[i + 3] = maskBits[i] == 0 ? 255 : 0;
        }

        // WriteableBitmap expects premultiplied alpha.
        for (size_t i = 0; i < pixels.size(); i += 4)
        {
            uint32_t a = pixels[i + 3];
            if (a == 255) continue;
            pixels[i] = static_cast<uint8_t>(pixels[i] * a / 255);
            pixels[i + 1] = static_cast<uint8_t>(pixels[i + 1] * a / 255);
            pixels[i + 2] = static_cast<uint8_t>(pixels[i + 2] * a / 255);
        }

        WriteableBitmap bitmap{ width, height };
        auto buffer = bitmap.PixelBuffer();
        memcpy(buffer.data(), pixels.data(), std::min<size_t>(pixels.size(), buffer.Capacity()));
        bitmap.Invalidate();
        return bitmap;
    }
}

namespace WindowEnumerator
{
    std::vector<HWND> GetSwitchableWindows(HWND exclude)
    {
        struct State { HWND exclude; std::vector<HWND> windows; } state{ exclude, {} };

        EnumWindows([](HWND hwnd, LPARAM lParam) -> BOOL
        {
            auto* s = reinterpret_cast<State*>(lParam);
            if (hwnd != s->exclude && IsAltTabWindow(hwnd))
                s->windows.push_back(hwnd);
            return TRUE;
        }, reinterpret_cast<LPARAM>(&state));

        return state.windows;
    }

    hstring GetTitle(HWND hwnd)
    {
        int length = GetWindowTextLengthW(hwnd);
        std::wstring title(static_cast<size_t>(length) + 1, L'\0');
        int copied = GetWindowTextW(hwnd, title.data(), length + 1);
        title.resize(static_cast<size_t>(std::max(copied, 0)));
        return hstring{ title };
    }

    ImageSource GetIcon(HWND hwnd)
    {
        try
        {
            if (HICON icon = GetIconFromWindow(hwnd))
                return IconToBitmap(icon);

            if (auto owned = GetIconFromProcess(hwnd))
                return IconToBitmap(owned.get());
        }
        catch (...)
        {
        }
        return nullptr;
    }
}
