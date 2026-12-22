// virtual-bill.exe        open every saved printer
// virtual-bill.exe <n>    open printer n only
#include "core/modules.h"
#include "core/ui.c"

// Take the first profile that is not running and launch the rest. Returns 0 if all are already open.
static int OpenSavedProfiles(void) {
    Profile p;
    int own = 0, first = 0;
    for (int slot = 1; slot <= MAX_PROFILES; slot++) {
        if (!LoadProfile(slot, &p)) continue;
        if (!first) first = slot;
        if (FindPrinterWindow(slot)) continue;
        if (!own) own = slot; else OpenProfile(slot);
    }
    if (!first) { // first run
        Profile initial = {1, 9100, L"Virtual Printer"};
        WriteProfile(&initial);
        return 1;
    }
    if (!own) OpenProfile(first);
    return own;
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE prev, PWSTR cmd, int show) {
    (void)prev;
    if (!InitProfiles(NULL)) {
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
        if (FindPrinterWindow(slot)) OpenProfile(slot);
        return 0;
    }

    HDC screen = GetDC(NULL);
    g_dpi = GetDeviceCaps(screen, LOGPIXELSY);
    ReleaseDC(NULL, screen);
    g_fontTitle = CreateFontW(-Scale(20), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_fontSmall = CreateFontW(-Scale(14), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_serverError = StartServer(g_profile.port);

    WNDCLASSW wc = {.lpfnWndProc = WindowProc, .hInstance = hi, .lpszClassName = className,
                    .hCursor = LoadCursor(NULL, IDC_ARROW), .hIcon = LoadIcon(NULL, IDI_APPLICATION)};
    RegisterClassW(&wc);
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int h = min(Scale(900), wa.bottom - wa.top), wd = Scale(450);
    int columns = max(1, (wa.right - wa.left) / wd), column = (slot - 1) % columns; // right to left, side by side
    HWND w = CreateWindowExW(0, className, g_profile.name, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                             wa.right - wd * (column + 1), wa.top + (wa.bottom - wa.top - h) / 2, wd, h,
                             NULL, NULL, hi, NULL);
    g_clearButton = CreateWindowW(L"BUTTON", L"Clear all", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                  0, 0, 0, 0, w, (HMENU)ID_CLEAR, hi, NULL);
    g_menuButton = CreateWindowW(L"BUTTON", L"Menu", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                 0, 0, 0, 0, w, (HMENU)ID_MENU, hi, NULL);
    RefreshStatus(w);
    SetTimer(w, TIMER_STATUS, 5000, NULL);
    g_notifyWindow = w;
    ShowWindow(w, show);
    PostMessageW(w, WM_APP, 0, 0); // jobs may have arrived before the window existed
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_TAB) {
            HWND f = GetFocus();
            SetFocus(f == w ? g_clearButton : f == g_clearButton ? g_menuButton : w);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
