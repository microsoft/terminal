// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include <algorithm>
#include <limits>
#include <optional>
#include <unordered_map>
#include <vector>
#include <winrt/Windows.UI.ViewManagement.h>

#include "TabStrip.g.h"
#include "TabStripDisplayItem.g.h"
#include "TabStripDragStartingEventArgs.g.h"
#include "TabStripItem.g.h"
#include "TabStripListView.g.h"

namespace TerminalAppLocalTests
{
    class TabTests;
}

namespace winrt::TerminalApp::implementation
{
    struct TabStripDragStartingEventArgs : TabStripDragStartingEventArgsT<TabStripDragStartingEventArgs>
    {
        WINRT_PROPERTY(winrt::TerminalApp::Tab, Tab, nullptr);
        WINRT_PROPERTY(winrt::Windows::ApplicationModel::DataTransfer::DataPackage, Data, nullptr);
        WINRT_PROPERTY(bool, Cancel, false);

    public:
        TabStripDragStartingEventArgs(const winrt::TerminalApp::Tab& tab,
                                      const winrt::Windows::ApplicationModel::DataTransfer::DataPackage& data) :
            _Tab{ tab },
            _Data{ data } {}
    };

    struct TabStripDisplayItem : TabStripDisplayItemT<TabStripDisplayItem>
    {
        explicit TabStripDisplayItem(const winrt::TerminalApp::Tab& tab);

        winrt::TerminalApp::Tab Tab() const noexcept { return _tab; }
        WINRT_OBSERVABLE_PROPERTY(winrt::TerminalApp::TabHeaderPresentation, Presentation, PropertyChanged.raise, nullptr);
        WINRT_OBSERVABLE_PROPERTY(winrt::Microsoft::UI::Xaml::Controls::IconSource, IconSource, PropertyChanged.raise, nullptr);
        WINRT_OBSERVABLE_PROPERTY(winrt::Windows::UI::Xaml::Visibility, IconVisibility, PropertyChanged.raise, winrt::Windows::UI::Xaml::Visibility::Collapsed);
        WINRT_OBSERVABLE_PROPERTY(winrt::Windows::UI::Xaml::Visibility, CloseVisibility, PropertyChanged.raise, winrt::Windows::UI::Xaml::Visibility::Collapsed);
        WINRT_OBSERVABLE_PROPERTY(winrt::Windows::UI::Xaml::Visibility, HeaderVisibility, PropertyChanged.raise, winrt::Windows::UI::Xaml::Visibility::Visible);
        WINRT_OBSERVABLE_PROPERTY(winrt::Windows::UI::Xaml::Visibility, CompactProgressVisibility, PropertyChanged.raise, winrt::Windows::UI::Xaml::Visibility::Collapsed);
        WINRT_OBSERVABLE_PROPERTY(winrt::Windows::UI::Xaml::Visibility, CompactBellVisibility, PropertyChanged.raise, winrt::Windows::UI::Xaml::Visibility::Collapsed);
        WINRT_OBSERVABLE_PROPERTY(winrt::Windows::UI::Xaml::Media::Brush, RowBackground, PropertyChanged.raise, nullptr);
        WINRT_OBSERVABLE_PROPERTY(winrt::Windows::UI::Xaml::Media::Brush, RowForeground, PropertyChanged.raise, nullptr);
        WINRT_OBSERVABLE_PROPERTY(winrt::hstring, ToolTipText, PropertyChanged.raise);
        WINRT_OBSERVABLE_PROPERTY(double, ItemWidth, PropertyChanged.raise, std::numeric_limits<double>::quiet_NaN());
        WINRT_OBSERVABLE_PROPERTY(double, ItemMinHeight, PropertyChanged.raise, 40);
        WINRT_OBSERVABLE_PROPERTY(double, CloseButtonWidth, PropertyChanged.raise, 28);
        WINRT_OBSERVABLE_PROPERTY(double, CloseButtonHeight, PropertyChanged.raise, 28);
        WINRT_OBSERVABLE_PROPERTY(double, CloseButtonFontSize, PropertyChanged.raise, 10);
        WINRT_OBSERVABLE_PROPERTY(double, HeaderFontSize, PropertyChanged.raise, 14);
        WINRT_OBSERVABLE_PROPERTY(double, LeadingWidth, PropertyChanged.raise, 28);
        WINRT_OBSERVABLE_PROPERTY(double, LeadingMinWidth, PropertyChanged.raise, 0);
        WINRT_OBSERVABLE_PROPERTY(int32_t, LeadingColumnSpan, PropertyChanged.raise, 1);
        WINRT_OBSERVABLE_PROPERTY(winrt::Windows::UI::Xaml::Thickness, LeadingMargin, PropertyChanged.raise, 6, 0, 10, 0);
        WINRT_OBSERVABLE_PROPERTY(winrt::Windows::UI::Xaml::Thickness, CloseButtonMargin, PropertyChanged.raise, 0, 4, 4, 0);
        WINRT_OBSERVABLE_PROPERTY(winrt::Windows::UI::Xaml::VerticalAlignment, CloseButtonAlignment, PropertyChanged.raise, winrt::Windows::UI::Xaml::VerticalAlignment::Top);
        WINRT_OBSERVABLE_PROPERTY(winrt::Windows::UI::Xaml::CornerRadius, ItemCornerRadius, PropertyChanged.raise, 6, 6, 6, 6);

