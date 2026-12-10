// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "TabStrip.h"
#include "TabHeaderControl.h"
#include "TabStripAutomationPeer.h"

#include <cmath>
#include <utility>

#include "TabStrip.g.cpp"
#include "TabStripDisplayItem.g.cpp"
#include "TabStripDragStartingEventArgs.g.cpp"
#include "TabStripItem.g.cpp"
#include "TabStripListView.g.cpp"

using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Foundation::Collections;
using namespace winrt::Windows::ApplicationModel::DataTransfer;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;

namespace winrt::TerminalApp::implementation
{
    namespace MUX = winrt::Microsoft::UI::Xaml::Controls;
    namespace WUX = winrt::Windows::UI::Xaml;

    namespace
    {
        constexpr Thickness HorizontalTabMargin{ 1, 0, 1, 0 };
        constexpr double TabScrollAmount = 50;

        bool _IsUnmodifiedKey()
        {
            const auto window = Windows::UI::Core::CoreWindow::GetForCurrentThread();
            if (!window)
            {
                return false;
            }
            for (const auto key : { Windows::System::VirtualKey::Control, Windows::System::VirtualKey::Menu, Windows::System::VirtualKey::Shift, Windows::System::VirtualKey::LeftWindows, Windows::System::VirtualKey::RightWindows })
            {
                if (WI_IsFlagSet(window.GetKeyState(key), Windows::UI::Core::CoreVirtualKeyStates::Down))
                {
                    return false;
                }
            }
            return true;
        }

        double _LookupMetric(const ResourceDictionary& resources, const wchar_t* key, const double fallback)
        {
            const auto resource = resources.TryLookup(box_value(hstring{ key }));
            return resource ? unbox_value<double>(resource) : fallback;
        }

        ScrollViewer _FindScrollViewer(const DependencyObject& element)
        {
            if (const auto viewer = element.try_as<ScrollViewer>())
            {
                return viewer;
            }
            const auto count = Media::VisualTreeHelper::GetChildrenCount(element);
            for (int32_t i = 0; i < count; ++i)
            {
                if (const auto viewer = _FindScrollViewer(Media::VisualTreeHelper::GetChild(element, i)))
                {
                    return viewer;
                }
            }
            return nullptr;
        }
    }

    TabStripDisplayItem::TabStripDisplayItem(const TerminalApp::Tab& tab) :
        _tab{ tab }
    {
        THROW_HR_IF(E_INVALIDARG, !tab);
        Presentation(tab.Presentation());
        _presentationChanged = Presentation().PropertyChanged(auto_revoke, [weakThis = get_weak()](auto&&, const Data::PropertyChangedEventArgs& args) {
            if (const auto self = weakThis.get())
            {
                if (args.PropertyName() == L"TabStatus")
                {
                    self->_ObserveStatus();
                }
                else if (args.PropertyName() == L"Title")
                {
                    self->PresentationChanged.raise(*self, nullptr);
                }
                else if (args.PropertyName() == L"IconSource")
                {
                    self->_UpdateIcon();
                }
                else if (args.PropertyName() == L"IsClosable")
                {
                    self->_UpdateCloseVisibility();
                }
                else if (args.PropertyName() == L"ToolTipText")
                {
                    self->ToolTipText(self->Presentation().ToolTipText());
                    self->PresentationChanged.raise(*self, nullptr);
                }
                else if (args.PropertyName() == L"ContextFlyout")
                {
                    self->PresentationChanged.raise(*self, nullptr);
                }
                else if (args.PropertyName() == L"Background")
                {
                    self->_UpdateColors();
                }
            }
        });
        _ObserveStatus();
        _UpdateCloseVisibility();
        _UpdateColors();
        ToolTipText(Presentation().ToolTipText());
    }

    void TabStripDisplayItem::_ObserveStatus()
    {
        _statusChanged.revoke();
        if (const auto status = Presentation().TabStatus())
        {
            _statusChanged = status.PropertyChanged(auto_revoke, [weakThis = get_weak()](auto&&, auto&&) {
                if (const auto self = weakThis.get())
                {
                    self->_UpdateIcon();
                }
            });
        }
        _UpdateIcon();
    }

    void TabStripDisplayItem::_UpdateIcon()
    {
        const auto source = Presentation().IconSource();
        IconSource(source ? source : _emptyIconSource);
        const auto status = Presentation().TabStatus();
        const auto iconOnly = _railCollapsed || _IsHorizontalCompact();
        const auto bell = iconOnly && status && status.BellIndicator();
        const auto progress = iconOnly && status && !bell && status.IsProgressRingActive();
        IconVisibility(source && !bell && !progress ? Visibility::Visible : Visibility::Collapsed);
        CompactBellVisibility(bell ? Visibility::Visible : Visibility::Collapsed);
        CompactProgressVisibility(progress ? Visibility::Visible : Visibility::Collapsed);
    }

    IconElement TabStripDisplayItem::CreateIcon(const IInspectable& source) const
    {
        const auto iconSource = source.try_as<MUX::IconSource>();
        THROW_HR_IF(E_INVALIDARG, !iconSource);
        auto icon = iconSource.CreateIconElement();
        THROW_HR_IF(E_UNEXPECTED, !icon);
        icon.Width(16);
        icon.Height(16);
        return icon;
    }

    void TabStripDisplayItem::SetSelected(const bool value)
    {
        _selected = value;
        _UpdateLayoutMetrics();
        _UpdateIcon();
        _UpdateCloseVisibility();
        _UpdateColors();
    }

    void TabStripDisplayItem::SetPointerOver(const bool value)
    {
        _pointerOver = value;
        _UpdateCloseVisibility();
        _UpdateColors();
    }

    void TabStripDisplayItem::SetKeyboardFocused(const bool value)
    {
        _keyboardFocused = value;
        _UpdateCloseVisibility();
    }

    void TabStripDisplayItem::SetTheme(const ElementTheme theme, const bool highContrast)
    {
        _theme = theme;
        _highContrast = highContrast;
        _UpdateColors();
    }

    void TabStripDisplayItem::_UpdateColors()
    {
        const auto dictionaries = Presentation().ColorResources().ThemeDictionaries();
        const auto key = box_value(_highContrast ? L"HighContrast" : _theme == ElementTheme::Light ? L"Light" :
                                                                                                     L"Dark");
        const auto palette = dictionaries.HasKey(key) ? dictionaries.Lookup(key).try_as<ResourceDictionary>() : nullptr;
        auto background = Presentation().Background();
        Media::Brush foreground{ nullptr };
        if (palette)
        {
            const auto backgroundKey = box_value(_selected ? L"TabViewItemHeaderBackgroundSelected" : L"TabViewItemHeaderBackgroundPointerOver");
            if ((_selected || _pointerOver) && palette.HasKey(backgroundKey))
            {
                background = palette.Lookup(backgroundKey).as<Media::Brush>();
            }
            const auto foregroundKey = box_value(_selected    ? L"TabViewItemHeaderForegroundSelected" :
                                                 _pointerOver ? L"TabViewItemHeaderForegroundPointerOver" :
                                                                L"TabViewItemHeaderForeground");
            if (palette.HasKey(foregroundKey))
            {
                foreground = palette.Lookup(foregroundKey).as<Media::Brush>();
            }
        }
        RowBackground(background);
        RowForeground(foreground);
    }

