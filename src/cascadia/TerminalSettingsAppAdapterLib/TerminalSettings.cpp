// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "TerminalSettings.h"
#include "winrt/Windows.UI.ViewManagement.h"
#include "../../types/inc/colorTable.hpp"

#include <random>

using namespace winrt::Microsoft::Terminal::Control;
using namespace winrt::Microsoft::Terminal::Settings;
using namespace Microsoft::Console::Utils;

namespace winrt::Microsoft::Terminal::Settings
{
    static std::tuple<Windows::UI::Xaml::HorizontalAlignment, Windows::UI::Xaml::VerticalAlignment> ConvertConvergedAlignment(Model::ConvergedAlignment alignment)
    {
        using Model::ConvergedAlignment;
        // extract horizontal alignment
        Windows::UI::Xaml::HorizontalAlignment horizAlign;
        switch (alignment & static_cast<ConvergedAlignment>(0x0F))
        {
        case ConvergedAlignment::Horizontal_Left:
            horizAlign = Windows::UI::Xaml::HorizontalAlignment::Left;
            break;
        case ConvergedAlignment::Horizontal_Right:
            horizAlign = Windows::UI::Xaml::HorizontalAlignment::Right;
            break;
        case ConvergedAlignment::Horizontal_Center:
        default:
            horizAlign = Windows::UI::Xaml::HorizontalAlignment::Center;
            break;
        }

        // extract vertical alignment
        Windows::UI::Xaml::VerticalAlignment vertAlign;
        switch (alignment & static_cast<ConvergedAlignment>(0xF0))
        {
        case ConvergedAlignment::Vertical_Top:
            vertAlign = Windows::UI::Xaml::VerticalAlignment::Top;
            break;
        case ConvergedAlignment::Vertical_Bottom:
            vertAlign = Windows::UI::Xaml::VerticalAlignment::Bottom;
            break;
        case ConvergedAlignment::Vertical_Center:
        default:
            vertAlign = Windows::UI::Xaml::VerticalAlignment::Center;
            break;
        }

        return { horizAlign, vertAlign };
    }

    winrt::com_ptr<TerminalSettings> TerminalSettings::_CreateWithProfileCommon(const Model::CascadiaSettings& appSettings, const Model::WindowSettings& windowSettings, const Model::Profile& profile)
    {
        auto settings{ winrt::make_self<TerminalSettings>() };

        const auto globals = appSettings.GlobalSettings();
        settings->_ApplyProfileSettings(profile);
        settings->_ApplyWindowSettings(windowSettings);
        settings->_ApplyAppearanceSettings(profile.DefaultAppearance(), globals.ColorSchemes(), globals.CurrentTheme(windowSettings));

        return settings;
    }

    winrt::com_ptr<TerminalSettings> TerminalSettings::CreateForPreview(const Model::CascadiaSettings& appSettings, const Model::WindowSettings& windowSettings, const Model::Profile& profile)
    {
        const auto settings = _CreateWithProfileCommon(appSettings, windowSettings, profile);
        settings->_UseBackgroundImageForWindow = false;
        return settings;
    }

    // Method Description:
    // - Like CreateForPreview, but overlays the profile's unfocused appearance on top of the
    //   resolved focused settings so the preview reflects the unfocused appearance. If the profile
    //   has no unfocused appearance, this behaves like CreateForPreview (the focused appearance).
    winrt::com_ptr<TerminalSettings> TerminalSettings::CreateForPreviewUnfocused(const Model::CascadiaSettings& appSettings, const Model::WindowSettings& windowSettings, const Model::Profile& profile)
    {
        const auto settings = _CreateWithProfileCommon(appSettings, windowSettings, profile);
        settings->_UseBackgroundImageForWindow = false;
        if (const auto& unfocusedAppearance{ profile.UnfocusedAppearance() })
        {
            const auto globals = appSettings.GlobalSettings();
            settings->_ApplyAppearanceSettings(unfocusedAppearance, globals.ColorSchemes(), globals.CurrentTheme(windowSettings));
        }
        return settings;
    }

