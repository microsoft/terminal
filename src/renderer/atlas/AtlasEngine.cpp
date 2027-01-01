// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "AtlasEngine.h"

#include <til/unicode.h>

#include "Backend.h"
#include "BuiltinGlyphs.h"
#include "DWriteTextAnalysis.h"
#include "../../interactivity/win32/CustomWindowMessages.h"

#include "../types/inc/ColorFix.hpp"

// #### NOTE ####
// This file should only contain methods that are only accessed by the caller of Present() (the "Renderer" class).
// Basically this file poses the "synchronization" point between the concurrently running
// general IRenderEngine API (like the Invalidate*() methods) and the Present() method
// and thus may access both _r and _api.

#pragma warning(disable : 4100) // '...': unreferenced formal parameter
#pragma warning(disable : 4127) // conditional expression is constant
// Disable a bunch of warnings which get in the way of writing performant code.
#pragma warning(disable : 26429) // Symbol 'data' is never tested for nullness, it can be marked as not_null (f.23).
#pragma warning(disable : 26446) // Prefer to use gsl::at() instead of unchecked subscript operator (bounds.4).
#pragma warning(disable : 26459) // You called an STL function '...' with a raw pointer parameter at position '...' that may be unsafe [...].
#pragma warning(disable : 26481) // Don't use pointer arithmetic. Use span instead (bounds.1).
#pragma warning(disable : 26490) // Don't use reinterpret_cast (type.1).
#pragma warning(disable : 26482) // Only index into arrays using constant expressions (bounds.2).

using namespace Microsoft::Console::Render::Atlas;

#pragma warning(suppress : 26455) // Default constructor may not throw. Declare it 'noexcept' (f.6).
AtlasEngine::AtlasEngine()
{
#ifdef NDEBUG
    THROW_IF_FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(_p.d2dFactory), nullptr, reinterpret_cast<void**>(_p.d2dFactory.addressof())));
#else
    static constexpr D2D1_FACTORY_OPTIONS options{ .debugLevel = D2D1_DEBUG_LEVEL_INFORMATION };
    THROW_IF_FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(_p.d2dFactory), &options, reinterpret_cast<void**>(_p.d2dFactory.addressof())));
#endif

    THROW_IF_FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(_p.dwriteFactory), reinterpret_cast<::IUnknown**>(_p.dwriteFactory.addressof())));
    _p.dwriteFactory4 = _p.dwriteFactory.try_query<IDWriteFactory4>();

    THROW_IF_FAILED(_p.dwriteFactory->GetSystemFontFallback(_api.systemFontFallback.addressof()));

    wil::com_ptr<IDWriteTextAnalyzer> textAnalyzer;
    THROW_IF_FAILED(_p.dwriteFactory->CreateTextAnalyzer(textAnalyzer.addressof()));
    _p.textAnalyzer = textAnalyzer.query<IDWriteTextAnalyzer1>();
}

#pragma region IRenderEngine

// StartPaint() is called while the console buffer lock is being held.
// --> Put as little in here as possible.
[[nodiscard]] HRESULT AtlasEngine::StartPaint() noexcept
try
{
    if (const auto hwnd = _api.s->target->hwnd)
    {
        RECT rect;
        LOG_IF_WIN32_BOOL_FALSE(GetClientRect(hwnd, &rect));
        std::ignore = SetWindowSize({ rect.right - rect.left, rect.bottom - rect.top });

        if (_api.invalidatedTitle)
        {
            LOG_IF_WIN32_BOOL_FALSE(PostMessageW(hwnd, CM_UPDATE_TITLE, 0, 0));
            _api.invalidatedTitle = false;
        }
    }

    if (_p.s != _api.s)
    {
        _handleSettingsUpdate();
    }

    if constexpr (ATLAS_DEBUG_DISABLE_PARTIAL_INVALIDATION)
    {
        _api.invalidatedRows = invalidatedRowsAll;
        _api.scrollOffset = 0;
    }

    // Clamp invalidation rects into valid value ranges.
    {
        _api.invalidatedCursorArea.left = std::min(_api.invalidatedCursorArea.left, _p.s->viewportCellCount.x);
        _api.invalidatedCursorArea.top = std::min(_api.invalidatedCursorArea.top, _p.s->viewportCellCount.y);
        _api.invalidatedCursorArea.right = clamp(_api.invalidatedCursorArea.right, _api.invalidatedCursorArea.left, _p.s->viewportCellCount.x);
        _api.invalidatedCursorArea.bottom = clamp(_api.invalidatedCursorArea.bottom, _api.invalidatedCursorArea.top, _p.s->viewportCellCount.y);
    }
    {
        _api.invalidatedRows.start = std::min(_api.invalidatedRows.start, _p.s->viewportCellCount.y);
        _api.invalidatedRows.end = clamp(_api.invalidatedRows.end, _api.invalidatedRows.start, _p.s->viewportCellCount.y);
    }
    if (_api.scrollOffset)
    {
        const auto limit = gsl::narrow_cast<i16>(_p.s->viewportCellCount.y & 0x7fff);
        const auto offset = gsl::narrow_cast<i16>(clamp<int>(_api.scrollOffset, -limit, limit));
        const auto nothingInvalid = _api.invalidatedRows.start == _api.invalidatedRows.end;

        _api.scrollOffset = offset;

        // Mark the newly scrolled in rows as invalidated
        if (offset < 0)
        {
            const u16 begRow = _p.s->viewportCellCount.y + offset;
            _api.invalidatedRows.start = nothingInvalid ? begRow : std::min(_api.invalidatedRows.start, begRow);
            _api.invalidatedRows.end = _p.s->viewportCellCount.y;
        }
        else
        {
            const u16 endRow = offset;
            _api.invalidatedRows.start = 0;
            _api.invalidatedRows.end = nothingInvalid ? endRow : std::max(_api.invalidatedRows.end, endRow);
        }
    }

    if (_api.invalidatedRows.empty() && _api.invalidatedCursorArea.empty() && !RequiresContinuousRedraw())
    {
        _api.invalidatedCursorArea = invalidatedAreaNone;
        _api.invalidatedRows = invalidatedRowsNone;
        _api.scrollOffset = 0;
        return S_FALSE;
    }

    _api.dirtyRect = {
        0,
        _api.invalidatedRows.start,
        _p.s->viewportCellCount.x,
        _api.invalidatedRows.end,
    };

    _p.dirtyRectInPx = {
        til::CoordTypeMax,
        til::CoordTypeMax,
        til::CoordTypeMin,
        til::CoordTypeMin,
    };
    _p.invalidatedRows = _api.invalidatedRows;
    _p.cursorRect = {};
    _p.scrollOffsetX = _api.viewportOffset.x;
    _p.scrollDeltaY = _api.scrollOffset;

    // This if condition serves 2 purposes:
    // * By setting top/bottom to the full height we ensure that we call Present() without
    //   any dirty rects and not Present1() on the first frame after the settings change.
    // * If the scrollOffset is so large that it scrolls the entire viewport, invalidatedRows will span
    //   the entire viewport as well. We need to set scrollOffset to 0 then, not just because scrolling
    //   the contents of the entire swap chain is redundant, but more importantly because the scroll rect
    //   is the subset of the contents that are being scrolled into. If you scroll the entire viewport
    //   then the scroll rect is empty, which Present1() will loudly complain about.
    if (_p.invalidatedRows == range<u16>{ 0, _p.s->viewportCellCount.y })
    {
        _p.MarkAllAsDirty();
    }

#if ATLAS_DEBUG_CONTINUOUS_REDRAW
    _p.MarkAllAsDirty();
#endif

    if (const auto offset = _p.scrollDeltaY)
    {
        if (offset < 0)
        {
            // scrollOffset/offset = -1
            // +----------+    +----------+
            // |          |    | xxxxxxxxx|
            // | xxxxxxxxx| -> |xxxxxxx   |
            // |xxxxxxx   |    |          |
            // +----------+    +----------+
            const auto dst = std::copy_n(_p.rows.begin() - offset, _p.rows.size() + offset, _p.rowsScratch.begin());
            std::copy_n(_p.rows.begin(), -offset, dst);
        }
        else
        {
            // scrollOffset/offset = 1
            // +----------+    +----------+
            // | xxxxxxxxx|    |          |
            // |xxxxxxx   | -> | xxxxxxxxx|
            // |          |    |xxxxxxx   |
            // +----------+    +----------+
            const auto dst = std::copy_n(_p.rows.end() - offset, offset, _p.rowsScratch.begin());
            std::copy_n(_p.rows.begin(), _p.rows.size() - offset, dst);
        }

        std::swap(_p.rows, _p.rowsScratch);

        // Now that the rows have scrolled, their cached dirty rects, naturally also need to do the same.
        // It doesn't really matter that some of these will end up being out of bounds,
        // because we'll call ShapedRow::Clear() later on which resets them.
        {
            const auto deltaPx = offset * _p.s->font->cellSize.y;
            for (const auto r : _p.rows)
            {
                r->dirtyTop += deltaPx;
                r->dirtyBottom += deltaPx;
            }
        }

        // Scrolling the background bitmap is a lot easier because we can rely on memmove which works
        // with both forwards and backwards copying. It's a mystery why the STL doesn't have this.
        {
            const auto srcOffset = std::max<ptrdiff_t>(0, -offset) * gsl::narrow_cast<ptrdiff_t>(_p.colorBitmapRowStride);
            const auto dstOffset = std::max<ptrdiff_t>(0, offset) * gsl::narrow_cast<ptrdiff_t>(_p.colorBitmapRowStride);
            const auto count = _p.colorBitmapDepthStride - std::max(srcOffset, dstOffset);
            assert(dstOffset >= 0 && dstOffset + count <= _p.colorBitmapDepthStride);
            assert(srcOffset >= 0 && srcOffset + count <= _p.colorBitmapDepthStride);

            auto src = _p.colorBitmap.data() + srcOffset;
            auto dst = _p.colorBitmap.data() + dstOffset;
            const auto bytes = count * sizeof(u32);

            for (size_t i = 0; i < 3; ++i)
            {
                // Avoid bumping the colorBitmapGeneration unless necessary. This approx. further halves
                // the (already small) GPU load. This could easily be replaced with some custom SIMD
                // to avoid going over the memory twice, but... that's a story for another day.
                if (memcmp(dst, src, bytes) != 0)
                {
                    memmove(dst, src, bytes);
                    _p.colorBitmapGenerations[i].bump();
                }

                src += _p.colorBitmapDepthStride;
                dst += _p.colorBitmapDepthStride;
            }
        }
    }

    // This serves two purposes. For each invalidated row, this will:
    // * Get the old dirty rect and mark that region as needing invalidation during the upcoming Present1(),
    //   because it'll now be replaced with something else (for instance nothing/whitespace).
    // * Clear() them to prepare them for the new incoming content from the TextBuffer.
    if (_p.invalidatedRows.non_empty())
    {
        const til::CoordType targetSizeX = _p.s->targetSize.x;
        const til::CoordType targetSizeY = _p.s->targetSize.y;

        _p.dirtyRectInPx.left = 0;
        _p.dirtyRectInPx.top = std::min(_p.dirtyRectInPx.top, _p.invalidatedRows.start * _p.s->font->cellSize.y);
        _p.dirtyRectInPx.right = targetSizeX;
        _p.dirtyRectInPx.bottom = std::max(_p.dirtyRectInPx.bottom, _p.invalidatedRows.end * _p.s->font->cellSize.y);

        for (auto y = _p.invalidatedRows.start; y < _p.invalidatedRows.end; ++y)
        {
            const auto r = _p.rows[y];
            const auto clampedTop = clamp(r->dirtyTop, 0, targetSizeY);
            const auto clampedBottom = clamp(r->dirtyBottom, 0, targetSizeY);

            if (clampedTop != clampedBottom)
            {
                _p.dirtyRectInPx.top = std::min(_p.dirtyRectInPx.top, clampedTop);
                _p.dirtyRectInPx.bottom = std::max(_p.dirtyRectInPx.bottom, clampedBottom);
            }

            r->Clear(y, _p.s->font->cellSize.y);
        }
    }

    return S_OK;
}
CATCH_RETURN()

