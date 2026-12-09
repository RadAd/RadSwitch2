#pragma once

#include "WindowItem.g.h"

namespace winrt::RadSwitch2::implementation
{
    struct WindowItem : WindowItemT<WindowItem>
    {
        static constexpr double MinimizedOpacity = 0.6;

        WindowItem(HWND hwnd, hstring title, Microsoft::UI::Xaml::Media::ImageSource icon, bool minimized, bool hung)
            : m_handle(reinterpret_cast<int64_t>(hwnd)), m_title(std::move(title)), m_icon(std::move(icon)),
              m_minimized(minimized), m_hung(hung)
        {
        }

        hstring Title() const { return m_title; }
        Microsoft::UI::Xaml::Media::ImageSource Icon() const { return m_icon; }
        int64_t Handle() const { return m_handle; }

        bool IsMinimized() const { return m_minimized; }
        double ContentOpacity() const { return m_minimized ? MinimizedOpacity : 1.0; }
        Microsoft::UI::Xaml::Visibility MinimizedGlyphVisibility() const
        {
            return m_minimized ? Microsoft::UI::Xaml::Visibility::Visible : Microsoft::UI::Xaml::Visibility::Collapsed;
        }

        bool IsHung() const { return m_hung; }
        Microsoft::UI::Xaml::Visibility HungGlyphVisibility() const
        {
            return m_hung ? Microsoft::UI::Xaml::Visibility::Visible : Microsoft::UI::Xaml::Visibility::Collapsed;
        }

        // Screen-reader name for the list item.
        hstring ToString() const
        {
            hstring name = m_title;
            if (m_hung)
                name = name + L", not responding";
            if (m_minimized)
                name = name + L", minimized";
            return name;
        }

    private:
        int64_t m_handle;
        hstring m_title;
        Microsoft::UI::Xaml::Media::ImageSource m_icon;
        bool m_minimized;
        bool m_hung;
    };
}
