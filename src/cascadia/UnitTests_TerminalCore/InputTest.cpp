// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include <WexTestClass.h>

#include "../cascadia/TerminalCore/Terminal.hpp"
#include "../renderer/inc/DummyRenderer.hpp"

using namespace WEX::Logging;
using namespace WEX::TestExecution;

using namespace Microsoft::Terminal::Core;

constexpr Microsoft::Console::VirtualTerminal::TerminalInput::OutputType unhandled()
{
    return {};
}

constexpr Microsoft::Console::VirtualTerminal::TerminalInput::OutputType escChar(const wchar_t wch)
{
    const wchar_t buffer[2]{ L'\x1b', wch };
    return { { &buffer[0], 2 } };
}

namespace TerminalCoreUnitTests
{
    class InputTest
    {
        TEST_CLASS(InputTest);

        TEST_METHOD(AltShiftKey);
        TEST_METHOD(InvalidKeyEvent);
        TEST_METHOD(IsInputKeyExcludesMediaKeys);
        TEST_METHOD(IsInputKeyIncludesTypingKeys);
        TEST_METHOD(MediaKeyDoesNotSnapToBottom);

        Terminal term{ Terminal::TestDummyMarker{} };
    };

    void InputTest::AltShiftKey()
    {
        // Tests GH:637

        // Verify that Alt+a generates a lowercase 'a' on the input
        VERIFY_ARE_EQUAL(escChar(L'a'), term.SendCharEvent(L'a', 0, ControlKeyStates::LeftAltPressed));

        // Verify that Alt+shift+a generates an uppercase 'a' on the input
        VERIFY_ARE_EQUAL(escChar(L'A'), term.SendCharEvent(L'A', 0, ControlKeyStates::LeftAltPressed | ControlKeyStates::ShiftPressed));
    }

    void InputTest::InvalidKeyEvent()
    {
        // Certain applications like AutoHotKey and its keyboard remapping feature,
        // send us key events using SendInput() whose values are outside of the valid range.
        VERIFY_ARE_EQUAL(unhandled(), term.SendKeyEvent(0, 123, {}, true));
        VERIFY_ARE_EQUAL(unhandled(), term.SendKeyEvent(255, 123, {}, true));
    }

    void InputTest::IsInputKeyExcludesMediaKeys()
    {
        // GH#5366 - browser, volume, media and app-launch keys are not input keys
        for (WORD vkey = VK_BROWSER_BACK; vkey <= VK_LAUNCH_APP2; ++vkey)
        {
            VERIFY_IS_FALSE(Terminal::IsInputKey(vkey));
        }
    }

    void InputTest::IsInputKeyIncludesTypingKeys()
    {
        // GH#5366 - typing keys are still input keys
        VERIFY_IS_TRUE(Terminal::IsInputKey('A'));
        VERIFY_IS_TRUE(Terminal::IsInputKey('0'));
        VERIFY_IS_TRUE(Terminal::IsInputKey(VK_RETURN));
        VERIFY_IS_TRUE(Terminal::IsInputKey(VK_UP));
        VERIFY_IS_TRUE(Terminal::IsInputKey(VK_F1));
        VERIFY_IS_TRUE(Terminal::IsInputKey(VK_PACKET));
        VERIFY_IS_TRUE(Terminal::IsInputKey(VK_OEM_1));
    }

    void InputTest::MediaKeyDoesNotSnapToBottom()
    {
        // GH#5366 - a media key must not scroll the viewport, a typing key still does
        Terminal testTerm{ Terminal::TestDummyMarker{} };
        DummyRenderer renderer{ &testTerm };
        testTerm.Create({ 80, 30 }, 100, renderer);
        testTerm.SetViewportPosition({ 0, 15 });
        testTerm.UserScrollViewport(10);

        const auto scrolledTop = testTerm.GetScrollOffset();
        VERIFY_IS_TRUE(scrolledTop != testTerm.ViewStartIndex());

        static_cast<void>(testTerm.SendKeyEvent(VK_VOLUME_MUTE, 0, {}, true));
        VERIFY_ARE_EQUAL(scrolledTop, testTerm.GetScrollOffset());

        static_cast<void>(testTerm.SendKeyEvent('A', 0, {}, true));
        VERIFY_ARE_EQUAL(testTerm.ViewStartIndex(), testTerm.GetScrollOffset());
    }
}