    void TabStripDisplayItem::SetCloseButtonOverlayMode(const MUX::TabViewCloseButtonOverlayMode value)
    {
        _closeButtonOverlayMode = value;
        _UpdateCloseVisibility();
    }

    void TabStripDisplayItem::_UpdateCloseVisibility()
    {
        const auto alwaysVisible = _closeButtonOverlayMode == MUX::TabViewCloseButtonOverlayMode::Always ||
                                   (!_isVertical && _closeButtonOverlayMode == MUX::TabViewCloseButtonOverlayMode::Auto);
        const auto visibleOnSelection = _selected &&
                                        (!_isVertical || _closeButtonOverlayMode == MUX::TabViewCloseButtonOverlayMode::Auto);
        const auto visible = !_railCollapsed && Presentation().IsClosable() &&
                             (alwaysVisible || _pointerOver || _keyboardFocused || visibleOnSelection);
        CloseVisibility(visible ? Visibility::Visible : Visibility::Collapsed);
    }

    void TabStripDisplayItem::SetTabWidthMode(const MUX::TabViewWidthMode value)
    {
        _tabWidthMode = value;
        _UpdateLayoutMetrics();
        _UpdateIcon();
        _UpdateCloseVisibility();
    }

    void TabStripDisplayItem::SetRailCollapsed(const bool value)
    {
        _railCollapsed = value;
        _UpdateLayoutMetrics();
        _UpdateIcon();
        _UpdateCloseVisibility();
    }

    void TabStripDisplayItem::SetOrientation(const WUX::Controls::Orientation value)
    {
        const auto vertical = value == WUX::Controls::Orientation::Vertical;
        const auto resources = Application::Current().Resources();
        const auto metric = [&resources](const wchar_t* key, const double fallback) {
            return _LookupMetric(resources, key, fallback);
        };
        _isVertical = vertical;
        if (!std::isnan(ItemWidth()))
        {
            ItemWidth(std::numeric_limits<double>::quiet_NaN());
        }
        CloseButtonWidth(vertical ? 28 : metric(L"TabViewItemHeaderCloseButtonWidth", 32));
        CloseButtonHeight(vertical ? 28 : metric(L"TabViewItemHeaderCloseButtonHeight", 24));
        CloseButtonFontSize(vertical ? 10 : metric(L"TabViewItemHeaderCloseFontSize", 12));
        HeaderFontSize(vertical ? metric(L"ControlContentThemeFontSize", 14) : metric(L"TabViewItemHeaderFontSize", 12));
        LeadingWidth(vertical ? 28 : metric(L"TabViewItemHeaderIconSize", 16));
        CloseButtonMargin(vertical ? Thickness{ 0, 4, 4, 0 } : Thickness{ 4, 0, 4, 0 });
        CloseButtonAlignment(vertical ? WUX::VerticalAlignment::Top : WUX::VerticalAlignment::Center);
        if (vertical)
        {
            ItemCornerRadius(CornerRadius{ 6, 6, 6, 6 });
        }
        else
        {
            const auto resource = resources.TryLookup(box_value(L"OverlayCornerRadius"));
            const auto radius = resource ? unbox_value<CornerRadius>(resource) : CornerRadius{ 8, 8, 8, 8 };
            ItemCornerRadius(CornerRadius{ radius.TopLeft, radius.TopRight, 0, 0 });
        }
        _UpdateLayoutMetrics();
        _UpdateIcon();
        _UpdateCloseVisibility();
    }

    bool TabStripDisplayItem::_IsHorizontalCompact() const noexcept
    {
        return !_isVertical && !_selected && _tabWidthMode == MUX::TabViewWidthMode::Compact;
    }

    void TabStripDisplayItem::_UpdateLayoutMetrics()
    {
        const auto compact = _IsHorizontalCompact();
        const auto iconOnly = _railCollapsed || compact;
        ItemMinHeight(_isVertical && !_railCollapsed ? 40 : 32);
        HeaderVisibility(iconOnly ? Visibility::Collapsed : Visibility::Visible);
        LeadingColumnSpan(_railCollapsed ? 3 : 1);
        LeadingMargin(_railCollapsed ? Thickness{} : compact ? Thickness{ 8, 0, 4, 0 } :
                                                 _isVertical ? Thickness{ 6, 0, 10, 0 } :
                                                               Thickness{ 8, 0, 10, 0 });
        const auto margin = LeadingMargin();
        LeadingMinWidth(compact ? LeadingWidth() + margin.Left + margin.Right : 0);
    }

    void TabStripItem::ClearPointerState()
    {
        _middleClickTab = nullptr;
        ReleasePointerCaptures();
    }

    void TabStripItem::OnKeyDown(const Input::KeyRoutedEventArgs& args)
    {
        if (const auto strip = _tabStrip.get())
        {
            get_self<TabStrip>(strip)->_OnItemKeyDown(*this, args);
        }
        if (!args.Handled())
        {
            base_type::OnKeyDown(args);
        }
    }

    void TabStripItem::OnGotFocus(const RoutedEventArgs& args)
    {
        base_type::OnGotFocus(args);
        if (const auto display = Content().try_as<TerminalApp::TabStripDisplayItem>())
        {
            get_self<TabStripDisplayItem>(display)->SetKeyboardFocused(true);
        }
    }

    void TabStripItem::OnLostFocus(const RoutedEventArgs& args)
    {
        base_type::OnLostFocus(args);
        bool focusWithin = false;
        const auto root = XamlRoot();
        for (auto element = root ? Input::FocusManager::GetFocusedElement(root).try_as<DependencyObject>() : nullptr;
             element;
             element = Media::VisualTreeHelper::GetParent(element))
        {
            if (element == *this)
            {
                focusWithin = true;
                break;
            }
        }
        if (const auto display = Content().try_as<TerminalApp::TabStripDisplayItem>())
        {
            get_self<TabStripDisplayItem>(display)->SetKeyboardFocused(focusWithin);
        }
    }