    public:
        winrt::Windows::UI::Xaml::Controls::IconElement CreateIcon(const winrt::Windows::Foundation::IInspectable& source) const;
        void SetSelected(bool value);
        void SetPointerOver(bool value);
        void SetKeyboardFocused(bool value);
        void SetTabWidthMode(winrt::Microsoft::UI::Xaml::Controls::TabViewWidthMode value);
        void SetCloseButtonOverlayMode(winrt::Microsoft::UI::Xaml::Controls::TabViewCloseButtonOverlayMode value);
        void SetRailCollapsed(bool value);
        void SetOrientation(winrt::Windows::UI::Xaml::Controls::Orientation value);
        void SetTheme(winrt::Windows::UI::Xaml::ElementTheme theme, bool highContrast);
        til::property_changed_event PropertyChanged;
        til::typed_event<TerminalApp::TabStripDisplayItem> PresentationChanged;

    private:
        winrt::TerminalApp::Tab _tab{ nullptr };
        winrt::Microsoft::UI::Xaml::Controls::BitmapIconSource _emptyIconSource;
        winrt::Microsoft::UI::Xaml::Controls::TabViewWidthMode _tabWidthMode{ winrt::Microsoft::UI::Xaml::Controls::TabViewWidthMode::Equal };
        winrt::Microsoft::UI::Xaml::Controls::TabViewCloseButtonOverlayMode _closeButtonOverlayMode{ winrt::Microsoft::UI::Xaml::Controls::TabViewCloseButtonOverlayMode::Always };
        bool _selected{ false };
        bool _pointerOver{ false };
        bool _keyboardFocused{ false };
        bool _railCollapsed{ false };
        bool _isVertical{ true };
        winrt::Windows::UI::Xaml::ElementTheme _theme{ winrt::Windows::UI::Xaml::ElementTheme::Default };
        bool _highContrast{ false };
        winrt::Windows::UI::Xaml::Data::INotifyPropertyChanged::PropertyChanged_revoker _presentationChanged;
        winrt::Windows::UI::Xaml::Data::INotifyPropertyChanged::PropertyChanged_revoker _statusChanged;

        void _UpdateIcon();
        void _UpdateCloseVisibility();
        void _ObserveStatus();
        void _UpdateColors();
        void _UpdateLayoutMetrics();
        bool _IsHorizontalCompact() const noexcept;
    };

    struct TabStripItem : TabStripItemT<TabStripItem>
    {
        TabStripItem() = default;

        TerminalApp::TabStrip ParentStrip() const { return _tabStrip.get(); }
        void ParentStrip(const TerminalApp::TabStrip& strip) { _tabStrip = winrt::make_weak(strip); }
        void ClearPointerState();
        void OnKeyDown(const winrt::Windows::UI::Xaml::Input::KeyRoutedEventArgs& args);
        void OnGotFocus(const winrt::Windows::UI::Xaml::RoutedEventArgs& args);
        void OnLostFocus(const winrt::Windows::UI::Xaml::RoutedEventArgs& args);
        void OnPointerPressed(const winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs& args);
        void OnPointerReleased(const winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs& args);
        void OnPointerCaptureLost(const winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs& args);
        winrt::Windows::UI::Xaml::Automation::Peers::AutomationPeer OnCreateAutomationPeer();

    private:
        winrt::weak_ref<TerminalApp::TabStrip> _tabStrip;
        TerminalApp::Tab _middleClickTab{ nullptr };
        uint32_t _middleClickPointerId{};
    };

