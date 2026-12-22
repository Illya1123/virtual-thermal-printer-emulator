// Drawing and paper animation. The newest bill sits right above the printer.
#include "printer/printer.h"
#include "platform/canvas.h"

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
static int g_viewWidth, g_viewHeight;
static WCHAR g_status[160];

static int Scale(int v) { return MulDiv(v, g_dpi, 96); }
static int SlotY(void) { return g_viewHeight - Scale(PRINTER - SLOT); }

// 80mm fills the window, narrower paper keeps its proportions.
static int PrintWidth(const Bill *b) { return max(1, MulDiv(g_viewWidth - 4 * Scale(PAD), b->dots, max(DOTS_80MM, b->dots))); }

static int BillHeight(const Bill *b) {
    if (!b->shown) return 0;
    return Scale(CAPTION + PAD) + MulDiv(b->shown, PrintWidth(b), b->dots) + Scale(b->lift);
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
static void AnimateReveal(void) {
    EnterCriticalSection(&g_billLock);
    int target = g_bills ? BillHeight(g_bills) + Scale(PAD) - (SlotY() - Scale(BAR)) : 0;
    LeaveCriticalSection(&g_billLock);
    if (g_scroll >= target) g_revealTop = FALSE;
    else g_scroll += max(1, (target - g_scroll) / 8);
}

static void ClampScroll(void) {
    int total = Scale(PAD);
    EnterCriticalSection(&g_billLock);
    for (Bill *b = g_bills; b; b = b->next) total += BillHeight(b);
    LeaveCriticalSection(&g_billLock);
    g_scroll = max(0, min(g_scroll, total - (SlotY() - Scale(BAR))));
}

// dir: 1 = top edge, -1 = bottom edge
static void TearEdge(Canvas *c, int l, int r, int y, int dir) {
    int step = max(2, Scale(4));
    for (int x = l; x < r; x += 2 * step)
        FillTriangle(c, x, y, min(r, x + 2 * step), y, min(r, x + step), y + dir * step, COLOR_BACK);
}

static void DrawBill(Canvas *c, const Bill *b, int y) {
    int pad = Scale(PAD), pw = PrintWidth(b), ph = MulDiv(b->shown, pw, b->dots);
    int l = (g_viewWidth - pw) / 2 - pad, r = l + pw + 2 * pad;
    int top = y + Scale(CAPTION), bottom = top + pad + ph + Scale(min(b->lift, PAD));
    const struct tm *t = localtime(&b->time);
    WCHAR s[120];
    swprintf(s, 120, T(L"Bill #%d   %02d:%02d:%02d   from %hs%ls", L"Bill #%d   %02d:%02d:%02d   từ %hs%ls"), b->number,
             t->tm_hour, t->tm_min, t->tm_sec, b->ip,
             b->open || b->shown < b->rows ? T(L"   printing…", L"   đang in…") : L"");
    DrawLabel(c, s, pad, y, g_viewWidth - pad, top, RGB(70, 78, 86), 0);
    Shade(c, l + Scale(3), top + Scale(4), r + Scale(3), bottom + Scale(3), 30);
    FillBox(c, l, top, r, bottom, RGB(255, 255, 255));
    DrawRows(c, b->bits, b->dots, b->shown, l + pad, top + pad, pw, ph);
    TearEdge(c, l, r, top, 1);
    if (b->lift > PAD) TearEdge(c, l, r, bottom, -1);
}

static void DrawPrinterBack(Canvas *c) {
    int slot = SlotY(), r = g_viewWidth;
    FillRound(c, Scale(3), slot - Scale(SLOT), r - Scale(3), g_viewHeight + Scale(20), Scale(10), COLOR_BODY);
    FillRound(c, Scale(7), slot - Scale(7), r - Scale(7), slot + Scale(7), Scale(4), RGB(12, 15, 17));
}

static void DrawPrinterFront(Canvas *c) {
    int slot = SlotY(), pad = Scale(PAD), r = g_viewWidth;
    for (int i = 0; i < 6; i++) // shadow at the slot
        Shade(c, pad, slot - Scale(12 - 2 * i), r - pad, slot, 14);
    FillBox(c, Scale(3), slot, r - Scale(3), g_viewHeight, COLOR_BODY);
    FillBox(c, Scale(7), slot, r - Scale(7), slot + max(1, Scale(2)), RGB(96, 110, 118));
    COLORREF led = g_serverError ? RGB(244, 67, 54)
                 : !g_printing ? RGB(76, 217, 100)
                 : TickCount() / 120 & 1 ? RGB(255, 193, 7) : RGB(110, 86, 20);
    int cy = slot + Scale(PRINTER - SLOT) / 2, x = r - Scale(28);
    FillRound(c, x, cy - Scale(5), x + Scale(10), cy + Scale(5), Scale(5), led);
    WCHAR port[24];
    swprintf(port, 24, T(L"Port %d", L"Cổng %d"), g_profile.port);
    DrawLabel(c, g_serverError ? T(L"Port error", L"Lỗi cổng") : g_printing ? T(L"Printing…", L"Đang in…") : port,
              x - Scale(110), slot, x - Scale(10), g_viewHeight, RGB(190, 200, 206), LABEL_RIGHT);
    DrawLabel(c, g_profile.name, Scale(20), slot, x - Scale(110), g_viewHeight, RGB(236, 240, 242), LABEL_TITLE);
}

static void DrawScreen(Canvas *c) {
    int bar = Scale(BAR), pad = Scale(PAD), slot = SlotY(), y = slot + g_scroll, r = g_viewWidth;
    FillBox(c, 0, 0, r, g_viewHeight, COLOR_BACK);
    DrawPrinterBack(c);

    EnterCriticalSection(&g_billLock);
    for (Bill *b = g_bills; b && y > bar; b = b->next) {
        int h = BillHeight(b);
        BOOL leaving = b->lift < LIFT_FULL; // still in the slot
        y -= h;
        int clip = leaving ? slot : slot - Scale(SLOT);
        if (!h || y >= clip) continue;
        PushClip(c, 0, bar, r, clip);
        DrawBill(c, b, y);
        PopClip(c);
    }
    BOOL empty = !g_bills;
    LeaveCriticalSection(&g_billLock);

    if (empty) {
        WCHAR s[200];
        swprintf(s, 200, T(L"No bills yet\n\nAdd a printer on a Standard TCP/IP Port\n"
                           L"with the IP above, protocol Raw, port %d",
                           L"Chưa có bill nào\n\nThêm máy in bằng cổng Standard TCP/IP Port,\n"
                           L"nhập IP ở trên, giao thức Raw, cổng %d"), g_profile.port);
        DrawLabel(c, s, 2 * pad, bar + (slot - bar) / 3, r - 2 * pad, slot, RGB(90, 98, 106), LABEL_PARAGRAPH);
    }
    DrawPrinterFront(c);

    FillBox(c, 0, 0, r, bar, g_serverError ? RGB(176, 32, 32) : RGB(0, 105, 92));
    DrawLabel(c, g_profile.name, Scale(16), Scale(6), r - Scale(140), bar / 2 + Scale(4), RGB(255, 255, 255), LABEL_TITLE);
    DrawLabel(c, g_status, Scale(16), bar / 2 + Scale(4), r - pad, bar - Scale(6), RGB(255, 255, 255), 0);
}
