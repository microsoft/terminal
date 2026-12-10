// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "winrt/Microsoft.UI.Xaml.Controls.h"

#include "TabRowControl.g.h"

namespace winrt::TerminalApp::implementation
{
    struct TabRowControl : TabRowControlT<TabRowControl>
    {
        TabRowControl();

        void OnNewTabButtonClick(const Windows::Foundation::IInspectable& sender, const Microsoft::UI::Xaml::Controls::SplitButtonClickEventArgs& args);
        void OnNewTabButtonDrop(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::DragEventArgs& e);
        void OnNewTabButtonDragOver(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::DragEventArgs& e);
        void OnNewTabButtonLoaded(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs&);
        void OnRailCollapseClick(const Windows::Foundation::IInspectable&, const Windows::UI::Xaml::RoutedEventArgs&);

        til::property_changed_event PropertyChanged;
        WINRT_OBSERVABLE_PROPERTY(bool, ShowElevationShield, PropertyChanged.raise, false);
        WINRT_OBSERVABLE_PROPERTY(bool, ShowWorkspacesButton, PropertyChanged.raise, true);
        WINRT_OBSERVABLE_PROPERTY(winrt::hstring, WorkspaceName, PropertyChanged.raise, L"");

    public:
        void SetVerticalLayout(bool vertical);
        void SetVerticalRailState(bool visible, bool collapsed, double width);
        winrt::Windows::UI::Xaml::Controls::Grid VerticalChrome() const noexcept { return _verticalChrome; }
        winrt::Microsoft::UI::Xaml::Controls::SplitButton VerticalNewTabButton();
        til::typed_event<TerminalApp::TabRowControl> RailCollapseRequested;

    private:
        bool _isVerticalLayout{ false };
        winrt::Windows::UI::Xaml::Controls::Grid _verticalChrome{ nullptr };
        winrt::Windows::UI::Xaml::Controls::StackPanel _verticalLeadingChrome{ nullptr };
        winrt::Windows::UI::Xaml::Controls::Button _verticalToggleButton{ nullptr };
        winrt::Windows::UI::Xaml::Controls::Grid _verticalExpandedChrome{ nullptr };
        winrt::Microsoft::UI::Xaml::Controls::SplitButton _verticalNewTabButton{ nullptr };

        void _EnsureVerticalChrome();
        void _UpdateVerticalLeadingChrome();
    };
}

namespace winrt::TerminalApp::factory_implementation
{
    BASIC_FACTORY(TabRowControl);
}