[[nodiscard]] HRESULT AtlasEngine::EndPaint() noexcept
try
{
    _flushBufferLine();

    for (const auto r : _p.rows)
    {
        if (r->bitmap.revision != 0 && !r->bitmap.active)
        {
            r->bitmap = {};
        }
    }

    // PaintCursor() is only called when the cursor is visible, but we need to invalidate the cursor area
    // even if it isn't. Otherwise, a transition from a visible to an invisible cursor wouldn't be rendered.
    if (const auto r = _api.invalidatedCursorArea; r.non_empty())
    {
        _p.dirtyRectInPx.left = std::min(_p.dirtyRectInPx.left, r.left * _p.s->font->cellSize.x);
        _p.dirtyRectInPx.top = std::min(_p.dirtyRectInPx.top, r.top * _p.s->font->cellSize.y);
        _p.dirtyRectInPx.right = std::max(_p.dirtyRectInPx.right, r.right * _p.s->font->cellSize.x);
        _p.dirtyRectInPx.bottom = std::max(_p.dirtyRectInPx.bottom, r.bottom * _p.s->font->cellSize.y);
    }

    _api.invalidatedCursorArea = invalidatedAreaNone;
    _api.invalidatedRows = invalidatedRowsNone;
    _api.scrollOffset = 0;
    return S_OK;
}
CATCH_RETURN()

[[nodiscard]] HRESULT AtlasEngine::ScrollFrame() noexcept
{
    return S_OK;
}

[[nodiscard]] HRESULT AtlasEngine::PrepareRenderInfo(RenderFrameInfo info) noexcept
{
    // remove the highlighted regions that falls outside of the dirty region
    {
        // get the buffer origin relative to the viewport, and use it to calculate
        // the dirty region to be relative to the buffer origin
        const til::CoordType offsetX = _api.viewportOffset.x;
        const til::CoordType offsetY = _api.viewportOffset.y;
        const til::point bufferOrigin{ -offsetX, -offsetY };
        const auto dr = _api.dirtyRect.to_origin(bufferOrigin);

        _api.searchHighlights = til::point_span_subspan_within_rect(info.searchHighlights, dr);

        // do the same for the focused search highlight
        if (info.searchHighlightFocused)
        {
            const auto focusedStartY = info.searchHighlightFocused->start.y;
            const auto focusedEndY = info.searchHighlightFocused->end.y;
            const auto isFocusedInside = (focusedStartY >= dr.top && focusedStartY < dr.bottom) || (focusedEndY >= dr.top && focusedEndY < dr.bottom) || (focusedStartY < dr.top && focusedEndY >= dr.bottom);
            if (isFocusedInside)
            {
                _api.searchHighlightFocused = { info.searchHighlightFocused, 1 };
            }
        }

        _api.selectionSpans = til::point_span_subspan_within_rect(info.selectionSpans, dr);

        const u32 newSelectionColor{ static_cast<COLORREF>(info.selectionBackground) | 0xff000000 };
        if (_api.s->misc->selectionColor != newSelectionColor)
        {
            auto misc = _api.s.write()->misc.write();
            misc->selectionColor = newSelectionColor;
            // Select a black or white foreground based on the perceptual lightness of the background.
            misc->selectionForeground = ColorFix::GetLightness(newSelectionColor) < 0.5f ? 0xffffffff : 0xff000000;

            // We copied the selection colors into _p during StartPaint, which happened just before PrepareRenderInfo
            // This keeps their generations in sync.
            auto pm = _p.s.write()->misc.write();
            pm->selectionColor = misc->selectionColor;
            pm->selectionForeground = misc->selectionForeground;
        }
    }

    return S_OK;
}

[[nodiscard]] HRESULT AtlasEngine::ResetLineTransform() noexcept
{
    return S_OK;
}

[[nodiscard]] HRESULT AtlasEngine::PrepareLineTransform(const LineRendition lineRendition, const til::CoordType targetRow, const til::CoordType viewportLeft) noexcept
{
    const auto y = gsl::narrow_cast<u16>(clamp<til::CoordType>(targetRow, 0, _p.s->viewportCellCount.y - 1));
    _p.rows[y]->lineRendition = lineRendition;
    _api.lineRendition = lineRendition;
    return S_OK;
}

[[nodiscard]] HRESULT AtlasEngine::PaintBackground() noexcept
{
    return S_OK;
}

void AtlasEngine::_fillColorBitmap(const size_t y, const size_t x1, const size_t x2, const u32 fgColor, const u32 bgColor, const u32 ulColor) noexcept
{
    const auto bitmap = _p.colorBitmap.begin() + _p.colorBitmapRowStride * y;
    const auto shift = gsl::narrow_cast<u8>(_p.rows[y]->lineRendition != LineRendition::SingleWidth);
    auto beg = bitmap + (x1 << shift);
    auto end = bitmap + (x2 << shift);

    const u32 colors[] = {
        u32ColorPremultiply(bgColor),
        fgColor,
        ulColor,
    };

    // This fills the color in the background bitmap, and then in the foreground bitmap.
    for (size_t i = 0; i < 3; ++i)
    {
        const auto color = colors[i];

        for (auto it = beg; it != end; ++it)
        {
            if (*it != color)
            {
                _p.colorBitmapGenerations[i].bump();
                std::fill(it, end, color);
                break;
            }
        }

        // go to the same range in the same row, but in the foreground bitmap
        beg += _p.colorBitmapDepthStride;
        end += _p.colorBitmapDepthStride;
    }
}

