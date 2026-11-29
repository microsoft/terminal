// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "precomp.h"
#include "WexTestClass.h"
#include "../../inc/consoletaeftemplates.hpp"

#include "stateMachine.hpp"

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;

namespace Microsoft
{
    namespace Console
    {
        namespace VirtualTerminal
        {
            class StateMachineTest;
            class TestStateMachineEngine;
        };
    };
};

using namespace Microsoft::Console::VirtualTerminal;

class Microsoft::Console::VirtualTerminal::TestStateMachineEngine : public IStateMachineEngine
{
public:
    void ResetTestState()
    {
        printed.clear();
        passedThrough.clear();
        executed.clear();
        csiId = 0;
        csiParams.clear();
        dcsId = 0;
        dcsParams.clear();
        dcsDataString.clear();
        escDispatchCount = 0;
    }

    void UnknownSequence() noexcept override
    {
    }

    bool EncounteredWin32InputModeSequence() const noexcept override
    {
        return false;
    }

    bool ActionExecute(const wchar_t wch) override
    {
        executed += wch;
        return true;
    };

    bool ActionExecuteFromEscape(const wchar_t /* wch */) override { return true; };
    bool ActionPrint(const wchar_t /* wch */) override { return true; };
    bool ActionPrintString(const std::wstring_view string) override
    {
        printed += string;
        return true;
    };

    bool ActionPassThroughString(const std::wstring_view string) override
    {
        passedThrough += string;
        return true;
    };

    bool ActionEscDispatch(const VTID /* id */) override
    {
        escDispatchCount++;
        return true;
    };

    bool ActionVt52EscDispatch(const VTID /*id*/, const VTParameters /*parameters*/) override { return true; };

    bool ActionOscDispatch(const size_t /* parameter */, const std::wstring_view /* string */) override
    {
        if (pfnFlushToTerminal)
        {
            pfnFlushToTerminal();
            return true;
        }
        return true;
    };

    bool ActionSs3Dispatch(const wchar_t /* wch */, const VTParameters /* parameters */) override { return true; };

    // ActionCsiDispatch is the only method that's actually implemented.
    bool ActionCsiDispatch(const VTID id, const VTParameters parameters) override
    {
        // If flush to terminal is registered for a test, then use it.
        if (pfnFlushToTerminal)
        {
            pfnFlushToTerminal();
            return true;
        }
        else
        {
            csiId = id;
            for (size_t i = 0; i < parameters.size(); i++)
            {
                csiParams.push_back(parameters.at(i).value_or(0));
            }
            return true;
        }
    }

    IStateMachineEngine::StringHandler ActionDcsDispatch(const VTID id, const VTParameters parameters) override
    {
        dcsId = id;
        for (size_t i = 0; i < parameters.size(); i++)
        {
            dcsParams.push_back(parameters.at(i).value_or(0));
        }
        dcsDataString.clear();
        if (!handleDcs)
        {
            return nullptr;
        }
        return [=](const auto ch) { dcsDataString += ch; return !rejectDcsData; };
    }

    // These will only be populated if ActionCsiDispatch is called.
    uint64_t csiId = 0;
    std::vector<size_t> csiParams;

    // Flush function for pass-through test.
    std::function<bool()> pfnFlushToTerminal;

    // Passed through string.
    std::wstring passedThrough;

    // Printed string.
    std::wstring printed;

    // Executed string.
    std::wstring executed;

    // These will only be populated if ActionDcsDispatch is called.
    uint64_t dcsId = 0;
    std::vector<size_t> dcsParams;
    std::wstring dcsDataString;
    bool handleDcs = true;
    bool rejectDcsData = false;
    size_t escDispatchCount = 0;
};

class Microsoft::Console::VirtualTerminal::StateMachineTest
{
    TEST_CLASS(StateMachineTest);

    TEST_CLASS_SETUP(ClassSetup)
    {
        return true;
    }

    TEST_CLASS_CLEANUP(ClassCleanup)
    {
        return true;
    }

    TEST_METHOD(TwoStateMachinesDoNotInterfereWithEachOther);

    TEST_METHOD(PassThroughUnhandled);
    TEST_METHOD(RunStorageBeforeEscape);
    TEST_METHOD(BulkTextPrint);
    TEST_METHOD(PassThroughUnhandledSplitAcrossWrites);

    TEST_METHOD(DcsDataStringsReceivedByHandler);
    TEST_METHOD(DcsParamIgnoresControlCharacters);

    TEST_METHOD(InputStringPassthrough);

    TEST_METHOD(VtParameterSubspanTest);
};

