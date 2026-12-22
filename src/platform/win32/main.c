// virtual-bill.exe        open every saved printer
// virtual-bill.exe <n>    open printer n only
#include "core/app.c"
#include "res/resource.h"
#include <commctrl.h>
#include <shobjidl.h>
#include <windowsx.h>

enum { ID_CLEAR = 1, ID_MENU };
enum { TIMER_PAPER = 1, TIMER_STATUS };

static int g_dragY = -1;
static HWND g_window, g_clearButton, g_menuButton;

static void OnPaper(void) { PostMessageW(g_window, WM_APP, 0, 0); }
static void Redraw(void) { InvalidateRect(g_window, NULL, FALSE); }

static void WindowClassName(int slot, WCHAR out[32]) { swprintf(out, 32, L"VirtualBill-%d", slot); }

static HWND FindPrinterWindow(int slot) {
    WCHAR name[32];
    WindowClassName(slot, name);
    return FindWindowW(name, NULL);
}

static BOOL IsProfileOpen(int slot) { return FindPrinterWindow(slot) != NULL; }

static BOOL OpenProfile(int slot) {
    HWND w = FindPrinterWindow(slot);
    if (w) {
        if (IsIconic(w)) ShowWindow(w, SW_RESTORE);
        return SetForegroundWindow(w);
    }
    WCHAR exe[MAX_PATH], cmd[MAX_PATH + 16];
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    swprintf(cmd, MAX_PATH + 16, L"\"%ls\" %d", exe, slot);
    STARTUPINFOW si = {.cb = sizeof si};
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(exe, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return FALSE;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return TRUE;
}

static BOOL Confirm(const WCHAR *question) {
    return MessageBoxW(g_window, question, g_profile.name, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES;
}
static BOOL PickFolder(const WCHAR *title, WCHAR out[PATH_CHARS]) {
    IFileOpenDialog *d;
    IShellItem *item;
    WCHAR *path;
    BOOL ok = FALSE;
    HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (SUCCEEDED(CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void **)&d))) {
        d->lpVtbl->SetOptions(d, FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        d->lpVtbl->SetTitle(d, title);
        if (SUCCEEDED(d->lpVtbl->Show(d, g_window)) && SUCCEEDED(d->lpVtbl->GetResult(d, &item))) {
            if (SUCCEEDED(item->lpVtbl->GetDisplayName(item, SIGDN_FILESYSPATH, &path))) {
                if ((ok = wcslen(path) < PATH_CHARS)) wcscpy(out, path);
                CoTaskMemFree(path);
            }
            item->lpVtbl->Release(item);
        }
        d->lpVtbl->Release(d);
    }
    if (SUCCEEDED(com)) CoUninitialize();
    return ok;
}
static void ShowError(const WCHAR *message) { MessageBoxW(g_window, message, g_profile.name, MB_ICONERROR); }
static void CloseApp(void) { DestroyWindow(g_window); }
static void ApplyOnTop(void) {
    SetWindowPos(g_window, g_onTop ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static void RefreshWindow(void) {
    SetWindowTextW(g_window, g_profile.name);
    RedrawWindow(g_window, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

static INT_PTR CALLBACK ProfileDialogProc(HWND d, UINT m, WPARAM wp, LPARAM lp) {
    Profile *profile = (Profile *)GetWindowLongPtrW(d, DWLP_USER);
    switch (m) {
    case WM_INITDIALOG:
        profile = (Profile *)lp;
        SetWindowLongPtrW(d, DWLP_USER, lp);
        SetWindowTextW(d, ProfileDialogTitle(profile));
        SendDlgItemMessageW(d, IDC_NAME, EM_LIMITTEXT, NAME_CHARS - 1, 0);
        SendDlgItemMessageW(d, IDC_PORT, EM_LIMITTEXT, 5, 0);
        SetDlgItemTextW(d, IDC_NAME_LABEL, T(NameLabel));
        SetDlgItemTextW(d, IDC_PORT_LABEL, T(PortLabel));
        SetDlgItemTextW(d, IDC_PAPER_LABEL, T(PaperLabel));
        for (int i = 0; i < (int)ARRAYSIZE(g_paperChoices); i++) {
            SendDlgItemMessageW(d, IDC_PAPER, CB_ADDSTRING, 0, (LPARAM)PaperName(g_paperChoices[i]));
            if (g_paperChoices[i] == profile->paper) SendDlgItemMessageW(d, IDC_PAPER, CB_SETCURSEL, i, 0);
        }
        SendDlgItemMessageW(d, IDC_ALLOW, EM_LIMITTEXT, ALLOW_CHARS - 1, 0);
        SendDlgItemMessageW(d, IDC_ALLOW, EM_SETCUEBANNER, TRUE, (LPARAM)T(AllowHint));
        SetDlgItemTextW(d, IDC_ALLOW_LABEL, T(AllowLabel));
        SetDlgItemTextW(d, IDC_ALLOW, profile->allow);
        SetDlgItemTextW(d, IDC_USB, T(UsbLabel));
        CheckDlgButton(d, IDC_USB, profile->usb ? BST_CHECKED : BST_UNCHECKED);
        SetDlgItemTextW(d, IDOK, T(Save));
        SetDlgItemTextW(d, IDCANCEL, T(Cancel));
        SetDlgItemTextW(d, IDC_NAME, profile->name);
        SetDlgItemInt(d, IDC_PORT, profile->port, FALSE);
        return TRUE;
    case WM_CTLCOLORSTATIC:
        if (GetDlgCtrlID((HWND)lp) != IDC_ERROR) return FALSE;
        SetTextColor((HDC)wp, RGB(176, 32, 32));
        SetBkMode((HDC)wp, TRANSPARENT);
        return (INT_PTR)GetSysColorBrush(COLOR_BTNFACE);
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            Profile edited = *profile;
            WCHAR error[200];
            GetDlgItemTextW(d, IDC_NAME, edited.name, NAME_CHARS);
            edited.port = GetDlgItemInt(d, IDC_PORT, NULL, FALSE);
            edited.paper = g_paperChoices[max(0, (int)SendDlgItemMessageW(d, IDC_PAPER, CB_GETCURSEL, 0, 0))];
            GetDlgItemTextW(d, IDC_ALLOW, edited.allow, ALLOW_CHARS);
            edited.usb = IsDlgButtonChecked(d, IDC_USB) == BST_CHECKED;
            if (SaveProfile(&edited, &g_profile, error, 200)) {
                *profile = edited;
                EndDialog(d, IDOK);
            } else SetDlgItemTextW(d, IDC_ERROR, error);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, IDCANCEL); return TRUE; }
    }
    return FALSE;
}

static BOOL EditProfile(Profile *profile) {
    return DialogBoxParamW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(IDD_PROFILE), g_window, ProfileDialogProc,
                           (LPARAM)profile) == IDOK;
}

static void ShowMenu(void) {
    HMENU menu = CreatePopupMenu();
    Profile p;
    int count = 0;
    for (int slot = 1; slot <= MAX_PROFILES; slot++) {
        if (!LoadProfile(slot, &p)) continue;
        WCHAR s[2 * NAME_CHARS + 40], port[24], *o = s;
        for (WCHAR *c = p.name; *c; c++) { if (*c == L'&') *o++ = L'&'; *o++ = *c; }
        BOOL open = IsProfileOpen(slot);
        swprintf(port, 24, T(PortNumber), p.port);
        swprintf(o, 40, L"\t%ls%ls", port, open ? L"" : T(Closed));
        AppendMenuW(menu, MF_STRING | (open ? MF_CHECKED : 0), CMD_OPEN + slot, s);
        count++;
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, CMD_CLONE, T(MenuClone));
    AppendMenuW(menu, MF_STRING, CMD_EDIT, T(MenuSettings));
    AppendMenuW(menu, MF_STRING | (count < 2 ? MF_GRAYED : 0), CMD_DELETE, T(MenuDelete));
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, CMD_SAVE, T(MenuSave));
    AppendMenuW(menu, MF_STRING | (g_autoSave ? MF_CHECKED : 0), CMD_AUTOSAVE, T(MenuAutoSave));
    AppendMenuW(menu, MF_STRING, CMD_FOLDER, T(MenuFolder));
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING | (g_onTop ? MF_CHECKED : 0), CMD_ONTOP, T(MenuOnTop));
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    for (int i = 0; i < LANGUAGE_COUNT; i++)
        AppendMenuW(menu, MF_STRING | (i == g_language ? MF_CHECKED : 0), CMD_LANGUAGE + i, g_languages[i].name);
    RECT r;
    GetWindowRect(g_menuButton, &r);
    TrackPopupMenu(menu, TPM_RIGHTALIGN, r.right, r.bottom, 0, g_window, NULL);
    DestroyMenu(menu);
}

