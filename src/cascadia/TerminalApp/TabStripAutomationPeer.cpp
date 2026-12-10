// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "TabStrip.h"
#include "TabStripAutomationPeer.h"

#include <UIAutomationCore.h>
#include <UIAutomationCoreApi.h>

#include "TabStripAutomationPeer.g.cpp"

namespace winrt::TerminalApp::implementation
{
    namespace Peers = winrt::Windows::UI::Xaml::Automation::Peers;
    namespace Provider = winrt::Windows::UI::Xaml::Automation::Provider;

    namespace
    {
        void _SelectTab(const TerminalApp::TabStrip& strip, const TerminalApp::Tab& tab)
        {
            uint32_t index{};
            THROW_HR_IF(static_cast<HRESULT>(UIA_E_ELEMENTNOTAVAILABLE), !strip || !tab || !strip.TabItems().IndexOf(tab, index));
            THROW_HR_IF(static_cast<HRESULT>(UIA_E_ELEMENTNOTENABLED), !strip.IsEnabled());
            strip.SelectedItem(tab);
            get_self<TabStrip>(strip)->ScrollTabIntoView(tab);
        }
    }

    TabStripAutomationPeer::TabStripAutomationPeer(const TerminalApp::TabStrip& owner) :
        base_type(owner)
    {
    }

    winrt::Windows::Foundation::IInspectable TabStripAutomationPeer::GetPatternCore(const Peers::PatternInterface pattern) const
    {
        if (pattern == Peers::PatternInterface::Selection)
        {
            return *this;
        }
        return base_type::GetPatternCore(pattern);
    }

    winrt::hstring TabStripAutomationPeer::GetClassNameCore() const
    {
        return L"TabStrip";
    }

    winrt::Windows::UI::Xaml::Automation::Peers::AutomationControlType TabStripAutomationPeer::GetAutomationControlTypeCore() const
    {
        return winrt::Windows::UI::Xaml::Automation::Peers::AutomationControlType::Tab;
    }

    winrt::hstring TabStripAutomationPeer::GetLocalizedControlTypeCore() const
    {
        return RS_(L"TabStrip_ControlType");
    }

    winrt::Windows::UI::Xaml::Automation::Peers::AutomationOrientation TabStripAutomationPeer::GetOrientationCore() const
    {
        const auto vertical = Owner().as<TerminalApp::TabStrip>().Orientation() == winrt::Windows::UI::Xaml::Controls::Orientation::Vertical;
        return vertical ? winrt::Windows::UI::Xaml::Automation::Peers::AutomationOrientation::Vertical :
                          winrt::Windows::UI::Xaml::Automation::Peers::AutomationOrientation::Horizontal;
    }

    winrt::com_array<Provider::IRawElementProviderSimple> TabStripAutomationPeer::GetSelection() const
    {
        const auto strip = Owner().as<TerminalApp::TabStrip>();
        const auto list = get_self<TabStrip>(strip)->ItemsList();
        if (const auto peer = Peers::FrameworkElementAutomationPeer::CreatePeerForElement(list))
        {
            if (const auto provider = peer.GetPattern(Peers::PatternInterface::Selection).try_as<Provider::ISelectionProvider>())
            {
                return provider.GetSelection();
            }
        }
        return {};
    }

    TabStripItemAutomationPeer::TabStripItemAutomationPeer(const TerminalApp::TabStripItem& owner) :
        base_type(owner)
    {
    }

    winrt::Windows::Foundation::IInspectable TabStripItemAutomationPeer::GetPatternCore(const Peers::PatternInterface pattern) const
    {
        if (pattern == Peers::PatternInterface::SelectionItem)
        {
            return *this;
        }
        return base_type::GetPatternCore(pattern);
    }

    winrt::hstring TabStripItemAutomationPeer::GetClassNameCore() const
    {
        return L"TabStripItem";
    }

    Peers::AutomationControlType TabStripItemAutomationPeer::GetAutomationControlTypeCore() const
    {
        return Peers::AutomationControlType::TabItem;
    }

    winrt::hstring TabStripItemAutomationPeer::GetLocalizedControlTypeCore() const
    {
        return RS_(L"TabStripItem_ControlType");
    }

    bool TabStripItemAutomationPeer::IsSelected() const
    {
        return Owner().as<TerminalApp::TabStripItem>().IsSelected();
    }

    Provider::IRawElementProviderSimple TabStripItemAutomationPeer::SelectionContainer() const
    {
        if (const auto strip = get_self<TabStripItem>(Owner().as<TerminalApp::TabStripItem>())->ParentStrip())
        {
            if (const auto peer = Peers::FrameworkElementAutomationPeer::CreatePeerForElement(strip))
            {
                return ProviderFromPeer(peer);
            }
        }
        return nullptr;
    }

