// Giao diện dọc kiểu điện thoại: bill mới nhất nằm trên cùng.
#include "printer/printer.h"
#include <windowsx.h>

#define PRINTER_PORT 9100
#define BAR 72 // mọi kích thước là dp, nhân qua dp()
#define CAPTION 30
#define PAD 12
#define ID_CLEAR 1

static int g_dpi, g_scroll, g_dragY = -1, g_topNumber, g_serverError;
static HFONT g_fontTitle, g_fontSmall;
static HWND g_clearButton;
static WCHAR g_status[160];

static int Scale(int v) { return MulDiv(v, g_dpi, 96); }

static void RefreshStatus(HWND w) {
    WCHAR s[160];
    char ip[46] = "127.0.0.1";
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(53)};
    int len = sizeof a;
    // connect UDP không gửi gói nào, chỉ hỏi Windows card mạng nào đang ra LAN
    SOCKET u = socket(AF_INET, SOCK_DGRAM, 0);
    a.sin_addr.s_addr = htonl(0x08080808);
    if (!connect(u, (struct sockaddr *)&a, sizeof a) && !getsockname(u, (struct sockaddr *)&a, &len))
        inet_ntop(AF_INET, &a.sin_addr, ip, sizeof ip);
    closesocket(u);
    if (g_serverError == WSAEADDRINUSE || g_serverError == WSAEACCES)
        swprintf(s, 160, L"✖ Cổng %d đang bị phần mềm khác dùng", PRINTER_PORT);
    else if (g_serverError) swprintf(s, 160, L"✖ Không mở được cổng %d (lỗi %d)", PRINTER_PORT, g_serverError);
    else swprintf(s, 160, L"● Sẵn sàng   %hs : %d", ip, PRINTER_PORT);
    if (wcscmp(s, g_status)) { wcscpy(g_status, s); InvalidateRect(w, NULL, FALSE); }
}

static int PaperWidth(int cw) { return max(1, cw - 4 * Scale(PAD)); }
static int BillHeight(const Bill *b, int cw) {
    return Scale(CAPTION) + MulDiv(b->shown, PaperWidth(cw), PAPER_DOTS) + 2 * Scale(PAD) + Scale(PAD);
}

static void ClampScroll(HWND w) {
    RECT r;
    GetClientRect(w, &r);
    int total = Scale(PAD);
    EnterCriticalSection(&g_billLock);
    for (Bill *b = g_bills; b; b = b->next) total += BillHeight(b, r.right);
    LeaveCriticalSection(&g_billLock);
    g_scroll = max(0, min(g_scroll, total - (r.bottom - Scale(BAR))));
    InvalidateRect(w, NULL, FALSE);
}

static void FillBox(HDC dc, int l, int t, int r, int b, COLORREF c) {
    RECT q = {l, t, r, b};
    SetDCBrushColor(dc, c);
    FillRect(dc, &q, GetStockObject(DC_BRUSH));
}

static void PaintWindow(HWND w) {
    PAINTSTRUCT ps;
    HDC wdc = BeginPaint(w, &ps), dc = CreateCompatibleDC(wdc);
    RECT r;
    GetClientRect(w, &r);
    HBITMAP bm = CreateCompatibleBitmap(wdc, r.right, r.bottom);
    HGDIOBJ oldbm = SelectObject(dc, bm), oldf = SelectObject(dc, g_fontSmall);
    int bar = Scale(BAR), pad = Scale(PAD), pw = PaperWidth(r.right), y = bar + pad - g_scroll;
    FillBox(dc, 0, 0, r.right, r.bottom, RGB(226, 230, 234));
    SetBkMode(dc, TRANSPARENT);
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, NULL);

    EnterCriticalSection(&g_billLock);
    for (Bill *b = g_bills; b && y < r.bottom; b = b->next) {
        int h = BillHeight(b, r.right);
        if (y + h > bar) {
            WCHAR s[120];
            swprintf(s, 120, L"Bill #%d   %02d:%02d:%02d   từ %hs%ls", b->number, b->time.wHour, b->time.wMinute,
                     b->time.wSecond, b->ip, b->open || b->shown < b->rows ? L"   đang in…" : L"");
            RECT t = {pad, y, r.right - pad, y + Scale(CAPTION)};
            SetTextColor(dc, RGB(70, 78, 86));
            DrawTextW(dc, s, -1, &t, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
            int top = y + Scale(CAPTION), ph = MulDiv(b->shown, pw, PAPER_DOTS);
            FillBox(dc, pad, top, r.right - pad, top + ph + 2 * pad, RGB(255, 255, 255));
            struct { BITMAPINFOHEADER h; RGBQUAD c[2]; } bi = {
                {sizeof(BITMAPINFOHEADER), PAPER_DOTS, -b->shown, 1, 1}, {{255, 255, 255, 0}, {20, 20, 20, 0}}};
            if (b->shown)
                StretchDIBits(dc, 2 * pad, top + pad, pw, ph, 0, 0, PAPER_DOTS, b->shown, b->bits,
                              (BITMAPINFO *)&bi, DIB_RGB_COLORS, SRCCOPY);
        }
        y += h;
    }
    BOOL empty = !g_bills;
    LeaveCriticalSection(&g_billLock);

    if (empty) {
        RECT t = {2 * pad, bar + (r.bottom - bar) / 3, r.right - 2 * pad, r.bottom};
        SetTextColor(dc, RGB(90, 98, 106));
        DrawTextW(dc, L"Chưa có bill nào\n\nThêm máy in bằng cổng Standard TCP/IP Port,\n"
                      L"nhập IP ở trên, giao thức Raw, cổng 9100", -1, &t, DT_CENTER | DT_WORDBREAK);
    }
    FillBox(dc, 0, 0, r.right, bar, g_serverError ? RGB(176, 32, 32) : RGB(0, 105, 92));
    SetTextColor(dc, RGB(255, 255, 255));
    RECT t2 = {Scale(16), bar / 2 + Scale(4), r.right - pad, bar};
    DrawTextW(dc, g_status, -1, &t2, DT_SINGLELINE | DT_END_ELLIPSIS);
    SelectObject(dc, g_fontTitle);
    RECT t1 = {Scale(16), Scale(6), r.right - Scale(100), bar / 2 + Scale(4)};
    DrawTextW(dc, L"Máy in ảo", -1, &t1, DT_SINGLELINE | DT_VCENTER);

    BitBlt(wdc, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldbm);
    SelectObject(dc, oldf);
    DeleteObject(bm);
    DeleteDC(dc);
    EndPaint(w, &ps);
}

