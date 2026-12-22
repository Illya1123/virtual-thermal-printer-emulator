// Main window: input, scrolling, title bar buttons.
#include "core/profile_ui.c"
#include <windowsx.h>

enum { ID_CLEAR = 1, ID_MENU };
enum { TIMER_PAPER = 1, TIMER_STATUS };

static int g_dragY = -1;
static HWND g_clearButton, g_menuButton;

static void RefreshStatus(HWND w) {
    WCHAR s[160];
    char ip[46] = "127.0.0.1";
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(53)};
    int len = sizeof a;
    BOOL wasVietnamese = g_vietnamese;
    LoadLanguage(); // may have been changed in another window
    if (g_vietnamese != wasVietnamese) RedrawWindow(w, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN);
    if (g_serverError) g_serverError = ListenOn(g_profile.port); // the port may be free by now
    // UDP connect sends nothing, it only picks the outgoing adapter
    SOCKET u = socket(AF_INET, SOCK_DGRAM, 0);
    a.sin_addr.s_addr = htonl(0x08080808);
    if (!connect(u, (struct sockaddr *)&a, sizeof a) && !getsockname(u, (struct sockaddr *)&a, &len))
        inet_ntop(AF_INET, &a.sin_addr, ip, sizeof ip);
    closesocket(u);
    if (g_serverError == WSAEADDRINUSE || g_serverError == WSAEACCES)
        swprintf(s, 160, T(L"✖ Port %d is in use by another program", L"✖ Cổng %d đang bị phần mềm khác dùng"), g_profile.port);
    else if (g_serverError) swprintf(s, 160, T(L"✖ Could not open port %d (error %d)", L"✖ Không mở được cổng %d (lỗi %d)"), g_profile.port, g_serverError);
    else swprintf(s, 160, T(L"● Ready   %hs : %d", L"● Sẵn sàng   %hs : %d"), ip, g_profile.port);
    if (wcscmp(s, g_status)) { wcscpy(g_status, s); InvalidateRect(w, NULL, FALSE); }
}

static void ScrollBy(HWND w, int delta) {
    g_revealTop = FALSE;
    g_scroll += delta;
    ClampScroll(w);
}

static void DrawBarButton(const DRAWITEMSTRUCT *d) {
    FillBox(d->hDC, 0, 0, d->rcItem.right, d->rcItem.bottom,
            d->itemState & (ODS_SELECTED | ODS_FOCUS) ? RGB(0, 77, 64) : RGB(0, 137, 123));
    SetBkMode(d->hDC, TRANSPARENT);
    SetTextColor(d->hDC, RGB(255, 255, 255));
    SelectObject(d->hDC, g_fontSmall);
    RECT r = d->rcItem;
    DrawTextW(d->hDC, d->CtlID == ID_MENU ? L"⋮" : T(L"Clear all", L"Xóa hết"), -1, &r, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
}

static LRESULT CALLBACK WindowProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    RECT r;
    GetClientRect(w, &r);
    int page = SlotY(&r) - Scale(BAR);
    switch (m) {
    case WM_APP:
        InterlockedExchange(&g_notifyPending, 0);
        SetTimer(w, TIMER_PAPER, 16, NULL);
        return 0;
    case WM_TIMER:
        if (wp == TIMER_STATUS) { RefreshStatus(w); return 0; }
        g_printing = AnimatePaper();
        if (g_revealTop && !g_printing) AnimateReveal(&r);
        if (!g_printing && !g_revealTop) KillTimer(w, TIMER_PAPER);
        ClampScroll(w);
        return 0;
    case WM_PAINT: PaintWindow(w); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SIZE:
        SetWindowPos(g_menuButton, NULL, LOWORD(lp) - Scale(44), Scale(8), Scale(32), Scale(30), SWP_NOZORDER);
        SetWindowPos(g_clearButton, NULL, LOWORD(lp) - Scale(124), Scale(8), Scale(72), Scale(30), SWP_NOZORDER);
        ClampScroll(w);
        return 0;
    case WM_GETMINMAXINFO:
        ((MINMAXINFO *)lp)->ptMinTrackSize = (POINT){Scale(320), Scale(420)};
        return 0;
    case WM_MOUSEWHEEL: ScrollBy(w, GET_WHEEL_DELTA_WPARAM(wp) * Scale(90) / 120); return 0;
    case WM_LBUTTONDOWN: SetFocus(w); SetCapture(w); g_dragY = GET_Y_LPARAM(lp); return 0;
    case WM_MOUSEMOVE:
        if (g_dragY >= 0 && GetCapture() == w) {
            int y = max(0, GET_Y_LPARAM(lp));
            ScrollBy(w, y - g_dragY);
            g_dragY = y;
        }
        return 0;
    case WM_LBUTTONUP: g_dragY = -1; ReleaseCapture(); return 0;
    case WM_KEYDOWN:
        switch (wp) {
        case VK_UP: ScrollBy(w, Scale(60)); break;
        case VK_DOWN: ScrollBy(w, -Scale(60)); break;
        case VK_PRIOR: ScrollBy(w, page); break;
        case VK_NEXT: ScrollBy(w, -page); break;
        case VK_HOME: ScrollBy(w, INT_MAX / 2); break;
        case VK_END: ScrollBy(w, -g_scroll); break;
        }
        return 0;
    case WM_COMMAND:
        if (LOWORD(wp) == ID_CLEAR) {
            EnterCriticalSection(&g_billLock);
            TrimBills(0);
            LeaveCriticalSection(&g_billLock);
            SetFocus(w);
            ScrollBy(w, 0);
        } else if (LOWORD(wp) == ID_MENU) {
            SetFocus(w);
            ShowMenu(w, g_menuButton);
        } else if (ProfileCommand(w, LOWORD(wp)) && IsWindow(w)) {
            RefreshStatus(w);
            RedrawWindow(w, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN);
        }
        return 0;
    case WM_DRAWITEM: DrawBarButton((DRAWITEMSTRUCT *)lp); return TRUE;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}