void StateMachineTest::TwoStateMachinesDoNotInterfereWithEachOther()
{
    auto firstEnginePtr{ std::make_unique<TestStateMachineEngine>() };
    // this dance is required because StateMachine presumes to take ownership of its engine.
    const auto& firstEngine{ *firstEnginePtr.get() };
    StateMachine firstStateMachine{ std::move(firstEnginePtr) };

    auto secondEnginePtr{ std::make_unique<TestStateMachineEngine>() };
    const auto& secondEngine{ *secondEnginePtr.get() };
    StateMachine secondStateMachine{ std::move(secondEnginePtr) };

    firstStateMachine.ProcessString(L"\x1b[12"); // partial sequence
    secondStateMachine.ProcessString(L"\x1b[3C"); // full sequence on second parser
    firstStateMachine.ProcessString(L";34m"); // completion to previous partial sequence on first parser

    std::vector<size_t> expectedFirstCsi{ 12u, 34u };
    std::vector<size_t> expectedSecondCsi{ 3u };

    VERIFY_ARE_EQUAL(expectedFirstCsi, firstEngine.csiParams);
    VERIFY_ARE_EQUAL(expectedSecondCsi, secondEngine.csiParams);
}

void StateMachineTest::PassThroughUnhandled()
{
    auto enginePtr{ std::make_unique<TestStateMachineEngine>() };
    // this dance is required because StateMachine presumes to take ownership of its engine.
    auto& engine{ *enginePtr.get() };
    StateMachine machine{ std::move(enginePtr) };

    // Hook up the passthrough function.
    engine.pfnFlushToTerminal = std::bind(&StateMachine::FlushToTerminal, &machine);

    machine.ProcessString(L"\x1b[?999h 12345 Hello World");

    VERIFY_ARE_EQUAL(String(L"\x1b[?999h"), String(engine.passedThrough.c_str()));
    VERIFY_ARE_EQUAL(String(L" 12345 Hello World"), String(engine.printed.c_str()));
}