// Method Description:
// - Applies the given highlighting colors to the columns in the highlighted regions within a given range.
// - Resumes from the last partially painted region if any.
// Arguments:
// - highlights: the list of highlighted regions (yet to be painted)
// - row: the row for which highlighted regions are to be painted
// - begX: the starting (inclusive) column to paint from (in Buffer coord)
// - endX: the ending (exclusive) column to paint up to (in Buffer coord)
// - fgColor: the foreground highlight color
// - bgColor: the background highlight color
// Returns:
// - S_OK if we painted successfully, else an appropriate HRESULT error code
[[nodiscard]] HRESULT AtlasEngine::_drawHighlighted(std::span<const til::point_span>& highlights, const u16 row, const u16 begX, const u16 endX, const u32 fgColor, const u32 bgColor) noexcept
try
{
    if (highlights.empty())
    {
        return S_OK;
    }

    const til::CoordType y = row;
    const til::CoordType x1 = begX;
    const til::CoordType x2 = endX;
    const auto offset = til::point{ _api.viewportOffset.x, _api.viewportOffset.y };
    auto it = highlights.begin();
    const auto itEnd = highlights.end();
    auto hiStart = it->start - offset;
    auto hiEnd = it->end - offset;

    // Nothing to paint if we haven't reached the row where the highlight region begins
    if (y < hiStart.y)
    {
        return S_OK;
    }

    // We might have painted a multi-line highlight region in the last call,
    // so we need to make sure we paint the whole region before moving on to
    // the next region.
    if (y > hiStart.y)
    {
        const auto isFinalRow = y == hiEnd.y;
        const auto end = isFinalRow ? std::min(hiEnd.x, x2) : x2;
        _fillColorBitmap(row, x1, end, fgColor, bgColor, fgColor);

        // Return early if we couldn't paint the whole region (either this was not the last row, or
        // it was the last row but the highlight ends outside of our x range.)
        // We will resume from here in the next call.
        if (!isFinalRow || hiEnd.x > x2)
        {
            return S_OK;
        }

        ++it;
    }

    // Pick a highlighted region and (try) to paint it
    while (it != itEnd)
    {
        hiStart = it->start - offset;
        hiEnd = it->end - offset;

        const auto isStartInside = y == hiStart.y && hiStart.x < x2;
        const auto isEndInside = y == hiEnd.y && hiEnd.x <= x2;
        if (isStartInside && isEndInside)
        {
            _fillColorBitmap(row, hiStart.x, static_cast<size_t>(hiEnd.x), fgColor, bgColor, fgColor);
            ++it;
        }
        else
        {
            // Paint the region partially if start is within the range.
            if (isStartInside)
            {
                const auto start = std::max(x1, hiStart.x);
                _fillColorBitmap(y, start, x2, fgColor, bgColor, fgColor);
            }

            break;
        }
    }

    // Shorten the list by removing processed regions
    highlights = { it, itEnd };

    return S_OK;
}
CATCH_RETURN()

constexpr bool isBidiControl(const wchar_t wch) noexcept
{
    return wch == L'\u061C' || // ALM
           (wch >= L'\u200E' && wch <= L'\u200F') || // LRM, RLM
           (wch >= L'\u202A' && wch <= L'\u202E') || // LRE, RLE, PDF, LRO, RLO
           (wch >= L'\u2066' && wch <= L'\u2069'); // LRI, RLI, FSI, PDI
}

// True if the character can make a row take the bidi path: a strong right-to-left
// character, or an explicit directional formatting character.
constexpr bool isBidiRelevant(const wchar_t wch) noexcept
{
    return (wch >= 0x0590 && wch <= 0x08FF) || // Hebrew, Arabic incl. U+061C, Syriac, Thaana, ...
           (wch >= 0xFB1D && wch <= 0xFDFF) || // presentation forms A
           (wch >= 0xFE70 && wch <= 0xFEFF) || // presentation forms B
           (isBidiControl(wch)) ||
           wch == 0xD802 || // lead surrogate of U+10800..U+10FFF (non-BMP RTL)
           wch == 0xD803 ||
           wch == 0xD83A ||
           wch == 0xD83B;
}

void ReorderBidiUnits(std::span<BidiUnit> units) noexcept
{
    std::uint8_t maxLevel = 0;
    for (const auto& u : units)
    {
        maxLevel = std::max(maxLevel, u.level);
    }
    if (maxLevel == 0)
    {
        return; // pure LTR row — nothing to do
    }

    // L2: from the highest level down to the lowest odd level (1 with an LTR base),
    // reverse every maximal contiguous run of units at that level or higher.
    // Even levels are included on purpose: a nested run (e.g. digits at level 2
    // inside level 1) is reversed here and re-reversed by the enclosing pass.
    for (auto k = maxLevel; k >= 1; --k)
    {
        size_t i = 0;
        while (i < units.size())
        {
            if (units[i].level < k)
            {
                ++i;
                continue;
            }

            const auto beg = i;
            while (i < units.size() && units[i].level >= k)
            {
                ++i;
            }
            const auto end = i;

            // The run's overall cell span stays [c1, c2).
            const auto c1 = units[beg].columnFrom;
            const auto c2 = units[end - 1].columnTo;

            std::reverse(units.begin() + beg, units.begin() + end);

            // Mirror each unit's span within [c1, c2): the unit that ended
            // rightmost (columnTo == c2) lands leftmost (columnFrom == c1).
            for (size_t j = beg; j < end; ++j)
            {
                const auto w = units[j].columnTo - units[j].columnFrom;
                units[j].columnFrom = c1 + (c2 - units[j].columnTo);
                units[j].columnTo = units[j].columnFrom + w;
            }
        }
    }
}

[[nodiscard]] HRESULT AtlasEngine::PaintBufferLine(std::span<const Cluster> clusters, til::point coord, const bool fTrimLeft) noexcept
try
{
    const auto y = gsl::narrow_cast<u16>(clamp<int>(coord.y, 0, _p.s->viewportCellCount.y - 1));

    if (_api.lastPaintBufferLineCoord.y != y)
    {
        _flushBufferLine();
    }

    const auto shift = gsl::narrow_cast<u8>(_api.lineRendition != LineRendition::SingleWidth);
    const auto x = gsl::narrow_cast<u16>(clamp<int>(coord.x - (_api.viewportOffset.x >> shift), 0, _p.s->viewportCellCount.x));
    auto columnEnd = x;

    // _api.bufferLineColumn contains 1 more item than _api.bufferLine, as it represents the
    // past-the-end index. It'll get appended again later once we built our new _api.bufferLine.
    if (!_api.bufferLineColumn.empty())
    {
        _api.bufferLineColumn.pop_back();
    }

    // Due to the current IRenderEngine interface (that wasn't refactored yet) we need to assemble
    // the current buffer line first as the remaining function operates on whole lines of text.
    {
        const bool bidiEnabled = _api.s->misc->bidi;
        for (const auto& cluster : clusters)
        {
            for (auto ch : cluster.GetText())
            {
                if (bidiEnabled && isBidiRelevant(ch))
                {
                    _api.bufferLineHasBidi = true;
                }
                else if (!bidiEnabled && ch >= L'\u2066' && ch <= L'\u2069')
                {
                    ch = L'\u200B';
                }

                _api.bufferLine.emplace_back(ch);
                _api.bufferLineColumn.emplace_back(columnEnd);
            }
            columnEnd += gsl::narrow_cast<u16>(cluster.GetColumns());
        }

        _api.bufferLineColumn.emplace_back(columnEnd);
    }

    // Apply the current foreground and background colors to the cells
    _fillColorBitmap(y, x, columnEnd, _api.currentForeground, _api.currentBackground, _api.currentUnderlineColor);

    // Apply the highlighting colors to the highlighted cells
    RETURN_IF_FAILED(_drawHighlighted(_api.searchHighlights, y, x, columnEnd, highlightFg, highlightBg));
    RETURN_IF_FAILED(_drawHighlighted(_api.searchHighlightFocused, y, x, columnEnd, highlightFocusFg, highlightFocusBg));
    RETURN_IF_FAILED(_drawHighlighted(_api.selectionSpans, y, x, columnEnd, _p.s->misc->selectionForeground, _p.s->misc->selectionColor));

    _api.lastPaintBufferLineCoord = { x, y };
    return S_OK;
}
CATCH_RETURN()

[[nodiscard]] HRESULT AtlasEngine::PaintBufferGridLines(const GridLineSet lines, const COLORREF gridlineColor, const COLORREF underlineColor, const size_t cchLine, const til::point coordTarget) noexcept
try
{
    UNREFERENCED_PARAMETER(gridlineColor);
    UNREFERENCED_PARAMETER(underlineColor);
    const auto shift = gsl::narrow_cast<u8>(_api.lineRendition != LineRendition::SingleWidth);
    const auto x = std::max(0, coordTarget.x - (_api.viewportOffset.x >> shift));
    const auto y = gsl::narrow_cast<u16>(clamp<til::CoordType>(coordTarget.y, 0, _p.s->viewportCellCount.y - 1));
    const auto from = gsl::narrow_cast<u16>(clamp<til::CoordType>(x << shift, 0, _p.s->viewportCellCount.x - 1));
    const auto to = gsl::narrow_cast<u16>(clamp<size_t>((x + cchLine) << shift, from, _p.s->viewportCellCount.x));
    _p.rows[y]->gridLineRanges.emplace_back(lines, from, to);
    return S_OK;
}
CATCH_RETURN()

