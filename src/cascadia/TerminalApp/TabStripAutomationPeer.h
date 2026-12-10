// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include <winrt/Windows.UI.Xaml.Automation.Provider.h>

#include "TabStripAutomationPeer.g.h"

namespace winrt::TerminalApp::implementation
{
    struct TabStripAutomationPeer : TabStripAutomationPeerT<TabStripAutomationPeer, winrt::Windows::UI::Xaml::Automation::Provider::ISelectionProvider>
    {
        using base_type = TabStripAutomationPeerT<TabStripAutomationPeer, winrt::Windows::UI::Xaml::Automation::Provider::ISelectionProvider>;

        explicit TabStripAutomationPeer(const TerminalApp::TabStrip& owner);

        winrt::Windows::Foundation::IInspectable GetPatternCore(winrt::Windows::UI::Xaml::Automation::Peers::PatternInterface pattern) const;
        winrt::hstring GetClassNameCore() const;
        winrt::Windows::UI::Xaml::Automation::Peers::AutomationControlType GetAutomationControlTypeCore() const;
        winrt::hstring GetLocalizedControlTypeCore() const;
        winrt::Windows::UI::Xaml::Automation::Peers::AutomationOrientation GetOrientationCore() const;
        bool CanSelectMultiple() const noexcept { return false; }
        bool IsSelectionRequired() const noexcept { return true; }
        winrt::com_array<winrt::Windows::UI::Xaml::Automation::Provider::IRawElementProviderSimple> GetSelection() const;
    };

    struct TabStripItemAutomationPeer :
        winrt::Windows::UI::Xaml::Automation::Peers::ListViewItemAutomationPeerT<TabStripItemAutomationPeer, winrt::Windows::UI::Xaml::Automation::Provider::ISelectionItemProvider>
    {
        using base_type = winrt::Windows::UI::Xaml::Automation::Peers::ListViewItemAutomationPeerT<TabStripItemAutomationPeer, winrt::Windows::UI::Xaml::Automation::Provider::ISelectionItemProvider>;

        explicit TabStripItemAutomationPeer(const TerminalApp::TabStripItem& owner);

        winrt::Windows::Foundation::IInspectable GetPatternCore(winrt::Windows::UI::Xaml::Automation::Peers::PatternInterface pattern) const;
        winrt::hstring GetClassNameCore() const;
        winrt::Windows::UI::Xaml::Automation::Peers::AutomationControlType GetAutomationControlTypeCore() const;
        winrt::hstring GetLocalizedControlTypeCore() const;
        bool IsSelected() const;
        winrt::Windows::UI::Xaml::Automation::Provider::IRawElementProviderSimple SelectionContainer() const;
        void Select();
        void AddToSelection();
        void RemoveFromSelection();
    };

    struct TabStripListViewAutomationPeer : winrt::Windows::UI::Xaml::Automation::Peers::ListViewAutomationPeerT<TabStripListViewAutomationPeer>
    {
        using base_type = winrt::Windows::UI::Xaml::Automation::Peers::ListViewAutomationPeerT<TabStripListViewAutomationPeer>;

        explicit TabStripListViewAutomationPeer(const TerminalApp::TabStripListView& owner);
        winrt::Windows::UI::Xaml::Automation::Peers::ItemAutomationPeer OnCreateItemAutomationPeer(const winrt::Windows::Foundation::IInspectable& item);
    };

    struct TabStripItemDataAutomationPeer :
        winrt::Windows::UI::Xaml::Automation::Peers::ListViewItemDataAutomationPeerT<TabStripItemDataAutomationPeer, winrt::Windows::UI::Xaml::Automation::Provider::ISelectionItemProvider>
    {
        using base_type = winrt::Windows::UI::Xaml::Automation::Peers::ListViewItemDataAutomationPeerT<TabStripItemDataAutomationPeer, winrt::Windows::UI::Xaml::Automation::Provider::ISelectionItemProvider>;

        TabStripItemDataAutomationPeer(const winrt::Windows::Foundation::IInspectable& item,
                                       const winrt::Windows::UI::Xaml::Automation::Peers::ListViewBaseAutomationPeer& parent);
        winrt::Windows::Foundation::IInspectable GetPatternCore(winrt::Windows::UI::Xaml::Automation::Peers::PatternInterface pattern) const;
        winrt::hstring GetClassNameCore() const;
        winrt::hstring GetLocalizedControlTypeCore() const;
        winrt::Windows::UI::Xaml::Automation::Peers::AutomationControlType GetAutomationControlTypeCore() const;
        winrt::hstring GetNameCore() const;
        winrt::hstring GetHelpTextCore() const;
        int32_t GetPositionInSetCore() const;
        int32_t GetSizeOfSetCore() const;
        bool IsSelected() const;
        winrt::Windows::UI::Xaml::Automation::Provider::IRawElementProviderSimple SelectionContainer() const;
        void Select();
        void AddToSelection();
        void RemoveFromSelection();

    private:
        TerminalApp::TabStrip _ParentStrip() const;
        winrt::Windows::UI::Xaml::Data::INotifyPropertyChanged::PropertyChanged_revoker _presentationChanged;
    };
}

namespace winrt::TerminalApp::factory_implementation
{
    BASIC_FACTORY(TabStripAutomationPeer);
}
