// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "TabStripAutomationPeer.h"

#include "TabStripAutomationPeer.g.cpp"

namespace winrt::TerminalApp::implementation
{
    TabStripAutomationPeer::TabStripAutomationPeer(const TerminalApp::TabStrip& owner) :
        TabStripAutomationPeerT<TabStripAutomationPeer>(owner)
    {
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
        return winrt::Windows::UI::Xaml::Automation::Peers::AutomationOrientation::Vertical;
    }
}
