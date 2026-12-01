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

        _verticalChrome = WUX::Controls::Grid{};
        _verticalChrome.Height(40);
        _verticalChrome.HorizontalAlignment(WUX::HorizontalAlignment::Left);
        WUX::Controls::ColumnDefinition toggleColumn;
        toggleColumn.Width(WUX::GridLengthHelper::FromValueAndType(40, WUX::GridUnitType::Pixel));
        _verticalChrome.ColumnDefinitions().Append(toggleColumn);
        _verticalChrome.ColumnDefinitions().Append(WUX::Controls::ColumnDefinition{});

        _verticalToggleButton = WUX::Controls::Button{};
        _verticalToggleButton.Width(40);
        _verticalToggleButton.Height(40);
        _verticalToggleButton.Padding(WUX::Thickness{});
        _verticalToggleButton.Background(WUX::Media::SolidColorBrush{ Windows::UI::Colors::Transparent() });
        _verticalToggleButton.BorderThickness(WUX::Thickness{});
        WUX::Controls::FontIcon toggleIcon;
        toggleIcon.FontFamily(WUX::Media::FontFamily{ L"Segoe Fluent Icons, Segoe MDL2 Assets" });
        toggleIcon.FontSize(16);
        toggleIcon.Glyph(L"\xE8A5");
        _verticalToggleButton.Content(toggleIcon);
        _verticalToggleButton.Click([weakThis = get_weak()](auto&&, auto&&) {
            if (const auto self = weakThis.get())
            {
                self->RailCollapseRequested.raise(*self, nullptr);
            }
        });
        _verticalChrome.Children().Append(_verticalToggleButton);

        _verticalExpandedChrome = WUX::Controls::Grid{};
        WUX::Controls::Grid::SetColumn(_verticalExpandedChrome, 1);
        for (const auto width : { WUX::GridLengthHelper::Auto(),
                                  WUX::GridLengthHelper::FromValueAndType(1, WUX::GridUnitType::Star),
                                  WUX::GridLengthHelper::Auto() })
        {
            WUX::Controls::ColumnDefinition column;
            column.Width(width);
            _verticalExpandedChrome.ColumnDefinitions().Append(column);
        }
        _verticalLeadingChrome = WUX::Controls::StackPanel{};
        _verticalLeadingChrome.Orientation(WUX::Controls::Orientation::Horizontal);
        _verticalLeadingChrome.VerticalAlignment(WUX::VerticalAlignment::Center);
        _verticalExpandedChrome.Children().Append(_verticalLeadingChrome);

        WUX::Controls::Border dragArea;
        WUX::Controls::Grid::SetColumn(dragArea, 1);
        _verticalExpandedChrome.Children().Append(dragArea);
        TerminalApp::TitlebarControl::SetContentDragArea(_verticalChrome, dragArea);

        _verticalNewTabButton = MUX::Controls::SplitButton{};
        _verticalNewTabButton.Height(24);
        _verticalNewTabButton.Margin(WUX::Thickness{ 0, 4, 4, 4 });
        _verticalNewTabButton.Padding(WUX::Thickness{});
        _verticalNewTabButton.VerticalAlignment(WUX::VerticalAlignment::Center);
        _verticalNewTabButton.AllowDrop(true);
        _verticalNewTabButton.Background(WUX::Media::SolidColorBrush{ Windows::UI::Colors::Transparent() });
        _verticalNewTabButton.BorderThickness(WUX::Thickness{});
        _verticalNewTabButton.Content(box_value(L"\xE710"));
        _verticalNewTabButton.FontFamily(WUX::Media::FontFamily{ L"Segoe Fluent Icons, Segoe MDL2 Assets" });
        _verticalNewTabButton.FontSize(12);
        WUX::Automation::AutomationProperties::SetName(_verticalNewTabButton, WUX::Automation::AutomationProperties::GetName(NewTabButton()));
        WUX::Controls::ToolTipService::SetToolTip(_verticalNewTabButton, box_value(RS_(L"NewTabRun/Text") + L"\n" + RS_(L"NewPaneRun/Text") + L"\n" + RS_(L"NewWindowRun/Text")));
        _verticalNewTabButton.DragOver({ get_weak(), &TabRowControl::OnNewTabButtonDragOver });
        WUX::Controls::Grid::SetColumn(_verticalNewTabButton, 2);
        _verticalExpandedChrome.Children().Append(_verticalNewTabButton);
        _verticalChrome.Children().Append(_verticalExpandedChrome);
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
        TabView().Visibility(vertical ? WUX::Visibility::Collapsed : WUX::Visibility::Visible);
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
