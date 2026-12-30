// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

// Keep in sync with TerminalTheme.cs
typedef struct _TerminalTheme
{
    COLORREF DefaultBackground;
    COLORREF DefaultForeground;
    COLORREF DefaultSelectionBackground;
    uint32_t CursorStyle; // This will be converted to Terminal::CursorStyle, but C# cannot marshal an enum type and have it fit in a size_t.
    COLORREF ColorTable[16];
} TerminalTheme;

typedef void* PTERM;
typedef void(__stdcall* PSIZECB)(til::size newSize);
typedef void(__stdcall* PSCROLLCB)(BOOL applyViewportTop, int viewportTop, int viewportHeight, int bufferHeight);
typedef void(__stdcall* PSTRINGANDLENGTHCB)(const wchar_t* data, int size);
typedef void(__stdcall* PNULLARYCB)();

typedef struct _TerminalDispatcherCallouts
{
    bool(__stdcall* pfnDispatcherTryEnqueueWork)(void* context, int priority, void* work);
    bool(__stdcall* pfnDispatcherHasThreadAccess)(void* context);
    // Context which will be passed back to the above function pointers.
    void* context;
} TerminalDispatcherCallouts;

#define TERMINAL_API_TABLE(XX)                                                                                 \
    XX(CalculateResize, _In_ til::CoordType, width, _In_ til::CoordType, height, _Out_ til::size*, dimensions) \
    XX(CopySelectionToClipboard)                                                                               \
    XX(DpiChanged, int, newDpi)                                                                                \
    XX(GetSelection, const wchar_t**, out)                                                                     \
    XX(IsSelectionActive, bool*, out)                                                                          \
    XX(PasteText, LPCWSTR, data)                                                                               \
    XX(RegisterConnectionSizeChangedCallback, PSIZECB, callback)                                               \
    XX(RegisterCopyToClipboardCallback, PSTRINGANDLENGTHCB, callback)                                          \
    XX(RegisterPasteRequestedCallback, PNULLARYCB, callback)                                                   \
    XX(RegisterScrollCallback, PSCROLLCB, callback)                                                            \
    XX(RegisterWriteCallback, PSTRINGANDLENGTHCB, callback)                                                    \
    XX(SendCharEvent, wchar_t, ch, WORD, scanCode, WORD, flags)                                                \
    XX(SendKeyEvent, WORD, vkey, WORD, scanCode, WORD, flags, bool, keyDown)                                   \
    XX(SendOutput, LPCWSTR, data)                                                                              \
    XX(SetTheme, TerminalTheme, theme, LPCWSTR, fontFamily, til::CoordType, fontSize, int, newDpi)             \
    XX(TriggerResize, _In_ til::CoordType, width, _In_ til::CoordType, height, _Out_ til::size*, dimensions)   \
    XX(TriggerResizeWithDimension, _In_ til::size, dimensions, _Out_ til::size*, dimensionsInPixels)           \
    XX(UserScroll, int, viewTop)

extern "C" {
#define API_NAME(name) Terminal##name
#define GENERATOR_0(name) \
    __declspec(dllexport) HRESULT __stdcall API_NAME(name)(PTERM);
#define GENERATOR_1(name, t1, a1) \
    __declspec(dllexport) HRESULT __stdcall API_NAME(name)(PTERM, t1);
#define GENERATOR_2(name, t1, a1, t2, a2) \
    __declspec(dllexport) HRESULT __stdcall API_NAME(name)(PTERM, t1, t2);
#define GENERATOR_3(name, t1, a1, t2, a2, t3, a3) \
    __declspec(dllexport) HRESULT __stdcall API_NAME(name)(PTERM, t1, t2, t3);
#define GENERATOR_4(name, t1, a1, t2, a2, t3, a3, t4, a4) \
    __declspec(dllexport) HRESULT __stdcall API_NAME(name)(PTERM, t1, t2, t3, t4);
#define GENERATOR_N(name, t1, a1, t2, a2, t3, a3, t4, a4, MACRO, ...) MACRO
#define GENERATOR(...)                                                                                                                            \
    GENERATOR_N(__VA_ARGS__, GENERATOR_4, GENERATOR_4, GENERATOR_3, GENERATOR_3, GENERATOR_2, GENERATOR_2, GENERATOR_1, GENERATOR_1, GENERATOR_0) \
    (__VA_ARGS__)
TERMINAL_API_TABLE(GENERATOR)
#undef GENERATOR
#undef GENERATOR_0
#undef GENERATOR_1
#undef GENERATOR_2
#undef GENERATOR_3
#undef GENERATOR_4
#undef GENERATOR_N
#undef API_NAME

__declspec(dllexport) HRESULT __stdcall CreateTerminal(HWND parentHwnd, TerminalDispatcherCallouts dispatcherCallouts, _Out_ void** hwnd, _Out_ PTERM* terminal);
__declspec(dllexport) void __stdcall DestroyTerminal(PTERM terminal);
};
