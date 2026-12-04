// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "TabStrip.h"
#include "TabHeaderControl.h"
#include "TabStripAutomationPeer.h"

#include "TabStrip.g.cpp"
#include "TabStripDisplayItem.g.cpp"
#include "TabStripDragStartingEventArgs.g.cpp"

using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Foundation::Collections;
using namespace winrt::Windows::ApplicationModel::DataTransfer;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;

namespace winrt::TerminalApp::implementation
{
    namespace MUX = winrt::Microsoft::UI::Xaml::Controls;

    TabStripDisplayItem::TabStripDisplayItem(const MUX::TabViewItem& tab) :
        _tab{ tab }
    {
        THROW_HR_IF(E_INVALIDARG, !tab);
        _UpdatePresentation();
        _UpdateIcon();
        _UpdateCloseVisibility();
        ToolTipText(Automation::AutomationProperties::GetHelpText(tab));

        for (const auto& property : { MUX::TabViewItem::HeaderProperty(),
                                      MUX::TabViewItem::IconSourceProperty(),
                                      MUX::TabViewItem::IsClosableProperty(),
                                      Control::BackgroundProperty(),
                                      FrameworkElement::RequestedThemeProperty(),
                                      Automation::AutomationProperties::HelpTextProperty() })
        {
            const auto token = tab.RegisterPropertyChangedCallback(property, [weakThis = get_weak()](auto&&, const DependencyProperty& changed) {
                if (const auto self = weakThis.get())
                {
                    if (changed == MUX::TabViewItem::HeaderProperty())
                    {
                        self->_UpdatePresentation();
                    }
                    else if (changed == MUX::TabViewItem::IconSourceProperty())
                    {
                        self->_UpdateIcon();
                    }
                    else if (changed == MUX::TabViewItem::IsClosableProperty())
                    {
                        self->_UpdateCloseVisibility();
                    }
                    else if (changed == Automation::AutomationProperties::HelpTextProperty())
                    {
                        self->ToolTipText(Automation::AutomationProperties::GetHelpText(self->_tab));
                    }
                    else
                    {
                        self->_UpdateColors();
                    }
                }
            });
            _propertyChangedTokens.emplace_back(property, token);
        }
    }

    TabStripDisplayItem::~TabStripDisplayItem()
    {
        for (const auto& [property, token] : _propertyChangedTokens)
        {
            try
            {
                _tab.UnregisterPropertyChangedCallback(property, token);
            }
            CATCH_LOG();
        }
    }

    void TabStripDisplayItem::_UpdatePresentation()
    {
        _headerChanged.revoke();
        _presentationChanged.revoke();
        const auto header = _tab.Header();
        if (const auto control = header.try_as<TerminalApp::TabHeaderControl>())
        {
            Presentation(control.Presentation());
            _headerChanged = control.PropertyChanged(auto_revoke, [weakThis = get_weak()](auto&&, const Data::PropertyChangedEventArgs& args) {
                if (const auto self = weakThis.get(); self && args.PropertyName() == L"Presentation")
                {
                    self->_UpdatePresentation();
                }
            });
        }
        else
        {
            THROW_HR_IF(E_INVALIDARG, header && !header.try_as<hstring>());
            auto presentation = winrt::make<TabHeaderPresentation>();
            presentation.Title(header ? unbox_value<hstring>(header) : Automation::AutomationProperties::GetName(_tab));
            Presentation(presentation);
        }
        _presentationChanged = Presentation().PropertyChanged(auto_revoke, [weakThis = get_weak()](auto&&, const Data::PropertyChangedEventArgs& args) {
            if (const auto self = weakThis.get())
            {
                if (args.PropertyName() == L"TabStatus")
                {
                    self->_ObserveStatus();
                }
                else if (args.PropertyName() == L"Title")
                {
                    self->TitleChanged.raise(*self, nullptr);
                }
            }
        });
        _ObserveStatus();
        TitleChanged.raise(*this, nullptr);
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
        const auto source = _tab.IconSource();
        IconSource(source ? source : _emptyIconSource);
        const auto status = Presentation().TabStatus();
        const auto bell = _railCollapsed && status && status.BellIndicator();
        const auto progress = _railCollapsed && status && !bell && status.IsProgressRingActive();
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
        const auto dictionaries = _tab.Resources().ThemeDictionaries();
        const auto key = box_value(_highContrast ? L"HighContrast" : _theme == ElementTheme::Light ? L"Light" :
                                                                                                     L"Dark");
        const auto palette = dictionaries.HasKey(key) ? dictionaries.Lookup(key).try_as<ResourceDictionary>() : nullptr;
        auto background = _tab.Background();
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
        const auto visible = !_railCollapsed && _tab.IsClosable() &&
                             (_closeButtonOverlayMode == MUX::TabViewCloseButtonOverlayMode::Always ||
                              _pointerOver || _keyboardFocused ||
                              (_closeButtonOverlayMode == MUX::TabViewCloseButtonOverlayMode::Auto && _selected));
        CloseVisibility(visible ? Visibility::Visible : Visibility::Collapsed);
    }