    struct TabStripListView : TabStripListViewT<TabStripListView>
    {
        TabStripListView() = default;

        winrt::Windows::UI::Xaml::DependencyObject GetContainerForItemOverride();
        bool IsItemItsOwnContainerOverride(const winrt::Windows::Foundation::IInspectable& item);
        winrt::Windows::UI::Xaml::Automation::Peers::AutomationPeer OnCreateAutomationPeer();
    };

    struct TabStrip : TabStripT<TabStrip>
    {
        TabStrip();
        ~TabStrip();

        winrt::Windows::UI::Xaml::Controls::Orientation Orientation() const noexcept { return _orientation; }
        void Orientation(winrt::Windows::UI::Xaml::Controls::Orientation value);
        winrt::Microsoft::UI::Xaml::Controls::TabViewWidthMode TabWidthMode() const noexcept { return _tabWidthMode; }
        void TabWidthMode(winrt::Microsoft::UI::Xaml::Controls::TabViewWidthMode value);
        winrt::Windows::Foundation::Size MeasureOverride(const winrt::Windows::Foundation::Size& availableSize);
        winrt::Windows::Foundation::Collections::IObservableVector<winrt::Windows::Foundation::IInspectable> TabItems() const { return _tabItems; }
        TerminalApp::Tab SelectedItem();
        void SelectedItem(const TerminalApp::Tab& value);
        int32_t SelectedIndex();
        void SelectedIndex(int32_t value);
        winrt::Windows::UI::Xaml::DependencyObject ContainerFromIndex(int32_t index);
        winrt::Microsoft::UI::Xaml::Controls::TabViewCloseButtonOverlayMode CloseButtonOverlayMode() const noexcept { return _closeButtonOverlayMode; }
        void CloseButtonOverlayMode(winrt::Microsoft::UI::Xaml::Controls::TabViewCloseButtonOverlayMode value);
        void SetNewTabButton(const winrt::Windows::UI::Xaml::Controls::Control& button);
        winrt::TerminalApp::TabHeaderControl HeaderForTab(const TerminalApp::Tab& item, bool realize = false);
        bool IsRailCollapsed() const noexcept { return _isRailCollapsed && _orientation == winrt::Windows::UI::Xaml::Controls::Orientation::Vertical; }
        void IsRailCollapsed(bool value);
        winrt::Windows::UI::Xaml::UIElement TopChromeContent();
        void TopChromeContent(const winrt::Windows::UI::Xaml::UIElement& value);
        void ScrollTabIntoView(const TerminalApp::Tab& item);
        void MoveTabItem(uint32_t from, uint32_t to);
        void RestoreTabOrder(const std::vector<winrt::Windows::Foundation::IInspectable>& items);
        bool IsDragging() const noexcept { return static_cast<bool>(_draggingItem); }
        bool CanDragTabs() const noexcept { return _canDragTabs && !IsRailCollapsed(); }
        void CanDragTabs(bool value);
        bool CanReorderTabs() const noexcept { return _canReorderTabs && !IsRailCollapsed(); }
        void CanReorderTabs(bool value);
        static constexpr double MinimumRailWidth = 180;
        static constexpr double MaximumRailWidth = 480;
        static constexpr double CollapsedRailWidth = 40;
        static constexpr double ClampRailWidth(const double width) noexcept { return std::clamp(width, MinimumRailWidth, MaximumRailWidth); }

