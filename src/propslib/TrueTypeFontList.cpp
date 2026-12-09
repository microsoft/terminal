// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "precomp.h"

#include "TrueTypeFontList.hpp"

#include "RegistrySerialization.hpp"

#pragma hdrstop

#define DEFAULT_NON_DBCS_FONTFACE L"Consolas"

SINGLE_LIST_ENTRY TrueTypeFontList::s_ttFontList;

static WORD ConvertStringToDec(__in LPCWSTR lpch)
{
    WCHAR ch;
    WORD val = 0;

    while ((ch = *lpch) != TEXT('\0'))
    {
        if (TEXT('0') <= ch && ch <= TEXT('9'))
            val = (val * 10) + (ch - TEXT('0'));
        else
            break;

        lpch++;
    }

    return val;
}

// Each value under `Software\Microsoft\Windows NT\CurrentVersion\Console\TrueTypeFont` maps a code page to a TrueType font.
// "0" and "00" both parse as code page 0, which the propsheet uses as the list of allowed non-East-Asian TrueType fonts.
// For any other code page (e.g. 932, 936) the value is the default font for it (see TrueTypeFontList::s_SearchByCodePage).
// A leading BOLD_MARK ('*') disables bold for that font.
//
// The value was originally designed to be a REG_MULTI_SZ with 2 names (FaceName1 and FaceName2),
// presumably the localized and English name of the same font, because GDI enumerates a font by
// the name for the *system locale* (not the UI language). On an en-US system locale MS Gothic's
// Japanese name is enumerated as "MS Gothic", and on a ja-JP system locale "NSimSun" stays "NSimSun".
// The propsheet compares names using string comparisons, so it needed both names to find a font.
//
// However, at no point since Windows 2000 have REG_MULTI_SZ values been used.
// And since Windows 10 RS2 and the introduction of this code a parsing bug meant FaceName2 was garbage anyway.
// No one noticed, so FaceName2 is effectively dead. It's now parsed correctly again (empty for REG_SZ).
//
// The entire file could effectively be replaced with a hardcoded UI CP -> FaceName1 LUT.
// Why I didn't do that? I'm wondering the same.
[[nodiscard]] NTSTATUS TrueTypeFontList::s_Initialize()
{
    HKEY hkRegistry;

    // Prevent memory leak. Delete if it's already allocated before refilling it.
    LOG_IF_FAILED(s_Destroy());

    const auto Status = RegistrySerialization::s_OpenKey(HKEY_LOCAL_MACHINE,
                                                         MACHINE_REGISTRY_CONSOLE_TTFONT_WIN32_PATH,
                                                         &hkRegistry);
    if (SUCCEEDED_NTSTATUS(Status))
    {
        for (DWORD index = 0;; index++)
        {
            WCHAR name[512];
            WCHAR data[512];
            DWORD cchName = ARRAYSIZE(name);
            DWORD cbData = sizeof(data);
            DWORD type = 0;

            const auto result = RegEnumValueW(hkRegistry, index, &name[0], &cchName, nullptr, &type, reinterpret_cast<BYTE*>(&data[0]), &cbData);
            if (result == ERROR_MORE_DATA)
            {
                continue;
            }
            if (result != ERROR_SUCCESS)
            {
                break;
            }
            // Values are either a REG_SZ with 1 face name, or a REG_MULTI_SZ with 2.
            if (type != REG_SZ && type != REG_MULTI_SZ)
            {
                continue;
            }

            const auto pTTFontList = static_cast<TTFONTLIST*>(HeapAlloc(GetProcessHeap(), 0, sizeof(TTFONTLIST)));
            memset(pTTFontList, 1, sizeof(TTFONTLIST));
            if (pTTFontList == nullptr)
            {
                break;
            }

            // The data isn't guaranteed to be null-terminated, so we must only rely on cbData.
            til::split_iterator faces{ std::wstring_view{ &data[0], cbData / sizeof(WCHAR) }, L'\0' };
            const auto parseFaceName = [&](WCHAR(&dst)[LF_FACESIZE]) {
                auto face = faces.next();

                if (!face.empty() && face.front() == BOLD_MARK)
                {
                    pTTFontList->fDisableBold = TRUE;
                    face = til::safe_slice_abs(face, 1, face.size());
                }

                StringCchCopyNW(&dst[0], ARRAYSIZE(dst), face.data(), face.size());
            };

            pTTFontList->fDisableBold = FALSE;
            pTTFontList->CodePage = ConvertStringToDec(&name[0]);
            parseFaceName(pTTFontList->FaceName1);
            parseFaceName(pTTFontList->FaceName2);

            PushEntryList(&s_ttFontList, &(pTTFontList->List));
        }

        RegCloseKey(hkRegistry);
    }

    return STATUS_SUCCESS;
}

[[nodiscard]] NTSTATUS TrueTypeFontList::s_Destroy()
{
    while (s_ttFontList.Next != nullptr)
    {
        auto pTTFontList = (LPTTFONTLIST)PopEntryList(&s_ttFontList);

        if (pTTFontList != nullptr)
        {
            HeapFree(GetProcessHeap(), 0, pTTFontList);
        }
    }

    s_ttFontList.Next = nullptr;

    return STATUS_SUCCESS;
}

LPTTFONTLIST TrueTypeFontList::s_SearchByName(_In_opt_ LPCWSTR pwszFace,
                                              _In_ BOOL fCodePage,
                                              _In_ UINT CodePage)
{
    auto pTemp = s_ttFontList.Next;

    // FaceName2 is usually empty.
    // Without this check, an empty pwszFace would match any entry.
    if (pwszFace && *pwszFace)
    {
        while (pTemp != nullptr)
        {
            auto pTTFontList = (LPTTFONTLIST)pTemp;

            if ((wcscmp(pwszFace, pTTFontList->FaceName1) == 0 ||
                 wcscmp(pwszFace, pTTFontList->FaceName2) == 0) &&
                (!fCodePage || pTTFontList->CodePage == CodePage))
            {
                return pTTFontList;
            }

            pTemp = pTemp->Next;
        }
    }

    return nullptr;
}

[[nodiscard]] NTSTATUS TrueTypeFontList::s_SearchByCodePage(const UINT uiCodePage,
                                                            _Out_writes_(cchFaceName) PWSTR pwszFaceName,
                                                            const size_t cchFaceName)
{
    auto status = STATUS_SUCCESS;
    auto fFontFound = FALSE;

    // Look through our list entries to see if we can find a corresponding truetype font for this codepage
    for (auto pListEntry = s_ttFontList.Next; pListEntry != nullptr && !fFontFound; pListEntry = pListEntry->Next)
    {
        auto pTTFontEntry = (LPTTFONTLIST)pListEntry;
        if (pTTFontEntry->CodePage == uiCodePage)
        {
            // found a match, use this font's primary facename
            status = StringCchCopyW(pwszFaceName, cchFaceName, pTTFontEntry->FaceName1);
            fFontFound = TRUE;
        }
    }

    if (!fFontFound)
    {
        status = StringCchCopyW(pwszFaceName, cchFaceName, DEFAULT_NON_DBCS_FONTFACE);
    }

    return status;
}