    // Method Description:
    // - Create a TerminalSettingsCreateResult for the provided profile guid. We'll
    //   use the guid to look up the profile that should be used to
    //   create these TerminalSettings. Then, we'll apply settings contained in the
    //   global and profile settings to the instance.
    // Arguments:
    // - appSettings: the set of settings being used to construct the new terminal
    // - profileGuid: the unique identifier (guid) of the profile
    // Return Value:
    // - A TerminalSettingsCreateResult, which contains a pair of TerminalSettings objects,
    //   one for when the terminal is focused and the other for when the terminal is unfocused
    TerminalSettingsCreateResult TerminalSettings::CreateWithProfile(const Model::CascadiaSettings& appSettings, const Model::WindowSettings& windowSettings, const Model::Profile& profile)
    {
        const auto settings = _CreateWithProfileCommon(appSettings, windowSettings, profile);

        winrt::com_ptr<TerminalSettings> child{ nullptr };
        if (const auto& unfocusedAppearance{ profile.UnfocusedAppearance() })
        {
            const auto globals = appSettings.GlobalSettings();
            child = winrt::make_self<TerminalSettings>();
            child->_parent = settings->get_strong();
            child->_ApplyAppearanceSettings(unfocusedAppearance, globals.ColorSchemes(), globals.CurrentTheme(windowSettings));
        }

        return TerminalSettingsCreateResult{ settings.get(), child.get() };
    }

    // Method Description:
    // - Create a TerminalSettings object for the provided newTerminalArgs. We'll
    //   use the newTerminalArgs to look up the profile that should be used to
    //   create these TerminalSettings. Then, we'll apply settings contained in the
    //   newTerminalArgs to the profile's settings, to enable customization on top
    //   of the profile's default values.
    // Arguments:
    // - appSettings: the set of settings being used to construct the new terminal
    // - newTerminalArgs: An object that may contain a profile name or GUID to
    //   actually use. If the Profile value is not a guid, we'll treat it as a name,
    //   and attempt to look the profile up by name instead.
    //   * Additionally, we'll use other values (such as Commandline,
    //     StartingDirectory) in this object to override the settings directly from
    //     the profile.
    // Return Value:
    // - A TerminalSettingsCreateResult object, which contains a pair of TerminalSettings
    //   objects. One for when the terminal is focused and one for when the terminal is unfocused.
    TerminalSettingsCreateResult TerminalSettings::CreateWithNewTerminalArgs(const Model::CascadiaSettings& appSettings,
                                                                             const Model::WindowSettings& windowSettings,
                                                                             const Model::NewTerminalArgs& newTerminalArgs)
    {
        const auto profile = appSettings.GetProfileForArgs(newTerminalArgs);
        auto settingsPair{ CreateWithProfile(appSettings, windowSettings, profile) };
        auto defaultSettings = settingsPair.DefaultSettings();

        if (newTerminalArgs)
        {
            if (const auto id = newTerminalArgs.SessionId(); id != winrt::guid{})
            {
                defaultSettings->_SessionId = id;
            }

            // Override commandline, starting directory if they exist in newTerminalArgs
            if (!newTerminalArgs.Commandline().empty())
            {
                if (!newTerminalArgs.AppendCommandLine())
                {
                    defaultSettings->_Commandline = newTerminalArgs.Commandline();
                }
                else
                {
                    defaultSettings->_Commandline = defaultSettings->Commandline() + L" " + newTerminalArgs.Commandline();
                }
            }
            if (!newTerminalArgs.StartingDirectory().empty())
            {
                defaultSettings->_StartingDirectory = newTerminalArgs.StartingDirectory();
            }
            if (!newTerminalArgs.TabTitle().empty())
            {
                defaultSettings->_StartingTitle = newTerminalArgs.TabTitle();
            }
            else
            {
                // There was no title, and no profile from which to infer the title.
                // Per GH#6776, promote the first component of the command line to the title.
                // This will ensure that the tab we spawn has a name (since it didn't get one from its profile!)
                if (newTerminalArgs.Profile().empty() && !newTerminalArgs.Commandline().empty())
                {
                    const std::wstring_view commandLine{ newTerminalArgs.Commandline() };
                    const auto start{ til::at(commandLine, 0) == L'"' ? 1 : 0 };
                    const auto terminator{ commandLine.find_first_of(start ? L'"' : L' ', start) }; // look past the first character if it starts with "
                    // We have to take a copy here; winrt::param::hstring requires a null-terminated string
                    const std::wstring firstComponent{ commandLine.substr(start, terminator - start) };
                    defaultSettings->_StartingTitle = winrt::hstring{ firstComponent };
                }
            }
            if (newTerminalArgs.TabColor())
            {
                defaultSettings->_StartingTabColor = winrt::Windows::Foundation::IReference<winrt::Microsoft::Terminal::Core::Color>{ static_cast<winrt::Microsoft::Terminal::Core::Color>(til::color{ newTerminalArgs.TabColor().Value() }) };
            }
            if (newTerminalArgs.SuppressApplicationTitle())
            {
                defaultSettings->_SuppressApplicationTitle = newTerminalArgs.SuppressApplicationTitle().Value();
            }
            if (!newTerminalArgs.ColorScheme().empty())
            {
                const auto schemes = appSettings.GlobalSettings().ColorSchemes();
                if (const auto& scheme = schemes.TryLookup(newTerminalArgs.ColorScheme()))
                {
                    defaultSettings->ApplyColorScheme(scheme);
                }
            }
            // Elevate on NewTerminalArgs is an optional value, so the default
            // value (null) doesn't override a profile's value. Note that
            // elevate:false in an already elevated terminal does nothing - the
            // profile will still be launched elevated.
            if (newTerminalArgs.Elevate())
            {
                defaultSettings->_Elevate = newTerminalArgs.Elevate().Value();
            }

            if (newTerminalArgs.ReloadEnvironmentVariables())
            {
                defaultSettings->_ReloadEnvironmentVariables = newTerminalArgs.ReloadEnvironmentVariables().Value();
            }
        }

        return settingsPair;
    }