    void TabStripDisplayItem::SetRailCollapsed(const bool value)
    {
        _railCollapsed = value;
        HeaderVisibility(value ? Visibility::Collapsed : Visibility::Visible);
        _UpdateIcon();
        _UpdateCloseVisibility();
    }

    TabStrip::TabStrip() :
        _tabItems{ single_threaded_observable_vector<IInspectable>() },
        _displayItems{ single_threaded_observable_vector<TerminalApp::TabStripDisplayItem>() }
    {
        InitializeComponent();
        ItemsList().ItemsSource(_displayItems);
        _itemsChanged = _tabItems.VectorChanged(auto_revoke, { get_weak(), &TabStrip::_OnItemsChanged });
        ItemsList().AddHandler(UIElement::KeyDownEvent(),
                               box_value(Input::KeyEventHandler{ get_weak(), &TabStrip::_OnListKeyDown }),
                               true);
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

    IInspectable TabStrip::SelectedItem()
    {
        const auto display = ItemsList().SelectedItem().try_as<TerminalApp::TabStripDisplayItem>();
        return display ? display.Tab() : nullptr;
    }

    void TabStrip::SelectedItem(const IInspectable& value)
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

    void TabStrip::IsRailCollapsed(const bool value)
    {
        if (_isRailCollapsed == value)
        {
            return;
        }
        _isRailCollapsed = value;
        _UpdateDragState();
        MinWidth(value ? CollapsedRailWidth : MinimumRailWidth);
        CompactToolbar().Visibility(value ? Visibility::Visible : Visibility::Collapsed);
        for (const auto& display : _displayItems)
        {
            get_self<TabStripDisplayItem>(display)->SetRailCollapsed(value);
        }
    }

    UIElement TabStrip::TopChromeContent()
    {
        return TopChromePresenter().Content().try_as<UIElement>();
    }

    void TabStrip::TopChromeContent(const UIElement& value)
    {
        TopChromePresenter().Content(value);
    }

    void TabStrip::ScrollTabIntoView(const IInspectable& item)
    {
        uint32_t index{};
        if (_tabItems.IndexOf(item, index))
        {
            ItemsList().ScrollIntoView(_displayItems.GetAt(index));
        }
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
            const auto tab = item.as<MUX::TabViewItem>();
            const auto found = existing.find(get_abi(tab));
            items.emplace_back(found != existing.end() ? found->second : _CreateDisplayItem(item));
        }
        _displayItems.ReplaceAll(items);
        uint32_t index{};
        SelectedItem(selected && _tabItems.IndexOf(selected, index) ? selected : nullptr);
    }

