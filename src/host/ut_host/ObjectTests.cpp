// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "precomp.h"
#include "WexTestClass.h"
#include "../../inc/consoletaeftemplates.hpp"

#include "ApiRoutines.h"
#include "CommonState.hpp"
#include "../interactivity/inc/ServiceLocator.hpp"
#include "../server/ApiMessage.h"
#include "../server/ApiSorter.h"
#include "../server/DeviceComm.h"
#include "../server/ProcessHandle.h"

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;
using Microsoft::Console::Interactivity::ServiceLocator;

namespace
{
    class TestDeviceComm final : public IDeviceComm
    {
    public:
        static constexpr ULONG_PTR ProcessToken = 1;
        static constexpr ULONG_PTR ObjectToken = 2;

        ConsoleProcessHandle* processHandle{ nullptr };
        ConsoleHandleData* objectHandle{ nullptr };
        mutable size_t completeCount{ 0 };
        mutable NTSTATUS lastStatus{ STATUS_UNSUCCESSFUL };
        mutable ULONG_PTR lastInformation{ 0 };

        [[nodiscard]] HRESULT SetServerInformation(_In_ CD_IO_SERVER_INFORMATION* const) const noexcept override
        {
            return E_NOTIMPL;
        }

        [[nodiscard]] HRESULT ReadIo(_In_opt_ PCONSOLE_API_MSG const, _Out_ CONSOLE_API_MSG* const) const noexcept override
        {
            return E_NOTIMPL;
        }

        [[nodiscard]] HRESULT CompleteIo(_In_ CD_IO_COMPLETE* const pCompletion) const noexcept override
        {
            ++completeCount;
            lastStatus = pCompletion->IoStatus.Status;
            lastInformation = pCompletion->IoStatus.Information;
            return S_OK;
        }

        [[nodiscard]] HRESULT ReadInput(_In_ CD_IO_OPERATION* const) const noexcept override
        {
            return E_NOTIMPL;
        }

        [[nodiscard]] HRESULT WriteOutput(_In_ CD_IO_OPERATION* const) const noexcept override
        {
            return E_NOTIMPL;
        }

        [[nodiscard]] HRESULT AllowUIAccess() const noexcept override
        {
            return S_OK;
        }

        [[nodiscard]] ULONG_PTR PutHandle(const void*) noexcept override
        {
            return 0;
        }

        [[nodiscard]] void* GetHandle(ULONG_PTR handleId) const noexcept override
        {
            if (handleId == ProcessToken)
            {
                return processHandle;
            }
            if (handleId == ObjectToken)
            {
                return objectHandle;
            }
            return nullptr;
        }

        [[nodiscard]] HRESULT GetServerHandle(_Out_ HANDLE* pHandle) const noexcept override
        {
            *pHandle = nullptr;
            return E_NOTIMPL;
        }
    };
}

class ObjectTests
{
    CommonState* m_state;

    TEST_CLASS(ObjectTests);

    TEST_CLASS_SETUP(ClassSetup)
    {
        m_state = new CommonState();

        m_state->InitEvents();
        m_state->PrepareGlobalInputBuffer();
        m_state->PrepareGlobalScreenBuffer();

        return true;
    }

    TEST_CLASS_CLEANUP(ClassCleanup)
    {
        m_state->CleanupGlobalScreenBuffer();
        m_state->CleanupGlobalInputBuffer();

        delete m_state;

        return true;
    }

    TEST_METHOD_SETUP(MethodSetup)
    {
        return true;
    }

    TEST_METHOD_CLEANUP(MethodCleanup)
    {
        return true;
    }