    void TerminalSettings::_ApplyAppearanceSettings(const Model::IAppearanceConfig& appearance,
                                                    const Windows::Foundation::Collections::IMapView<winrt::hstring, Model::ColorScheme>& schemes,
                                                    const winrt::Microsoft::Terminal::Settings::Model::Theme currentTheme)
    {
        _CursorShape = appearance.CursorShape();
        _CursorHeight = appearance.CursorHeight();

        auto requestedTheme = currentTheme.RequestedTheme();
        if (requestedTheme == winrt::Windows::UI::Xaml::ElementTheme::Default)
        {
            requestedTheme = Model::Theme::IsSystemInDarkTheme() ?
                                 winrt::Windows::UI::Xaml::ElementTheme::Dark :
                                 winrt::Windows::UI::Xaml::ElementTheme::Light;
        }

        // GH#9422: The special "_random" token causes us to randomly select
        // a color scheme from the set of available schemes each time a new
        // tab or pane is created.
        static constexpr std::wstring_view RandomSchemeToken{ L"_random" };

        // Helper to pick a random scheme from the available schemes map.
        const auto pickRandomScheme = [&]() -> Model::ColorScheme {
            const auto size = schemes.Size();
            if (size == 0)
            {
                return nullptr;
            }
            // Use a random_device for non-deterministic seeding so each
            // tab gets a truly random color scheme.
            std::random_device rd;
            std::mt19937 gen(rd());
            std::uniform_int_distribution<uint32_t> dist(0, size - 1);
            const auto index = dist(gen);

            uint32_t i = 0;
            for (const auto& [name, scheme] : schemes)
            {
                if (i == index)
                {
                    return scheme;
                }
                ++i;
            }
            return nullptr;
        };

        switch (requestedTheme)
        {
        case winrt::Windows::UI::Xaml::ElementTheme::Light:
            if (appearance.LightColorSchemeName() == RandomSchemeToken)
            {
                if (const auto scheme = pickRandomScheme())
                {
                    ApplyColorScheme(scheme);
                }
            }
            else if (const auto scheme = schemes.TryLookup(appearance.LightColorSchemeName()))
            {
                ApplyColorScheme(scheme);
            }
            break;
        case winrt::Windows::UI::Xaml::ElementTheme::Dark:
            if (appearance.DarkColorSchemeName() == RandomSchemeToken)
            {
                if (const auto scheme = pickRandomScheme())
                {
                    ApplyColorScheme(scheme);
                }
            }
            else if (const auto scheme = schemes.TryLookup(appearance.DarkColorSchemeName()))
            {
                ApplyColorScheme(scheme);
            }
            break;
        case winrt::Windows::UI::Xaml::ElementTheme::Default:
            // This shouldn't happen!
            break;
        }

        if (appearance.Foreground())
        {
            _DefaultForeground = til::color{ appearance.Foreground().Value() };
        }
        if (appearance.Background())
        {
            _DefaultBackground = til::color{ appearance.Background().Value() };
        }
        if (appearance.SelectionBackground())
        {
            _SelectionBackground = til::color{ appearance.SelectionBackground().Value() };
        }
        if (appearance.CursorColor())
        {
            _CursorColor = til::color{ appearance.CursorColor().Value() };
        }

        if (const auto backgroundImage{ appearance.BackgroundImagePath() })
        {
            _BackgroundImage = backgroundImage.Resolved();
        }

        if (const auto pixelShader{ appearance.PixelShaderPath() })
        {
            _PixelShaderPath = pixelShader.Resolved();
        }

        if (const auto pixelShaderImage{ appearance.PixelShaderImagePath() })
        {
            _PixelShaderImagePath = pixelShaderImage.Resolved();
        }

        _BackgroundImageOpacity = appearance.BackgroundImageOpacity();
        _BackgroundImageStretchMode = appearance.BackgroundImageStretchMode();
        std::tie(_BackgroundImageHorizontalAlignment, _BackgroundImageVerticalAlignment) = ConvertConvergedAlignment(appearance.BackgroundImageAlignment());

        _RetroTerminalEffect = appearance.RetroTerminalEffect();

        _IntenseIsBold = WI_IsFlagSet(appearance.IntenseTextStyle(), Microsoft::Terminal::Settings::Model::IntenseStyle::Bold);
        _IntenseIsBright = WI_IsFlagSet(appearance.IntenseTextStyle(), Microsoft::Terminal::Settings::Model::IntenseStyle::Bright);

        _AdjustIndistinguishableColors = appearance.AdjustIndistinguishableColors();
        _Opacity = appearance.Opacity();
        _UseAcrylic = appearance.UseAcrylic();
    }