// On input, valid but unsupported DCS and SOS/PM/APC strings are passed through
// verbatim once terminated by ST, even when split across reads. Malformed and
// cancelled strings remain dropped, and an abort starts a fresh raw sequence.
void StateMachineTest::InputStringPassthrough()
{
    struct Case
    {
        std::wstring_view input;
        std::wstring_view expected;
        bool handleDcs = true;
        bool rejectDcsData = false;
        bool flushCsiOrOsc = false;
        size_t expectedEscDispatches = 0;
        bool checkEscDispatches = true;
    };
    static constexpr Case cases[]{
        { L"\x1bXdata\x1b\\", L"\x1bXdata\x1b\\" },
        { L"\x1b^data\x1b\\", L"\x1b^data\x1b\\" },
        { L"\x1b_data\x1b\\", L"\x1b_data\x1b\\" },
        { L"\x98"
          L"data\x9c",
          L"\x98"
          L"data\x9c" },
        { L"\x9e"
          L"data\x9c",
          L"\x9e"
          L"data\x9c" },
        { L"\x9f"
          L"data\x9c",
          L"\x9f"
          L"data\x9c" },
        { L"\x1b_data\x9c", L"\x1b_data\x9c" },
        { L"\x9f"
          L"data\x1b\\",
          L"\x9f"
          L"data\x1b\\" },
        { L"\x1bP0;1qdata\x1b\\", L"\x1bP0;1qdata\x1b\\", false },
        { L"\x1bPtmux;\x1b\x1b[31m\x1b\\", L"\x1bPtmux;\x1b\x1b[31m\x1b\\", false },
        { L"\x90"
          L"0;1qdata\x9c",
          L"\x90"
          L"0;1qdata\x9c",
          false },
        { L"\x1b_Ga\x1b\x7f\\", L"\x1b_Ga\x1b\x7f\\" },
        // Aborting one APC with another must not leak the cancelled prefix.
        { L"\x1b_old\x1b_new\x1b\\", L"\x1b_new\x1b\\" },
        { L"\x1b_old\x1b[?999h", L"\x1b[?999h", true, false, true },
        { L"\x1b_old\x1b]10;rgb:ffff/ffff/ffff\x07", L"\x1b]10;rgb:ffff/ffff/ffff\x07", true, false, true },
        // A malformed or handler-rejected DCS must never be replayed raw.
        { L"\x1bP1:qdata\x1b\\", L"" },
        { L"\x1bP0;1qdata\x1b\\", L"", true, true },
        { L"\x1bP1:qdata\x1b[?999h", L"\x1b[?999h", true, false, true },
        { L"\x1bP1\x1b[?999h", L"\x1b[?999h", true, false, true },
        { L"\x1bP1:qdata\x1b\x7f[?999h", L"\x1b\x7f[?999h", true, false, true },
        // A later ESC \\ after cancellation is an ordinary Alt+\\ keypress.
        { L"\x1b_a\x18\x1b\\", L"", true, false, false, 1, false },
        { L"\x1b_a\x1a\x1b\\", L"", true, false, false, 1, false },
        { L"\x1b_a\x1b\x1b\\", L"", true, false, false, 1, false },
    };

    const auto run = [](const size_t caseIndex, const Case& c, const auto& chunks) {
        auto enginePtr{ std::make_unique<TestStateMachineEngine>() };
        auto& engine{ *enginePtr };
        engine.handleDcs = c.handleDcs;
        engine.rejectDcsData = c.rejectDcsData;
        StateMachine machine{ std::move(enginePtr), true };
        if (c.flushCsiOrOsc)
        {
            engine.pfnFlushToTerminal = std::bind(&StateMachine::FlushToTerminal, &machine);
        }
        for (const auto chunk : chunks)
        {
            machine.ProcessString(chunk);
        }
        const auto context = NoThrowString().Format(L"case %zu, chunks %zu, first %zu chars, expected %zu, got %zu",
                                                    caseIndex,
                                                    chunks.size(),
                                                    chunks.front().size(),
                                                    c.expected.size(),
                                                    engine.passedThrough.size());
        VERIFY_ARE_EQUAL(std::wstring{ c.expected }, engine.passedThrough, context);
        if (c.checkEscDispatches)
        {
            VERIFY_ARE_EQUAL(c.expectedEscDispatches, engine.escDispatchCount, context);
        }
    };

    for (size_t caseIndex = 0; caseIndex < std::size(cases); caseIndex++)
    {
        const auto& c = cases[caseIndex];
        run(caseIndex, c, std::array{ c.input });
        const auto firstSplit = c.input.front() == L'\x1b' ? 3 : 1;
        for (size_t split = firstSplit; split < c.input.size(); split++)
        {
            run(caseIndex, c, std::array{ c.input.substr(0, split), c.input.substr(split) });
        }

        std::vector<std::wstring_view> characters;
        characters.emplace_back(c.input.substr(0, firstSplit));
        for (size_t i = firstSplit; i < c.input.size(); i++)
        {
            characters.emplace_back(c.input.substr(i, 1));
        }
        run(caseIndex, c, characters);
    }

    auto enginePtr{ std::make_unique<TestStateMachineEngine>() };
    auto& engine{ *enginePtr };
    StateMachine machine{ std::move(enginePtr), true };
    machine.ProcessString(L"\x1b_pending\x1b");
    machine.ResetState();
    machine.ProcessString(L"\x1b\\");
    VERIFY_ARE_EQUAL(std::wstring{}, engine.passedThrough);
    VERIFY_ARE_EQUAL(static_cast<size_t>(1), engine.escDispatchCount);

    auto outputEnginePtr{ std::make_unique<TestStateMachineEngine>() };
    const auto& outputEngine{ *outputEnginePtr };
    StateMachine outputMachine{ std::move(outputEnginePtr), false };
    outputMachine.ProcessString(L"\x1b_Ga=q;AAAA\x1b\\");
    VERIFY_ARE_EQUAL(std::wstring{}, outputEngine.passedThrough);

    // ProcessCharacter has no backing raw string view, so it must safely drop
    // raw-string replay rather than use stale ProcessString offsets.
    auto characterEnginePtr{ std::make_unique<TestStateMachineEngine>() };
    const auto& characterEngine{ *characterEnginePtr };
    StateMachine characterMachine{ std::move(characterEnginePtr), true };
    for (const auto ch : std::wstring_view{ L"\x1b_Ga=q;AAAA\x1b\\" })
    {
        characterMachine.ProcessCharacter(ch);
    }
    VERIFY_ARE_EQUAL(std::wstring{}, characterEngine.passedThrough);

    auto mixedEnginePtr{ std::make_unique<TestStateMachineEngine>() };
    const auto& mixedEngine{ *mixedEnginePtr };
    StateMachine mixedMachine{ std::move(mixedEnginePtr), true };
    mixedMachine.ProcessString(L"\x1b_Ga");
    for (const auto ch : std::wstring_view{ L"=q;AAAA\x1b\\" })
    {
        mixedMachine.ProcessCharacter(ch);
    }
    VERIFY_ARE_EQUAL(std::wstring{}, mixedEngine.passedThrough);

    auto resumedEnginePtr{ std::make_unique<TestStateMachineEngine>() };
    const auto& resumedEngine{ *resumedEnginePtr };
    StateMachine resumedMachine{ std::move(resumedEnginePtr), true };
    resumedMachine.ProcessString(L"\x1b_Ga");
    resumedMachine.ProcessCharacter(L'X');
    resumedMachine.ProcessString(L"\x1b\\");
    VERIFY_ARE_EQUAL(std::wstring{}, resumedEngine.passedThrough);
}

