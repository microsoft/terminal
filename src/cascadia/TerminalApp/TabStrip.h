// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include <algorithm>
#include <unordered_map>
#include <vector>
#include <winrt/Windows.UI.ViewManagement.h>

#include "TabStrip.g.h"
#include "TabStripDisplayItem.g.h"
#include "TabStripDragStartingEventArgs.g.h"

namespace TerminalAppLocalTests
{
    class TabTests;
}

namespace winrt::TerminalApp::implementation
{
    struct TabStripDragStartingEventArgs : TabStripDragStartingEventArgsT<TabStripDragStartingEventArgs>
    {
        WINRT_PROPERTY(winrt::Microsoft::UI::Xaml::Controls::TabViewItem, Tab, nullptr);
        WINRT_PROPERTY(winrt::Windows::ApplicationModel::DataTransfer::DataPackage, Data, nullptr);
        WINRT_PROPERTY(bool, Cancel, false);

    public:
        TabStripDragStartingEventArgs(const winrt::Microsoft::UI::Xaml::Controls::TabViewItem& tab,
                                      const winrt::Windows::ApplicationModel::DataTransfer::DataPackage& data) :
            _Tab{ tab },
            _Data{ data } {}
    };

    struct TabStripDisplayItem : TabStripDisplayItemT<TabStripDisplayItem>
    {
        explicit TabStripDisplayItem(const winrt::Microsoft::UI::Xaml::Controls::TabViewItem& tab);
        ~TabStripDisplayItem();

        winrt::Microsoft::UI::Xaml::Controls::TabViewItem Tab() const noexcept { return _tab; }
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

    public:
        winrt::Windows::UI::Xaml::Controls::IconElement CreateIcon(const winrt::Windows::Foundation::IInspectable& source) const;
        void SetSelected(bool value);
        void SetPointerOver(bool value);
        void SetKeyboardFocused(bool value);
        void SetCloseButtonOverlayMode(winrt::Microsoft::UI::Xaml::Controls::TabViewCloseButtonOverlayMode value);
        void SetRailCollapsed(bool value);
        void SetTheme(winrt::Windows::UI::Xaml::ElementTheme theme, bool highContrast);
        til::property_changed_event PropertyChanged;
        til::typed_event<TerminalApp::TabStripDisplayItem> TitleChanged;

    private:
        winrt::Microsoft::UI::Xaml::Controls::TabViewItem _tab{ nullptr };
        winrt::Microsoft::UI::Xaml::Controls::BitmapIconSource _emptyIconSource;
        std::vector<std::pair<winrt::Windows::UI::Xaml::DependencyProperty, int64_t>> _propertyChangedTokens;
        winrt::Microsoft::UI::Xaml::Controls::TabViewCloseButtonOverlayMode _closeButtonOverlayMode{ winrt::Microsoft::UI::Xaml::Controls::TabViewCloseButtonOverlayMode::Always };
        bool _selected{ false };
        bool _pointerOver{ false };
        bool _keyboardFocused{ false };
        bool _railCollapsed{ false };
        winrt::Windows::UI::Xaml::ElementTheme _theme{ winrt::Windows::UI::Xaml::ElementTheme::Default };
        bool _highContrast{ false };
        winrt::Windows::UI::Xaml::Data::INotifyPropertyChanged::PropertyChanged_revoker _headerChanged;
        winrt::Windows::UI::Xaml::Data::INotifyPropertyChanged::PropertyChanged_revoker _presentationChanged;
        winrt::Windows::UI::Xaml::Data::INotifyPropertyChanged::PropertyChanged_revoker _statusChanged;

        void _UpdatePresentation();
        void _UpdateIcon();
        void _UpdateCloseVisibility();
        void _ObserveStatus();
        void _UpdateColors();
    };

    struct TabStrip : TabStripT<TabStrip>
    {
        TabStrip();
        ~TabStrip();