    void TabStripItem::OnPointerPressed(const Input::PointerRoutedEventArgs& args)
    {
        if (!args.Handled() && !TabStrip::_IsInteractiveSource(args.OriginalSource().try_as<DependencyObject>(), *this))
        {
            const auto point = args.GetCurrentPoint(*this);
            if (point.Properties().PointerUpdateKind() == Windows::UI::Input::PointerUpdateKind::MiddleButtonPressed)
            {
                if (const auto display = Content().try_as<TerminalApp::TabStripDisplayItem>(); display && CapturePointer(args.Pointer()))
                {
                    _middleClickTab = display.Tab();
                    _middleClickPointerId = args.Pointer().PointerId();
                    args.Handled(true);
                    return;
                }
            }
            if (IsSelected() && point.Properties().IsLeftButtonPressed())
            {
                const auto window = Windows::UI::Core::CoreWindow::GetForCurrentThread();
                if (window && WI_IsFlagSet(window.GetKeyState(Windows::System::VirtualKey::Control), Windows::UI::Core::CoreVirtualKeyStates::Down))
                {
                    return;
                }
            }
        }
        base_type::OnPointerPressed(args);
    }

    void TabStripItem::OnPointerReleased(const Input::PointerRoutedEventArgs& args)
    {
        if (_middleClickTab && args.Pointer().PointerId() == _middleClickPointerId &&
            args.GetCurrentPoint(*this).Properties().PointerUpdateKind() == Windows::UI::Input::PointerUpdateKind::MiddleButtonReleased)
        {
            const auto tab = std::exchange(_middleClickTab, nullptr);
            const auto point = args.GetCurrentPoint(*this).Position();
            ReleasePointerCapture(args.Pointer());
            args.Handled(true);
            const auto display = Content().try_as<TerminalApp::TabStripDisplayItem>();
            const auto strip = _tabStrip.get();
            uint32_t index{};
            if (strip && display && display.Tab() == tab && strip.TabItems().IndexOf(tab, index) &&
                point.X >= 0 && point.Y >= 0 && point.X < ActualWidth() && point.Y < ActualHeight())
            {
                // Middle click still works when the theme hides close buttons.
                get_self<TabStrip>(strip)->TabCloseRequested.raise(strip, tab);
            }
            return;
        }
        base_type::OnPointerReleased(args);
    }

    void TabStripItem::OnPointerCaptureLost(const Input::PointerRoutedEventArgs& args)
    {
        _middleClickTab = nullptr;
        base_type::OnPointerCaptureLost(args);
    }

    Automation::Peers::AutomationPeer TabStripItem::OnCreateAutomationPeer()
    {
        return winrt::make<TabStripItemAutomationPeer>(*this);
    }

    DependencyObject TabStripListView::GetContainerForItemOverride()
    {
        return winrt::make<TabStripItem>();
    }

    bool TabStripListView::IsItemItsOwnContainerOverride(const IInspectable& item)
    {
        return static_cast<bool>(item.try_as<TerminalApp::TabStripItem>());
    }

    Automation::Peers::AutomationPeer TabStripListView::OnCreateAutomationPeer()
    {
        return winrt::make<TabStripListViewAutomationPeer>(*this);
    }

    TabStrip::TabStrip() :
        _tabItems{ single_threaded_observable_vector<IInspectable>() },
        _displayItems{ single_threaded_observable_vector<TerminalApp::TabStripDisplayItem>() }
    {
        InitializeComponent();
        _UpdateOrientation();
        ItemsList().ItemsSource(_displayItems);
        _itemsChanged = _tabItems.VectorChanged(auto_revoke, { get_weak(), &TabStrip::_OnItemsChanged });
        ActualThemeChanged([weakThis = get_weak()](auto&&, auto&&) {
            if (const auto self = weakThis.get())
            {
                self->_RefreshColors();
            }
        });
        _highContrastChanged = _accessibilitySettings.HighContrastChanged(auto_revoke, [weakThis = get_weak(), dispatcher = Dispatcher()](auto&&, auto&&) {
            try
            {
                dispatcher.RunAsync(Windows::UI::Core::CoreDispatcherPriority::Normal, [weakThis]() {
                    if (const auto self = weakThis.get())
                    {
                        self->_RefreshColors();
                    }
                });
            }
            CATCH_LOG();
        });
    }

    TabStrip::~TabStrip()
    {
        for (const auto& [_, subscription] : _headerSubscriptions)
        {
            if (const auto header = subscription.Header.get())
            {
                try
                {
                    header.TitleChangeRequested(subscription.TitleChangeRequested);
                    header.RenameEnded(subscription.RenameEnded);
                }
                CATCH_LOG();
            }
        }
    }

    void TabStrip::_RefreshColors()
    {
        for (const auto& display : _displayItems)
        {
            get_self<TabStripDisplayItem>(display)->SetTheme(ActualTheme(), _accessibilitySettings.HighContrast());
        }
    }

    void TabStrip::Orientation(const WUX::Controls::Orientation value)
    {
        if (_orientation != value)
        {
            const auto peer = Automation::Peers::FrameworkElementAutomationPeer::FromElement(*this);
            const auto previousOrientation = peer ? peer.GetOrientation() : Automation::Peers::AutomationOrientation::None;
            _orientation = value;
            _UpdateOrientation();
            if (peer)
            {
                peer.RaisePropertyChangedEvent(Automation::AutomationElementIdentifiers::OrientationProperty(),
                                               box_value(previousOrientation),
                                               box_value(peer.GetOrientation()));
            }
        }
    }

    void TabStrip::TabWidthMode(const MUX::TabViewWidthMode value)
    {
        if (_tabWidthMode == value)
        {
            return;
        }
        _tabWidthMode = value;
        _deferEqualWidthGrowth = false;
        for (const auto& display : _displayItems)
        {
            get_self<TabStripDisplayItem>(display)->SetTabWidthMode(value);
        }
        InvalidateMeasure();
        _QueueLayoutUpdate(true);
    }

    Size TabStrip::MeasureOverride(const Size& availableSize)
    {
        if (_orientation == WUX::Controls::Orientation::Horizontal)
        {
            const auto changed = _horizontalAvailableWidth != availableSize.Width;
            _horizontalAvailableWidth = availableSize.Width;
            _UpdateTabWidths(_horizontalAvailableWidth);
            if (changed)
            {
                _QueueLayoutUpdate(true);
            }
        }
        return base_type::MeasureOverride(availableSize);
    }

    void TabStrip::_UpdateTabWidths(const double availableWidth)
    {
        auto width = std::numeric_limits<double>::quiet_NaN();
        const auto count = _tabItems.Size();
        if (_tabWidthMode == MUX::TabViewWidthMode::Equal && count > 0)
        {
            const auto resources = Application::Current().Resources();
            const auto minimum = _LookupMetric(resources, L"TabViewItemMinWidth", 48);
            const auto maximum = _LookupMetric(resources, L"TabViewItemMaxWidth", 200);
            const auto margin = HorizontalTabMargin.Left + HorizontalTabMargin.Right;
            width = std::clamp(availableWidth / count - margin, minimum, maximum);
            if (_deferEqualWidthGrowth)
            {
                width = std::min(width, _equalTabWidth);
            }
            _equalTabWidth = width;
        }
        for (const auto& display : _displayItems)
        {
            const auto impl = get_self<TabStripDisplayItem>(display);
            // NaN denotes Auto; writing it again would invalidate measure on every pass.
            if (std::isnan(width) ? !std::isnan(impl->ItemWidth()) : impl->ItemWidth() != width)
            {
                impl->ItemWidth(width);
            }
        }
    }