void StateMachineTest::RunStorageBeforeEscape()
{
    auto enginePtr{ std::make_unique<TestStateMachineEngine>() };
    // this dance is required because StateMachine presumes to take ownership of its engine.
    auto& engine{ *enginePtr.get() };
    StateMachine machine{ std::move(enginePtr) };

    // Hook up the passthrough function.
    engine.pfnFlushToTerminal = std::bind(&StateMachine::FlushToTerminal, &machine);

    // Print a bunch of regular text to build up the run buffer before transitioning state.
    machine.ProcessString(L"12345 Hello World\x1b[?999h");

    // Then ensure the entire buffered run was printed all at once back to us.
    VERIFY_ARE_EQUAL(String(L"12345 Hello World"), String(engine.printed.c_str()));
    VERIFY_ARE_EQUAL(String(L"\x1b[?999h"), String(engine.passedThrough.c_str()));
}

void StateMachineTest::BulkTextPrint()
{
    auto enginePtr{ std::make_unique<TestStateMachineEngine>() };
    // this dance is required because StateMachine presumes to take ownership of its engine.
    auto& engine{ *enginePtr.get() };
    StateMachine machine{ std::move(enginePtr) };

    // Print a bunch of regular text to build up the run buffer before transitioning state.
    machine.ProcessString(L"12345 Hello World");

    // Then ensure the entire buffered run was printed all at once back to us.
    VERIFY_ARE_EQUAL(String(L"12345 Hello World"), String(engine.printed.c_str()));
}

void StateMachineTest::PassThroughUnhandledSplitAcrossWrites()
{
    auto enginePtr{ std::make_unique<TestStateMachineEngine>() };
    // this dance is required because StateMachine presumes to take ownership of its engine.
    auto& engine{ *enginePtr.get() };
    StateMachine machine{ std::move(enginePtr) };

    // Hook up the passthrough function.
    engine.pfnFlushToTerminal = std::bind(&StateMachine::FlushToTerminal, &machine);

    // Broken in two pieces (test case from GH#3081)
    machine.ProcessString(L"\x1b[?12");
    VERIFY_ARE_EQUAL(L"", engine.passedThrough); // nothing out yet
    VERIFY_ARE_EQUAL(L"", engine.printed);

    machine.ProcessString(L"34h");
    VERIFY_ARE_EQUAL(L"\x1b[?1234h", engine.passedThrough); // whole sequence out, no other output
    VERIFY_ARE_EQUAL(L"", engine.printed);

    engine.ResetTestState();

    // Three pieces
    machine.ProcessString(L"\x1b[?2");
    VERIFY_ARE_EQUAL(L"", engine.passedThrough); // nothing out yet
    VERIFY_ARE_EQUAL(L"", engine.printed);

    machine.ProcessString(L"34");
    VERIFY_ARE_EQUAL(L"", engine.passedThrough); // nothing out yet
    VERIFY_ARE_EQUAL(L"", engine.printed);

    machine.ProcessString(L"5h");
    VERIFY_ARE_EQUAL(L"\x1b[?2345h", engine.passedThrough); // whole sequence out, no other output
    VERIFY_ARE_EQUAL(L"", engine.printed);

    engine.ResetTestState();

    // Split during OSC terminator (test case from GH#3080)
    machine.ProcessString(L"\x1b]99;foo\x1b");
    VERIFY_ARE_EQUAL(L"", engine.passedThrough); // nothing out yet
    VERIFY_ARE_EQUAL(L"", engine.printed);

    machine.ProcessString(L"\\");
    VERIFY_ARE_EQUAL(L"\x1b]99;foo\x1b\\", engine.passedThrough);
    VERIFY_ARE_EQUAL(L"", engine.printed);
}