    TEST_METHOD(TestFailedHandleAllocationWhenNotShared)
    {
        Log::Comment(L"Create a new output buffer modeled from the default/active one.");
        const auto& gci = ServiceLocator::LocateGlobals().getConsoleInformation();
        const auto& existingOutput = gci.GetActiveOutputBuffer();

        SCREEN_INFORMATION* newOutput;

        VERIFY_NT_SUCCESS(SCREEN_INFORMATION::CreateInstance(existingOutput.GetViewport().Dimensions(),
                                                             existingOutput.GetDesiredFont(),
                                                             existingOutput.GetCurrentFont(),
                                                             existingOutput.GetBufferSize().Dimensions(),
                                                             existingOutput.GetAttributes(),
                                                             existingOutput.GetPopupAttributes(),
                                                             existingOutput.GetTextBuffer().GetCursor().GetSize(),
                                                             &newOutput));

        auto newOutputAsHeader = static_cast<ConsoleObjectHeader*>(newOutput);

        VERIFY_ARE_EQUAL(0ul, newOutputAsHeader->_ulOpenCount);
        VERIFY_ARE_EQUAL(0ul, newOutputAsHeader->_ulReaderCount);
        VERIFY_ARE_EQUAL(0ul, newOutputAsHeader->_ulReadShareCount);
        VERIFY_ARE_EQUAL(0ul, newOutputAsHeader->_ulWriterCount);
        VERIFY_ARE_EQUAL(0ul, newOutputAsHeader->_ulWriteShareCount);

        std::unique_ptr<ConsoleHandleData> unsharedHandle;
        VERIFY_SUCCEEDED(newOutput->AllocateIoHandle(ConsoleHandleData::HandleType::Output,
                                                     GENERIC_READ | GENERIC_WRITE,
                                                     0,
                                                     unsharedHandle));
        unsharedHandle.release(); // leak the pointer because destruction will attempt count decrement

        VERIFY_ARE_EQUAL(1ul, newOutputAsHeader->_ulOpenCount);
        VERIFY_ARE_EQUAL(1ul, newOutputAsHeader->_ulReaderCount);
        VERIFY_ARE_EQUAL(0ul, newOutputAsHeader->_ulReadShareCount);
        VERIFY_ARE_EQUAL(1ul, newOutputAsHeader->_ulWriterCount);
        VERIFY_ARE_EQUAL(0ul, newOutputAsHeader->_ulWriteShareCount);

        std::unique_ptr<ConsoleHandleData> secondHandleAttempt;
        VERIFY_ARE_EQUAL(HRESULT_FROM_WIN32(ERROR_SHARING_VIOLATION), newOutput->AllocateIoHandle(ConsoleHandleData::HandleType::Output, GENERIC_READ | GENERIC_WRITE, 0, secondHandleAttempt));

        VERIFY_ARE_EQUAL(1ul, newOutputAsHeader->_ulOpenCount);
        VERIFY_ARE_EQUAL(1ul, newOutputAsHeader->_ulReaderCount);
        VERIFY_ARE_EQUAL(0ul, newOutputAsHeader->_ulReadShareCount);
        VERIFY_ARE_EQUAL(1ul, newOutputAsHeader->_ulWriterCount);
        VERIFY_ARE_EQUAL(0ul, newOutputAsHeader->_ulWriteShareCount);
    }

