// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "precomp.h"
#include "WexTestClass.h"
#include "../../inc/consoletaeftemplates.hpp"

#include "ApiRoutines.h"
#include "CommonState.hpp"
#include "../interactivity/inc/ServiceLocator.hpp"
#include "../server/ApiSorter.h"
#include "../server/DeviceComm.h"
#include "../server/ProcessHandle.h"

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;
using Microsoft::Console::Interactivity::ServiceLocator;

namespace
{
    // Handle IDs are the ConsoleProcessHandle/ConsoleHandleData pointers themselves.
    struct TestDeviceComm final : IDeviceComm
    {
        mutable NTSTATUS status = STATUS_PENDING;

        HRESULT SetServerInformation(_In_ CD_IO_SERVER_INFORMATION* const) const noexcept override { return E_NOTIMPL; }
        HRESULT ReadIo(_In_opt_ PCONSOLE_API_MSG const, _Out_ CONSOLE_API_MSG* const) const noexcept override { return E_NOTIMPL; }
        HRESULT CompleteIo(_In_ CD_IO_COMPLETE* const completion) const noexcept override
        {
            status = completion->IoStatus.Status;
            return S_OK;
        }
        HRESULT ReadInput(_In_ CD_IO_OPERATION* const) const noexcept override { return E_NOTIMPL; }
        HRESULT WriteOutput(_In_ CD_IO_OPERATION* const) const noexcept override { return E_NOTIMPL; }
        HRESULT AllowUIAccess() const noexcept override { return E_NOTIMPL; }
        ULONG_PTR PutHandle(const void* handle) noexcept override { return reinterpret_cast<ULONG_PTR>(handle); }
        void* GetHandle(ULONG_PTR id) const noexcept override { return reinterpret_cast<void*>(id); }
        HRESULT GetServerHandle(_Out_ HANDLE* handle) const noexcept override
        {
            *handle = nullptr;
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

    TEST_METHOD(RemovingScreenBufferCancelsSuspendedWriteData)
    {
        auto& g = ServiceLocator::LocateGlobals();
        auto& gci = g.getConsoleInformation();
        auto& previousOutput = gci.GetActiveOutputBuffer();

        gci.LockConsole();
        const auto unlock = wil::scope_exit([&] { gci.UnlockConsole(); });

        TestDeviceComm deviceComm;
        auto* const previousDeviceComm = g.pDeviceComm;
        g.pDeviceComm = &deviceComm;
        const auto previousFlags = gci.Flags;
        const auto restore = wil::scope_exit([&] {
            g.pDeviceComm = previousDeviceComm;
            gci.Flags = previousFlags;
        });

        SCREEN_INFORMATION* output = nullptr;
        VERIFY_NT_SUCCESS(SCREEN_INFORMATION::CreateInstance(
            previousOutput.GetViewport().Dimensions(),
            previousOutput.GetDesiredFont(),
            previousOutput.GetCurrentFont(),
            previousOutput.GetBufferSize().Dimensions(),
            previousOutput.GetAttributes(),
            previousOutput.GetPopupAttributes(),
            previousOutput.GetTextBuffer().GetCursor().GetSize(),
            &output));
        SCREEN_INFORMATION::s_InsertScreenBuffer(output);

        std::unique_ptr<ConsoleHandleData> handle;
        VERIFY_SUCCEEDED(output->AllocateIoHandle(
            ConsoleHandleData::HandleType::Output,
            GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            handle));

        VERIFY_NT_SUCCESS(output->UseAlternateScreenBuffer(output->GetAttributes()));
        auto& altOutput = output->GetActiveBuffer();

        ConsoleProcessHandle process{ GetCurrentProcessId(), GetCurrentThreadId(), 0 };
        CONSOLE_API_MSG msg;
        msg._pDeviceComm = &deviceComm;
        msg.Descriptor.Process = deviceComm.PutHandle(&process);
        msg.Descriptor.Object = deviceComm.PutHandle(handle.get());
        msg.msgHeader.ApiNumber = API_NUMBER_WRITECONSOLE;
        msg.u.consoleMsgL1.WriteConsole.Unicode = TRUE;

        WI_SetFlag(gci.Flags, CONSOLE_SUSPENDED);

        ApiRoutines routines;
        size_t written = 0;
        VERIFY_ARE_EQUAL(CONSOLE_STATUS_WAIT, routines.WriteConsoleWImpl(altOutput, L"hello", written, &msg));

        // The write is bound to the main buffer, so deleting the alternate one must keep it queued.
        altOutput.UseMainScreenBuffer();
        VERIFY_ARE_EQUAL(STATUS_PENDING, deviceComm.status);

        // Closing the last handle deletes the buffer and must cancel the write first.
        // In practice, condrv only sends CLOSE_OBJECT after the client's pending IO is gone,
        // e.g. via CancelSynchronousIo, but conhost isn't told about the cancellation.
        handle.reset();
        VERIFY_ARE_EQUAL(STATUS_ALERTED, deviceComm.status);

        // Resuming output must find no WriteData referencing the deleted buffer.
        WI_ClearFlag(gci.Flags, CONSOLE_SUSPENDED);
        VERIFY_IS_FALSE(gci.OutputQueue.NotifyWaiters(true));
    }
};
