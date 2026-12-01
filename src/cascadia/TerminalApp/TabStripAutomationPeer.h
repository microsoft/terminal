// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "TabStripAutomationPeer.g.h"

namespace winrt::TerminalApp::implementation
{
    struct TabStripAutomationPeer : TabStripAutomationPeerT<TabStripAutomationPeer>
    {
        explicit TabStripAutomationPeer(const TerminalApp::TabStrip& owner);

        winrt::hstring GetClassNameCore() const;
        winrt::Windows::UI::Xaml::Automation::Peers::AutomationControlType GetAutomationControlTypeCore() const;
        winrt::hstring GetLocalizedControlTypeCore() const;
        winrt::Windows::UI::Xaml::Automation::Peers::AutomationOrientation GetOrientationCore() const;
    };
}

namespace winrt::TerminalApp::factory_implementation
{
    BASIC_FACTORY(TabStripAutomationPeer);
}