void StateMachineTest::DcsDataStringsReceivedByHandler()
{
    BEGIN_TEST_METHOD_PROPERTIES()
        TEST_METHOD_PROPERTY(L"Data:terminatorType", L"{ 0, 1, 2, 3 }")
    END_TEST_METHOD_PROPERTIES()

    size_t terminatorType;
    VERIFY_SUCCEEDED(TestData::TryGetValue(L"terminatorType", terminatorType));

    auto enginePtr{ std::make_unique<TestStateMachineEngine>() };
    // this dance is required because StateMachine presumes to take ownership of its engine.
    auto& engine{ *enginePtr.get() };
    StateMachine machine{ std::move(enginePtr) };

    uint64_t expectedCsiId = 0;
    std::wstring expectedExecuted = L"";

    std::wstring terminatorString;
    switch (terminatorType)
    {
    case 0:
        Log::Comment(L"Data string terminated with ST");
        terminatorString = L"\033\\";
        break;
    case 1:
        Log::Comment(L"Data string terminated with CSI sequence");
        terminatorString = L"\033[m";
        expectedCsiId = VTID(L'm');
        break;
    case 2:
        Log::Comment(L"Data string terminated with CAN");
        terminatorString = L"\030";
        expectedExecuted = L"\030";
        break;
    case 3:
        Log::Comment(L"Data string terminated with SUB");
        terminatorString = L"\032";
        expectedExecuted = L"\032";
        break;
    }

    // Output a DCS sequence terminated with the current test string
    machine.ProcessString(L"\033P1;2;3|data string");
    machine.ProcessString(terminatorString);
    machine.ProcessString(L"printed text");

    // Verify the sequence ID and parameters are received.
    VERIFY_ARE_EQUAL(VTID("|"), engine.dcsId);
    VERIFY_ARE_EQUAL(std::vector<size_t>({ 1, 2, 3 }), engine.dcsParams);

    // Verify that the data string is received (ESC terminated).
    VERIFY_ARE_EQUAL(L"data string\033", engine.dcsDataString);

    // Verify the characters following the sequence are printed.
    VERIFY_ARE_EQUAL(L"printed text", engine.printed);

    // Verify the CSI sequence was received (if expected).
    VERIFY_ARE_EQUAL(expectedCsiId, engine.csiId);

    // Verify the control characters were executed (if expected).
    VERIFY_ARE_EQUAL(expectedExecuted, engine.executed);
}

void StateMachineTest::DcsParamIgnoresControlCharacters()
{
    auto enginePtr{ std::make_unique<TestStateMachineEngine>() };
    const auto& engine{ *enginePtr };
    StateMachine machine{ std::move(enginePtr) };

    // Ignore BEL within a parameter and DEL before the final character.
    machine.ProcessString(L"\033P1\a2;3\x7f|data string\033\\");

    VERIFY_ARE_EQUAL(VTID("|"), engine.dcsId);
    VERIFY_ARE_EQUAL(std::vector<size_t>({ 12, 3 }), engine.dcsParams);
    VERIFY_ARE_EQUAL(L"data string\033", engine.dcsDataString);
}

void StateMachineTest::VtParameterSubspanTest()
{
    const auto parameterList = std::vector<VTParameter>{ 12, 34, 56, 78 };
    const auto parameterSpan = VTParameters{ parameterList.data(), parameterList.size() };

    {
        Log::Comment(L"Subspan from 0 gives all the parameters");
        const auto subspan = parameterSpan.subspan(0);
        VERIFY_ARE_EQUAL(4u, subspan.size());
        VERIFY_ARE_EQUAL(12, subspan.at(0));
        VERIFY_ARE_EQUAL(34, subspan.at(1));
        VERIFY_ARE_EQUAL(56, subspan.at(2));
        VERIFY_ARE_EQUAL(78, subspan.at(3));
    }
    {
        Log::Comment(L"Subspan from 2 gives the last 2 parameters");
        const auto subspan = parameterSpan.subspan(2);
        VERIFY_ARE_EQUAL(2u, subspan.size());
        VERIFY_ARE_EQUAL(56, subspan.at(0));
        VERIFY_ARE_EQUAL(78, subspan.at(1));
    }
    {
        Log::Comment(L"Subspan at the end of the range gives 1 omitted value");
        const auto subspan = parameterSpan.subspan(4);
        VERIFY_ARE_EQUAL(1u, subspan.size());
        VERIFY_IS_FALSE(subspan.at(0).has_value());
    }
    {
        Log::Comment(L"Subspan past the end of the range gives 1 omitted value");
        const auto subspan = parameterSpan.subspan(6);
        VERIFY_ARE_EQUAL(1u, subspan.size());
        VERIFY_IS_FALSE(subspan.at(0).has_value());
    }
}