    void TabStrip::_QueueLayoutUpdate(const bool bringSelectionIntoView)
    {
        _bringSelectionIntoView = _bringSelectionIntoView || bringSelectionIntoView;
        if (_layoutUpdateQueued)
        {
            return;
        }
        _layoutUpdateQueued = true;
        Dispatcher().RunAsync(Windows::UI::Core::CoreDispatcherPriority::Low, [weakThis = get_weak()]() {
            try
            {
                if (const auto self = weakThis.get())
                {
                    self->_layoutUpdateQueued = false;
                    self->_UpdateOverflow();
                    const auto bringSelection = std::exchange(self->_bringSelectionIntoView, false);
                    if (bringSelection && self->_orientation == WUX::Controls::Orientation::Horizontal)
                    {
                        if (const auto selected = self->SelectedItem())
                        {
                            self->ScrollTabIntoView(selected);
                        }
                    }
                }
            }
            CATCH_LOG();
        });
    }

    void TabStrip::_UpdateOverflow()
    {
        const auto overflow = _orientation == WUX::Controls::Orientation::Horizontal && _scrollViewer &&
                              std::isfinite(_horizontalAvailableWidth) &&
                              _scrollViewer.ExtentWidth() > _horizontalAvailableWidth + 1;
        const auto visibility = overflow ? Visibility::Visible : Visibility::Collapsed;
        ScrollDecreaseContainer().Visibility(visibility);
        ScrollIncreaseContainer().Visibility(visibility);
        _UpdateScrollButtons();
    }

    void TabStrip::_UpdateScrollButtons()
    {
        const auto offset = _scrollViewer ? _scrollViewer.HorizontalOffset() : 0;
        const auto maximum = _scrollViewer ? _scrollViewer.ScrollableWidth() : 0;
        ScrollDecreaseButton().IsEnabled(offset > 0.1);
        ScrollIncreaseButton().IsEnabled(offset < maximum - 0.1);
    }

    void TabStrip::OnItemsListLoaded(const IInspectable&, const RoutedEventArgs&)
    {
        ItemsList().ApplyTemplate();
        _scrollViewChanged.revoke();
        _scrollViewer = _FindScrollViewer(ItemsList());
        THROW_HR_IF(E_UNEXPECTED, !_scrollViewer);
        _scrollViewChanged = _scrollViewer.ViewChanged(auto_revoke, [weakThis = get_weak()](auto&&, auto&&) {
            if (const auto self = weakThis.get())
            {
                self->_UpdateScrollButtons();
            }
        });
        _QueueLayoutUpdate(true);
    }

    void TabStrip::OnItemsPanelSizeChanged(const IInspectable&, const SizeChangedEventArgs&)
    {
        _QueueLayoutUpdate();
    }

    void TabStrip::OnStripPointerEntered(const IInspectable&, const Input::PointerRoutedEventArgs&)
    {
        _pointerInStrip = true;
    }

    void TabStrip::OnStripPointerExited(const IInspectable&, const Input::PointerRoutedEventArgs&)
    {
        _pointerInStrip = false;
        if (_deferEqualWidthGrowth)
        {
            _deferEqualWidthGrowth = false;
            InvalidateMeasure();
            _QueueLayoutUpdate();
        }
    }

    void TabStrip::OnScrollDecreaseClick(const IInspectable&, const RoutedEventArgs&)
    {
        if (_scrollViewer)
        {
            _scrollViewer.ChangeView(std::max(0.0, _scrollViewer.HorizontalOffset() - TabScrollAmount), nullptr, nullptr);
        }
    }

    void TabStrip::OnScrollIncreaseClick(const IInspectable&, const RoutedEventArgs&)
    {
        if (_scrollViewer)
        {
            _scrollViewer.ChangeView(std::min(_scrollViewer.ScrollableWidth(), _scrollViewer.HorizontalOffset() + TabScrollAmount), nullptr, nullptr);
        }
    }

    void TabStrip::_UpdateOrientation()
    {
        _deferEqualWidthGrowth = false;
        const auto vertical = _orientation == WUX::Controls::Orientation::Vertical;
        ItemsList().ItemsPanel(Resources().Lookup(box_value(vertical ? L"VerticalTabItemsPanel" : L"HorizontalTabItemsPanel")).as<ItemsPanelTemplate>());
        ScrollViewer::SetHorizontalScrollBarVisibility(ItemsList(), vertical ? ScrollBarVisibility::Disabled : ScrollBarVisibility::Hidden);
        ScrollViewer::SetVerticalScrollBarVisibility(ItemsList(), vertical ? ScrollBarVisibility::Auto : ScrollBarVisibility::Disabled);
        ScrollViewer::SetHorizontalScrollMode(ItemsList(), vertical ? ScrollMode::Disabled : ScrollMode::Enabled);
        ScrollViewer::SetVerticalScrollMode(ItemsList(), vertical ? ScrollMode::Enabled : ScrollMode::Disabled);
        MinHeight(vertical ? 0 : 32);
        for (const auto& display : _displayItems)
        {
            get_self<TabStripDisplayItem>(display)->SetOrientation(_orientation);
            if (const auto container = ItemsList().ContainerFromItem(display).try_as<Primitives::SelectorItem>())
            {
                _UpdateContainerLayout(container, display);
            }
        }
        _UpdateRailState();
        _UpdateOverflow();
        InvalidateMeasure();
        _QueueLayoutUpdate(true);
    }

    void TabStrip::_UpdateRailState()
    {
        const auto collapsed = IsRailCollapsed();
        MinWidth(_orientation == WUX::Controls::Orientation::Vertical ? (collapsed ? CollapsedRailWidth : MinimumRailWidth) : 0);
        CompactToolbar().Visibility(collapsed ? Visibility::Visible : Visibility::Collapsed);
        for (const auto& display : _displayItems)
        {
            get_self<TabStripDisplayItem>(display)->SetRailCollapsed(collapsed);
        }
        _UpdateDragState();
    }

    TerminalApp::Tab TabStrip::SelectedItem()
    {
        const auto display = ItemsList().SelectedItem().try_as<TerminalApp::TabStripDisplayItem>();
        return display ? display.Tab() : nullptr;
    }

    void TabStrip::SelectedItem(const TerminalApp::Tab& value)
    {
        if (!value)
        {
            ItemsList().SelectedItem(nullptr);
            return;
        }
        uint32_t index{};
        THROW_HR_IF(E_INVALIDARG, !_tabItems.IndexOf(value, index));
        ItemsList().SelectedItem(_displayItems.GetAt(index));
    }

