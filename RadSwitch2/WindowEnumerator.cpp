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

    // The window that stands for the app whose root owner (top of the chain of owners) is `root`: the root's last
    // active popup (an owned window), followed on through popups that are hidden, ending at the first visible one.
    HWND LastVisiblePopup(HWND root)
    {
        HWND walk = root;
        for (int i = 0; i < 16; ++i) // a chain of owners is short; the limit only guards against a loop
        {
            HWND popup = GetLastActivePopup(walk);
            if (popup == walk || IsWindowVisible(popup))
                return popup;
            walk = popup;
        }
        return walk;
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
            {
                // An owned window (a dialog, say) is normally part of its owner's entry. But some frameworks (e.g.
                // Delphi, older WinForms setups) make the main window owned by a hidden window, so it's listed when
                // the root owner is hidden - as Windows' own Alt+Tab does - and only the one window that app last
                // activated, so the app has a single entry rather than one per dialog.
                HWND root = GetAncestor(hwnd, GA_ROOTOWNER);
                if (IsWindowVisible(root) || LastVisiblePopup(root) != hwnd)
                    return false;
            }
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
            if (!SendMessageTimeoutW(hwnd, WM_GETICON, type, 0, SMTO_ABORTIFHUNG, 100, &result))
                break; // timed out or hung: the other sizes would only wait again
            if (result)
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

    // Copies premultiplied BGRA pixels into a XAML WriteableBitmap.
    ImageSource PixelsToImage(std::vector<uint8_t> const& pixels, int width, int height)
    {
        WriteableBitmap bitmap{ width, height };
        auto buffer = bitmap.PixelBuffer();
        memcpy(buffer.data(), pixels.data(), std::min<size_t>(pixels.size(), buffer.Capacity()));
        bitmap.Invalidate();
        return bitmap;
    }

    void Premultiply(std::vector<uint8_t>& pixels)
    {
        for (size_t i = 0; i < pixels.size(); i += 4)
        {
            uint32_t a = pixels[i + 3];
            if (a == 255) continue;
            pixels[i] = static_cast<uint8_t>(pixels[i] * a / 255);
            pixels[i + 1] = static_cast<uint8_t>(pixels[i + 1] * a / 255);
            pixels[i + 2] = static_cast<uint8_t>(pixels[i + 2] * a / 255);
        }
    }

    // ---- Store (packaged) apps ---------------------------------------------------------------

    // PKEY_AppUserModel_ID, defined here to avoid linking propsys.lib.
    constexpr PROPERTYKEY PKEY_AppUserModelId{ { 0x9F4C2855, 0x9F79, 0x4B39, { 0xA8, 0xD0, 0xE1, 0xD4, 0x2D, 0xE1, 0xD5, 0xF3 } }, 5 };

    // AppUserModelID stored on the window itself (set by the shell for frame-hosted apps).
    std::wstring GetWindowAumidProperty(HWND hwnd)
    {
        com_ptr<IPropertyStore> store;
        if (FAILED(SHGetPropertyStoreForWindow(hwnd, IID_PPV_ARGS(store.put()))))
            return {};

        wil::unique_prop_variant value;
        if (FAILED(store->GetValue(PKEY_AppUserModelId, &value)) || value.vt != VT_LPWSTR || !value.pwszVal)
            return {};
        return value.pwszVal;
    }

    // AppUserModelID of a packaged process, or empty if the process isn't packaged.
    std::wstring GetProcessAumid(DWORD pid)
    {
        wil::unique_handle process{ OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) };
        if (!process)
            return {};

        UINT32 length = 0;
        if (GetApplicationUserModelId(process.get(), &length, nullptr) != ERROR_INSUFFICIENT_BUFFER || length == 0)
            return {};

        std::wstring aumid(length, L'\0');
        if (GetApplicationUserModelId(process.get(), &length, aumid.data()) != ERROR_SUCCESS)
            return {};
        aumid.resize(wcslen(aumid.c_str()));
        return aumid;
    }

    // AppUserModelID for windows that belong to Store/packaged apps; empty for ordinary desktop apps.
    std::wstring GetPackagedAumid(HWND hwnd)
    {
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);

        // Older Store apps (e.g. Sticky Notes) are hosted in an ApplicationFrameWindow owned by
        // ApplicationFrameHost.exe; the real app process owns a CoreWindow child.
        if (GetClassNameString(hwnd) == L"ApplicationFrameWindow")
        {
            struct Search { DWORD hostPid; DWORD appPid; } search{ pid, 0 };
            EnumChildWindows(hwnd, [](HWND child, LPARAM lParam) -> BOOL
            {
                auto* s = reinterpret_cast<Search*>(lParam);
                DWORD childPid = 0;
                GetWindowThreadProcessId(child, &childPid);
                if (childPid != s->hostPid)
                {
                    s->appPid = childPid;
                    return FALSE;
                }
                return TRUE;
            }, reinterpret_cast<LPARAM>(&search));

            if (search.appPid)
            {
                if (auto aumid = GetProcessAumid(search.appPid); !aumid.empty())
                    return aumid;
            }
            return GetWindowAumidProperty(hwnd); // app suspended: the CoreWindow child may be detached
        }

        return GetProcessAumid(pid);
    }

    // Icons of packaged apps by AUMID (see GetPackagedAppIcon). Cleared by ClearIconCache.
    std::unordered_map<std::wstring, ImageSource>& PackagedAppIconCache()
    {
        static std::unordered_map<std::wstring, ImageSource> cache;
        return cache;
    }

    // The app's icon as shown in Start / the taskbar, via the shell's Apps folder.
    ImageSource GetPackagedAppIcon(std::wstring const& aumid)
    {
        auto& cache = PackagedAppIconCache();
        if (auto it = cache.find(aumid); it != cache.end())
            return it->second;

        ImageSource image{ nullptr };
        com_ptr<IShellItemImageFactory> factory;
        std::wstring parsingName = L"shell:AppsFolder\\" + aumid;
        if (SUCCEEDED(SHCreateItemFromParsingName(parsingName.c_str(), nullptr, IID_PPV_ARGS(factory.put()))))
        {
            wil::unique_hbitmap hbitmap;
            if (SUCCEEDED(factory->GetImage(SIZE{ 48, 48 }, SIIGBF_ICONONLY, hbitmap.put())))
            {
                BITMAP bmp{};
                GetObjectW(hbitmap.get(), sizeof(bmp), &bmp);
                if (bmp.bmWidth > 0 && bmp.bmHeight > 0)
                {
                    wil::unique_hdc_window screen{ wil::window_dc(GetDC(nullptr)) };
                    auto pixels = ReadBits(screen.get(), hbitmap.get(), bmp.bmWidth, bmp.bmHeight);

                    // The shell normally returns premultiplied alpha; premultiply if it didn't.
                    bool straight = false;
                    for (size_t i = 0; i < pixels.size() && !straight; i += 4)
                    {
                        uint8_t a = pixels[i + 3];
                        straight = pixels[i] > a || pixels[i + 1] > a || pixels[i + 2] > a;
                    }
                    if (straight)
                        Premultiply(pixels);

                    image = PixelsToImage(pixels, bmp.bmWidth, bmp.bmHeight);
                }
            }
        }

        // Only remember icons that loaded: a failure may be temporary (an app just installed, the shell busy),
        // so it's tried again next time rather than leaving the app without its icon until RadSwitch2 restarts.
        if (image)
            cache.emplace(aumid, image);
        return image;
    }

    // ---- Classic window icons ----------------------------------------------------------------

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

        // Icon pixels are straight alpha; WriteableBitmap expects premultiplied.
        Premultiply(pixels);
        return PixelsToImage(pixels, width, height);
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
            // Store apps: use the same icon as Start and the taskbar. Their window icons are
            // often missing or belong to the ApplicationFrameHost.exe host process.
            if (auto aumid = GetPackagedAumid(hwnd); !aumid.empty())
            {
                if (auto image = GetPackagedAppIcon(aumid))
                    return image;
            }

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

    void ClearIconCache()
    {
        PackagedAppIconCache().clear();
    }
}