    // Method Description:
    // - Apply Profile settings, as well as any colors from our color scheme, if we have one.
    // Arguments:
    // - profile: the profile settings we're applying
    // - schemes: a map of schemes to look for our color scheme in, if we have one.
    // Return Value:
    // - <none>
    void TerminalSettings::_ApplyProfileSettings(const Model::Profile& profile)
    {
        // Fill in the Terminal Setting's CoreSettings from the profile
        _HistorySize = profile.HistorySize();
        _SnapOnInput = profile.SnapOnInput();
        _AltGrAliasing = profile.AltGrAliasing();
        _AnswerbackMessage = profile.AnswerbackMessage();

        const auto fontInfo = profile.FontInfo();
        _FontFace = fontInfo.FontFace();
        _FontSize = fontInfo.FontSize();
        _FontWeight = fontInfo.FontWeight();
        _FontFeatures = fontInfo.FontFeatures();
        _FontAxes = fontInfo.FontAxes();
        _EnableBuiltinGlyphs = fontInfo.EnableBuiltinGlyphs();
        _EnableColorGlyphs = fontInfo.EnableColorGlyphs();
        _CellWidth = fontInfo.CellWidth();
        _CellHeight = fontInfo.CellHeight();
        _Padding = profile.Padding();

        _Commandline = profile.Commandline();

        _StartingDirectory = profile.EvaluatedStartingDirectory();

        // GH#2373: Use the tabTitle as the starting title if it exists; otherwise,
        // use the profile name
        _StartingTitle = !profile.TabTitle().empty() ? profile.TabTitle() : profile.Name();

        if (profile.SuppressApplicationTitle())
        {
            _SuppressApplicationTitle = profile.SuppressApplicationTitle();
        }

        _ScrollState = profile.ScrollState();

        _CursorBlinking = profile.CursorBlinking();
        _AntialiasingMode = profile.AntialiasingMode();

        if (profile.TabColor())
        {
            const til::color colorRef{ profile.TabColor().Value() };
            _TabColor = static_cast<winrt::Microsoft::Terminal::Core::Color>(colorRef);
        }

        if (const auto profileEnvVars{ profile.EnvironmentVariables() })
        {
            std::unordered_map<winrt::hstring, winrt::hstring> environmentVariables;
            for (const auto& [key, value] : profileEnvVars)
            {
                environmentVariables.emplace(key, value);
            }
            _EnvironmentVariables = winrt::single_threaded_map(std::move(environmentVariables)).GetView();
        }
        else
        {
            _EnvironmentVariables = std::nullopt;
        }

        _Elevate = profile.Elevate();
        _AutoMarkPrompts = Feature_ScrollbarMarks::IsEnabled() && profile.AutoMarkPrompts();
        _ShowMarks = Feature_ScrollbarMarks::IsEnabled() && profile.ShowMarks();

        _RightClickContextMenu = profile.RightClickContextMenu();
        _RepositionCursorWithMouse = profile.RepositionCursorWithMouse();
        _ReloadEnvironmentVariables = profile.ReloadEnvironmentVariables();
        _RainbowSuggestions = profile.RainbowSuggestions();
        _ForceVTInput = profile.ForceVTInput();
        _AllowKittyKeyboardMode = profile.AllowKittyKeyboardMode();
        _AllowVtChecksumReport = profile.AllowVtChecksumReport();
        _AllowVtCursorBlinking = profile.AllowVtCursorBlinking();
        _AllowVtClipboardWrite = profile.AllowVtClipboardWrite();
        _AllowOscNotifications = profile.AllowOscNotifications();
        _PathTranslationStyle = profile.PathTranslationStyle();
        _DragDropDelimiter = profile.DragDropDelimiter();
    }