    int32_t TabStrip::SelectedIndex()
    {
        return ItemsList().SelectedIndex();
    }

    void TabStrip::SelectedIndex(const int32_t value)
    {
        THROW_HR_IF(E_BOUNDS, value < -1 || value >= gsl::narrow_cast<int32_t>(_tabItems.Size()));
        ItemsList().SelectedIndex(value);
    }

    DependencyObject TabStrip::ContainerFromIndex(const int32_t index)
    {
        return ItemsList().ContainerFromIndex(index);
    }

    void TabStrip::CloseButtonOverlayMode(const MUX::TabViewCloseButtonOverlayMode value)
    {
        _closeButtonOverlayMode = value;
        for (const auto& display : _displayItems)
        {
            get_self<TabStripDisplayItem>(display)->SetCloseButtonOverlayMode(value);
        }
    }

    void TabStrip::SetNewTabButton(const Control& button)
    {
        _newTabButtonKeyDown.revoke();
        _newTabButton = winrt::make_weak(button);
        _newTabButtonKeyDown = button.KeyDown(auto_revoke, { get_weak(), &TabStrip::OnChromeKeyDown });
    }

    void TabStrip::IsRailCollapsed(const bool value)
    {
        if (_isRailCollapsed == value)
        {
            return;
        }
        _isRailCollapsed = value;
        _UpdateRailState();
    }

    UIElement TabStrip::TopChromeContent()
    {
        return TopChromePresenter().Content().try_as<UIElement>();
    }

    void TabStrip::TopChromeContent(const UIElement& value)
    {
        TopChromePresenter().Content(value);
    }

    void TabStrip::ScrollTabIntoView(const TerminalApp::Tab& item)
    {
        // Let insertion layout realize the row before requesting visibility.
        Dispatcher().RunAsync(Windows::UI::Core::CoreDispatcherPriority::Low, [weakThis = get_weak(), item]() {
            try
            {
                if (const auto self = weakThis.get(); self && self->SelectedItem() == item)
                {
                    uint32_t index{};
                    if (self->_tabItems.IndexOf(item, index))
                    {
                        const auto list = self->ItemsList();
                        const auto display = self->_displayItems.GetAt(index);
                        if (const auto container = list.ContainerFromItem(display).try_as<UIElement>())
                        {
                            container.StartBringIntoView();
                        }
                        else
                        {
                            list.ScrollIntoView(display);
                        }
                    }
                }
            }
            CATCH_LOG();
        });
    }

    void TabStrip::MoveTabItem(const uint32_t from, const uint32_t to)
    {
        if (_draggingItem)
        {
            _dragCollectionChanged = true;
            _SyncDisplayItems();
        }
        const auto item = _tabItems.GetAt(from);
        const auto display = _displayItems.GetAt(from);
        const auto selection = SelectedItem();
        _movingItems = true;
        auto restore = wil::scope_exit([&]() { _movingItems = false; });
        _tabItems.RemoveAt(from);
        _tabItems.InsertAt(to, item);
        _displayItems.RemoveAt(from);
        _displayItems.InsertAt(to, display);
        SelectedItem(selection);
        _UpdateAutomationSetInfo();
    }

    void TabStrip::RestoreTabOrder(const std::vector<IInspectable>& items)
    {
        _movingItems = true;
        auto restore = wil::scope_exit([&]() { _movingItems = false; });
        _tabItems.ReplaceAll(items);
        _SyncDisplayItems();
    }

    void TabStrip::CanDragTabs(const bool value)
    {
        _canDragTabs = value;
        _UpdateDragState();
    }

    void TabStrip::CanReorderTabs(const bool value)
    {
        _canReorderTabs = value;
        _UpdateDragState();
    }

    void TabStrip::_UpdateDragState()
    {
        ItemsList().CanDragItems(CanDragTabs());
        ItemsList().CanReorderItems(CanReorderTabs());
        ItemsList().AllowDrop(CanReorderTabs());
        ItemsList().ReorderMode(CanReorderTabs() ? ListViewReorderMode::Enabled : ListViewReorderMode::Disabled);
    }

    void TabStrip::_SyncDisplayItems()
    {
        const auto selected = SelectedItem();
        std::unordered_map<void*, TerminalApp::TabStripDisplayItem> existing;
        for (const auto& display : _displayItems)
        {
            existing.emplace(get_abi(display.Tab()), display);
        }
        std::vector<TerminalApp::TabStripDisplayItem> items;
        items.reserve(_tabItems.Size());
        for (const auto& item : _tabItems)
        {
            const auto tab = item.as<TerminalApp::Tab>();
            const auto found = existing.find(get_abi(tab));
            items.emplace_back(found != existing.end() ? found->second : _CreateDisplayItem(item));
        }
        _displayItems.ReplaceAll(items);
        uint32_t index{};
        SelectedItem(selected && _tabItems.IndexOf(selected, index) ? selected : nullptr);
        _UpdateAutomationSetInfo();
    }

    TerminalApp::TabHeaderControl TabStrip::HeaderForTab(const TerminalApp::Tab& item, const bool realize)
    {
        uint32_t index{};
        if (!_tabItems.IndexOf(item, index))
        {
            return nullptr;
        }
        const auto display = _displayItems.GetAt(index);
        if (realize)
        {
            ItemsList().ScrollIntoView(display);
            UpdateLayout();
        }
        const auto container = ItemsList().ContainerFromItem(display).try_as<ListViewItem>();
        const auto root = container ? container.ContentTemplateRoot().try_as<FrameworkElement>() : nullptr;
        return root ? root.FindName(L"HeaderPresenter").try_as<TerminalApp::TabHeaderControl>() : nullptr;
    }

    TerminalApp::TabStripDisplayItem TabStrip::_CreateDisplayItem(const IInspectable& item)
    {
        auto display = winrt::make<TabStripDisplayItem>(item.as<TerminalApp::Tab>());
        get_self<TabStripDisplayItem>(display)->SetOrientation(_orientation);
        get_self<TabStripDisplayItem>(display)->SetTabWidthMode(_tabWidthMode);
        get_self<TabStripDisplayItem>(display)->SetCloseButtonOverlayMode(_closeButtonOverlayMode);
        get_self<TabStripDisplayItem>(display)->SetRailCollapsed(IsRailCollapsed());
        get_self<TabStripDisplayItem>(display)->SetTheme(ActualTheme(), _accessibilitySettings.HighContrast());
        get_self<TabStripDisplayItem>(display)->PresentationChanged({ get_weak(), &TabStrip::_OnDisplayItemPresentationChanged });
        return display;
    }

