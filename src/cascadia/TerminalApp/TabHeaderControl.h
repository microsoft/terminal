// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "winrt/Microsoft.UI.Xaml.Controls.h"

#include "TabHeaderControl.g.h"
#include "TabHeaderPresentation.g.h"

namespace winrt::TerminalApp::implementation
{
    struct TabHeaderPresentation : TabHeaderPresentationT<TabHeaderPresentation>
    {
        til::property_changed_event PropertyChanged;
        WINRT_OBSERVABLE_PROPERTY(winrt::hstring, Title, PropertyChanged.raise);
        WINRT_OBSERVABLE_PROPERTY(double, RenamerMaxWidth, PropertyChanged.raise);
        WINRT_OBSERVABLE_PROPERTY(winrt::TerminalApp::TerminalTabStatus, TabStatus, PropertyChanged.raise);
        WINRT_OBSERVABLE_PROPERTY(winrt::Microsoft::UI::Xaml::Controls::IconSource, IconSource, PropertyChanged.raise, nullptr);
        WINRT_OBSERVABLE_PROPERTY(winrt::hstring, ToolTipText, PropertyChanged.raise);
        WINRT_OBSERVABLE_PROPERTY(bool, IsClosable, PropertyChanged.raise, true);
        WINRT_OBSERVABLE_PROPERTY(winrt::Windows::UI::Xaml::Controls::Primitives::FlyoutBase, ContextFlyout, PropertyChanged.raise, nullptr);
        WINRT_OBSERVABLE_PROPERTY(winrt::Windows::UI::Xaml::Media::Brush, Background, PropertyChanged.raise, nullptr);
        WINRT_PROPERTY(winrt::Windows::UI::Xaml::ResourceDictionary, ColorResources);
    };

    struct TabHeaderControl : TabHeaderControlT<TabHeaderControl>
    {
        TabHeaderControl();
        void BeginRename();
        void CancelRename();

        void RenameBoxLostFocusHandler(const winrt::Windows::Foundation::IInspectable& sender,
                                       const winrt::Windows::UI::Xaml::RoutedEventArgs& e);

        bool InRename();

        til::event<TerminalApp::TitleChangeRequestedArgs> TitleChangeRequested;
        til::typed_event<> RenameEnded;

        til::property_changed_event PropertyChanged;
        winrt::TerminalApp::TabHeaderPresentation Presentation() const noexcept { return _presentation; }
        void Presentation(const winrt::TerminalApp::TabHeaderPresentation& value);
        winrt::hstring Title() const { return _presentation.Title(); }
        void Title(const winrt::hstring& value) { _presentation.Title(value); }
        double RenamerMaxWidth() const { return _presentation.RenamerMaxWidth(); }
        void RenamerMaxWidth(double value) { _presentation.RenamerMaxWidth(value); }
        winrt::TerminalApp::TerminalTabStatus TabStatus() const { return _presentation.TabStatus(); }
        void TabStatus(const winrt::TerminalApp::TerminalTabStatus& value) { _presentation.TabStatus(value); }

    private:
        bool _receivedKeyDown{ false };
        bool _renameCancelled{ false };
        winrt::TerminalApp::TabHeaderPresentation _presentation{ nullptr };
        winrt::Windows::UI::Xaml::Data::INotifyPropertyChanged::PropertyChanged_revoker _presentationChanged;

        void _CloseRenameBox(bool notify = true);
    };
}

namespace winrt::TerminalApp::factory_implementation
{
    BASIC_FACTORY(TabHeaderControl);
}