// Cho giấy chạy ra dần; trả về TRUE khi còn đang chạy.
static BOOL AnimatePaper(void) {
    BOOL more = FALSE;
    EnterCriticalSection(&g_billLock);
    for (Bill *b = g_bills; b; b = b->next)
        if (b->shown < b->rows) {
            b->shown = min(b->rows, b->shown + max(24, (b->rows - b->shown) / 20));
            more = TRUE;
        }
    if (g_bills && g_bills->number != g_topNumber) { g_topNumber = g_bills->number; g_scroll = 0; }
    LeaveCriticalSection(&g_billLock);
    return more;
}

static LRESULT CALLBACK WindowProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    RECT r;
    switch (m) {
    case WM_APP:
        InterlockedExchange(&g_notifyPending, 0);
        SetTimer(w, 1, 16, NULL);
        return 0;
    case WM_TIMER:
        if (wp == 2) RefreshStatus(w);
        else { if (!AnimatePaper()) KillTimer(w, 1); ClampScroll(w); }
        return 0;
    case WM_PAINT: PaintWindow(w); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SIZE:
        SetWindowPos(g_clearButton, NULL, LOWORD(lp) - Scale(84), Scale(8), Scale(72), Scale(30), SWP_NOZORDER);
        ClampScroll(w);
        return 0;
    case WM_GETMINMAXINFO:
        ((MINMAXINFO *)lp)->ptMinTrackSize = (POINT){Scale(300), Scale(400)};
        return 0;
    case WM_MOUSEWHEEL: g_scroll -= GET_WHEEL_DELTA_WPARAM(wp) * Scale(90) / 120; ClampScroll(w); return 0;
    case WM_LBUTTONDOWN: SetFocus(w); SetCapture(w); g_dragY = GET_Y_LPARAM(lp); return 0;
    case WM_MOUSEMOVE:
        if (g_dragY >= 0 && GetCapture() == w) {
            g_scroll += g_dragY - GET_Y_LPARAM(lp);
            g_dragY = max(0, GET_Y_LPARAM(lp));
            ClampScroll(w);
        }
        return 0;
    case WM_LBUTTONUP: g_dragY = -1; ReleaseCapture(); return 0;
    case WM_KEYDOWN:
        GetClientRect(w, &r);
        switch (wp) {
        case VK_UP: g_scroll -= Scale(60); break;
        case VK_DOWN: g_scroll += Scale(60); break;
        case VK_PRIOR: g_scroll -= r.bottom - Scale(BAR); break;
        case VK_NEXT: g_scroll += r.bottom - Scale(BAR); break;
        case VK_HOME: g_scroll = 0; break;
        case VK_END: g_scroll = INT_MAX / 2; break;
        case VK_TAB: SetFocus(g_clearButton); break;
        }
        ClampScroll(w);
        return 0;
    case WM_COMMAND:
        if (LOWORD(wp) == ID_CLEAR) {
            EnterCriticalSection(&g_billLock);
            TrimBills(0);
            LeaveCriticalSection(&g_billLock);
            SetFocus(w);
            ClampScroll(w);
        }
        return 0;
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT *d = (DRAWITEMSTRUCT *)lp;
        FillBox(d->hDC, 0, 0, d->rcItem.right, d->rcItem.bottom,
             d->itemState & (ODS_SELECTED | ODS_FOCUS) ? RGB(0, 77, 64) : RGB(0, 137, 123));
        SetBkMode(d->hDC, TRANSPARENT);
        SetTextColor(d->hDC, RGB(255, 255, 255));
        SelectObject(d->hDC, g_fontSmall);
        DrawTextW(d->hDC, L"Xóa hết", -1, &d->rcItem, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
        return TRUE;
    }
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}
