// Virtual Bill: máy in bill ảo qua LAN.
#include "core/modules.h"
#include "core/ui.c"

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE prev, PWSTR cmd, int show) {
    (void)prev; (void)cmd;
    SetProcessDPIAware();
    HDC screen = GetDC(NULL);
    g_dpi = GetDeviceCaps(screen, LOGPIXELSY);
    ReleaseDC(NULL, screen);
    g_fontTitle = CreateFontW(-Scale(20), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_fontSmall = CreateFontW(-Scale(14), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_serverError = StartServer(PRINTER_PORT);

    WNDCLASSW wc = {.lpfnWndProc = WindowProc, .hInstance = hi, .lpszClassName = L"VirtualBill",
                    .hCursor = LoadCursor(NULL, IDC_ARROW), .hIcon = LoadIcon(NULL, IDI_APPLICATION)};
    RegisterClassW(&wc);
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int h = min(Scale(900), wa.bottom - wa.top), wd = Scale(450);
    HWND w = CreateWindowExW(0, L"VirtualBill", L"Máy in ảo", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                             wa.right - wd - Scale(20), wa.top + (wa.bottom - wa.top - h) / 2, wd, h, NULL, NULL, hi, NULL);
    g_clearButton = CreateWindowW(L"BUTTON", L"Xóa hết", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                             0, 0, 0, 0, w, (HMENU)ID_CLEAR, hi, NULL);
    RefreshStatus(w);
    SetTimer(w, 2, 5000, NULL);
    g_notifyWindow = w;
    ShowWindow(w, show);
    PostMessageW(w, WM_APP, 0, 0); // bill tới trước khi cửa sổ sẵn sàng
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    return 0;
}