    TEST_METHOD(ClosingSecondaryScreenBufferCancelsSuspendedWriteData)
    {
        auto& g = ServiceLocator::LocateGlobals();
        auto& gci = g.getConsoleInformation();
        const auto& existingOutput = gci.GetActiveOutputBuffer();

        gci.LockConsole();
        const auto unlock = wil::scope_exit([&] { gci.UnlockConsole(); });

        TestDeviceComm deviceComm;
        auto* const previousDeviceComm = g.pDeviceComm;
        g.pDeviceComm = &deviceComm;
        const auto restoreDeviceComm = wil::scope_exit([&] { g.pDeviceComm = previousDeviceComm; });

        const auto previousFlags = gci.Flags;
        const auto restoreFlags = wil::scope_exit([&] { gci.Flags = previousFlags; });

        auto& previousCurrentScreenBuffer = gci.GetActiveOutputBuffer();
        const auto restoreCurrentScreenBuffer = wil::scope_exit([&] { gci.SetActiveOutputBuffer(previousCurrentScreenBuffer); });

        ConsoleProcessHandle processHandle{ GetCurrentProcessId(), GetCurrentThreadId(), 0 };
        deviceComm.processHandle = &processHandle;

        SCREEN_INFORMATION* secondaryOutput = nullptr;
        VERIFY_NT_SUCCESS(SCREEN_INFORMATION::CreateInstance(existingOutput.GetViewport().Dimensions(),
                                                             existingOutput.GetDesiredFont(),
                                                             existingOutput.GetCurrentFont(),
                                                             existingOutput.GetBufferSize().Dimensions(),
                                                             existingOutput.GetAttributes(),
                                                             existingOutput.GetPopupAttributes(),
                                                             existingOutput.GetTextBuffer().GetCursor().GetSize(),
                                                             &secondaryOutput));
        SCREEN_INFORMATION::s_InsertScreenBuffer(secondaryOutput);

        std::unique_ptr<ConsoleHandleData> firstHandle;
        VERIFY_SUCCEEDED(secondaryOutput->AllocateIoHandle(ConsoleHandleData::HandleType::Output,
                                                           GENERIC_READ | GENERIC_WRITE,
                                                           FILE_SHARE_READ | FILE_SHARE_WRITE,
                                                           firstHandle));

        std::unique_ptr<ConsoleHandleData> secondHandle;
        VERIFY_SUCCEEDED(secondaryOutput->AllocateIoHandle(ConsoleHandleData::HandleType::Output,
                                                           GENERIC_READ | GENERIC_WRITE,
                                                           FILE_SHARE_READ | FILE_SHARE_WRITE,
                                                           secondHandle));

        deviceComm.objectHandle = firstHandle.get();

        CONSOLE_API_MSG msg;
        msg._pDeviceComm = &deviceComm;
        msg.Descriptor.Process = TestDeviceComm::ProcessToken;
        msg.Descriptor.Object = TestDeviceComm::ObjectToken;
        msg.msgHeader.ApiNumber = API_NUMBER_WRITECONSOLE;
        msg.u.consoleMsgL1.WriteConsole.Unicode = TRUE;

        WI_ClearAllFlags(gci.Flags, CONSOLE_SUSPENDED | CONSOLE_SELECTING | CONSOLE_SCROLLBAR_TRACKING);
        WI_SetFlag(gci.Flags, CONSOLE_SUSPENDED);

        ApiRoutines routines;
        size_t written = 0;
        VERIFY_ARE_EQUAL(CONSOLE_STATUS_WAIT, routines.WriteConsoleWImpl(*secondaryOutput, L"hello", written, &msg));

        // Closing one of two open handles keeps the screen buffer alive and the write queued.
        firstHandle.reset();
        VERIFY_ARE_EQUAL(0u, deviceComm.completeCount);

        // Closing the final handle deletes the secondary screen buffer and must cancel its queued write first.
        secondHandle.reset();
        VERIFY_ARE_EQUAL(1u, deviceComm.completeCount);
        VERIFY_ARE_EQUAL(STATUS_ALERTED, deviceComm.lastStatus);
        VERIFY_ARE_EQUAL(0u, deviceComm.lastInformation);

        // Resuming output must find no stale WriteData referencing the freed screen buffer.
        WI_ClearFlag(gci.Flags, CONSOLE_SUSPENDED);
        VERIFY_IS_FALSE(gci.OutputQueue.NotifyWaiters(true));
    }

