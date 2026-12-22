// Drawing and paper animation. The newest bill sits right above the printer.
#include "core/profile.c"

#define BAR 72       // sizes are in dp, see Scale()
#define PRINTER 96
#define SLOT 24      // top of the printer body to the paper slot
#define CAPTION 30
#define PAD 12
#define LIFT_FULL (PAD + SLOT + 10) // bottom margin, then clear of the printer
#define COLOR_BACK RGB(222, 227, 231)
#define COLOR_BODY RGB(44, 54, 60)

static int g_dpi = 96, g_scroll, g_serverError; // g_scroll: 0 = at the printer, grows towards older bills
static BOOL g_printing, g_revealTop;
static HFONT g_fontTitle, g_fontSmall;
static WCHAR g_status[160];
static Profile g_profile;

static int Scale(int v) { return MulDiv(v, g_dpi, 96); }
static int SlotY(const RECT *r) { return r->bottom - Scale(PRINTER - SLOT); }
static int PaperWidth(int cw) { return max(1, cw - 4 * Scale(PAD)); }

static int BillHeight(const Bill *b, int cw) {
    if (!b->shown) return 0;
    return Scale(CAPTION + PAD) + MulDiv(b->shown, PaperWidth(cw), PAPER_DOTS) + Scale(b->lift);
}

// One sheet at a time, oldest first.
static BOOL AnimatePaper(void) {
    Bill *work = NULL;
    int pending = 0;
    EnterCriticalSection(&g_billLock);
    for (Bill *b = g_bills; b; b = b->next) {
        pending += b->rows - b->shown;
        BOOL torn = !b->open || b != g_bills; // cut, or pushed up by the next bill
        if (b->shown < b->rows || (torn && b->lift < LIFT_FULL)) work = b;
    }
    if (work && work->shown < work->rows) {
        if (!work->shown) { g_scroll = 0; g_revealTop = FALSE; }
        work->shown = min(work->rows, work->shown + max(10, pending / 60)); // speed up when bills queue up
    } else if (work) {
        work->lift = min(LIFT_FULL, work->lift + 3);
        if (work == g_bills && work->lift == LIFT_FULL && !g_scroll) g_revealTop = TRUE;
    }
    LeaveCriticalSection(&g_billLock);
    return work != NULL;
}

// Bring the top of a long bill into view once it is done.
static void AnimateReveal(const RECT *r) {
    EnterCriticalSection(&g_billLock);
    int target = g_bills ? BillHeight(g_bills, r->right) + Scale(PAD) - (SlotY(r) - Scale(BAR)) : 0;
    LeaveCriticalSection(&g_billLock);
    if (g_scroll >= target) g_revealTop = FALSE;
    else g_scroll += max(1, (target - g_scroll) / 8);
}

static void ClampScroll(HWND w) {
    RECT r;
    GetClientRect(w, &r);
    int total = Scale(PAD);
    EnterCriticalSection(&g_billLock);
    for (Bill *b = g_bills; b; b = b->next) total += BillHeight(b, r.right);
    LeaveCriticalSection(&g_billLock);
    g_scroll = max(0, min(g_scroll, total - (SlotY(&r) - Scale(BAR))));
    InvalidateRect(w, NULL, FALSE);
}

static void FillBox(HDC dc, int l, int t, int r, int b, COLORREF c) {
    RECT q = {l, t, r, b};
    SetDCBrushColor(dc, c);
    FillRect(dc, &q, GetStockObject(DC_BRUSH));
}

static void FillRound(HDC dc, int l, int t, int r, int b, int radius, COLORREF c) {
    SelectObject(dc, GetStockObject(NULL_PEN));
    SelectObject(dc, GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc, c);
    RoundRect(dc, l, t, r + 1, b + 1, radius, radius);
}

static void Shade(HDC dc, HDC black, int l, int t, int r, int b, int alpha) {
    BLENDFUNCTION f = {AC_SRC_OVER, 0, (BYTE)alpha, 0};
    if (r > l && b > t) GdiAlphaBlend(dc, l, t, r - l, b - t, black, 0, 0, 1, 1, f);
}

