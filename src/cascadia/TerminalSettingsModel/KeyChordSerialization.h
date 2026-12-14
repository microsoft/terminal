// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "KeyChordSerialization.g.h"
#include "JsonUtils.h"

namespace winrt::Microsoft::Terminal::Settings::Model::implementation
{
    struct ParsedKeyChord
    {
        winrt::Windows::System::VirtualKeyModifiers modifiers{};
        int32_t vkey{};
        int32_t scanCode{};
        wchar_t character{};
        bool layoutDependent{};

        std::optional<Control::KeyChord> Resolve() const;
    };

    struct KeyChordSerialization
    {
        KeyChordSerialization() = default;

        static winrt::Microsoft::Terminal::Control::KeyChord FromString(const winrt::hstring& str);
        static winrt::hstring ToString(const winrt::Microsoft::Terminal::Control::KeyChord& chord);
        static std::optional<ParsedKeyChord> TryParseBinding(std::wstring_view text);
        static winrt::hstring ToBindingString(const winrt::Microsoft::Terminal::Control::KeyChord& chord);
    };
}

template<>
struct Microsoft::Terminal::Settings::Model::JsonUtils::ConversionTrait<winrt::Microsoft::Terminal::Control::KeyChord>
{
    winrt::Microsoft::Terminal::Control::KeyChord FromJson(const Json::Value& json);
    bool CanConvert(const Json::Value& json);
    Json::Value ToJson(const winrt::Microsoft::Terminal::Control::KeyChord& val);
    std::string TypeDescription() const;
};

namespace winrt::Microsoft::Terminal::Settings::Model::factory_implementation
{
    // C++/WinRT generates a constructor even though one is not specified in the IDL
    BASIC_FACTORY(KeyChordSerialization);
}