[[nodiscard]] HRESULT AtlasEngine::PaintImageSlice(const ImageSlice& imageSlice, const til::CoordType targetRow, const til::CoordType viewportLeft) noexcept
try
{
    const auto y = clamp<til::CoordType>(targetRow, 0, _p.s->viewportCellCount.y - 1);
    const auto row = _p.rows[y];
    const auto revision = imageSlice.Revision();
    const auto srcWidth = std::max(0, imageSlice.PixelWidth());
    const auto srcCellSize = imageSlice.CellSize();
    auto& b = row->bitmap;

    // If this row's ImageSlice has changed we need to update our snapshot.
    // Theoretically another _p.rows[y]->bitmap may have this particular revision already,
    // but that can only happen if we're scrolling _and_ the entire viewport was invalidated.
    if (b.revision != revision)
    {
        const auto srcHeight = std::max(0, srcCellSize.height);
        const auto pixels = imageSlice.Pixels();
        const auto expectedSize = gsl::narrow_cast<size_t>(srcWidth) * gsl::narrow_cast<size_t>(srcHeight);

        // Sanity check.
        if (pixels.size() != expectedSize)
        {
            assert(false);
            return S_OK;
        }

        if (b.source.size() != pixels.size())
        {
            b.source = Buffer<u32, 32>{ pixels.size() };
        }

        memcpy(b.source.data(), pixels.data(), pixels.size_bytes());
        b.revision = revision;
        b.sourceSize.x = srcWidth;
        b.sourceSize.y = srcHeight;
    }

    b.targetOffset = (imageSlice.ColumnOffset() - viewportLeft);
    b.targetWidth = srcWidth / srcCellSize.width;
    b.active = true;
    return S_OK;
}
CATCH_RETURN()

[[nodiscard]] HRESULT AtlasEngine::PaintSelection(const til::rect& rect) noexcept
{
    return S_OK;
}

[[nodiscard]] HRESULT AtlasEngine::PaintCursor(const CursorOptions& options) noexcept
try
{
    // Unfortunately there's no step after Renderer::_PaintBufferOutput that
    // would inform us that it's done with the last AtlasEngine::PaintBufferLine.
    // As such we got to call _flushBufferLine() here just to be sure.
    _flushBufferLine();

    {
        const CursorSettings cachedOptions{
            .cursorColor = gsl::narrow_cast<u32>(options.fUseColor ? options.cursorColor | 0xff000000 : INVALID_COLOR),
            .cursorType = gsl::narrow_cast<u16>(options.cursorType),
            .heightPercentage = gsl::narrow_cast<u16>(options.ulCursorHeightPercent),
        };
        if (*_api.s->cursor != cachedOptions)
        {
            *_api.s.write()->cursor.write() = cachedOptions;
            *_p.s.write()->cursor.write() = cachedOptions;
        }
    }

    if (options.isOn)
    {
        const auto cursorWidth = 1 + (options.fIsDoubleWidth & (options.cursorType != CursorType::VerticalBar));
        const auto top = options.coordCursor.y;
        const auto bottom = top + 1;
        const auto shift = gsl::narrow_cast<u8>(_p.rows[top]->lineRendition != LineRendition::SingleWidth);
        auto left = options.coordCursor.x - (_api.viewportOffset.x >> shift);
        auto right = left + cursorWidth;

        left <<= shift;
        right <<= shift;

        _p.cursorRect = {
            std::max<til::CoordType>(left, 0),
            std::max<til::CoordType>(top, 0),
            std::min<til::CoordType>(right, _p.s->viewportCellCount.x),
            std::min<til::CoordType>(bottom, _p.s->viewportCellCount.y),
        };

        if (_p.cursorRect)
        {
            _p.dirtyRectInPx.left = std::min(_p.dirtyRectInPx.left, left * _p.s->font->cellSize.x);
            _p.dirtyRectInPx.top = std::min(_p.dirtyRectInPx.top, top * _p.s->font->cellSize.y);
            _p.dirtyRectInPx.right = std::max(_p.dirtyRectInPx.right, right * _p.s->font->cellSize.x);
            _p.dirtyRectInPx.bottom = std::max(_p.dirtyRectInPx.bottom, bottom * _p.s->font->cellSize.y);
        }
    }

    return S_OK;
}
CATCH_RETURN()

[[nodiscard]] HRESULT AtlasEngine::UpdateDrawingBrushes(const TextAttribute& textAttributes, const RenderSettings& renderSettings, const gsl::not_null<IRenderData*> /*pData*/, const bool usingSoftFont, const bool isSettingDefaultBrushes) noexcept
try
{
    auto [fg, bg] = renderSettings.GetAttributeColorsWithAlpha(textAttributes);
    auto ul = renderSettings.GetAttributeUnderlineColor(textAttributes);
    fg |= 0xff000000;
    ul |= 0xff000000;
    bg |= _api.backgroundOpaqueMixin;

    if (!isSettingDefaultBrushes)
    {
        auto attributes = FontRelevantAttributes::None;
        WI_SetFlagIf(attributes, FontRelevantAttributes::Bold, textAttributes.IsBold(renderSettings.GetRenderMode(RenderSettings::Mode::IntenseIsBold)));
        WI_SetFlagIf(attributes, FontRelevantAttributes::Italic, textAttributes.IsItalic());

        if (_api.attributes != attributes)
        {
            _flushBufferLine();
        }

        _api.currentBackground = gsl::narrow_cast<u32>(bg);
        _api.currentForeground = gsl::narrow_cast<u32>(fg);
        _api.currentUnderlineColor = gsl::narrow_cast<u32>(ul);
        _api.attributes = attributes;
    }
    else
    {
        if (textAttributes.BackgroundIsDefault() && bg != _api.s->misc->backgroundColor)
        {
            _api.s.write()->misc.write()->backgroundColor = bg;
            _p.s.write()->misc.write()->backgroundColor = bg;
        }

        if (textAttributes.GetForeground().IsDefault() && fg != _api.s->misc->foregroundColor)
        {
            _api.s.write()->misc.write()->foregroundColor = fg;
        }
    }

    return S_OK;
}
CATCH_RETURN()

#pragma endregion

void AtlasEngine::_handleSettingsUpdate()
{
    const auto targetChanged = _p.s->target != _api.s->target;
    const auto fontChanged = _p.s->font != _api.s->font;
    const auto cellCountChanged = _p.s->viewportCellCount != _api.s->viewportCellCount;

    _p.s = _api.s;

    if (targetChanged)
    {
        // target->useWARP affects the selection of our IDXGIAdapter which requires us to reset _p.dxgi.
        // This will indirectly also recreate the backend, when AtlasEngine::_recreateAdapter() detects this change.
        _p.dxgi = {};
    }
    if (fontChanged)
    {
        _recreateFontDependentResources();
    }
    if (cellCountChanged)
    {
        _recreateCellCountDependentResources();
    }

    _api.invalidatedRows = invalidatedRowsAll;
}

void AtlasEngine::_recreateFontDependentResources()
{
    _api.replacementCharacterFontFace.reset();
    _api.replacementCharacterGlyphIndex = 0;
    _api.replacementCharacterLookedUp = false;

    {
        wchar_t localeName[LOCALE_NAME_MAX_LENGTH];

        if (!GetUserDefaultLocaleName(&localeName[0], LOCALE_NAME_MAX_LENGTH))
        {
            memcpy(&localeName[0], L"en-US", 12);
        }

        _p.userLocaleName = std::wstring{ &localeName[0] };
    }

    if (_p.s->font->fontAxisValues.empty())
    {
        for (auto& axes : _api.textFormatAxes)
        {
            axes = {};
        }
    }
    else
    {
        // See AtlasEngine::UpdateFont.
        // It hardcodes indices 0/1/2 in fontAxisValues to the weight/italic/slant axes.
        // If they're -1 they haven't been set by the user and must be filled by us.
        const auto& standardAxes = _p.s->font->fontAxisValues;
        auto fontAxisValues = _p.s->font->fontAxisValues;

        for (size_t i = 0; i < 4; ++i)
        {
            const auto bold = (i & static_cast<size_t>(FontRelevantAttributes::Bold)) != 0;
            const auto italic = (i & static_cast<size_t>(FontRelevantAttributes::Italic)) != 0;
            // The wght axis defaults to the font weight.
            fontAxisValues[0].value = bold ? DWRITE_FONT_WEIGHT_BOLD : (standardAxes[0].value < 0 ? static_cast<f32>(_p.s->font->fontWeight) : standardAxes[0].value);
            // The ital axis defaults to 1 if this is italic and 0 otherwise.
            fontAxisValues[1].value = italic ? 1.0f : (standardAxes[1].value < 0 ? 0.0f : standardAxes[1].value);
            // The slnt axis defaults to -12 if this is italic and 0 otherwise.
            fontAxisValues[2].value = italic ? -12.0f : (standardAxes[2].value < 0 ? 0.0f : standardAxes[2].value);
            _api.textFormatAxes[i] = { fontAxisValues.data(), fontAxisValues.size() };
        }
    }
}

