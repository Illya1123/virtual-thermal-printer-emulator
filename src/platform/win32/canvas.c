#include "printer/printer.h"

struct Canvas { HDC dc, black; };
static HFONT g_fontTitle, g_fontSmall;

static void FillBox(Canvas *c, int l, int t, int r, int b, COLORREF color) {
    RECT q = {l, t, r, b};
    SetDCBrushColor(c->dc, color);
    FillRect(c->dc, &q, GetStockObject(DC_BRUSH));
}

static void UseBrush(Canvas *c, COLORREF color) {
    SelectObject(c->dc, GetStockObject(NULL_PEN));
    SelectObject(c->dc, GetStockObject(DC_BRUSH));
    SetDCBrushColor(c->dc, color);
}

static void FillRound(Canvas *c, int l, int t, int r, int b, int radius, COLORREF color) {
    UseBrush(c, color);
    RoundRect(c->dc, l, t, r + 1, b + 1, 2 * radius, 2 * radius);
}

static void FillTriangle(Canvas *c, int x0, int y0, int x1, int y1, int x2, int y2, COLORREF color) {
    POINT p[3] = {{x0, y0}, {x1, y1}, {x2, y2}};
    UseBrush(c, color);
    Polygon(c->dc, p, 3);
}

static void Shade(Canvas *c, int l, int t, int r, int b, int alpha) {
    BLENDFUNCTION f = {AC_SRC_OVER, 0, (BYTE)alpha, 0};
    if (r > l && b > t) GdiAlphaBlend(c->dc, l, t, r - l, b - t, c->black, 0, 0, 1, 1, f);
}

static void DrawLabel(Canvas *c, const WCHAR *s, int l, int t, int r, int b, COLORREF color, int style) {
    RECT q = {l, t, r, b};
    UINT f = DT_NOPREFIX;
    if (style & LABEL_PARAGRAPH) f |= DT_CENTER | DT_WORDBREAK;
    else f |= DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | (style & LABEL_RIGHT ? DT_RIGHT : 0);
    SelectObject(c->dc, style & LABEL_TITLE ? g_fontTitle : g_fontSmall);
    SetTextColor(c->dc, color);
    SetBkMode(c->dc, TRANSPARENT);
    DrawTextW(c->dc, s, -1, &q, f);
}

static void DrawRows(Canvas *c, const BYTE *bits, int dots, int rows, int x, int y, int w, int h) {
    struct { BITMAPINFOHEADER h; RGBQUAD c[2]; } bi = {
        {sizeof(BITMAPINFOHEADER), PAPER_DOTS, -rows, 1, 1}, {{255, 255, 255, 0}, {20, 20, 20, 0}}};
    SetStretchBltMode(c->dc, HALFTONE);
    SetBrushOrgEx(c->dc, 0, 0, NULL);
    StretchDIBits(c->dc, x, y, w, h, 0, 0, dots, rows, bits, (BITMAPINFO *)&bi, DIB_RGB_COLORS, SRCCOPY);
}

static void PushClip(Canvas *c, int l, int t, int r, int b) {
    SaveDC(c->dc);
    IntersectClipRect(c->dc, l, t, r, b);
}

static void PopClip(Canvas *c) { RestoreDC(c->dc, -1); }
