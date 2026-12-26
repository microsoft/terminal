/*++
Copyright (c) Microsoft Corporation
Licensed under the MIT license.

Module Name:
- SettingsExpander

Abstract:
- A collapsable container for grouping multiple SettingsCards. Based
  on the Windows Community Toolkit's SettingsExpander.

Author(s):
- Carlos Zamora - May 2026 (port from CommunityToolkit.WinUI.Controls.SettingsExpander)

--*/

#pragma once

#include "SettingsExpander.g.h"
#include "SettingsExpanderItemStyleSelector.g.h"
#include "SettingsExpanderHeaderButton.g.h"
#include "Utils.h"

namespace winrt::Microsoft::Terminal::Settings::Editor::implementation
{
    struct SettingsExpander : SettingsExpanderT<SettingsExpander>
    {
    public:
        SettingsExpander();

        void OnApplyTemplate();

        Windows::UI::Xaml::Automation::Peers::AutomationPeer OnCreateAutomationPeer();

        til::typed_event<Editor::SettingsExpander, Windows::Foundation::IInspectable> Expanded;
        til::typed_event<Editor::SettingsExpander, Windows::Foundation::IInspectable> Collapsed;

        DEPENDENCY_PROPERTY(Windows::Foundation::IInspectable, Header);
        DEPENDENCY_PROPERTY(Windows::Foundation::IInspectable, Description);
        DEPENDENCY_PROPERTY(Windows::UI::Xaml::Controls::IconElement, HeaderIcon);
        DEPENDENCY_PROPERTY(Windows::Foundation::IInspectable, Content);
        DEPENDENCY_PROPERTY(bool, IsExpanded);
        DEPENDENCY_PROPERTY(bool, IsExperimental);
        DEPENDENCY_PROPERTY(Windows::UI::Xaml::UIElement, ItemsHeader);
        DEPENDENCY_PROPERTY(Windows::UI::Xaml::UIElement, ItemsFooter);
        DEPENDENCY_PROPERTY(Windows::Foundation::Collections::IVector<Windows::Foundation::IInspectable>, Items);
        DEPENDENCY_PROPERTY(Windows::Foundation::IInspectable, ItemsSource);
        DEPENDENCY_PROPERTY(Windows::Foundation::IInspectable, ItemTemplate);
        DEPENDENCY_PROPERTY(Windows::UI::Xaml::Controls::StyleSelector, ItemContainerStyleSelector);

    private:
        static void _InitializeProperties();
        static void _OnIsExpandedChanged(const Windows::UI::Xaml::DependencyObject& d, const Windows::UI::Xaml::DependencyPropertyChangedEventArgs& e);
        static void _OnDescriptionChanged(const Windows::UI::Xaml::DependencyObject& d, const Windows::UI::Xaml::DependencyPropertyChangedEventArgs& e);
        static void _OnItemsConnectedPropertyChanged(const Windows::UI::Xaml::DependencyObject& d, const Windows::UI::Xaml::DependencyPropertyChangedEventArgs& e);

        void _SetAccessibleName();
        void _UpdateFullDescription();
        void _UpdateItemsSource();
        void _SubscribeToItemsVectorChanged();
        void _ApplyItemContainerStyles();

        Windows::UI::Xaml::Controls::ItemsControl _itemsHost{ nullptr };
        Windows::Foundation::Collections::IObservableVector<Windows::Foundation::IInspectable>::VectorChanged_revoker _itemsVectorChangedRevoker;
    };

    // AutomationPeer for SettingsExpander. Reports class name and falls back to
    // Header text for the name when AutomationProperties.Name is unset.
    struct SettingsExpanderAutomationPeer : Windows::UI::Xaml::Automation::Peers::FrameworkElementAutomationPeerT<SettingsExpanderAutomationPeer>
    {
    public:
        SettingsExpanderAutomationPeer(const Editor::SettingsExpander& owner);

        Windows::UI::Xaml::Automation::Peers::AutomationControlType GetAutomationControlTypeCore() const;
        hstring GetClassNameCore() const;
        hstring GetNameCore() const;
    };

    // StyleSelector used by SettingsExpander to choose between a clickable vs.
    // non-clickable SettingsCard container style for items in its ItemsControl.
    // Ported from the Windows Community Toolkit's SettingsExpanderItemStyleSelector.
    struct SettingsExpanderItemStyleSelector : SettingsExpanderItemStyleSelectorT<SettingsExpanderItemStyleSelector>
    {
        SettingsExpanderItemStyleSelector() = default;

        Windows::UI::Xaml::Style SelectStyleCore(const Windows::Foundation::IInspectable& item, const Windows::UI::Xaml::DependencyObject& container);

        WINRT_PROPERTY(Windows::UI::Xaml::Style, DefaultStyle, nullptr);
        WINRT_PROPERTY(Windows::UI::Xaml::Style, ClickableStyle, nullptr);
    };

    struct SettingsExpanderHeaderButton : SettingsExpanderHeaderButtonT<SettingsExpanderHeaderButton>
    {
        SettingsExpanderHeaderButton() = default;

        void OnKeyDown(const Windows::UI::Xaml::Input::KeyRoutedEventArgs& e);
        void OnKeyUp(const Windows::UI::Xaml::Input::KeyRoutedEventArgs& e);

    private:
        bool _IsOwnKeyEvent(const Windows::UI::Xaml::Input::KeyRoutedEventArgs& e);
    };
}

namespace winrt::Microsoft::Terminal::Settings::Editor::factory_implementation
{
    BASIC_FACTORY(SettingsExpander);
    BASIC_FACTORY(SettingsExpanderItemStyleSelector);
    BASIC_FACTORY(SettingsExpanderHeaderButton);
}