    TEST_METHOD(ClosingAlternateScreenBufferPreservesSuspendedWriteData)
    {
        auto& g = ServiceLocator::LocateGlobals();
        auto& gci = g.getConsoleInformation();
        const auto& existingOutput = gci.GetActiveOutputBuffer();

        gci.LockConsole();
        const auto unlock = wil::scope_exit([&] { gci.UnlockConsole(); });

        TestDeviceComm deviceComm;
        auto* const previousDeviceComm = g.pDeviceComm;
        g.pDeviceComm = &deviceComm;
        const auto restoreDeviceComm = wil::scope_exit([&] { g.pDeviceComm = previousDeviceComm; });

        const auto previousFlags = gci.Flags;
        const auto restoreFlags = wil::scope_exit([&] { gci.Flags = previousFlags; });

        auto& previousCurrentScreenBuffer = gci.GetActiveOutputBuffer();
        const auto restoreCurrentScreenBuffer = wil::scope_exit([&] { gci.SetActiveOutputBuffer(previousCurrentScreenBuffer); });

        ConsoleProcessHandle processHandle{ GetCurrentProcessId(), GetCurrentThreadId(), 0 };
        deviceComm.processHandle = &processHandle;

        SCREEN_INFORMATION* mainOutput = nullptr;
        VERIFY_NT_SUCCESS(SCREEN_INFORMATION::CreateInstance(existingOutput.GetViewport().Dimensions(),
                                                             existingOutput.GetDesiredFont(),
                                                             existingOutput.GetCurrentFont(),
                                                             existingOutput.GetBufferSize().Dimensions(),
                                                             existingOutput.GetAttributes(),
                                                             existingOutput.GetPopupAttributes(),
                                                             existingOutput.GetTextBuffer().GetCursor().GetSize(),
                                                             &mainOutput));
        SCREEN_INFORMATION::s_InsertScreenBuffer(mainOutput);

        std::unique_ptr<ConsoleHandleData> mainHandle;
        VERIFY_SUCCEEDED(mainOutput->AllocateIoHandle(ConsoleHandleData::HandleType::Output,
                                                      GENERIC_READ | GENERIC_WRITE,
                                                      FILE_SHARE_READ | FILE_SHARE_WRITE,
                                                      mainHandle));

        VERIFY_NT_SUCCESS(mainOutput->UseAlternateScreenBuffer(mainOutput->GetAttributes()));
        auto& altOutput = mainOutput->GetActiveBuffer();
        VERIFY_ARE_NOT_EQUAL(mainOutput, &altOutput);

        deviceComm.objectHandle = mainHandle.get();

        CONSOLE_API_MSG msg;
        msg._pDeviceComm = &deviceComm;
        msg.Descriptor.Process = TestDeviceComm::ProcessToken;
        msg.Descriptor.Object = TestDeviceComm::ObjectToken;
        msg.msgHeader.ApiNumber = API_NUMBER_WRITECONSOLE;
        msg.u.consoleMsgL1.WriteConsole.Unicode = TRUE;

        WI_ClearAllFlags(gci.Flags, CONSOLE_SUSPENDED | CONSOLE_SELECTING | CONSOLE_SCROLLBAR_TRACKING);
        WI_SetFlag(gci.Flags, CONSOLE_SUSPENDED);

        ApiRoutines routines;
        size_t written = 0;
        VERIFY_ARE_EQUAL(CONSOLE_STATUS_WAIT, routines.WriteConsoleWImpl(altOutput, L"hello", written, &msg));

        // Exiting the alternate screen buffer deletes altOutput but must keep writes bound to mainOutput queued.
        altOutput.UseMainScreenBuffer();
        VERIFY_ARE_EQUAL(0u, deviceComm.completeCount);

        // Resuming output flushes the queued write to mainOutput.
        WI_ClearFlag(gci.Flags, CONSOLE_SUSPENDED);
        VERIFY_IS_TRUE(gci.OutputQueue.NotifyWaiters(true));
        VERIFY_ARE_EQUAL(1u, deviceComm.completeCount);
        VERIFY_ARE_EQUAL(STATUS_SUCCESS, deviceComm.lastStatus);
        VERIFY_ARE_EQUAL(5u, deviceComm.lastInformation);
        VERIFY_ARE_EQUAL(L"hello", mainOutput->GetTextBuffer().GetRowByOffset(0).GetText().substr(0, 5));

        gci.SetActiveOutputBuffer(previousCurrentScreenBuffer);
        mainHandle.reset();
    }
};
