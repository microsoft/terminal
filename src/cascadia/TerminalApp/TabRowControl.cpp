// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "TabRowControl.h"

#include "TabRowControl.g.cpp"

using namespace winrt::Windows::ApplicationModel::DataTransfer;

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Windows::UI::Text;

namespace winrt
{
    namespace MUX = Microsoft::UI::Xaml;
    namespace WUX = Windows::UI::Xaml;
}

namespace winrt::TerminalApp::implementation
{
    TabRowControl::TabRowControl()
    {
        InitializeComponent();
        PropertyChanged([weakThis = get_weak()](auto&&, auto&&) {
            if (const auto self = weakThis.get(); self && self->_isVerticalLayout)
            {
                self->_UpdateVerticalLeadingChrome();
            }
        });
    }

    void TabRowControl::_EnsureVerticalChrome()
    {
        if (_verticalChrome)
        {
            return;
        }

        const auto chromeTemplate = Resources().Lookup(box_value(L"VerticalChromeTemplate")).as<WUX::DataTemplate>();
        _verticalChrome = chromeTemplate.LoadContent().as<WUX::Controls::Grid>();
        _verticalToggleButton = _verticalChrome.FindName(L"VerticalToggleButton").as<WUX::Controls::Button>();
        _verticalExpandedChrome = _verticalChrome.FindName(L"VerticalExpandedChrome").as<WUX::Controls::Grid>();
        _verticalLeadingChrome = _verticalChrome.FindName(L"VerticalLeadingChrome").as<WUX::Controls::StackPanel>();
        _verticalNewTabButton = _verticalChrome.FindName(L"VerticalNewTabButton").as<MUX::Controls::SplitButton>();
        const auto dragArea = _verticalChrome.FindName(L"VerticalDragArea").as<WUX::FrameworkElement>();
        TerminalApp::TitlebarControl::SetContentDragArea(_verticalChrome, dragArea);
    }

    void TabRowControl::OnRailCollapseClick(const IInspectable&, const WUX::RoutedEventArgs&)
    {
        RailCollapseRequested.raise(*this, nullptr);
    }

    void TabRowControl::OnNewTabButtonLoaded(const IInspectable& sender, const WUX::RoutedEventArgs&)
    {
        const auto button = sender.as<MUX::Controls::SplitButton>();
        button.ApplyTemplate();
        if (WUX::Media::VisualTreeHelper::GetChildrenCount(button) > 0)
        {
            if (const auto root = WUX::Media::VisualTreeHelper::GetChild(button, 0).try_as<WUX::Controls::Grid>())
            {
                for (const auto name : { L"PrimaryBackgroundGrid", L"SecondaryBackgroundGrid" })
                {
                    if (const auto background = root.FindName(name).try_as<WUX::Controls::Grid>())
                    {
                        background.CornerRadius(button.CornerRadius());
                    }
                }
                if (button == _verticalNewTabButton)
                {
                    if (const auto secondary = root.FindName(L"SecondaryButton").try_as<WUX::Controls::Button>())
                    {
                        secondary.Padding(WUX::Thickness{});
                        secondary.HorizontalContentAlignment(WUX::HorizontalAlignment::Center);
                        if (const auto icon = secondary.Content().try_as<WUX::FrameworkElement>())
                        {
                            icon.HorizontalAlignment(WUX::HorizontalAlignment::Center);
                        }
                    }
                }
            }
        }
    }

    void TabRowControl::SetVerticalLayout(const bool vertical)
    {
        if (_isVerticalLayout == vertical)
        {
            return;
        }
        _EnsureVerticalChrome();
        const auto source = vertical ? HorizontalChromeHeader() : _verticalLeadingChrome;
        const auto destination = vertical ? _verticalLeadingChrome : HorizontalChromeHeader();
        for (const auto& element : { ElevationShieldIcon().as<WUX::UIElement>(), WorkspaceDropdown().as<WUX::UIElement>() })
        {
            uint32_t index{};
            if (source.Children().IndexOf(element, index))
            {
                source.Children().RemoveAt(index);
            }
            destination.Children().Append(element);
        }
        _isVerticalLayout = vertical;
        if (vertical)
        {
            _UpdateVerticalLeadingChrome();
        }
        HorizontalChromeRoot().Visibility(vertical ? WUX::Visibility::Collapsed : WUX::Visibility::Visible);
    }