        void OnListSelectionChanged(const winrt::Windows::Foundation::IInspectable&, const winrt::Windows::UI::Xaml::Controls::SelectionChangedEventArgs& args);
        void OnContainerContentChanging(const winrt::Windows::UI::Xaml::Controls::ListViewBase&, const winrt::Windows::UI::Xaml::Controls::ContainerContentChangingEventArgs& args);
        void OnRowHeaderLoaded(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::RoutedEventArgs&);
        void OnRowHeaderUnloaded(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::RoutedEventArgs&);
        void OnRowPointerEntered(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs&);
        void OnRowPointerExited(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs&);
        void OnRowDoubleTapped(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::Input::DoubleTappedRoutedEventArgs& args);
        void OnRowTapped(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::Input::TappedRoutedEventArgs& args);
        void OnCloseClick(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::RoutedEventArgs&);
        void OnCompactNewTabClick(const winrt::Windows::Foundation::IInspectable&, const winrt::Windows::UI::Xaml::RoutedEventArgs&);
        void OnCompactMenuClick(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::RoutedEventArgs&);
        void OnChromeKeyDown(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::Input::KeyRoutedEventArgs& args);
        void OnItemsListLoaded(const winrt::Windows::Foundation::IInspectable&, const winrt::Windows::UI::Xaml::RoutedEventArgs&);
        void OnItemsPanelSizeChanged(const winrt::Windows::Foundation::IInspectable&, const winrt::Windows::UI::Xaml::SizeChangedEventArgs&);
        void OnStripPointerEntered(const winrt::Windows::Foundation::IInspectable&, const winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs&);
        void OnStripPointerExited(const winrt::Windows::Foundation::IInspectable&, const winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs&);
        void OnScrollDecreaseClick(const winrt::Windows::Foundation::IInspectable&, const winrt::Windows::UI::Xaml::RoutedEventArgs&);
        void OnScrollIncreaseClick(const winrt::Windows::Foundation::IInspectable&, const winrt::Windows::UI::Xaml::RoutedEventArgs&);
        void OnDragItemsStarting(const winrt::Windows::Foundation::IInspectable&, const winrt::Windows::UI::Xaml::Controls::DragItemsStartingEventArgs& args);
        void OnDragItemsCompleted(const winrt::Windows::UI::Xaml::Controls::ListViewBase&, const winrt::Windows::UI::Xaml::Controls::DragItemsCompletedEventArgs& args);
        void OnListDragOver(const winrt::Windows::Foundation::IInspectable&, const winrt::Windows::UI::Xaml::DragEventArgs& args);
        void OnListDrop(const winrt::Windows::Foundation::IInspectable&, const winrt::Windows::UI::Xaml::DragEventArgs& args);
        winrt::Windows::UI::Xaml::Automation::Peers::AutomationPeer OnCreateAutomationPeer();

        til::typed_event<TerminalApp::TabStrip, winrt::Windows::Foundation::IInspectable> SelectionChanged;
        til::typed_event<TerminalApp::TabStrip, winrt::Windows::Foundation::Collections::IVectorChangedEventArgs> TabItemsChanged;
        til::typed_event<TerminalApp::TabStrip, TerminalApp::Tab> TabCloseRequested;
        til::typed_event<TerminalApp::TabStrip, TerminalApp::Tab> TabRenameRequested;
        til::typed_event<TerminalApp::TabStrip, TerminalApp::Tab> TabFocusRequested;
        til::event<TerminalApp::TabStripTitleChangeRequestedArgs> HeaderTitleChangeRequested;
        til::typed_event<TerminalApp::TabStrip> CompactNewTabRequested;
        til::typed_event<TerminalApp::TabStrip> CompactMenuRequested;
        til::typed_event<TerminalApp::TabStrip, TerminalApp::TabStripDragStartingEventArgs> TabDragStarting;
        til::typed_event<TerminalApp::TabStrip> TabDragCompleted;
        til::typed_event<TerminalApp::TabStrip, winrt::Windows::UI::Xaml::DragEventArgs> TabStripDragOver;
        til::typed_event<TerminalApp::TabStrip, winrt::Windows::UI::Xaml::DragEventArgs> TabStripDrop;
        til::typed_event<TerminalApp::TabStrip, TerminalApp::Tab> TabDroppedOutside;

    private:
        friend class ::TerminalAppLocalTests::TabTests;
        friend struct TabStripItem;
        struct HeaderSubscription
        {
            winrt::weak_ref<TerminalApp::TabHeaderControl> Header;
            winrt::event_token TitleChangeRequested;
            winrt::event_token RenameEnded;
        };