        winrt::Windows::Foundation::Collections::IObservableVector<winrt::Windows::Foundation::IInspectable> TabItems() const { return _tabItems; }
        winrt::Windows::Foundation::IInspectable SelectedItem();
        void SelectedItem(const winrt::Windows::Foundation::IInspectable& value);
        int32_t SelectedIndex();
        void SelectedIndex(int32_t value);
        winrt::Windows::UI::Xaml::DependencyObject ContainerFromIndex(int32_t index);
        winrt::Microsoft::UI::Xaml::Controls::TabViewCloseButtonOverlayMode CloseButtonOverlayMode() const noexcept { return _closeButtonOverlayMode; }
        void CloseButtonOverlayMode(winrt::Microsoft::UI::Xaml::Controls::TabViewCloseButtonOverlayMode value);
        winrt::TerminalApp::TabHeaderControl HeaderForTab(const winrt::Windows::Foundation::IInspectable& item, bool realize = false);
        bool IsRailCollapsed() const noexcept { return _isRailCollapsed; }
        void IsRailCollapsed(bool value);
        winrt::Windows::UI::Xaml::UIElement TopChromeContent();
        void TopChromeContent(const winrt::Windows::UI::Xaml::UIElement& value);
        void ScrollTabIntoView(const winrt::Windows::Foundation::IInspectable& item);
        void MoveTabItem(uint32_t from, uint32_t to);
        void RestoreTabOrder(const std::vector<winrt::Windows::Foundation::IInspectable>& items);
        bool IsDragging() const noexcept { return static_cast<bool>(_draggingItem); }
        bool CanDragTabs() const noexcept { return _canDragTabs && !_isRailCollapsed; }
        void CanDragTabs(bool value);
        bool CanReorderTabs() const noexcept { return _canReorderTabs && !_isRailCollapsed; }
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
        void OnRowGotFocus(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::RoutedEventArgs&);
        void OnRowLostFocus(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::RoutedEventArgs&);
        void OnRowPointerPressed(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs& args);
        void OnRowDoubleTapped(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::Input::DoubleTappedRoutedEventArgs& args);
        void OnRowTapped(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::Input::TappedRoutedEventArgs& args);
        void OnCloseClick(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::RoutedEventArgs&);
        void OnCompactNewTabClick(const winrt::Windows::Foundation::IInspectable&, const winrt::Windows::UI::Xaml::RoutedEventArgs&);
        void OnCompactMenuClick(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::RoutedEventArgs&);
        void OnDragItemsStarting(const winrt::Windows::Foundation::IInspectable&, const winrt::Windows::UI::Xaml::Controls::DragItemsStartingEventArgs& args);
        void OnDragItemsCompleted(const winrt::Windows::UI::Xaml::Controls::ListViewBase&, const winrt::Windows::UI::Xaml::Controls::DragItemsCompletedEventArgs& args);
        void OnListDragOver(const winrt::Windows::Foundation::IInspectable&, const winrt::Windows::UI::Xaml::DragEventArgs& args);
        void OnListDrop(const winrt::Windows::Foundation::IInspectable&, const winrt::Windows::UI::Xaml::DragEventArgs& args);
        winrt::Windows::UI::Xaml::Automation::Peers::AutomationPeer OnCreateAutomationPeer();

        til::typed_event<TerminalApp::TabStrip, winrt::Windows::Foundation::IInspectable> SelectionChanged;
        til::typed_event<TerminalApp::TabStrip, winrt::Windows::Foundation::Collections::IVectorChangedEventArgs> TabItemsChanged;
        til::typed_event<TerminalApp::TabStrip, winrt::Microsoft::UI::Xaml::Controls::TabViewItem> TabCloseRequested;
        til::typed_event<TerminalApp::TabStrip, winrt::Microsoft::UI::Xaml::Controls::TabViewItem> TabRenameRequested;
        til::typed_event<TerminalApp::TabStrip, winrt::Microsoft::UI::Xaml::Controls::TabViewItem> TabFocusRequested;
        til::event<TerminalApp::TabStripTitleChangeRequestedArgs> HeaderTitleChangeRequested;
        til::typed_event<TerminalApp::TabStrip> CompactNewTabRequested;
        til::typed_event<TerminalApp::TabStrip> CompactMenuRequested;
        til::typed_event<TerminalApp::TabStrip, TerminalApp::TabStripDragStartingEventArgs> TabDragStarting;
        til::typed_event<TerminalApp::TabStrip> TabDragCompleted;
        til::typed_event<TerminalApp::TabStrip, winrt::Windows::UI::Xaml::DragEventArgs> TabStripDragOver;
        til::typed_event<TerminalApp::TabStrip, winrt::Windows::UI::Xaml::DragEventArgs> TabStripDrop;
        til::typed_event<TerminalApp::TabStrip, winrt::Microsoft::UI::Xaml::Controls::TabViewItem> TabDroppedOutside;