    MUX::Controls::SplitButton TabRowControl::VerticalNewTabButton()
    {
        _EnsureVerticalChrome();
        return _verticalNewTabButton;
    }

    void TabRowControl::_UpdateVerticalLeadingChrome()
    {
        // The detached TabRow may never receive Loading to initialize x:Bind.
        ElevationShieldIcon().Visibility(ShowElevationShield() ? WUX::Visibility::Visible : WUX::Visibility::Collapsed);
        WorkspaceDropdown().Visibility(ShowWorkspacesButton() ? WUX::Visibility::Visible : WUX::Visibility::Collapsed);
        WorkspaceNameText().Text(WorkspaceName());
        WorkspaceNameText().Visibility(WorkspaceName().empty() ? WUX::Visibility::Collapsed : WUX::Visibility::Visible);
    }

    void TabRowControl::SetVerticalRailState(const bool visible, const bool collapsed, const double width)
    {
        _verticalChrome.Width(width);
        _verticalChrome.Visibility(visible ? WUX::Visibility::Visible : WUX::Visibility::Collapsed);
        _verticalExpandedChrome.Visibility(collapsed ? WUX::Visibility::Collapsed : WUX::Visibility::Visible);
        const auto label = collapsed ? RS_(L"VerticalTabsExpandPane") : RS_(L"VerticalTabsCollapsePane");
        WUX::Automation::AutomationProperties::SetName(_verticalToggleButton, label);
        WUX::Controls::ToolTipService::SetToolTip(_verticalToggleButton, box_value(label));
    }

    // Method Description:
    // - Bound in the Xaml editor to the [+] button.
    // Arguments:
    // <unused>
    void TabRowControl::OnNewTabButtonClick(const IInspectable&, const Controls::SplitButtonClickEventArgs&)
    {
    }

    // Method Description:
    // - Bound in Drag&Drop of the Xaml editor to the [+] button.
    // Arguments:
    // <unused>
    void TabRowControl::OnNewTabButtonDrop(const IInspectable&, const winrt::Windows::UI::Xaml::DragEventArgs&)
    {
    }

    // Method Description:
    // - Bound in Drag-over of the Xaml editor to the [+] button.
    // Allows drop of 'StorageItems' which will be used as StartingDirectory
    // Arguments:
    //  - <unused>
    //  - e: DragEventArgs which hold the items
    void TabRowControl::OnNewTabButtonDragOver(const IInspectable&, const winrt::Windows::UI::Xaml::DragEventArgs& e)
    {
        // We can only handle drag/dropping StorageItems (files).
        // If the format on the clipboard is anything else, returning
        // early here will prevent the drag/drop from doing anything.
        if (!e.DataView().Contains(StandardDataFormats::StorageItems()))
        {
            return;
        }

        // Make sure to set the AcceptedOperation, so that we can later receive the path in the Drop event
        e.AcceptedOperation(DataPackageOperation::Copy);

        const auto modifiers = static_cast<uint32_t>(e.Modifiers());
        if (WI_IsFlagSet(modifiers, static_cast<uint32_t>(DragDrop::DragDropModifiers::Alt)))
        {
            e.DragUIOverride().Caption(RS_(L"DropPathTabSplit/Text"));
        }
        else if (WI_IsFlagSet(modifiers, static_cast<uint32_t>(DragDrop::DragDropModifiers::Shift)))
        {
            e.DragUIOverride().Caption(RS_(L"DropPathTabNewWindow/Text"));
        }
        else
        {
            e.DragUIOverride().Caption(RS_(L"DropPathTabRun/Text"));
        }

        // Sets if the caption is visible
        e.DragUIOverride().IsCaptionVisible(true);
        // Sets if the dragged content is visible
        e.DragUIOverride().IsContentVisible(false);
        // Sets if the glyph is visible
        e.DragUIOverride().IsGlyphVisible(false);
    }
}