        winrt::Windows::Foundation::Collections::IObservableVector<winrt::Windows::Foundation::IInspectable> _tabItems;
        winrt::Windows::Foundation::Collections::IObservableVector<TerminalApp::TabStripDisplayItem> _displayItems;
        winrt::Windows::Foundation::Collections::IObservableVector<winrt::Windows::Foundation::IInspectable>::VectorChanged_revoker _itemsChanged;
        winrt::Microsoft::UI::Xaml::Controls::TabViewWidthMode _tabWidthMode{ winrt::Microsoft::UI::Xaml::Controls::TabViewWidthMode::Equal };
        winrt::Microsoft::UI::Xaml::Controls::TabViewCloseButtonOverlayMode _closeButtonOverlayMode{ winrt::Microsoft::UI::Xaml::Controls::TabViewCloseButtonOverlayMode::Always };
        winrt::Windows::UI::Xaml::Controls::ScrollViewer _scrollViewer{ nullptr };
        winrt::Windows::UI::Xaml::Controls::ScrollViewer::ViewChanged_revoker _scrollViewChanged;
        winrt::weak_ref<winrt::Windows::UI::Xaml::Controls::Control> _newTabButton;
        winrt::Windows::UI::Xaml::UIElement::KeyDown_revoker _newTabButtonKeyDown;
        std::unordered_map<void*, HeaderSubscription> _headerSubscriptions;
        winrt::Windows::UI::Xaml::Controls::Orientation _orientation{ winrt::Windows::UI::Xaml::Controls::Orientation::Vertical };
        double _horizontalAvailableWidth{ std::numeric_limits<double>::infinity() };
        double _equalTabWidth{ 200 };
        bool _pointerInStrip{ false };
        bool _deferEqualWidthGrowth{ false };
        bool _layoutUpdateQueued{ false };
        bool _bringSelectionIntoView{ false };
        bool _isRailCollapsed{ false };
        bool _movingItems{ false };
        bool _canDragTabs{ false };
        bool _canReorderTabs{ false };
        bool _dragCollectionChanged{ false };
        TerminalApp::Tab _draggingItem{ nullptr };
        winrt::Windows::UI::ViewManagement::AccessibilitySettings _accessibilitySettings;
        winrt::Windows::UI::ViewManagement::AccessibilitySettings::HighContrastChanged_revoker _highContrastChanged;

        void _OnItemsChanged(const winrt::Windows::Foundation::Collections::IObservableVector<winrt::Windows::Foundation::IInspectable>& sender,
                             const winrt::Windows::Foundation::Collections::IVectorChangedEventArgs& args);
        void _OnItemKeyDown(const TerminalApp::TabStripItem& item, const winrt::Windows::UI::Xaml::Input::KeyRoutedEventArgs& args);
        std::optional<bool> _FocusDirection(const winrt::Windows::UI::Xaml::Input::KeyRoutedEventArgs& args) const;
        bool _MoveFocus(const winrt::Windows::UI::Xaml::Controls::Control& current, bool forward);
        bool _FocusTab(uint32_t index, bool closeButton);
        static bool _FocusCloseButton(const winrt::Windows::UI::Xaml::Controls::ListViewItem& item);
        static bool _FocusControl(const winrt::Windows::UI::Xaml::Controls::Control& control);
        TerminalApp::TabStripDisplayItem _CreateDisplayItem(const winrt::Windows::Foundation::IInspectable& item);
        void _OnDisplayItemPresentationChanged(const TerminalApp::TabStripDisplayItem& display, const winrt::Windows::Foundation::IInspectable&);
        void _UpdateContainerAutomation(const winrt::Windows::UI::Xaml::Controls::Primitives::SelectorItem& container, const TerminalApp::TabStripDisplayItem& display);
        void _UpdateAutomationSetInfo();
        void _UnhookHeader(const TerminalApp::TabHeaderControl& header);
        void _RefreshColors();
        void _UpdateDragState();
        void _UpdateOrientation();
        void _UpdateRailState();
        void _UpdateTabWidths(double availableWidth);
        void _QueueLayoutUpdate(bool bringSelectionIntoView = false);
        void _UpdateOverflow();
        void _UpdateScrollButtons();
        void _UpdateContainerLayout(const winrt::Windows::UI::Xaml::Controls::Primitives::SelectorItem& container, const TerminalApp::TabStripDisplayItem& display);
        void _SyncDisplayItems();
        bool _BeginDrag(const TerminalApp::Tab& tab,
                        const winrt::Windows::ApplicationModel::DataTransfer::DataPackage& data);
        void _CompleteDrag(winrt::Windows::ApplicationModel::DataTransfer::DataPackageOperation result, bool canceled = false);
        static TerminalApp::TabStripDisplayItem _DisplayItemFromElement(const winrt::Windows::Foundation::IInspectable& sender);
        static bool _IsInteractiveSource(winrt::Windows::UI::Xaml::DependencyObject source, const winrt::Windows::UI::Xaml::DependencyObject& root);
    };
}

namespace winrt::TerminalApp::factory_implementation
{
    BASIC_FACTORY(TabStrip);
    BASIC_FACTORY(TabStripItem);
    BASIC_FACTORY(TabStripListView);
}
