// Printer menu and the name/port dialog.
#include "core/view.c"
#include "res/resource.h"

enum { CMD_CLONE = 900, CMD_EDIT, CMD_DELETE, CMD_LANGUAGE, CMD_OPEN = 1000 }; // CMD_OPEN + slot

static void WindowClassName(int slot, WCHAR out[32]) { swprintf(out, 32, L"VirtualBill-%d", slot); }

static HWND FindPrinterWindow(int slot) {
    WCHAR name[32];
    WindowClassName(slot, name);
    return FindWindowW(name, NULL);
}

// Start the printer, or bring its window to the front.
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

static INT_PTR CALLBACK ProfileDialogProc(HWND d, UINT m, WPARAM wp, LPARAM lp) {
    Profile *profile = (Profile *)GetWindowLongPtrW(d, DWLP_USER);
    switch (m) {
    case WM_INITDIALOG:
        profile = (Profile *)lp;
        SetWindowLongPtrW(d, DWLP_USER, lp);
        SetWindowTextW(d, profile->slot ? T(L"Name and port", L"Đổi tên và cổng") : T(L"Clone printer", L"Nhân bản máy in"));
        SendDlgItemMessageW(d, IDC_NAME, EM_LIMITTEXT, NAME_CHARS - 1, 0);
        SendDlgItemMessageW(d, IDC_PORT, EM_LIMITTEXT, 5, 0);
        SetDlgItemTextW(d, IDC_NAME_LABEL, T(L"Printer &name", L"&Tên máy in"));
        SetDlgItemTextW(d, IDC_PORT_LABEL, T(L"&Port (each printer needs its own)", L"&Cổng (mỗi máy in một cổng riêng)"));
        SetDlgItemTextW(d, IDOK, T(L"Save", L"Lưu"));
        SetDlgItemTextW(d, IDCANCEL, T(L"Cancel", L"Hủy"));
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

static BOOL EditProfile(HWND w, Profile *profile) {
    return DialogBoxParamW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(IDD_PROFILE), w, ProfileDialogProc,
                           (LPARAM)profile) == IDOK;
}

static void ShowMenu(HWND w, HWND button) {
    HMENU menu = CreatePopupMenu();
    Profile p;
    int count = 0;
    for (int slot = 1; slot <= MAX_PROFILES; slot++) {
        if (!LoadProfile(slot, &p)) continue;
        WCHAR s[2 * NAME_CHARS + 40], *o = s;
        for (WCHAR *c = p.name; *c; c++) { if (*c == L'&') *o++ = L'&'; *o++ = *c; }
        BOOL running = FindPrinterWindow(slot) != NULL;
        swprintf(o, 40, T(L"\tPort %d%ls", L"\tCổng %d%ls"), p.port, running ? L"" : T(L" (closed)", L" (đang tắt)"));
        AppendMenuW(menu, MF_STRING | (running ? MF_CHECKED : 0), CMD_OPEN + slot, s);
        count++;
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, CMD_CLONE, T(L"Clone this printer…", L"Nhân bản máy in này…"));
    AppendMenuW(menu, MF_STRING, CMD_EDIT, T(L"Name and port…", L"Đổi tên và cổng…"));
    AppendMenuW(menu, MF_STRING | (count < 2 ? MF_GRAYED : 0), CMD_DELETE, T(L"Delete this printer…", L"Xóa máy in này…"));
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, CMD_LANGUAGE, g_vietnamese ? L"English" : L"Tiếng Việt");
    RECT r;
    GetWindowRect(button, &r);
    TrackPopupMenu(menu, TPM_RIGHTALIGN, r.right, r.bottom, 0, w, NULL);
    DestroyMenu(menu);
}

static BOOL ProfileCommand(HWND w, int cmd) {
    if (cmd > CMD_OPEN && cmd <= CMD_OPEN + MAX_PROFILES) {
        if (!OpenProfile(cmd - CMD_OPEN)) MessageBoxW(w, T(L"Could not open this printer.", L"Không mở được máy in này."), g_profile.name, MB_ICONERROR);
    } else if (cmd == CMD_CLONE) {
        Profile clone;
        SuggestClone(&g_profile, &clone);
        if (EditProfile(w, &clone) && !OpenProfile(clone.slot))
            MessageBoxW(w, T(L"The clone was saved, but its window could not be opened.", L"Đã lưu bản nhân bản nhưng không mở được cửa sổ."), g_profile.name, MB_ICONERROR);
    } else if (cmd == CMD_EDIT) {
        Profile edited = g_profile;
        if (EditProfile(w, &edited)) {
            if (edited.port != g_profile.port) g_serverError = 0;
            g_profile = edited;
            SetWindowTextW(w, g_profile.name);
        }
    } else if (cmd == CMD_DELETE) {
        WCHAR s[200];
        swprintf(s, 200, T(L"Delete \"%ls\" (port %d)?\nThe bills shown in this window will be lost too.",
                           L"Xóa máy in \"%ls\" (cổng %d)?\nCác bill đang hiện trong cửa sổ này cũng mất."),
                 g_profile.name, g_profile.port);
        if (MessageBoxW(w, s, T(L"Delete printer", L"Xóa máy in"), MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES) {
            if (DeleteProfile(g_profile.slot)) DestroyWindow(w);
            else MessageBoxW(w, T(L"Could not write the settings file.", L"Không ghi được file cấu hình."), T(L"Delete printer", L"Xóa máy in"), MB_ICONERROR);
        }
    } else if (cmd == CMD_LANGUAGE) {
        g_vietnamese = !g_vietnamese;
        WritePrivateProfileStringW(L"app", L"language", g_vietnamese ? L"vi" : L"en", g_iniPath);
    } else return FALSE;
    return TRUE;
}
