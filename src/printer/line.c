// The line being composed: text, alignment, wrapping, cutting.
#include "printer/printer.h"

static void SetDot(BYTE *row, int x) { if (x >= 0 && x < PAPER_DOTS) row[x >> 3] |= 0x80 >> (x & 7); }

static int AlignOffset(Printer *prn, int w) {
    int slack = max(0, prn->areaWidth - w);
    return prn->leftMargin + (prn->justify == 1 ? slack / 2 : prn->justify == 2 ? slack : 0);
}

static void ClearLine(Printer *prn) {
    memset(prn->line, 0, sizeof prn->line);
    prn->x = prn->lineWidth = prn->lineHeight = 0;
    prn->prevChar = 0;
}

// Print the line and feed adv dots in total, never less than the line height.
static void FlushLine(Printer *prn, int adv) {
    int lh = prn->lineHeight, dx = AlignOffset(prn, prn->lineWidth);
    if (lh) {
        for (int y = LINE_ROWS - lh; dx && y < LINE_ROWS; y++) {
            BYTE r[ROW_BYTES] = {0};
            for (int x = 0; x < prn->lineWidth; x++)
                if (prn->line[y][x >> 3] & (0x80 >> (x & 7))) SetDot(r, x + dx);
            memcpy(prn->line[y], r, ROW_BYTES);
        }
        FeedRows(prn, prn->line[LINE_ROWS - lh], lh);
    }
    FeedRows(prn, NULL, adv - lh);
    ClearLine(prn);
}

static void FlushPending(Printer *prn) { if (prn->lineHeight) FlushLine(prn, prn->lineSpacing); }

static void CutPaper(Printer *prn) {
    FlushPending(prn);
    EnterCriticalSection(&g_billLock);
    EndBill(prn);
    prn->blankRows = 0;
    LeaveCriticalSection(&g_billLock);
    NotifyUi();
}

static void DrawGlyph(Printer *prn, WCHAR c, int x0) {
    int cw = (prn->fontB ? 9 : 12) * prn->scaleX, ch = (prn->fontB ? 17 : 24) * prn->scaleY;
    const BYTE *cell = DrawGlyphCell(prn->glyph, c, cw, ch, prn->bold);
    for (int y = 0; y < ch; y++) {
        BYTE *row = prn->line[LINE_ROWS - ch + y];
        for (int x = 0; x < cw; x++) {
            int on = cell[y * GLYPH_STRIDE + (x >> 3)] >> (7 - (x & 7)) & 1;
            if (prn->underline && y >= ch - prn->underline) on = 1;
            on ^= prn->reverse;
            int X = x0 + x;
            if (X >= PAPER_DOTS) break;
            row[X >> 3] &= ~(0x80 >> (X & 7));
            if (on) SetDot(row, X);
        }
    }
    prn->lineHeight = max(prn->lineHeight, ch);
}

static void PutChar(Printer *prn, WCHAR c) {
    // CP1258 sends tone marks as separate bytes after the letter
    if (c >= 0x300 && c < 0x370 && prn->prevChar) {
        WCHAR composed = ComposeChar(prn->prevChar, c);
        if (composed) {
            prn->prevChar = composed;
            DrawGlyph(prn, composed, prn->prevX);
        }
        return;
    }
    int cw = (prn->fontB ? 9 : 12) * prn->scaleX;
    if (prn->x && prn->x + cw > prn->areaWidth) FlushLine(prn, prn->lineSpacing);
    DrawGlyph(prn, c, prn->x);
    prn->prevChar = c;
    prn->prevX = prn->x;
    prn->x += cw + prn->charSpacing * prn->scaleX;
    prn->lineWidth = min(PAPER_DOTS, max(prn->lineWidth, prn->x));
}

static void PrintNote(Printer *prn, const WCHAR *s) {
    FlushPending(prn);
    while (*s) PutChar(prn, *s++);
    FlushLine(prn, prn->lineSpacing);
}