    private:
        friend class ::TerminalAppLocalTests::TabTests;
        struct HeaderSubscription
        {
            winrt::weak_ref<TerminalApp::TabHeaderControl> Header;
            winrt::event_token TitleChangeRequested;
            winrt::event_token RenameEnded;
        };

        winrt::Windows::Foundation::Collections::IObservableVector<winrt::Windows::Foundation::IInspectable> _tabItems;
        winrt::Windows::Foundation::Collections::IObservableVector<TerminalApp::TabStripDisplayItem> _displayItems;
        winrt::Windows::Foundation::Collections::IObservableVector<winrt::Windows::Foundation::IInspectable>::VectorChanged_revoker _itemsChanged;
        winrt::Microsoft::UI::Xaml::Controls::TabViewCloseButtonOverlayMode _closeButtonOverlayMode{ winrt::Microsoft::UI::Xaml::Controls::TabViewCloseButtonOverlayMode::Always };
        std::unordered_map<void*, HeaderSubscription> _headerSubscriptions;
        bool _isRailCollapsed{ false };
        bool _movingItems{ false };
        bool _canDragTabs{ false };
        bool _canReorderTabs{ false };
        bool _dragCollectionChanged{ false };
        winrt::Microsoft::UI::Xaml::Controls::TabViewItem _draggingItem{ nullptr };
        winrt::Windows::UI::ViewManagement::AccessibilitySettings _accessibilitySettings;
        winrt::Windows::UI::ViewManagement::AccessibilitySettings::HighContrastChanged_revoker _highContrastChanged;

        void _OnItemsChanged(const winrt::Windows::Foundation::Collections::IObservableVector<winrt::Windows::Foundation::IInspectable>& sender,
                             const winrt::Windows::Foundation::Collections::IVectorChangedEventArgs& args);
        void _OnListKeyDown(const winrt::Windows::Foundation::IInspectable&, const winrt::Windows::UI::Xaml::Input::KeyRoutedEventArgs& args);
        TerminalApp::TabStripDisplayItem _CreateDisplayItem(const winrt::Windows::Foundation::IInspectable& item);
        void _OnDisplayItemTitleChanged(const TerminalApp::TabStripDisplayItem& display, const winrt::Windows::Foundation::IInspectable&);
        void _UnhookHeader(const TerminalApp::TabHeaderControl& header);
        void _RefreshColors();
        void _UpdateDragState();
        void _SyncDisplayItems();
        bool _BeginDrag(const winrt::Microsoft::UI::Xaml::Controls::TabViewItem& tab,
                        const winrt::Windows::ApplicationModel::DataTransfer::DataPackage& data);
        void _CompleteDrag(winrt::Windows::ApplicationModel::DataTransfer::DataPackageOperation result);
        static TerminalApp::TabStripDisplayItem _DisplayItemFromElement(const winrt::Windows::Foundation::IInspectable& sender);
        static bool _IsInteractiveSource(winrt::Windows::UI::Xaml::DependencyObject source, const winrt::Windows::UI::Xaml::DependencyObject& root);
    };
}

namespace winrt::TerminalApp::factory_implementation
{
    BASIC_FACTORY(TabStrip);
}