void AtlasEngine::_recreateCellCountDependentResources()
{
    // Let's guess that every cell consists of a surrogate pair.
    const auto projectedTextSize = static_cast<size_t>(_p.s->viewportCellCount.x) * 2;
    // IDWriteTextAnalyzer::GetGlyphs says:
    //   The recommended estimate for the per-glyph output buffers is (3 * textLength / 2 + 16).
    const auto projectedGlyphSize = 3 * projectedTextSize / 2 + 16;

    _api.bufferLine = std::vector<wchar_t>{};
    _api.bufferLine.reserve(projectedTextSize);
    _api.bufferLineColumn.reserve(projectedTextSize + 1);

    _api.analysisResults = std::vector<TextAnalysisSinkResult>{};
    _api.bidiLevels = Buffer<u8>{ projectedTextSize };
    _api.clusterMap = Buffer<u16>{ projectedTextSize };
    _api.textProps = Buffer<DWRITE_SHAPING_TEXT_PROPERTIES>{ projectedTextSize };
    _api.glyphIndices = Buffer<u16>{ projectedGlyphSize };
    _api.glyphProps = Buffer<DWRITE_SHAPING_GLYPH_PROPERTIES>{ projectedGlyphSize };
    _api.glyphAdvances = Buffer<f32>{ projectedGlyphSize };
    _api.glyphOffsets = Buffer<DWRITE_GLYPH_OFFSET>{ projectedGlyphSize };

    _p.unorderedRows = Buffer<ShapedRow>(_p.s->viewportCellCount.y);
    _p.rowsScratch = Buffer<ShapedRow*>(_p.s->viewportCellCount.y);
    _p.rows = Buffer<ShapedRow*>(_p.s->viewportCellCount.y);

    // Our render loop heavily relies on memcpy() which is up to between 1.5x (Intel)
    // and 40x (AMD) faster for allocations with an alignment of 32 or greater.
    // backgroundBitmapStride is a "count" of u32 and not in bytes,
    // so we round up to multiple of 8 because 8 * sizeof(u32) == 32.
    _p.colorBitmapRowStride = alignForward<size_t>(_p.s->viewportCellCount.x, 8);
    _p.colorBitmapDepthStride = _p.colorBitmapRowStride * _p.s->viewportCellCount.y;
    _p.colorBitmap = Buffer<u32, 32>(_p.colorBitmapDepthStride * 3);
    _p.backgroundBitmap = { _p.colorBitmap.data(), _p.colorBitmapDepthStride };
    _p.foregroundBitmap = { _p.colorBitmap.data() + _p.colorBitmapDepthStride, _p.colorBitmapDepthStride };
    _p.underlineBitmap = { _p.colorBitmap.data() + (_p.colorBitmapDepthStride << 1), _p.colorBitmapDepthStride };

    memset(_p.colorBitmap.data(), 0, _p.colorBitmap.size() * sizeof(u32));

    auto it = _p.unorderedRows.data();
    for (auto& r : _p.rows)
    {
        r = it++;
    }
}

void AtlasEngine::_flushBufferLine()
{
    if (_api.bufferLine.empty())
    {
        return;
    }

    const auto cleanup = wil::scope_exit([this]() noexcept {
        _api.bufferLine.clear();
        _api.bufferLineColumn.clear();
        _api.bufferLineHasBidi = false;
    });

    // This would seriously blow us up otherwise.
    Expects(_api.bufferLineColumn.size() == _api.bufferLine.size() + 1);

    const bool hasBidi = _api.bufferLineHasBidi;

    if (hasBidi)
    {
        _api.pendingUnits.clear();
        _api.pendingParts.clear();
        _api.scratchGlyphIndices.clear();
        _api.scratchGlyphAdvances.clear();
        _api.scratchGlyphOffsets.clear();

        _api.bufferLineShaped.clear();

        _analyzeBidi();
        _buildBufferLineShaped();
    }

    _mapLineSegments();

    if (hasBidi)
    {
        _mergeBidiFragments();
        ReorderBidiUnits(std::span{ _api.pendingUnits });
        ShapedRow& row = *_p.rows[_api.lastPaintBufferLineCoord.y];
        _emitBidiUnits(row);
    }
}

void AtlasEngine::_mapLineSegments()
{
    const bool hasBidi = _api.bufferLineHasBidi;

    const std::vector<wchar_t>& line = hasBidi ? _api.bufferLineShaped : _api.bufferLine;

    const auto builtinGlyphs = _p.s->font->builtinGlyphs;
    const auto beg = line.data();
    const auto len = line.size();
    size_t segmentBeg = 0;
    size_t segmentEnd = 0;
    bool custom = false;

    while (segmentBeg < len)
    {
        segmentEnd = segmentBeg;
        do
        {
            auto i = segmentEnd;
            char32_t codepoint = beg[i++];
            if (til::is_leading_surrogate(codepoint) && i < len)
            {
                codepoint = til::combine_surrogates(codepoint, beg[i++]);
            }

            const auto c = (builtinGlyphs && BuiltinGlyphs::IsBuiltinGlyph(codepoint)) || BuiltinGlyphs::IsSoftFontChar(codepoint);
            if (custom != c)
            {
                break;
            }

            segmentEnd = i;
        } while (segmentEnd < len);

        if (segmentBeg != segmentEnd)
        {
            if (custom)
            {
                if (hasBidi)
                    _mapBuiltinGlyphsBidi(segmentBeg, segmentEnd);
                else
                    _mapBuiltinGlyphs(segmentBeg, segmentEnd);
            }
            else
            {
                if (hasBidi)
                    _mapRegularTextBidi(segmentBeg, segmentEnd);
                else
                    _mapRegularText(segmentBeg, segmentEnd);
            }
        }

        segmentBeg = segmentEnd;
        custom = !custom;
    }
}

void AtlasEngine::_analyzeBidi()
{
    if (_api.bufferLine.empty())
    {
        return;
    }

    const auto textLength = gsl::narrow<UINT32>(_api.bufferLine.size());

    if (_api.bidiLevels.size() < textLength)
    {
        _api.bidiLevels = Buffer<u8>{ textLength };
    }

    TextAnalysisSource analysisSource{ _p.userLocaleName.c_str(), _api.bufferLine.data(), textLength };
    TextAnalysisBidiSink analysisBidiSink{ _api.bidiLevels };
    THROW_IF_FAILED(_p.textAnalyzer->AnalyzeBidi(&analysisSource, 0, textLength, &analysisBidiSink));

    _patchControlLevels();
}

void AtlasEngine::_patchControlLevels() noexcept
{
    const size_t textLength = _api.bufferLine.size();
    for (size_t i = 1; i < textLength; ++i)
        if (isBidiControl(_api.bufferLine[i]))
            _api.bidiLevels[i] = _api.bidiLevels[i - 1];
}

void AtlasEngine::_buildBufferLineShaped()
{
    for (const wchar_t ch : _api.bufferLine)
    {
        _api.bufferLineShaped.emplace_back(isBidiControl(ch) ? L'\u200B' : ch);
    }
}