    // Method Description:
    // - Applies appropriate settings from the globals into the TerminalSettings object.
    // Arguments:
    // - globalSettings: the global property values we're applying.
    // Return Value:
    // - <none>
    void TerminalSettings::_ApplyWindowSettings(const Model::WindowSettings& windowSettings) noexcept
    {
        _InitialRows = windowSettings.InitialRows();
        _InitialCols = windowSettings.InitialCols();

        _WordDelimiters = windowSettings.WordDelimiters();
        _CopyOnSelect = windowSettings.CopyOnSelect();
        _CopyFormatting = windowSettings.CopyFormatting();
        _FocusFollowMouse = windowSettings.FocusFollowMouse();
        _ShowResizeOverlay = windowSettings.ShowResizeOverlay();
        _ScrollToZoom = windowSettings.ScrollToZoom();
        _ScrollToChangeOpacity = windowSettings.ScrollToChangeOpacity();
        _GraphicsAPI = windowSettings.GraphicsAPI();
        _DisablePartialInvalidation = windowSettings.DisablePartialInvalidation();
        _SoftwareRendering = windowSettings.SoftwareRendering();
        _TextMeasurement = windowSettings.TextMeasurement();
        _AmbiguousWidth = windowSettings.AmbiguousWidth();
        _DefaultInputScope = windowSettings.DefaultInputScope();
        _UseBackgroundImageForWindow = windowSettings.UseBackgroundImageForWindow();
        _TrimBlockSelection = windowSettings.TrimBlockSelection();
        _DetectURLs = windowSettings.DetectURLs();
        _EnableUnfocusedAcrylic = windowSettings.EnableUnfocusedAcrylic();
    }

    // Method Description:
    // - Apply a given ColorScheme's values to the TerminalSettings object.
    //      Sets the foreground, background, and color table of the settings object.
    // Arguments:
    // - scheme: the ColorScheme we are applying to the TerminalSettings object
    // Return Value:
    // - <none>
    void TerminalSettings::ApplyColorScheme(const Model::ColorScheme& scheme)
    {
        // If the scheme was nullptr, then just clear out the current color
        // settings.
        if (scheme == nullptr)
        {
            _DefaultForeground = std::nullopt;
            _DefaultBackground = std::nullopt;
            _SelectionBackground = std::nullopt;
            _CursorColor = std::nullopt;
            _ColorTable = std::nullopt;
        }
        else
        {
            _DefaultForeground = til::color{ scheme.Foreground() };
            _DefaultBackground = til::color{ scheme.Background() };
            _SelectionBackground = til::color{ scheme.SelectionBackground() };
            _CursorColor = til::color{ scheme.CursorColor() };

            const auto table = scheme.Table();
            std::array<winrt::Microsoft::Terminal::Core::Color, COLOR_TABLE_SIZE> colorTable{};
            std::transform(table.cbegin(), table.cend(), colorTable.begin(), [](auto&& color) {
                return static_cast<winrt::Microsoft::Terminal::Core::Color>(til::color{ color });
            });
            SetColorTable(colorTable);
        }
    }

    void TerminalSettings::SetColorTable(const std::array<winrt::Microsoft::Terminal::Core::Color, 16>& colors)
    {
        _ColorTable = colors;
    }

    void TerminalSettings::GetColorTable(winrt::com_array<Microsoft::Terminal::Core::Color>& table) noexcept
    {
        auto span = _getColorTableImpl();
        std::array<winrt::Microsoft::Terminal::Core::Color, COLOR_TABLE_SIZE> colorTable{};
        if (span.size() > 0)
        {
            std::copy(span.begin(), span.end(), colorTable.begin());
        }
        else
        {
            const auto campbellSpan = CampbellColorTable();
            std::transform(campbellSpan.begin(), campbellSpan.end(), colorTable.begin(), [](auto&& color) {
                return static_cast<winrt::Microsoft::Terminal::Core::Color>(til::color{ color });
            });
            span = colorTable;
        }

        table = winrt::com_array(span.begin(), span.end());
    }

    std::span<winrt::Microsoft::Terminal::Core::Color> TerminalSettings::_getColorTableImpl()
    {
        if (_ColorTable.has_value())
        {
            return std::span{ *_ColorTable };
        }
        if (_parent)
        {
            auto parentSpan = _parent->_getColorTableImpl();
            if (parentSpan.size() > 0)
            {
                return parentSpan;
            }
        }
        return {};
    }
}