static void PaintWindow(void) {
    PAINTSTRUCT ps;
    HDC target = BeginPaint(g_window, &ps);
    Canvas c = {CreateCompatibleDC(target), CreateCompatibleDC(target)};
    HBITMAP screen = CreateCompatibleBitmap(target, g_viewWidth, g_viewHeight), pixel = CreateCompatibleBitmap(target, 1, 1);
    int saved = SaveDC(c.dc), savedBlack = SaveDC(c.black);
    SelectObject(c.dc, screen);
    SelectObject(c.black, pixel);
    SetPixel(c.black, 0, 0, 0);
    DrawScreen(&c);
    BitBlt(target, 0, 0, g_viewWidth, g_viewHeight, c.dc, 0, 0, SRCCOPY);
    RestoreDC(c.dc, saved);
    RestoreDC(c.black, savedBlack);
    DeleteObject(screen);
    DeleteObject(pixel);
    DeleteDC(c.dc);
    DeleteDC(c.black);
    EndPaint(g_window, &ps);
}

static void DrawBarButton(const DRAWITEMSTRUCT *d) {
    Canvas c = {d->hDC, NULL};
    RECT r = d->rcItem;
    FillBox(&c, 0, 0, r.right, r.bottom, d->itemState & (ODS_SELECTED | ODS_FOCUS) ? RGB(0, 77, 64) : RGB(0, 137, 123));
    SetBkMode(d->hDC, TRANSPARENT);
    SetTextColor(d->hDC, RGB(255, 255, 255));
    SelectObject(d->hDC, g_fontSmall);
    DrawTextW(d->hDC, d->CtlID == ID_MENU ? L"⋮" : T(ClearAll), -1, &r, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
}

static int WorkHeight(HWND w) {
    MONITORINFO mi = {.cbSize = sizeof mi};
    GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &mi);
    return mi.rcWork.bottom - mi.rcWork.top;
}