void AtlasEngine::_emitBidiUnits(ShapedRow& row)
{
    const auto cellWidth = static_cast<f32>(_p.s->font->cellSize.x);
    const auto& parts = _api.pendingParts;
    const auto& scratchIndices = _api.scratchGlyphIndices;
    const auto& scratchAdvances = _api.scratchGlyphAdvances;
    const auto& scratchOffsets = _api.scratchGlyphOffsets;

    for (const auto& u : _api.pendingUnits)
    {
        // Fragments merged forward; lone zero-span units dropped (see _mergeBidiFragments).
        Expects(u.glyphCount > 0);
        Expects(u.partCount >= 1);

        const bool rtl = (u.level & 1) != 0;
        const auto expected = static_cast<f32>((u.columnTo - u.columnFrom) * cellWidth);

        // Absolute glyph range of part j (reading order), for j in [0, partCount).
        const auto partGlyphBeg = [&](size_t j) {
            size_t off = u.glyphFrom;
            for (size_t k = 0; k < j; ++k)
            {
                off += parts[u.partFrom + k].glyphCount;
            }
            return off;
        };

        const auto lastVisualPart = rtl ? 0 : static_cast<size_t>(u.partCount - 1);
        f32 natural = 0;
        {
            const auto p = partGlyphBeg(lastVisualPart);
            const auto n = parts[u.partFrom + lastVisualPart].glyphCount;
            for (size_t g = p; g < p + n; ++g)
            {
                natural += scratchAdvances[g];
            }
        }

        size_t glyphsEmitted = 0;
        for (size_t vi = 0; vi < u.partCount; ++vi)
        {
            const auto j = rtl ? (u.partCount - 1 - vi) : vi; // visual index -> reading index
            const auto& part = parts[u.partFrom + j];
            const bool lastPart = (vi == u.partCount - 1);

            // A part is internally reversed only if it was SHAPED in an RTL run.
            // Builtin parts (fontFace == nullptr) hold UTF-16 code units, never shaped
            // glyphs: they must keep code-unit order (reversing a surrogate pair would
            // emit an invalid sequence).
            const bool partRtl = (part.level & 1) != 0;
            const bool reverseGlyphs = part.fontFace != nullptr && partRtl;

            // New mapping whenever the face changes, including inside a unit
            // (a merged unit can span faces: ی Cascadia + ZWNJ Segoe UI).
            if (row.mappings.empty() || row.mappings.back().fontFace.get() != part.fontFace.get())
            {
                row.mappings.emplace_back(part.fontFace, row.glyphIndices.size(), row.glyphIndices.size());
            }

            const auto p = partGlyphBeg(j);
            const auto n = part.glyphCount;
            for (size_t k = 0; k < n; ++k)
            {
                const auto g = reverseGlyphs ? (p + n - 1 - k) : (p + k);

                auto off = scratchOffsets[g];
                if (partRtl)
                {
                    off.advanceOffset = -off.advanceOffset;
                }

                f32 adv = 0;
                if (lastPart)
                {
                    adv = scratchAdvances[g];
                }

                row.glyphIndices.emplace_back(scratchIndices[g]);
                row.glyphAdvances.emplace_back(adv);
                row.glyphOffsets.emplace_back(off);

                ++glyphsEmitted;
                if (glyphsEmitted == u.glyphCount)
                {
                    // Last glyph in visual order: absorb the slack so the unit's
                    // advances sum to exactly its cell span.
                    row.glyphAdvances.back() += expected - natural;
                }

                row.mappings.back().glyphsTo = row.glyphIndices.size();
            }
        }

        row.colors.insert(row.colors.end(), u.glyphCount, u.color);
    }
}

void AtlasEngine::_mapBuiltinGlyphsBidi(size_t offBeg, size_t offEnd)
{
    const auto& row = *_p.rows[_api.lastPaintBufferLineCoord.y];
    const auto shift = gsl::narrow_cast<u8>(row.lineRendition != LineRendition::SingleWidth);
    const auto colors = _p.foregroundBitmap.begin() + _p.colorBitmapRowStride * _api.lastPaintBufferLineCoord.y;
    const auto base = reinterpret_cast<const u16*>(_api.bufferLineShaped.data());

    for (size_t i = offBeg; i < offEnd; ++i)
    {
        const auto col1 = _api.bufferLineColumn[i];
        const auto col2 = _api.bufferLineColumn[i + 1];

        _api.pendingParts.push_back(BidiUnitPart{ .glyphCount = 1, .level = _api.bidiLevels[i], .fontFace = nullptr });
        _api.pendingUnits.push_back(BidiUnit{
            .glyphFrom = _api.scratchGlyphIndices.size(),
            .glyphCount = 1,
            .partFrom = gsl::narrow_cast<u32>(_api.pendingParts.size() - 1),
            .partCount = 1,
            .columnFrom = col1,
            .columnTo = col2,
            .level = _api.bidiLevels[i],
            .color = colors[static_cast<size_t>(col1) << shift],
        });

        _api.scratchGlyphIndices.push_back(base[i]);
        _api.scratchGlyphAdvances.push_back(static_cast<f32>((col2 - col1) * _p.s->font->cellSize.x));
        _api.scratchGlyphOffsets.emplace_back();
    }
}

void AtlasEngine::_mapRegularTextBidi(size_t offBeg, size_t offEnd)
{
    auto& row = *_p.rows[_api.lastPaintBufferLineCoord.y];

    for (u32 idx = gsl::narrow_cast<u32>(offBeg), mappedEnd = 0; idx < offEnd; idx = mappedEnd)
    {
        u32 mappedLength = 0;
        wil::com_ptr<IDWriteFontFace2> mappedFontFace;
        _mapCharacters(_api.bufferLineShaped.data() + idx, gsl::narrow_cast<u32>(offEnd - idx), &mappedLength, mappedFontFace.addressof());
        mappedEnd = idx + mappedLength;

        if (!mappedFontFace)
        {
            _mapReplacementCharacter(idx, mappedEnd, row);
        }
        else
        {
            _mapComplex(mappedFontFace, idx, mappedLength, row, _api.bufferLineShaped);
        }
    }
}

void AtlasEngine::_shapeRun(const wil::com_ptr<IDWriteFontFace2>& mappedFontFace, u32 textPosition, u32 textLength, const DWRITE_SCRIPT_ANALYSIS& analysis, u8 level, const std::vector<wchar_t>& bufferLine)
{
    auto& row = *_p.rows[_api.lastPaintBufferLineCoord.y];

    u32 actualGlyphCount = 0;

#pragma warning(push)
#pragma warning(disable : 26494) // Variable '...' is uninitialized. Always initialize an object (type.5).
    // None of these variables need to be initialized.
    // features/featureRangeLengths are marked _In_reads_opt_(featureRanges).
    // featureRanges is only > 0 when we also initialize all these variables.
    DWRITE_TYPOGRAPHIC_FEATURES feature;
    const DWRITE_TYPOGRAPHIC_FEATURES* features;
    u32 featureRangeLengths;
#pragma warning(pop)
    u32 featureRanges = 0;

    if (!_p.s->font->fontFeatures.empty())
    {
        // Direct2D, why is this mutable?         Why?
#pragma warning(suppress : 26492) // Don't use const_cast to cast away const or volatile (type.3).
        feature.features = const_cast<DWRITE_FONT_FEATURE*>(_p.s->font->fontFeatures.data());
        feature.featureCount = gsl::narrow_cast<u32>(_p.s->font->fontFeatures.size());
        features = &feature;
        featureRangeLengths = textLength;
        featureRanges = 1;
    }

    if (_api.clusterMap.size() <= textLength)
    {
        _api.clusterMap = Buffer<u16>{ static_cast<size_t>(textLength) + 1 };
        _api.textProps = Buffer<DWRITE_SHAPING_TEXT_PROPERTIES>{ textLength };
    }

    for (auto retry = 0;;)
    {
        const auto hr = _p.textAnalyzer->GetGlyphs(
            /* textString          */ bufferLine.data() + textPosition,
            /* textLength          */ textLength,
            /* fontFace            */ mappedFontFace.get(),
            /* isSideways          */ false,
            /* isRightToLeft       */ gsl::narrow_cast<BOOL>(level & 1),
            /* scriptAnalysis      */ &analysis,
            /* localeName          */ _p.userLocaleName.c_str(),
            /* numberSubstitution  */ nullptr,
            /* features            */ &features,
            /* featureRangeLengths */ &featureRangeLengths,
            /* featureRanges       */ featureRanges,
            /* maxGlyphCount       */ gsl::narrow_cast<u32>(_api.glyphIndices.size()),
            /* clusterMap          */ _api.clusterMap.data(),
            /* textProps           */ _api.textProps.data(),
            /* glyphIndices        */ _api.glyphIndices.data(),
            /* glyphProps          */ _api.glyphProps.data(),
            /* actualGlyphCount    */ &actualGlyphCount);

        if (hr == HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER) && ++retry < 8)
        {
            // Grow factor 1.5x.
            auto size = _api.glyphIndices.size();
            size = size + (size >> 1);
            // Overflow check.
            Expects(size > _api.glyphIndices.size());
            _api.glyphIndices = Buffer<u16>{ size };
            _api.glyphProps = Buffer<DWRITE_SHAPING_GLYPH_PROPERTIES>{ size };
            continue;
        }

        THROW_IF_FAILED(hr);
        break;
    }

    if (_api.glyphAdvances.size() < actualGlyphCount)
    {
        // Grow the buffer by at least 1.5x and at least of `actualGlyphCount` items.
        // The 1.5x growth ensures we don't reallocate every time we need 1 more slot.
        auto size = _api.glyphAdvances.size();
        size = size + (size >> 1);
        size = std::max<size_t>(size, actualGlyphCount);
        _api.glyphAdvances = Buffer<f32>{ size };
        _api.glyphOffsets = Buffer<DWRITE_GLYPH_OFFSET>{ size };
    }

    THROW_IF_FAILED(_p.textAnalyzer->GetGlyphPlacements(
        /* textString          */ bufferLine.data() + textPosition,
        /* clusterMap          */ _api.clusterMap.data(),
        /* textProps           */ _api.textProps.data(),
        /* textLength          */ textLength,
        /* glyphIndices        */ _api.glyphIndices.data(),
        /* glyphProps          */ _api.glyphProps.data(),
        /* glyphCount          */ actualGlyphCount,
        /* fontFace            */ mappedFontFace.get(),
        /* fontEmSize          */ _p.s->font->fontSize,
        /* isSideways          */ false,
        /* isRightToLeft       */ gsl::narrow_cast<BOOL>(level & 1),
        /* scriptAnalysis      */ &analysis,
        /* localeName          */ _p.userLocaleName.c_str(),
        /* features            */ &features,
        /* featureRangeLengths */ &featureRangeLengths,
        /* featureRanges       */ featureRanges,
        /* glyphAdvances       */ _api.glyphAdvances.data(),
        /* glyphOffsets        */ _api.glyphOffsets.data()));

    _api.clusterMap[textLength] = gsl::narrow_cast<u16>(actualGlyphCount);

    const auto shift = gsl::narrow_cast<u8>(row.lineRendition != LineRendition::SingleWidth);
    const auto colors = _p.foregroundBitmap.begin() + _p.colorBitmapRowStride * _api.lastPaintBufferLineCoord.y;

    if (_api.bufferLineHasBidi)
    {
        const auto runGlyphFrom = _api.scratchGlyphIndices.size();
        _api.scratchGlyphIndices.insert(_api.scratchGlyphIndices.end(), _api.glyphIndices.data(), _api.glyphIndices.data() + actualGlyphCount);
        _api.scratchGlyphAdvances.insert(_api.scratchGlyphAdvances.end(), _api.glyphAdvances.data(), _api.glyphAdvances.data() + actualGlyphCount);
        _api.scratchGlyphOffsets.insert(_api.scratchGlyphOffsets.end(), _api.glyphOffsets.data(), _api.glyphOffsets.data() + actualGlyphCount);

        auto prevCluster = _api.clusterMap[0];
        size_t beg = 0;
        for (size_t i = 1; i <= textLength; ++i)
        {
            const auto nextCluster = _api.clusterMap[i];
            if (prevCluster == nextCluster)
            {
                continue;
            }

            const size_t colFrom = _api.bufferLineColumn[textPosition + beg];
            const size_t colTo = _api.bufferLineColumn[textPosition + i];
            const auto glyphCount = static_cast<size_t>(nextCluster - prevCluster);

            _api.pendingParts.push_back(BidiUnitPart{
                .glyphCount = gsl::narrow_cast<u32>(glyphCount),
                .level = level,
                .fontFace = mappedFontFace,
            });
            _api.pendingUnits.push_back(BidiUnit{
                .glyphFrom = runGlyphFrom + prevCluster,
                .glyphCount = glyphCount,
                .partFrom = gsl::narrow_cast<u32>(_api.pendingParts.size() - 1),
                .partCount = 1,
                .columnFrom = colFrom,
                .columnTo = colTo,
                .level = level,
                .color = colors[static_cast<size_t>(colFrom) << shift],
            });

            prevCluster = nextCluster;
            beg = i;
        }
    }
    else
    {
        auto prevCluster = _api.clusterMap[0];
        size_t beg = 0;

        for (size_t i = 1; i <= textLength; ++i)
        {
            const auto nextCluster = _api.clusterMap[i];
            if (prevCluster == nextCluster)
            {
                continue;
            }

            const size_t col1 = _api.bufferLineColumn[textPosition + beg];
            const size_t col2 = _api.bufferLineColumn[textPosition + i];
            const auto fg = colors[col1 << shift];

            const auto expectedAdvance = (col2 - col1) * _p.s->font->cellSize.x;
            f32 actualAdvance = 0;
            for (auto j = prevCluster; j < nextCluster; ++j)
            {
                actualAdvance += _api.glyphAdvances[j];
            }
            _api.glyphAdvances[nextCluster - 1] += expectedAdvance - actualAdvance;

            row.colors.insert(row.colors.end(), nextCluster - prevCluster, fg);

            prevCluster = nextCluster;
            beg = i;
        }

        row.glyphIndices.insert(row.glyphIndices.end(), _api.glyphIndices.begin(), _api.glyphIndices.begin() + actualGlyphCount);
        row.glyphAdvances.insert(row.glyphAdvances.end(), _api.glyphAdvances.begin(), _api.glyphAdvances.begin() + actualGlyphCount);
        row.glyphOffsets.insert(row.glyphOffsets.end(), _api.glyphOffsets.begin(), _api.glyphOffsets.begin() + actualGlyphCount);
    }
}