    void TabStripItemAutomationPeer::Select()
    {
        const auto item = Owner().as<TerminalApp::TabStripItem>();
        THROW_HR_IF(static_cast<HRESULT>(UIA_E_ELEMENTNOTENABLED), !item.IsEnabled());
        const auto strip = get_self<TabStripItem>(item)->ParentStrip();
        const auto display = item.Content().try_as<TerminalApp::TabStripDisplayItem>();
        _SelectTab(strip, display ? display.Tab() : nullptr);
    }

    void TabStripItemAutomationPeer::AddToSelection()
    {
        Select();
    }

    void TabStripItemAutomationPeer::RemoveFromSelection()
    {
        // A tab strip always retains its selection.
    }

    TabStripListViewAutomationPeer::TabStripListViewAutomationPeer(const TerminalApp::TabStripListView& owner) :
        base_type(owner)
    {
    }

    Peers::ItemAutomationPeer TabStripListViewAutomationPeer::OnCreateItemAutomationPeer(const Windows::Foundation::IInspectable& item)
    {
        return winrt::make<TabStripItemDataAutomationPeer>(item, *this);
    }

    TabStripItemDataAutomationPeer::TabStripItemDataAutomationPeer(const Windows::Foundation::IInspectable& item,
                                                                   const Peers::ListViewBaseAutomationPeer& parent) :
        base_type(item, parent)
    {
        _presentationChanged = item.as<TerminalApp::TabStripDisplayItem>().Presentation().PropertyChanged(auto_revoke, [weakThis = get_weak()](auto&&, const auto& args) {
            if (args.PropertyName() == L"Title" || args.PropertyName() == L"ToolTipText")
            {
                if (const auto self = weakThis.get())
                {
                    self->InvalidatePeer();
                }
            }
        });
    }

    Windows::Foundation::IInspectable TabStripItemDataAutomationPeer::GetPatternCore(const Peers::PatternInterface pattern) const
    {
        if (pattern == Peers::PatternInterface::SelectionItem)
        {
            return *this;
        }
        return base_type::GetPatternCore(pattern);
    }

    winrt::hstring TabStripItemDataAutomationPeer::GetClassNameCore() const
    {
        return L"TabStripItem";
    }

    winrt::hstring TabStripItemDataAutomationPeer::GetLocalizedControlTypeCore() const
    {
        return RS_(L"TabStripItem_ControlType");
    }

    Peers::AutomationControlType TabStripItemDataAutomationPeer::GetAutomationControlTypeCore() const
    {
        return Peers::AutomationControlType::TabItem;
    }

    winrt::hstring TabStripItemDataAutomationPeer::GetNameCore() const
    {
        return Item().as<TerminalApp::TabStripDisplayItem>().Presentation().Title();
    }

    winrt::hstring TabStripItemDataAutomationPeer::GetHelpTextCore() const
    {
        return Item().as<TerminalApp::TabStripDisplayItem>().Presentation().ToolTipText();
    }

    TerminalApp::TabStrip TabStripItemDataAutomationPeer::_ParentStrip() const
    {
        for (auto element = ItemsControlAutomationPeer().Owner().as<Windows::UI::Xaml::DependencyObject>();
             element;
             element = Windows::UI::Xaml::Media::VisualTreeHelper::GetParent(element))
        {
            if (const auto strip = element.try_as<TerminalApp::TabStrip>())
            {
                return strip;
            }
        }
        return nullptr;
    }

    int32_t TabStripItemDataAutomationPeer::GetPositionInSetCore() const
    {
        const auto strip = _ParentStrip();
        uint32_t index{};
        return strip && strip.TabItems().IndexOf(Item().as<TerminalApp::TabStripDisplayItem>().Tab(), index) ?
                   gsl::narrow_cast<int32_t>(index + 1) :
                   0;
    }

    int32_t TabStripItemDataAutomationPeer::GetSizeOfSetCore() const
    {
        const auto strip = _ParentStrip();
        return strip ? gsl::narrow_cast<int32_t>(strip.TabItems().Size()) : 0;
    }

    bool TabStripItemDataAutomationPeer::IsSelected() const
    {
        const auto strip = _ParentStrip();
        return strip && strip.SelectedItem() == Item().as<TerminalApp::TabStripDisplayItem>().Tab();
    }

    Provider::IRawElementProviderSimple TabStripItemDataAutomationPeer::SelectionContainer() const
    {
        if (const auto strip = _ParentStrip())
        {
            if (const auto peer = Peers::FrameworkElementAutomationPeer::CreatePeerForElement(strip))
            {
                return ProviderFromPeer(peer);
            }
        }
        return nullptr;
    }

    void TabStripItemDataAutomationPeer::Select()
    {
        _SelectTab(_ParentStrip(), Item().as<TerminalApp::TabStripDisplayItem>().Tab());
    }

    void TabStripItemDataAutomationPeer::AddToSelection()
    {
        Select();
    }

    void TabStripItemDataAutomationPeer::RemoveFromSelection()
    {
        // A tab strip always retains its selection.
    }
}
