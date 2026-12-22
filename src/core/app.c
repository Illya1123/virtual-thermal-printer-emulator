// Everything the window does that is not tied to one operating system.
#include "core/modules.h"

enum { CMD_CLONE = 900, CMD_EDIT, CMD_DELETE, CMD_LANGUAGE, CMD_OPEN = 1000 }; // CMD_OPEN + slot

// platform/<os>/main.c
static BOOL IsProfileOpen(int slot);
static BOOL OpenProfile(int slot);          // start it, or bring its window to the front
static BOOL EditProfile(Profile *profile);  // name and port dialog, saves on OK
static BOOL Confirm(const WCHAR *question);
static void ShowError(const WCHAR *message);
static void CloseApp(void);
static void RefreshWindow(void);            // title, buttons and contents

// Returns TRUE if the status line changed.
static BOOL UpdateStatus(void) {
    WCHAR s[160];
    char ip[46] = "127.0.0.1";
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(53)};
    socklen_t len = sizeof a;
    LoadLanguage(); // may have been changed in another window
    if (g_serverError) g_serverError = ListenOn(g_profile.port); // the port may be free by now
    // UDP connect sends nothing, it only picks the outgoing adapter
    SOCKET u = socket(AF_INET, SOCK_DGRAM, 0);
    a.sin_addr.s_addr = htonl(0x08080808);
    if (!connect(u, (struct sockaddr *)&a, sizeof a) && !getsockname(u, (struct sockaddr *)&a, &len))
        inet_ntop(AF_INET, &a.sin_addr, ip, sizeof ip);
    closesocket(u);
    if (g_serverError) PortErrorText(g_profile.port, g_serverError, s, 160);
    else swprintf(s, 160, T(L"● Ready   %hs : %d", L"● Sẵn sàng   %hs : %d"), ip, g_profile.port);
    if (!wcscmp(s, g_status)) return FALSE;
    wcscpy(g_status, s);
    return TRUE;
}

static void ScrollBy(int delta) {
    g_revealTop = FALSE;
    g_scroll += delta;
    ClampScroll();
}

static void ClearBills(void) {
    EnterCriticalSection(&g_billLock);
    TrimBills(0);
    LeaveCriticalSection(&g_billLock);
    ScrollBy(0);
}

// One animation frame. Returns FALSE when nothing moves any more.
static BOOL StepPaper(void) {
    g_printing = AnimatePaper();
    if (g_revealTop && !g_printing) AnimateReveal();
    ClampScroll();
    return g_printing || g_revealTop;
}

static void RunCommand(int cmd) {
    if (cmd > CMD_OPEN && cmd <= CMD_OPEN + MAX_PROFILES) {
        if (!OpenProfile(cmd - CMD_OPEN)) ShowError(T(L"Could not open this printer.", L"Không mở được máy in này."));
    } else if (cmd == CMD_CLONE) {
        Profile clone;
        SuggestClone(&g_profile, &clone);
        if (EditProfile(&clone) && !OpenProfile(clone.slot))
            ShowError(T(L"The clone was saved, but its window could not be opened.",
                        L"Đã lưu bản nhân bản nhưng không mở được cửa sổ."));
    } else if (cmd == CMD_EDIT) {
        Profile edited = g_profile;
        if (EditProfile(&edited)) {
            if (edited.port != g_profile.port) g_serverError = 0;
            g_profile = edited;
        }
    } else if (cmd == CMD_DELETE) {
        WCHAR s[240];
        swprintf(s, 240, T(L"Delete \"%ls\" (port %d)?\nThe bills shown in this window will be lost too.",
                           L"Xóa máy in \"%ls\" (cổng %d)?\nCác bill đang hiện trong cửa sổ này cũng mất."),
                 g_profile.name, g_profile.port);
        if (Confirm(s)) {
            if (DeleteProfile(g_profile.slot)) { CloseApp(); return; }
            ShowError(T(L"Could not write the settings file.", L"Không ghi được file cấu hình."));
        }
    } else if (cmd == CMD_LANGUAGE) WriteSetting(L"app", L"language", g_vietnamese ? L"en" : L"vi");
    UpdateStatus();
    RefreshWindow();
}

// Take the first profile that is not running and launch the rest. Returns 0 if all are already open.
static int OpenSavedProfiles(void) {
    Profile p;
    int own = 0, first = 0;
    for (int slot = 1; slot <= MAX_PROFILES; slot++) {
        if (!LoadProfile(slot, &p)) continue;
        if (!first) first = slot;
        if (IsProfileOpen(slot)) continue;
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