void AtlasEngine::_mergeBidiFragments()
{
    auto& units = _api.pendingUnits;
    size_t write = 0;

    size_t fragGlyphFrom = 0;
    size_t fragGlyphCount = 0;
    u32 fragPartFrom = 0;
    u32 fragParts = 0;

    for (size_t read = 0; read < units.size(); ++read)
    {
        auto& u = units[read];
        if (u.columnFrom == u.columnTo)
        {
            if (fragParts == 0)
            {
                fragGlyphFrom = u.glyphFrom;
                fragPartFrom = u.partFrom;
            }
            fragGlyphCount += u.glyphCount;
            fragParts += u.partCount;
            continue;
        }

        if (fragParts > 0)
        {
            u.glyphFrom = fragGlyphFrom;
            u.glyphCount += fragGlyphCount;
            u.partFrom = fragPartFrom;
            u.partCount += fragParts;
        }
        units[write++] = u;
        fragGlyphFrom = fragGlyphCount = 0;
        fragPartFrom = 0;
        fragParts = 0;
    }

    if (fragParts > 0)
    {
        if (write == 0)
        {
            return; // row made entirely of zero-column clusters: emit nothing
        }
        units[write - 1].glyphCount += fragGlyphCount;
        units[write - 1].partCount += fragParts;
    }

    units.resize(write);
}

void AtlasEngine::_mapRegularText(size_t offBeg, size_t offEnd)
{
    auto& row = *_p.rows[_api.lastPaintBufferLineCoord.y];

    for (u32 idx = gsl::narrow_cast<u32>(offBeg), mappedEnd = 0; idx < offEnd; idx = mappedEnd)
    {
        u32 mappedLength = 0;
        wil::com_ptr<IDWriteFontFace2> mappedFontFace;
        _mapCharacters(_api.bufferLine.data() + idx, gsl::narrow_cast<u32>(offEnd - idx), &mappedLength, mappedFontFace.addressof());
        mappedEnd = idx + mappedLength;

        if (!mappedFontFace)
        {
            _mapReplacementCharacter(idx, mappedEnd, row);
            continue;
        }

        const auto initialIndicesCount = row.glyphIndices.size();

        // GetTextComplexity() returns as many glyph indices as its textLength parameter (here: mappedLength).
        // This block ensures that the buffer has sufficient capacity. It also initializes the glyphProps buffer because it and
        // glyphIndices sort of form a "pair" in the _mapComplex() code and are always simultaneously resized there as well.
        if (mappedLength > _api.glyphIndices.size())
        {
            auto size = _api.glyphIndices.size();
            size = size + (size >> 1);
            size = std::max<size_t>(size, mappedLength);
            Expects(size > _api.glyphIndices.size());
            _api.glyphIndices = Buffer<u16>{ size };
            _api.glyphProps = Buffer<DWRITE_SHAPING_GLYPH_PROPERTIES>{ size };
        }

        if (_p.s->font->fontFeatures.empty())
        {
            // We can reuse idx here, as it'll be reset to "idx = mappedEnd" in the outer loop anyways.
            for (u32 complexityLength = 0; idx < mappedEnd; idx += complexityLength)
            {
                BOOL isTextSimple = FALSE;
                THROW_IF_FAILED(_p.textAnalyzer->GetTextComplexity(_api.bufferLine.data() + idx, mappedEnd - idx, mappedFontFace.get(), &isTextSimple, &complexityLength, _api.glyphIndices.data()));

                if (isTextSimple)
                {
                    const auto shift = gsl::narrow_cast<u8>(row.lineRendition != LineRendition::SingleWidth);
                    const auto colors = _p.foregroundBitmap.begin() + _p.colorBitmapRowStride * _api.lastPaintBufferLineCoord.y;

                    for (size_t i = 0; i < complexityLength; ++i)
                    {
                        const auto col1 = _api.bufferLineColumn[idx + i + 0];
                        const auto col2 = _api.bufferLineColumn[idx + i + 1];
                        const auto glyphAdvance = (col2 - col1) * _p.s->font->cellSize.x;
                        const auto fg = colors[static_cast<size_t>(col1) << shift];
                        row.glyphIndices.emplace_back(_api.glyphIndices[i]);
                        row.glyphAdvances.emplace_back(static_cast<f32>(glyphAdvance));
                        row.glyphOffsets.emplace_back();
                        row.colors.emplace_back(fg);
                    }
                }
                else
                {
                    _mapComplex(mappedFontFace, idx, complexityLength, row, _api.bufferLine);
                }
            }
        }
        else
        {
            _mapComplex(mappedFontFace, idx, mappedLength, row, _api.bufferLine);
        }

        const auto indicesCount = row.glyphIndices.size();
        if (indicesCount > initialIndicesCount)
        {
            // IDWriteFontFallback::MapCharacters() isn't just awfully slow,
            // it can also repeatedly return the same font face again and again. :)
            if (row.mappings.empty() || row.mappings.back().fontFace != mappedFontFace)
            {
                row.mappings.emplace_back(std::move(mappedFontFace), gsl::narrow_cast<u32>(initialIndicesCount), gsl::narrow_cast<u32>(indicesCount));
            }
            else
            {
                row.mappings.back().glyphsTo = gsl::narrow_cast<u32>(indicesCount);
            }
        }
    }
}

