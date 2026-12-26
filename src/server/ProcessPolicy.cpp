// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "precomp.h"

#include "ProcessPolicy.h"

#include "../inc/conint.h"

// Process Policies
// These policies have a very narrow purpose: prevent lower-IL applications
// from *writing actual input* and *reading buffer contents*.
//
// Read Operations
// - ReadConsoleOutput, ReadConsoleOutputString
// - GetConsoleCommandHistory (command history is printed in the buffer, after all)
//
// Write Operations
// - WriteConsoleInput
// - AddConsoleAlias (aliases transform user input)
//
// Other operations like "clear the history" and "check how many
// entries are in the history" are not guarded because they are
// not considered sensitive information.

[[nodiscard]]
static HRESULT s_GetIntegrityLevel(const HANDLE hToken,
                                   DWORD& dwIntegrityLevel) noexcept
{
    dwIntegrityLevel = 0;

    // Get the Integrity level.
    wil::unique_tokeninfo_ptr<TOKEN_MANDATORY_LABEL> tokenLabel;
    RETURN_IF_FAILED(wil::get_token_information_nothrow(tokenLabel, hToken));

    dwIntegrityLevel = *GetSidSubAuthority(tokenLabel->Label.Sid,
                                           (DWORD)(UCHAR)(*GetSidSubAuthorityCount(tokenLabel->Label.Sid) - 1));

    return S_OK;
}

[[nodiscard]]
static HRESULT s_CheckIntegrityLevelPolicy(const HANDLE hOtherToken,
                                           bool& fIsWrongWayBlocked) noexcept
{
    // If we cannot determine the policy status, then we block access by default.
    fIsWrongWayBlocked = true;

    // Tokens with *any* restrictions should not be allowed wrong-way verbs.
    // This dumb API returns FALSE if it succeeded and was truly FALSE _or_ failed and we don't know.
    SetLastError(ERROR_SUCCESS); // ...but it does not clear the error on success, so we have to.
    BOOL restricted = IsTokenRestricted(hOtherToken);
    if (restricted || GetLastError() != ERROR_SUCCESS)
    {
        // Restricted _or_ failed, the determination is complete.
        // We don't need to check integrity levels.
        return S_OK;
    }

    // This is a magic value, we don't need to free it.
    const HANDLE hMyToken = GetCurrentProcessToken();

    DWORD dwMyIntegrityLevel;
    RETURN_IF_FAILED(s_GetIntegrityLevel(hMyToken, dwMyIntegrityLevel));

    DWORD dwOtherIntegrityLevel;
    RETURN_IF_FAILED(s_GetIntegrityLevel(hOtherToken, dwOtherIntegrityLevel));

    // If the other process is at or above the conhost's integrity, we allow the verbs.
    if (dwOtherIntegrityLevel >= dwMyIntegrityLevel)
    {
        fIsWrongWayBlocked = false;
    }

    return S_OK;
}

// Routine Description:
// - Constructs a new instance of the process policy class.
// Arguments:
// - All arguments specify a true/false status to a policy that could be applied to a console client app.
ConsoleProcessPolicy::ConsoleProcessPolicy(const bool fCanReadOutputBuffer,
                                           const bool fCanWriteInputBuffer) :
    _fCanReadOutputBuffer(fCanReadOutputBuffer),
    _fCanWriteInputBuffer(fCanWriteInputBuffer)
{
}

// Routine Description:
// - Destructs an instance of the process policy class.
ConsoleProcessPolicy::~ConsoleProcessPolicy() = default;

// Routine Description:
// - Opens the process token for the given handle and resolves the application model policies
//   that apply to the given process handle. This may reveal restrictions on operations that are
//   supposed to be enforced against a given console client application.
// Arguments:
// - hProcess - Handle to a connected process
// Return Value:
// - ConsoleProcessPolicy object containing resolved policy data.
ConsoleProcessPolicy ConsoleProcessPolicy::s_CreateInstance(const HANDLE hProcess)
{
    // If we cannot determine the policy status, then we block access by default.
    auto fCanReadOutputBuffer = false;
    auto fCanWriteInputBuffer = false;

    wil::unique_handle hToken;
    if (LOG_IF_WIN32_BOOL_FALSE(OpenProcessToken(hProcess, TOKEN_READ, &hToken)))
    {
        auto fIsWrongWayBlocked = true;

        // First check AppModel Policy:
        LOG_IF_FAILED(Microsoft::Console::Internal::ProcessPolicy::CheckAppModelPolicy(hToken.get(), fIsWrongWayBlocked));

        // If we're not restricted by AppModel Policy, also check for Integrity Level below our own.
        if (!fIsWrongWayBlocked)
        {
            LOG_IF_FAILED(s_CheckIntegrityLevelPolicy(hToken.get(), fIsWrongWayBlocked));
        }

        // If we're not blocking wrong way verbs, adjust the read/write policies to permit read out and write in.
        if (!fIsWrongWayBlocked)
        {
            fCanReadOutputBuffer = true;
            fCanWriteInputBuffer = true;
        }
    }

    return ConsoleProcessPolicy(fCanReadOutputBuffer, fCanWriteInputBuffer);
}

// Routine Description:
// - Determines whether a console client should be allowed to read back from the output buffers.
// - This includes any of our classic APIs which could allow retrieving data from the output "screen buffer".
// Arguments:
// - <none>
// Return Value:
// - True if read back is allowed. False otherwise.
bool ConsoleProcessPolicy::CanReadOutputBuffer() const
{
    return _fCanReadOutputBuffer;
}

// Routine Description:
// - Determines whether a console client should be allowed to write to the input buffers.
// - This includes any of our classic APIs which could allow inserting data into the input buffer.
// Arguments:
// - <none>
// Return Value:
// - True if writing input is allowed. False otherwise.
bool ConsoleProcessPolicy::CanWriteInputBuffer() const
{
    return _fCanWriteInputBuffer;
}