    void TabStrip::_OnDisplayItemPresentationChanged(const TerminalApp::TabStripDisplayItem& display, const IInspectable&)
    {
        if (const auto container = ItemsList().ContainerFromItem(display).try_as<ListViewItem>();
            container && ItemsList().ItemFromContainer(container) == display)
        {
            _UpdateContainerAutomation(container, display);
        }
    }

    void TabStrip::_UpdateContainerAutomation(const Primitives::SelectorItem& container, const TerminalApp::TabStripDisplayItem& display)
    {
        const auto presentation = display.Presentation();
        Automation::AutomationProperties::SetName(container, presentation.Title());
        Automation::AutomationProperties::SetHelpText(container, presentation.ToolTipText());
        container.ContextFlyout(presentation.ContextFlyout());
        uint32_t index{};
        if (_tabItems.IndexOf(display.Tab(), index))
        {
            Automation::AutomationProperties::SetPositionInSet(container, gsl::narrow_cast<int32_t>(index + 1));
            Automation::AutomationProperties::SetSizeOfSet(container, gsl::narrow_cast<int32_t>(_tabItems.Size()));
        }
    }

    void TabStrip::_UpdateAutomationSetInfo()
    {
        for (const auto& display : _displayItems)
        {
            if (const auto container = ItemsList().ContainerFromItem(display).try_as<Primitives::SelectorItem>();
                container && ItemsList().ItemFromContainer(container) == display)
            {
                _UpdateContainerAutomation(container, display);
            }
        }
    }

    void TabStrip::_OnItemsChanged(const IObservableVector<IInspectable>& sender, const IVectorChangedEventArgs& args)
    {
        if (_movingItems)
        {
            TabItemsChanged.raise(*this, args);
            return;
        }
        if (_draggingItem)
        {
            _dragCollectionChanged = true;
            _SyncDisplayItems();
            TabItemsChanged.raise(*this, args);
            return;
        }
        switch (args.CollectionChange())
        {
        case CollectionChange::ItemInserted:
            _deferEqualWidthGrowth = false;
            _displayItems.InsertAt(args.Index(), _CreateDisplayItem(sender.GetAt(args.Index())));
            break;
        case CollectionChange::ItemRemoved:
        {
            const auto deferGrowth = _orientation == WUX::Controls::Orientation::Horizontal &&
                                     _tabWidthMode == MUX::TabViewWidthMode::Equal && _pointerInStrip;
            const auto occupiedWidth = _scrollViewer ? _scrollViewer.ViewportWidth() : ActualWidth();
            _displayItems.RemoveAt(args.Index());
            if (deferGrowth && args.Index() == sender.Size())
            {
                // Redistribute only the space already occupied when closing the last tab.
                _deferEqualWidthGrowth = false;
                _UpdateTabWidths(occupiedWidth);
            }
            _deferEqualWidthGrowth = deferGrowth;
            break;
        }
        case CollectionChange::ItemChanged:
            _displayItems.SetAt(args.Index(), _CreateDisplayItem(sender.GetAt(args.Index())));
            break;
        case CollectionChange::Reset:
        {
            _deferEqualWidthGrowth = false;
            std::vector<TerminalApp::TabStripDisplayItem> items;
            items.reserve(sender.Size());
            for (const auto& item : sender)
            {
                items.emplace_back(_CreateDisplayItem(item));
            }
            _displayItems.ReplaceAll(items);
            break;
        }
        }
        InvalidateMeasure();
        _QueueLayoutUpdate();
        _UpdateAutomationSetInfo();
        TabItemsChanged.raise(*this, args);
    }

    void TabStrip::OnListSelectionChanged(const IInspectable&, const SelectionChangedEventArgs& args)
    {
        for (const auto& item : args.RemovedItems())
        {
            const auto display = item.as<TerminalApp::TabStripDisplayItem>();
            get_self<TabStripDisplayItem>(display)->SetSelected(false);
        }
        for (const auto& item : args.AddedItems())
        {
            const auto display = item.as<TerminalApp::TabStripDisplayItem>();
            get_self<TabStripDisplayItem>(display)->SetSelected(true);
        }
        if (const auto peer = Automation::Peers::FrameworkElementAutomationPeer::FromElement(*this))
        {
            peer.RaiseAutomationEvent(Automation::Peers::AutomationEvents::SelectionPatternOnInvalidated);
        }
        SelectionChanged.raise(*this, nullptr);
    }

    void TabStrip::OnContainerContentChanging(const ListViewBase&, const ContainerContentChangingEventArgs& args)
    {
        const auto container = args.ItemContainer();
        if (args.InRecycleQueue())
        {
            get_self<TabStripItem>(container.as<TerminalApp::TabStripItem>())->ClearPointerState();
            container.ClearValue(Automation::AutomationProperties::NameProperty());
            container.ClearValue(Automation::AutomationProperties::HelpTextProperty());
            container.ClearValue(Automation::AutomationProperties::PositionInSetProperty());
            container.ClearValue(Automation::AutomationProperties::SizeOfSetProperty());
            container.ContextFlyout(nullptr);
            if (const auto display = args.Item().try_as<TerminalApp::TabStripDisplayItem>())
            {
                const auto impl = get_self<TabStripDisplayItem>(display);
                impl->SetPointerOver(false);
                impl->SetKeyboardFocused(false);
            }
            return;
        }
        const auto display = args.Item().as<TerminalApp::TabStripDisplayItem>();
        get_self<TabStripItem>(container.as<TerminalApp::TabStripItem>())->ParentStrip(*this);
        _UpdateContainerLayout(container, display);
        _UpdateContainerAutomation(container, display);
    }

    void TabStrip::_UpdateContainerLayout(const Primitives::SelectorItem& container, const TerminalApp::TabStripDisplayItem& display)
    {
        container.Margin(_orientation == WUX::Controls::Orientation::Vertical ? Thickness{ 6, 2, 6, 2 } : HorizontalTabMargin);
        container.CornerRadius(display.ItemCornerRadius());
    }

    TerminalApp::TabStripDisplayItem TabStrip::_DisplayItemFromElement(const IInspectable& sender)
    {
        const auto element = sender.try_as<FrameworkElement>();
        return element ? element.DataContext().try_as<TerminalApp::TabStripDisplayItem>() : nullptr;
    }