void AtlasEngine::_mapBuiltinGlyphs(size_t offBeg, size_t offEnd)
{
    auto& row = *_p.rows[_api.lastPaintBufferLineCoord.y];
    auto initialIndicesCount = row.glyphIndices.size();
    const auto shift = gsl::narrow_cast<u8>(row.lineRendition != LineRendition::SingleWidth);
    const auto colors = _p.foregroundBitmap.begin() + _p.colorBitmapRowStride * _api.lastPaintBufferLineCoord.y;
    const auto base = reinterpret_cast<const u16*>(_api.bufferLine.data());
    const auto len = offEnd - offBeg;

    row.glyphIndices.insert(row.glyphIndices.end(), base + offBeg, base + offEnd);
    row.glyphAdvances.insert(row.glyphAdvances.end(), len, static_cast<f32>(_p.s->font->cellSize.x));
    row.glyphOffsets.insert(row.glyphOffsets.end(), len, {});

    for (size_t i = offBeg; i < offEnd; ++i)
    {
        const auto col = _api.bufferLineColumn[i];
        row.colors.emplace_back(colors[static_cast<size_t>(col) << shift]);
    }

    row.mappings.emplace_back(nullptr, gsl::narrow_cast<u32>(initialIndicesCount), gsl::narrow_cast<u32>(row.glyphIndices.size()));
}

void AtlasEngine::_mapCharacters(const wchar_t* text, const u32 textLength, u32* mappedLength, IDWriteFontFace2** mappedFontFace) const
{
    TextAnalysisSource analysisSource{ _p.userLocaleName.c_str(), text, textLength };
    const auto& textFormatAxis = _api.textFormatAxes[static_cast<size_t>(_api.attributes)];

    // We don't read from scale anyways.
#pragma warning(suppress : 26494) // Variable 'scale' is uninitialized. Always initialize an object (type.5).
    f32 scale;

    if (textFormatAxis)
    {
        THROW_IF_FAILED(_p.s->font->fontFallback1->MapCharacters(
            /* analysisSource     */ &analysisSource,
            /* textPosition       */ 0,
            /* textLength         */ textLength,
            /* baseFontCollection */ _p.s->font->fontCollection.get(),
            /* baseFamilyName     */ _p.s->font->fontName.c_str(),
            /* fontAxisValues     */ textFormatAxis.data(),
            /* fontAxisValueCount */ gsl::narrow_cast<u32>(textFormatAxis.size()),
            /* mappedLength       */ mappedLength,
            /* scale              */ &scale,
            /* mappedFontFace     */ reinterpret_cast<IDWriteFontFace5**>(mappedFontFace)));
    }
    else
    {
        const auto baseWeight = WI_IsFlagSet(_api.attributes, FontRelevantAttributes::Bold) ? DWRITE_FONT_WEIGHT_BOLD : static_cast<DWRITE_FONT_WEIGHT>(_p.s->font->fontWeight);
        const auto baseStyle = WI_IsFlagSet(_api.attributes, FontRelevantAttributes::Italic) ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL;
        wil::com_ptr<IDWriteFont> font;

        THROW_IF_FAILED(_p.s->font->fontFallback->MapCharacters(
            /* analysisSource     */ &analysisSource,
            /* textPosition       */ 0,
            /* textLength         */ textLength,
            /* baseFontCollection */ _p.s->font->fontCollection.get(),
            /* baseFamilyName     */ _p.s->font->fontName.c_str(),
            /* baseWeight         */ baseWeight,
            /* baseStyle          */ baseStyle,
            /* baseStretch        */ DWRITE_FONT_STRETCH_NORMAL,
            /* mappedLength       */ mappedLength,
            /* mappedFont         */ font.addressof(),
            /* scale              */ &scale));

        if (font)
        {
            THROW_IF_FAILED(font->CreateFontFace(reinterpret_cast<IDWriteFontFace**>(mappedFontFace)));
        }
    }

    // Oh wow! You found a case where scale isn't 1! I tried every font and none
    // returned something besides 1. I just couldn't figure out why this exists.
    assert(scale == 1);
}

void AtlasEngine::_mapComplex(const wil::com_ptr<IDWriteFontFace2>& mappedFontFace, u32 idx, u32 length, ShapedRow& row, const std::vector<wchar_t>& bufferLine)
{
    _api.analysisResults.clear();

    TextAnalysisSource analysisSource{ _p.userLocaleName.c_str(), bufferLine.data(), gsl::narrow<UINT32>(bufferLine.size()) };
    TextAnalysisSink analysisSink{ _api.analysisResults };
    THROW_IF_FAILED(_p.textAnalyzer->AnalyzeScript(&analysisSource, idx, length, &analysisSink));

    for (const auto& a : _api.analysisResults)
    {
        auto p = a.textPosition;
        const auto runEnd = a.textPosition + a.textLength;
        while (p < runEnd)
        {
            const auto level = _api.bidiLevels[p];
            auto q = p + 1;
            while (q < runEnd && _api.bidiLevels[q] == level)
            {
                ++q;
            }
            _shapeRun(mappedFontFace, p, q - p, a.analysis, level, bufferLine);
            p = q;
        }
    }
}

void AtlasEngine::_mapReplacementCharacter(u32 from, u32 to, ShapedRow& row)
{
    if (!_api.replacementCharacterLookedUp)
    {
        bool succeeded = false;

        u32 mappedLength = 0;
        _mapCharacters(L"\uFFFD", 1, &mappedLength, _api.replacementCharacterFontFace.put());

        if (mappedLength == 1)
        {
            static constexpr u32 codepoint = 0xFFFD;
            succeeded = SUCCEEDED(_api.replacementCharacterFontFace->GetGlyphIndicesW(&codepoint, 1, &_api.replacementCharacterGlyphIndex));
        }

        if (!succeeded)
        {
            _api.replacementCharacterFontFace.reset();
            _api.replacementCharacterGlyphIndex = 0;
        }

        _api.replacementCharacterLookedUp = true;
    }

    if (!_api.replacementCharacterFontFace)
    {
        return;
    }

    auto pos = from;
    auto col1 = _api.bufferLineColumn[from];
    auto initialIndicesCount = row.glyphIndices.size();
    const auto shift = gsl::narrow_cast<u8>(row.lineRendition != LineRendition::SingleWidth);
    const auto colors = _p.foregroundBitmap.begin() + _p.colorBitmapRowStride * _api.lastPaintBufferLineCoord.y;

    while (pos < to)
    {
        const auto col2 = _api.bufferLineColumn[++pos];
        if (col1 == col2)
        {
            continue;
        }

        if (_api.bufferLineHasBidi)
        {
            const auto level = _api.bidiLevels[pos - 1];
            const auto fg = colors[static_cast<size_t>(col1) << shift];
            const auto glyphFrom = _api.scratchGlyphIndices.size();

            _api.pendingParts.push_back(BidiUnitPart{
                .glyphCount = 1,
                .level = level,
                .fontFace = _api.replacementCharacterFontFace,
            });
            _api.pendingUnits.push_back(BidiUnit{
                .glyphFrom = glyphFrom,
                .glyphCount = 1,
                .partFrom = gsl::narrow_cast<u32>(_api.pendingParts.size() - 1),
                .partCount = 1,
                .columnFrom = col1,
                .columnTo = col2,
                .level = level,
                .color = fg,
            });

            _api.scratchGlyphIndices.push_back(_api.replacementCharacterGlyphIndex);
            _api.scratchGlyphAdvances.push_back(static_cast<f32>((col2 - col1) * _p.s->font->cellSize.x));
            _api.scratchGlyphOffsets.emplace_back();
        }
        else
        {
            row.glyphIndices.emplace_back(_api.replacementCharacterGlyphIndex);
            row.glyphAdvances.emplace_back(static_cast<f32>((col2 - col1) * _p.s->font->cellSize.x));
            row.glyphOffsets.emplace_back();
            row.colors.emplace_back(colors[static_cast<size_t>(col1) << shift]);
        }
        col1 = col2;
    }

    {
        const auto indicesCount = row.glyphIndices.size();
        const auto fontFace = _api.replacementCharacterFontFace.get();

        if (indicesCount > initialIndicesCount)
        {
            row.mappings.emplace_back(fontFace, gsl::narrow_cast<u32>(initialIndicesCount), gsl::narrow_cast<u32>(indicesCount));
        }
    }
}
