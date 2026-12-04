#pragma once

#include "WindowItem.g.h"

namespace winrt::RadSwitch2::implementation
{
    struct WindowItem : WindowItemT<WindowItem>
    {
        WindowItem(HWND hwnd, hstring title, Microsoft::UI::Xaml::Media::ImageSource icon)
            : m_handle(reinterpret_cast<int64_t>(hwnd)), m_title(std::move(title)), m_icon(std::move(icon))
        {
        }

        hstring Title() const { return m_title; }
        Microsoft::UI::Xaml::Media::ImageSource Icon() const { return m_icon; }
        int64_t Handle() const { return m_handle; }

    private:
        int64_t m_handle;
        hstring m_title;
        Microsoft::UI::Xaml::Media::ImageSource m_icon;
    };
}