// dir: 1 = top edge, -1 = bottom edge
static void TearEdge(HDC dc, int l, int r, int y, int dir) {
    int step = max(2, Scale(4));
    SelectObject(dc, GetStockObject(NULL_PEN));
    SelectObject(dc, GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc, COLOR_BACK);
    for (int x = l; x < r; x += 2 * step) {
        POINT p[3] = {{x, y}, {min(r, x + 2 * step), y}, {min(r, x + step), y + dir * step}};
        Polygon(dc, p, 3);
    }
}

static void DrawBill(HDC dc, HDC black, const Bill *b, int cw, int y) {
    int pad = Scale(PAD), l = pad, r = cw - pad, pw = PaperWidth(cw), ph = MulDiv(b->shown, pw, PAPER_DOTS);
    int top = y + Scale(CAPTION), bottom = top + pad + ph + Scale(min(b->lift, PAD));
    WCHAR s[120];
    swprintf(s, 120, T(L"Bill #%d   %02d:%02d:%02d   from %hs%ls", L"Bill #%d   %02d:%02d:%02d   từ %hs%ls"), b->number, b->time.wHour, b->time.wMinute,
             b->time.wSecond, b->ip, b->open || b->shown < b->rows ? T(L"   printing…", L"   đang in…") : L"");
    RECT t = {l, y, r, top};
    SetTextColor(dc, RGB(70, 78, 86));
    DrawTextW(dc, s, -1, &t, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    Shade(dc, black, l + Scale(3), top + Scale(4), r + Scale(3), bottom + Scale(3), 30);
    FillBox(dc, l, top, r, bottom, RGB(255, 255, 255));
    struct { BITMAPINFOHEADER h; RGBQUAD c[2]; } bi = {
        {sizeof(BITMAPINFOHEADER), PAPER_DOTS, -b->shown, 1, 1}, {{255, 255, 255, 0}, {20, 20, 20, 0}}};
    StretchDIBits(dc, 2 * pad, top + pad, pw, ph, 0, 0, PAPER_DOTS, b->shown, b->bits,
                  (BITMAPINFO *)&bi, DIB_RGB_COLORS, SRCCOPY);
    TearEdge(dc, l, r, top, 1);
    if (b->lift > PAD) TearEdge(dc, l, r, bottom, -1);
}

static void DrawPrinterBack(HDC dc, const RECT *r) {
    int slot = SlotY(r);
    FillRound(dc, Scale(3), slot - Scale(SLOT), r->right - Scale(3), r->bottom + Scale(20), Scale(20), COLOR_BODY);
    FillRound(dc, Scale(7), slot - Scale(7), r->right - Scale(7), slot + Scale(7), Scale(8), RGB(12, 15, 17));
}

static void DrawPrinterFront(HDC dc, HDC black, const RECT *r) {
    int slot = SlotY(r), pad = Scale(PAD);
    for (int i = 0; i < 6; i++) // shadow at the slot
        Shade(dc, black, pad, slot - Scale(12 - 2 * i), r->right - pad, slot, 14);
    FillBox(dc, Scale(3), slot, r->right - Scale(3), r->bottom, COLOR_BODY);
    FillBox(dc, Scale(7), slot, r->right - Scale(7), slot + max(1, Scale(2)), RGB(96, 110, 118));
    COLORREF led = g_serverError ? RGB(244, 67, 54)
                 : !g_printing ? RGB(76, 217, 100)
                 : GetTickCount() / 120 & 1 ? RGB(255, 193, 7) : RGB(110, 86, 20);
    int cy = slot + Scale(PRINTER - SLOT) / 2, x = r->right - Scale(28);
    FillRound(dc, x, cy - Scale(5), x + Scale(10), cy + Scale(5), Scale(10), led);
    WCHAR s[24];
    swprintf(s, 24, T(L"Port %d", L"Cổng %d"), g_profile.port);
    RECT right = {x - Scale(150), slot, x - Scale(10), r->bottom};
    RECT left = {Scale(20), slot, x - Scale(110), r->bottom};
    SelectObject(dc, g_fontSmall);
    SetTextColor(dc, RGB(190, 200, 206));
    DrawTextW(dc, g_serverError ? T(L"Port error", L"Lỗi cổng") : g_printing ? T(L"Printing…", L"Đang in…") : s, -1, &right,
              DT_SINGLELINE | DT_VCENTER | DT_RIGHT);
    SelectObject(dc, g_fontTitle);
    SetTextColor(dc, RGB(236, 240, 242));
    DrawTextW(dc, g_profile.name, -1, &left, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
}

static void DrawScreen(HDC dc, const RECT *r) {
    int bar = Scale(BAR), pad = Scale(PAD), slot = SlotY(r), y = slot + g_scroll;
    HDC black = CreateCompatibleDC(dc);
    HBITMAP pixel = CreateCompatibleBitmap(dc, 1, 1);
    HGDIOBJ oldPixel = SelectObject(black, pixel);
    SetPixel(black, 0, 0, 0);
    FillBox(dc, 0, 0, r->right, r->bottom, COLOR_BACK);
    SelectObject(dc, g_fontSmall);
    SetBkMode(dc, TRANSPARENT);
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, NULL);
    DrawPrinterBack(dc, r);

    EnterCriticalSection(&g_billLock);
    for (Bill *b = g_bills; b && y > bar; b = b->next) {
        int h = BillHeight(b, r->right);
        BOOL leaving = b->lift < LIFT_FULL; // still in the slot
        y -= h;
        int clip = leaving ? slot : slot - Scale(SLOT);
        if (!h || y >= clip) continue;
        int saved = SaveDC(dc);
        IntersectClipRect(dc, 0, bar, r->right, clip);
        DrawBill(dc, black, b, r->right, y);
        RestoreDC(dc, saved);
    }
    BOOL empty = !g_bills;
    LeaveCriticalSection(&g_billLock);

    if (empty) {
        WCHAR s[200];
        swprintf(s, 200, T(L"No bills yet\n\nAdd a printer on a Standard TCP/IP Port\n"
                           L"with the IP above, protocol Raw, port %d",
                           L"Chưa có bill nào\n\nThêm máy in bằng cổng Standard TCP/IP Port,\n"
                           L"nhập IP ở trên, giao thức Raw, cổng %d"), g_profile.port);
        RECT t = {2 * pad, bar + (slot - bar) / 3, r->right - 2 * pad, slot};
        SetTextColor(dc, RGB(90, 98, 106));
        DrawTextW(dc, s, -1, &t, DT_CENTER | DT_WORDBREAK);
    }
    DrawPrinterFront(dc, black, r);

    FillBox(dc, 0, 0, r->right, bar, g_serverError ? RGB(176, 32, 32) : RGB(0, 105, 92));
    SetTextColor(dc, RGB(255, 255, 255));
    RECT t1 = {Scale(16), Scale(6), r->right - Scale(140), bar / 2 + Scale(4)};
    DrawTextW(dc, g_profile.name, -1, &t1, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(dc, g_fontSmall);
    RECT t2 = {Scale(16), bar / 2 + Scale(6), r->right - pad, bar};
    DrawTextW(dc, g_status, -1, &t2, DT_SINGLELINE | DT_END_ELLIPSIS);
    SelectObject(black, oldPixel);
    DeleteObject(pixel);
    DeleteDC(black);
}

static void PaintWindow(HWND w) {
    PAINTSTRUCT ps;
    HDC wdc = BeginPaint(w, &ps), dc = CreateCompatibleDC(wdc);
    RECT r;
    GetClientRect(w, &r);
    HBITMAP bm = CreateCompatibleBitmap(wdc, r.right, r.bottom);
    int saved = SaveDC(dc);
    SelectObject(dc, bm);
    DrawScreen(dc, &r);
    BitBlt(wdc, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY);
    RestoreDC(dc, saved);
    DeleteObject(bm);
    DeleteDC(dc);
    EndPaint(w, &ps);
}
