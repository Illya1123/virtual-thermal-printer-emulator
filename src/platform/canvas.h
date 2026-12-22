// Drawing primitives used by core/view.c. Boxes are left, top, right, bottom.
#pragma once
enum { LABEL_TITLE = 1, LABEL_RIGHT = 2, LABEL_PARAGRAPH = 4 };

typedef struct Canvas Canvas;
static void FillBox(Canvas *c, int l, int t, int r, int b, COLORREF color);
static void FillRound(Canvas *c, int l, int t, int r, int b, int radius, COLORREF color);
static void FillTriangle(Canvas *c, int x0, int y0, int x1, int y1, int x2, int y2, COLORREF color);
static void Shade(Canvas *c, int l, int t, int r, int b, int alpha);
static void DrawLabel(Canvas *c, const WCHAR *s, int l, int t, int r, int b, COLORREF color, int style);
static void DrawRows(Canvas *c, const BYTE *bits, int dots, int rows, int x, int y, int w, int h); // 1 bpp paper, scaled
static void PushClip(Canvas *c, int l, int t, int r, int b);
static void PopClip(Canvas *c);