    void TabStrip::OnRowHeaderLoaded(const IInspectable& sender, const RoutedEventArgs&)
    {
        const auto header = sender.as<TerminalApp::TabHeaderControl>();
        if (_headerSubscriptions.contains(get_abi(header)))
        {
            return;
        }
        const auto weakHeader = make_weak(header);
        const auto titleChanged = header.TitleChangeRequested([weakThis = get_weak(), weakHeader](const hstring& title) {
            const auto self = weakThis.get();
            const auto view = weakHeader.get();
            const auto display = view ? _DisplayItemFromElement(view) : nullptr;
            uint32_t index{};
            if (self && display && view.Presentation() == display.Presentation() &&
                self->_tabItems.IndexOf(display.Tab(), index))
            {
                self->HeaderTitleChangeRequested.raise(display.Tab(), title);
            }
        });
        const auto renameEnded = header.RenameEnded([weakThis = get_weak(), weakHeader](auto&&, auto&&) {
            const auto self = weakThis.get();
            const auto view = weakHeader.get();
            const auto display = view ? _DisplayItemFromElement(view) : nullptr;
            uint32_t index{};
            if (self && display && self->_tabItems.IndexOf(display.Tab(), index))
            {
                self->TabFocusRequested.raise(*self, display.Tab());
            }
        });
        _headerSubscriptions.emplace(get_abi(header), HeaderSubscription{ weakHeader, titleChanged, renameEnded });
    }

    void TabStrip::_UnhookHeader(const TerminalApp::TabHeaderControl& header)
    {
        if (const auto found = _headerSubscriptions.find(get_abi(header)); found != _headerSubscriptions.end())
        {
            header.TitleChangeRequested(found->second.TitleChangeRequested);
            header.RenameEnded(found->second.RenameEnded);
            _headerSubscriptions.erase(found);
        }
    }

    void TabStrip::OnRowHeaderUnloaded(const IInspectable& sender, const RoutedEventArgs&)
    {
        const auto header = sender.as<TerminalApp::TabHeaderControl>();
        header.CancelRename();
        if (const auto display = _DisplayItemFromElement(header))
        {
            const auto impl = get_self<TabStripDisplayItem>(display);
            impl->SetPointerOver(false);
            impl->SetKeyboardFocused(false);
        }
        _UnhookHeader(header);
    }

    void TabStrip::OnRowPointerEntered(const IInspectable& sender, const Input::PointerRoutedEventArgs&)
    {
        if (const auto display = _DisplayItemFromElement(sender))
        {
            get_self<TabStripDisplayItem>(display)->SetPointerOver(true);
        }
    }

    void TabStrip::OnRowPointerExited(const IInspectable& sender, const Input::PointerRoutedEventArgs&)
    {
        if (const auto display = _DisplayItemFromElement(sender))
        {
            get_self<TabStripDisplayItem>(display)->SetPointerOver(false);
        }
    }

    bool TabStrip::_IsInteractiveSource(DependencyObject source, const DependencyObject& root)
    {
        for (; source && source != root; source = Media::VisualTreeHelper::GetParent(source))
        {
            if (source.try_as<Primitives::ButtonBase>() || source.try_as<TextBox>())
            {
                return true;
            }
        }
        return false;
    }

    void TabStrip::OnRowDoubleTapped(const IInspectable& sender, const Input::DoubleTappedRoutedEventArgs& args)
    {
        const auto root = sender.as<FrameworkElement>();
        if (!_IsInteractiveSource(args.OriginalSource().try_as<DependencyObject>(), root))
        {
            if (const auto display = _DisplayItemFromElement(root))
            {
                args.Handled(true);
                TabRenameRequested.raise(*this, display.Tab());
            }
        }
    }

    void TabStrip::OnRowTapped(const IInspectable& sender, const Input::TappedRoutedEventArgs& args)
    {
        const auto root = sender.as<FrameworkElement>();
        if (!_IsInteractiveSource(args.OriginalSource().try_as<DependencyObject>(), root))
        {
            if (const auto display = _DisplayItemFromElement(root); display && SelectedItem() == display.Tab())
            {
                TabFocusRequested.raise(*this, display.Tab());
                args.Handled(true);
            }
        }
    }

    void TabStrip::OnCloseClick(const IInspectable& sender, const RoutedEventArgs&)
    {
        if (const auto display = _DisplayItemFromElement(sender); display && display.Presentation().IsClosable())
        {
            TabCloseRequested.raise(*this, display.Tab());
        }
    }

    void TabStrip::OnCompactNewTabClick(const IInspectable&, const RoutedEventArgs&)
    {
        CompactNewTabRequested.raise(*this, nullptr);
    }

    void TabStrip::OnCompactMenuClick(const IInspectable& sender, const RoutedEventArgs&)
    {
        CompactMenuRequested.raise(*this, sender);
    }

    bool TabStrip::_BeginDrag(const TerminalApp::Tab& tab, const DataPackage& data)
    {
        uint32_t index{};
        if (!CanDragTabs() || !tab || !data || !_tabItems.IndexOf(tab, index))
        {
            return false;
        }
        _draggingItem = tab;
        _dragCollectionChanged = false;
        const auto args = winrt::make_self<TabStripDragStartingEventArgs>(tab, data);
        TabDragStarting.raise(*this, *args);
        if (args->Cancel())
        {
            _draggingItem = nullptr;
            _dragCollectionChanged = false;
            TabDragCompleted.raise(*this, nullptr);
            return false;
        }
        return true;
    }

    void TabStrip::OnDragItemsStarting(const IInspectable&, const DragItemsStartingEventArgs& args)
    {
        const auto display = args.Items().Size() == 1 ? args.Items().GetAt(0).try_as<TerminalApp::TabStripDisplayItem>() : nullptr;
        if (!display || !_BeginDrag(display.Tab(), args.Data()))
        {
            args.Cancel(true);
        }
    }

    void TabStrip::_CompleteDrag(const DataPackageOperation result, const bool canceled)
    {
        if (!_draggingItem)
        {
            return;
        }
        const auto tab = _draggingItem;
        auto finish = wil::scope_exit([&]() {
            _draggingItem = nullptr;
            _dragCollectionChanged = false;
        });
        uint32_t from{};
        const auto stillPresent = _tabItems.IndexOf(tab, from);
        try
        {
            if (result == DataPackageOperation::Move && CanDragTabs() && CanReorderTabs() && !_dragCollectionChanged && stillPresent)
            {
                uint32_t to{};
                for (; to < _displayItems.Size(); ++to)
                {
                    if (_displayItems.GetAt(to).Tab() == tab)
                    {
                        break;
                    }
                }
                THROW_HR_IF(E_UNEXPECTED, to == _displayItems.Size());
                if (from != to)
                {
                    // ListView already moved the descriptor. Only the canonical items need updating.
                    _movingItems = true;
                    auto restore = wil::scope_exit([&]() { _movingItems = false; });
                    _tabItems.RemoveAt(from);
                    _tabItems.InsertAt(to, tab);
                }
            }
            else
            {
                _SyncDisplayItems();
            }
        }
        catch (...)
        {
            LOG_CAUGHT_EXCEPTION();
            _dragCollectionChanged = true;
            _SyncDisplayItems();
        }
        _UpdateAutomationSetInfo();
        TabDragCompleted.raise(*this, nullptr);
        // Match TabView: an unaccepted drop outside the strip requests a new window.
        if (!canceled && result == DataPackageOperation::None && CanDragTabs() && stillPresent && !_dragCollectionChanged)
        {
            TabDroppedOutside.raise(*this, tab);
        }
    }