// The window is always twice as high as wide, like a phone. The side that is not dragged stays in place.
static void KeepPhoneShape(HWND w, int edge, RECT *r) {
    int most = WorkHeight(w), least = min(Scale(640), most), height = r->bottom - r->top;
    if (edge == WMSZ_LEFT || edge == WMSZ_RIGHT) height = 2 * (r->right - r->left);
    height = max(least, min(most, height)) & ~1;
    if (edge == WMSZ_TOP || edge == WMSZ_TOPLEFT || edge == WMSZ_TOPRIGHT) r->top = r->bottom - height;
    else r->bottom = r->top + height;
    if (edge == WMSZ_LEFT || edge == WMSZ_TOPLEFT || edge == WMSZ_BOTTOMLEFT) r->left = r->right - height / 2;
    else r->right = r->left + height / 2;
}

static LRESULT CALLBACK WindowProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    int page = SlotY() - Scale(BAR);
    switch (m) {
    case WM_APP:
        __atomic_store_n(&g_paperPending, 0, __ATOMIC_RELEASE);
        SetTimer(w, TIMER_PAPER, 16, NULL);
        return 0;
    case WM_TIMER:
        if (wp == TIMER_STATUS) { if (UpdateStatus()) RefreshWindow(); return 0; }
        if (!StepPaper()) KillTimer(w, TIMER_PAPER);
        Redraw();
        return 0;
    case WM_PAINT: PaintWindow(); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SIZE:
        if (wp == SIZE_MINIMIZED) return 0;
        g_viewWidth = LOWORD(lp);
        g_viewHeight = HIWORD(lp);
        SetWindowPos(g_menuButton, NULL, g_viewWidth - Scale(44), Scale(8), Scale(32), Scale(30), SWP_NOZORDER);
        SetWindowPos(g_clearButton, NULL, g_viewWidth - Scale(124), Scale(8), Scale(72), Scale(30), SWP_NOZORDER);
        ClampScroll();
        Redraw();
        return 0;
    case WM_SIZING: KeepPhoneShape(w, (int)wp, (RECT *)lp); return TRUE;
    case WM_WINDOWPOSCHANGING: { // sizes set by other programs, such as window managers
        WINDOWPOS *p = (WINDOWPOS *)lp;
        if (p->flags & SWP_NOSIZE || IsIconic(w)) break;
        RECT r = {0, 0, p->cx, p->cy};
        KeepPhoneShape(w, WMSZ_BOTTOM, &r);
        p->cx = r.right;
        p->cy = r.bottom;
        return 0;
    }
    case WM_SYSCOMMAND:
        if ((wp & 0xFFF0) == SC_MAXIMIZE) return 0;
        break;
    case WM_MOUSEWHEEL: ScrollBy(GET_WHEEL_DELTA_WPARAM(wp) * Scale(90) / 120); Redraw(); return 0;
    case WM_LBUTTONDOWN: SetFocus(w); SetCapture(w); g_dragY = GET_Y_LPARAM(lp); return 0;
    case WM_MOUSEMOVE:
        if (g_dragY >= 0 && GetCapture() == w) {
            int y = max(0, GET_Y_LPARAM(lp));
            ScrollBy(y - g_dragY);
            g_dragY = y;
            Redraw();
        }
        return 0;
    case WM_LBUTTONUP: g_dragY = -1; ReleaseCapture(); return 0;
    case WM_KEYDOWN:
        switch (wp) {
        case VK_UP: ScrollBy(Scale(60)); break;
        case VK_DOWN: ScrollBy(-Scale(60)); break;
        case VK_PRIOR: ScrollBy(page); break;
        case VK_NEXT: ScrollBy(-page); break;
        case VK_HOME: ScrollBy(INT_MAX / 2); break;
        case VK_END: ScrollBy(-g_scroll); break;
        }
        Redraw();
        return 0;
    case WM_COMMAND:
        if (LOWORD(wp) == ID_CLEAR) { ClearBills(); SetFocus(w); Redraw(); }
        else if (LOWORD(wp) == ID_MENU) { SetFocus(w); ShowMenu(); }
        else RunCommand(LOWORD(wp));
        return 0;
    case WM_DRAWITEM: DrawBarButton((DRAWITEMSTRUCT *)lp); return TRUE;
    case WM_DESTROY: AutoSave(); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

static HFONT UiFont(int size, int weight) {
    return CreateFontW(-Scale(size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE prev, PWSTR cmd, int show) {
    (void)prev;
    if (!OpenSettings(NULL)) {
        MessageBoxW(NULL, L"Could not create the settings file in %LOCALAPPDATA%\\VirtualBill.", L"Virtual Printer", MB_ICONERROR);
        return 1;
    }
    LoadLanguage();
    int slot = _wtoi(cmd);
    if (!slot) slot = OpenSavedProfiles();
    if (slot < 1 || slot > MAX_PROFILES || !LoadProfile(slot, &g_profile)) return 0;
    WCHAR className[32], mutexName[48];
    WindowClassName(slot, className);
    swprintf(mutexName, 48, L"Local\\%ls", className);
    CreateMutexW(NULL, TRUE, mutexName); // held until exit, one window per profile
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (IsProfileOpen(slot)) OpenProfile(slot);
        return 0;
    }

    HDC screen = GetDC(NULL);
    g_dpi = GetDeviceCaps(screen, LOGPIXELSY);
    ReleaseDC(NULL, screen);
    g_fontTitle = UiFont(20, FW_SEMIBOLD);
    g_fontSmall = UiFont(14, FW_NORMAL);
    g_serverError = StartServer(g_profile.port);
    UseProfileUsb();

    WNDCLASSW wc = {.lpfnWndProc = WindowProc, .hInstance = hi, .lpszClassName = className,
                    .hCursor = LoadCursor(NULL, IDC_ARROW), .hIcon = LoadIcon(NULL, IDI_APPLICATION)};
    RegisterClassW(&wc);
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int h = min(Scale(900), wa.bottom - wa.top), wd = h / 2;
    int columns = max(1, (wa.right - wa.left) / wd), column = (slot - 1) % columns; // right to left, side by side
    g_window = CreateWindowExW(0, className, g_profile.name, (WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX) | WS_CLIPCHILDREN,
                               wa.right - wd * (column + 1), wa.top + (wa.bottom - wa.top - h) / 2, wd, h,
                               NULL, NULL, hi, NULL);
    g_clearButton = CreateWindowW(L"BUTTON", L"Clear all", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                  0, 0, 0, 0, g_window, (HMENU)ID_CLEAR, hi, NULL);
    g_menuButton = CreateWindowW(L"BUTTON", L"Menu", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                 0, 0, 0, 0, g_window, (HMENU)ID_MENU, hi, NULL);
    UpdateStatus();
    SetTimer(g_window, TIMER_STATUS, 1000, NULL);
    LoadOnTop();
    ApplyOnTop();
    ShowWindow(g_window, show);
    if (IsZoomed(g_window)) ShowWindow(g_window, SW_RESTORE); // started from a "maximized" shortcut
    g_onPaper = OnPaper;
    OnPaper(); // jobs may have arrived before the window existed
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_TAB) {
            HWND f = GetFocus();
            SetFocus(f == g_window ? g_clearButton : f == g_clearButton ? g_menuButton : g_window);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