    TerminalApp::TabHeaderControl TabStrip::HeaderForTab(const IInspectable& item, const bool realize)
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
        auto display = winrt::make<TabStripDisplayItem>(item.as<MUX::TabViewItem>());
        get_self<TabStripDisplayItem>(display)->SetCloseButtonOverlayMode(_closeButtonOverlayMode);
        get_self<TabStripDisplayItem>(display)->SetRailCollapsed(_isRailCollapsed);
        get_self<TabStripDisplayItem>(display)->SetTheme(ActualTheme(), _accessibilitySettings.HighContrast());
        get_self<TabStripDisplayItem>(display)->TitleChanged({ get_weak(), &TabStrip::_OnDisplayItemTitleChanged });
        return display;
    }

    void TabStrip::_OnDisplayItemTitleChanged(const TerminalApp::TabStripDisplayItem& display, const IInspectable&)
    {
        if (const auto container = ItemsList().ContainerFromItem(display).try_as<ListViewItem>();
            container && ItemsList().ItemFromContainer(container) == display)
        {
            Automation::AutomationProperties::SetName(container, display.Presentation().Title());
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
            _displayItems.InsertAt(args.Index(), _CreateDisplayItem(sender.GetAt(args.Index())));
            break;
        case CollectionChange::ItemRemoved:
            _displayItems.RemoveAt(args.Index());
            break;
        case CollectionChange::ItemChanged:
            _displayItems.SetAt(args.Index(), _CreateDisplayItem(sender.GetAt(args.Index())));
            break;
        case CollectionChange::Reset:
        {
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
        TabItemsChanged.raise(*this, args);
    }

    void TabStrip::OnListSelectionChanged(const IInspectable&, const SelectionChangedEventArgs& args)
    {
        for (const auto& item : args.RemovedItems())
        {
            const auto display = item.as<TerminalApp::TabStripDisplayItem>();
            display.Tab().IsSelected(false);
            get_self<TabStripDisplayItem>(display)->SetSelected(false);
        }
        for (const auto& item : args.AddedItems())
        {
            const auto display = item.as<TerminalApp::TabStripDisplayItem>();
            display.Tab().IsSelected(true);
            get_self<TabStripDisplayItem>(display)->SetSelected(true);
        }
        SelectionChanged.raise(*this, nullptr);
    }

    void TabStrip::OnContainerContentChanging(const ListViewBase&, const ContainerContentChangingEventArgs& args)
    {
        const auto container = args.ItemContainer();
        if (args.InRecycleQueue())
        {
            container.ClearValue(Automation::AutomationProperties::NameProperty());
            if (const auto display = args.Item().try_as<TerminalApp::TabStripDisplayItem>())
            {
                const auto impl = get_self<TabStripDisplayItem>(display);
                impl->SetPointerOver(false);
                impl->SetKeyboardFocused(false);
            }
            return;
        }
        const auto display = args.Item().as<TerminalApp::TabStripDisplayItem>();
        Automation::AutomationProperties::SetName(container, display.Presentation().Title());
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

    void TabStrip::OnRowGotFocus(const IInspectable& sender, const RoutedEventArgs&)
    {
        if (const auto display = _DisplayItemFromElement(sender))
        {
            get_self<TabStripDisplayItem>(display)->SetKeyboardFocused(true);
        }
    }

    void TabStrip::OnRowLostFocus(const IInspectable& sender, const RoutedEventArgs&)
    {
        if (const auto display = _DisplayItemFromElement(sender))
        {
            get_self<TabStripDisplayItem>(display)->SetKeyboardFocused(false);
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

    void TabStrip::OnRowPointerPressed(const IInspectable& sender, const Input::PointerRoutedEventArgs& args)
    {
        const auto root = sender.as<FrameworkElement>();
        if (args.GetCurrentPoint(root).Properties().IsMiddleButtonPressed() &&
            !_IsInteractiveSource(args.OriginalSource().try_as<DependencyObject>(), root))
        {
            if (const auto display = _DisplayItemFromElement(root))
            {
                args.Handled(true);
                TabCloseRequested.raise(*this, display.Tab());
            }
        }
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
        if (const auto display = _DisplayItemFromElement(sender); display && display.Tab().IsClosable())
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

    bool TabStrip::_BeginDrag(const MUX::TabViewItem& tab, const DataPackage& data)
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

    void TabStrip::_CompleteDrag(const DataPackageOperation result)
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
        TabDragCompleted.raise(*this, nullptr);
        // Match TabView: an unaccepted drop outside the strip requests a new window.
        if (result == DataPackageOperation::None && CanDragTabs() && stillPresent && !_dragCollectionChanged)
        {
            TabDroppedOutside.raise(*this, tab);
        }
    }

    void TabStrip::OnDragItemsCompleted(const ListViewBase&, const DragItemsCompletedEventArgs& args)
    {
        _CompleteDrag(args.DropResult());
    }

    void TabStrip::OnListDragOver(const IInspectable&, const DragEventArgs& args)
    {
        TabStripDragOver.raise(*this, args);
    }

    void TabStrip::OnListDrop(const IInspectable&, const DragEventArgs& args)
    {
        TabStripDrop.raise(*this, args);
    }

    void TabStrip::_OnListKeyDown(const IInspectable&, const Input::KeyRoutedEventArgs& args)
    {
        if (args.OriginalKey() != Windows::System::VirtualKey::Enter)
        {
            return;
        }
        const auto window = Windows::UI::Core::CoreWindow::GetForCurrentThread();
        if (!window)
        {
            return;
        }
        for (const auto key : { Windows::System::VirtualKey::Control, Windows::System::VirtualKey::Menu, Windows::System::VirtualKey::Shift, Windows::System::VirtualKey::LeftWindows, Windows::System::VirtualKey::RightWindows })
        {
            if (WI_IsFlagSet(window.GetKeyState(key), Windows::UI::Core::CoreVirtualKeyStates::Down))
            {
                return;
            }
        }
        const auto root = XamlRoot();
        const auto focused = root ? Input::FocusManager::GetFocusedElement(root).try_as<ListViewItem>() : nullptr;
        const auto display = focused ? ItemsList().ItemFromContainer(focused).try_as<TerminalApp::TabStripDisplayItem>() : nullptr;
        if (display)
        {
            SelectedItem(display.Tab());
            args.Handled(true);
            TabFocusRequested.raise(*this, display.Tab());
        }
    }

    Automation::Peers::AutomationPeer TabStrip::OnCreateAutomationPeer()
    {
        return winrt::make<TabStripAutomationPeer>(*this);
    }
}