    void TabStrip::OnDragItemsCompleted(const ListViewBase&, const DragItemsCompletedEventArgs& args)
    {
        const auto result = args.DropResult();
        // Escape cancels the system drag loop before the mouse button is released.
        const auto canceled = result == DataPackageOperation::None &&
                              ((GetAsyncKeyState(VK_ESCAPE) & 0x8000) || (GetAsyncKeyState(VK_LBUTTON) & 0x8000));
        _CompleteDrag(result, canceled);
    }

    void TabStrip::OnListDragOver(const IInspectable&, const DragEventArgs& args)
    {
        TabStripDragOver.raise(*this, args);
    }

    void TabStrip::OnListDrop(const IInspectable&, const DragEventArgs& args)
    {
        TabStripDrop.raise(*this, args);
    }

    std::optional<bool> TabStrip::_FocusDirection(const Input::KeyRoutedEventArgs& args) const
    {
        if (args.Handled() || !_IsUnmodifiedKey())
        {
            return std::nullopt;
        }
        const auto key = args.OriginalKey();
        if (_orientation == WUX::Controls::Orientation::Vertical)
        {
            if (key == Windows::System::VirtualKey::Up || key == Windows::System::VirtualKey::Down)
            {
                return key == Windows::System::VirtualKey::Down;
            }
        }
        else if (key == Windows::System::VirtualKey::Left || key == Windows::System::VirtualKey::Right)
        {
            return (key == Windows::System::VirtualKey::Right) == (FlowDirection() == WUX::FlowDirection::LeftToRight);
        }
        return std::nullopt;
    }

    bool TabStrip::_FocusControl(const Control& control)
    {
        if (!control || !control.IsEnabled() || control.Visibility() != Visibility::Visible)
        {
            return false;
        }
        const auto wasTabStop = control.IsTabStop();
        auto restore = wil::scope_exit([&]() { control.IsTabStop(wasTabStop); });
        control.IsTabStop(true);
        return control.Focus(FocusState::Keyboard);
    }

    bool TabStrip::_FocusCloseButton(const ListViewItem& item)
    {
        const auto root = item.ContentTemplateRoot().try_as<FrameworkElement>();
        return root && _FocusControl(root.FindName(L"CloseButton").try_as<Control>());
    }

    bool TabStrip::_FocusTab(const uint32_t index, const bool closeButton)
    {
        const auto display = _displayItems.GetAt(index);
        auto item = ItemsList().ContainerFromItem(display).try_as<ListViewItem>();
        if (!item)
        {
            ItemsList().ScrollIntoView(display);
            ItemsList().UpdateLayout();
            item = ItemsList().ContainerFromItem(display).try_as<ListViewItem>();
        }
        if (!_FocusControl(item))
        {
            return false;
        }
        item.StartBringIntoView();
        if (closeButton)
        {
            _FocusCloseButton(item);
        }
        return true;
    }

    bool TabStrip::_MoveFocus(const Control& current, const bool forward)
    {
        const auto count = gsl::narrow_cast<int32_t>(_displayItems.Size());
        if (count == 0)
        {
            return false;
        }
        std::vector<Control> chrome;
        if (IsRailCollapsed())
        {
            chrome = { CompactNewTabButton(), CompactTabMenuButton() };
        }
        else if (const auto button = _newTabButton.get())
        {
            chrome.emplace_back(button);
        }
        ListViewItem item{ nullptr };
        for (auto element = current.as<DependencyObject>(); element && element != *this; element = Media::VisualTreeHelper::GetParent(element))
        {
            if (element.try_as<TerminalApp::TabStripItem>())
            {
                item = element.as<ListViewItem>();
                break;
            }
        }
        auto index = item ? ItemsList().IndexFromContainer(item) : -1;
        if (index >= 0)
        {
            if (forward && current == item && _FocusCloseButton(item))
            {
                return true;
            }
            if (!forward && current != item)
            {
                return _FocusControl(item);
            }
            index += forward ? 1 : -1;
        }
        else
        {
            const auto position = std::find(chrome.begin(), chrome.end(), current);
            if (position == chrome.end())
            {
                return false;
            }
            const auto next = (position - chrome.begin()) + (forward ? 1 : -1);
            if (next >= 0 && next < gsl::narrow_cast<ptrdiff_t>(chrome.size()))
            {
                return _FocusControl(chrome[gsl::narrow_cast<size_t>(next)]);
            }
            index = forward ? 0 : count - 1;
        }
        for (auto remaining = count; remaining > 0; --remaining)
        {
            if (index < 0 || index >= count)
            {
                if (!chrome.empty() && _FocusControl(forward ? chrome.front() : chrome.back()))
                {
                    return true;
                }
                index = forward ? 0 : count - 1;
            }
            if (_FocusTab(gsl::narrow_cast<uint32_t>(index), !forward))
            {
                return true;
            }
            index += forward ? 1 : -1;
        }
        return false;
    }

    void TabStrip::OnChromeKeyDown(const IInspectable& sender, const Input::KeyRoutedEventArgs& args)
    {
        if (const auto forward = _FocusDirection(args))
        {
            args.Handled(_MoveFocus(sender.as<Control>(), *forward));
        }
    }

    void TabStrip::_OnItemKeyDown(const TerminalApp::TabStripItem& item, const Input::KeyRoutedEventArgs& args)
    {
        if (args.Handled())
        {
            return;
        }
        const auto root = XamlRoot();
        const auto focused = root ? Input::FocusManager::GetFocusedElement(root).try_as<Control>() : nullptr;
        if (!focused || focused.try_as<TextBox>())
        {
            return;
        }
        if (const auto forward = _FocusDirection(args))
        {
            args.Handled(_MoveFocus(focused, *forward));
        }
        else if (_IsUnmodifiedKey())
        {
            const auto key = args.OriginalKey();
            if ((key == Windows::System::VirtualKey::Home || key == Windows::System::VirtualKey::End) && _displayItems.Size() > 0)
            {
                args.Handled(_FocusTab(key == Windows::System::VirtualKey::Home ? 0 : _displayItems.Size() - 1, false));
            }
            else if (key == Windows::System::VirtualKey::Enter && focused == item)
            {
                const auto display = item.Content().try_as<TerminalApp::TabStripDisplayItem>();
                uint32_t index{};
                if (display && _tabItems.IndexOf(display.Tab(), index))
                {
                    args.Handled(true);
                    SelectedItem(display.Tab());
                    TabFocusRequested.raise(*this, display.Tab());
                }
            }
        }
    }

    Automation::Peers::AutomationPeer TabStrip::OnCreateAutomationPeer()
    {
        return winrt::make<TabStripAutomationPeer>(*this);
    }
}
