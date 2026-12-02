// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include "../../renderer/uia/UiaRenderer.hpp"

#include <thread>

using namespace Microsoft::Console;
using namespace Microsoft::Console::Render;
using namespace Microsoft::Console::Types;
using namespace WEX::TestExecution;

namespace ControlUnitTests
{
    class NoopUiaDispatcher final : public IUiaEventDispatcher
    {
    public:
        void SignalSelectionChanged() override {}
        void SignalTextChanged() override {}
        void SignalCursorChanged() override {}
        void NotifyNewOutput(std::wstring_view /*newOutput*/) override {}
    };

    class UiaRendererTests
    {
        BEGIN_TEST_CLASS(UiaRendererTests)
            TEST_CLASS_PROPERTY(L"TestTimeout", L"0:0:10")
        END_TEST_CLASS()

        TEST_METHOD(DisableDuringNotifyNewText);
    };

    void UiaRendererTests::DisableDuringNotifyNewText()
    {
        NoopUiaDispatcher dispatcher;
        UiaEngine engine{ &dispatcher };
        // Longer than the small-string buffer, so append grows a heap string.
        const std::wstring chunk(64, L'a');

        // Both sides are finite. An unbounded writer holds the mutex and
        // starves Disable on a one-core arm64 runner until the 10s timeout.
        constexpr auto iterations = 80;

        std::thread writer([&] {
            for (auto i = 0; i < iterations; ++i)
            {
                // The failure mode is an access violation, not a failed HRESULT.
                static_cast<void>(engine.NotifyNewText(chunk));
                std::this_thread::yield();
            }
        });

        for (auto i = 0; i < iterations; ++i)
        {
            VERIFY_SUCCEEDED(engine.Disable());
            VERIFY_SUCCEEDED(engine.Enable());
            std::this_thread::yield();
        }

        writer.join();
    }
}
