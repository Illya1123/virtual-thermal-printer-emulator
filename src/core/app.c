// Everything the window does that is not tied to one operating system.
#include "core/modules.h"

enum { CMD_CLONE = 900, CMD_EDIT, CMD_DELETE, CMD_SAVE, CMD_AUTOSAVE, CMD_ONTOP, CMD_FOLDER, CMD_LANGUAGE = 950, CMD_OPEN = 1000 }; // CMD_OPEN + slot

static BOOL g_autoSave, g_autoSaveFailed, g_onTop;

static void LoadAutoSave(void) {
    WCHAR s[4];
    ReadSetting(L"app", L"autosave", L"0", s, 4);
    g_autoSave = s[0] == L'1';
}

static void LoadOnTop(void) { // each printer remembers its own
    WCHAR section[12], s[4];
    ReadSetting(Section(g_profile.slot, section), L"ontop", L"0", s, 4);
    g_onTop = s[0] == L'1';
}

// platform/<os>/main.c
static BOOL IsProfileOpen(int slot);
static BOOL OpenProfile(int slot);          // start it, or bring its window to the front
static BOOL EditProfile(Profile *profile);  // name and port dialog, saves on OK
static BOOL PickFolder(const WCHAR *title, WCHAR out[PATH_CHARS]);
static BOOL Confirm(const WCHAR *question);
static void ShowError(const WCHAR *message);
static void CloseApp(void);
static void ApplyOnTop(void);               // g_onTop to the window
static void RefreshWindow(void);            // title, buttons and contents

#define USB_HELP "https://github.com/Illya1123/virtual-thermal-printer-emulator#usb"

static void UseProfileUsb(void) { if (g_profile.usb) StartUsb(g_profile.slot); }

static const WCHAR *UsbStatus(void) {
    switch (g_usbState) {
    case USB_PLUGGED: return T(UsbReady);
    case USB_NO_DRIVER: return T(UsbNoDriver);
    case USB_FAILED: return T(UsbFailed);
    }
    return L"";
}

// Returns TRUE if the window needs a repaint.
static BOOL UpdateStatus(void) {
    WCHAR s[160];
    char ip[46] = "127.0.0.1", blocked[46] = "";
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(53)};
    socklen_t len = sizeof a;
    if (!g_autoSaveFailed) LoadAutoSave();
    BOOL changed = LoadLanguage(); // the other windows pick it up here
    if (g_serverError) g_serverError = ListenOn(g_profile.port); // the port may be free by now
    // UDP connect sends nothing, it only picks the outgoing adapter
    SOCKET u = socket(AF_INET, SOCK_DGRAM, 0);
    a.sin_addr.s_addr = htonl(0x08080808);
    if (!connect(u, (struct sockaddr *)&a, sizeof a) && !getsockname(u, (struct sockaddr *)&a, &len))
        inet_ntop(AF_INET, &a.sin_addr, ip, sizeof ip);
    closesocket(u);
    EnterCriticalSection(&g_billLock);
    if (g_blockedIp[0] && TickCount() - g_blockedAt < 10000) strcpy(blocked, g_blockedIp);
    LeaveCriticalSection(&g_billLock);
    if (g_usbState == USB_NO_DRIVER && HasUsbDriver()) UseProfileUsb(); // installed meanwhile
    if (g_serverError) PortErrorText(g_profile.port, g_serverError, s, 160);
    else if (blocked[0]) swprintf(s, 160, T(Blocked), blocked);
    else {
        int n = swprintf(s, 160, T(Ready), ip, g_profile.port);
        swprintf(s + n, 160 - n, L"%ls", UsbStatus());
    }
    if (!wcscmp(s, g_status)) return changed;
    wcscpy(g_status, s);
    return TRUE;
}

static void ScrollBy(int delta) {
    g_revealTop = FALSE;
    g_scroll += delta;
    ClampScroll();
}

// Bills that finished since the last call.
static void AutoSave(void) {
    if (!g_autoSave || SaveBills()) return;
    g_autoSaveFailed = TRUE;
    g_autoSave = FALSE; // one message, not one per bill
    ShowError(T(AutoSaveFailed));
}

static void ClearBills(void) {
    AutoSave();
    EnterCriticalSection(&g_billLock);
    TrimBills(0);
    LeaveCriticalSection(&g_billLock);
    ScrollBy(0);
}

// One animation frame. Returns FALSE when nothing moves any more.
static BOOL StepPaper(void) {
    AutoSave();
    g_printing = AnimatePaper();
    if (g_revealTop && !g_printing) AnimateReveal();
    ClampScroll();
    return g_printing || g_revealTop;
}

static void RunCommand(int cmd) {
    if (cmd > CMD_OPEN && cmd <= CMD_OPEN + MAX_PROFILES) {
        if (!OpenProfile(cmd - CMD_OPEN)) ShowError(T(OpenFailed));
    } else if (cmd == CMD_CLONE) {
        Profile clone;
        SuggestClone(&g_profile, &clone);
        if (EditProfile(&clone) && !OpenProfile(clone.slot))
            ShowError(T(CloneNotOpened));
    } else if (cmd == CMD_EDIT) {
        Profile edited = g_profile;
        if (EditProfile(&edited)) {
            if (edited.port != g_profile.port) g_serverError = 0;
            BOOL usb = edited.usb != g_profile.usb;
            EnterCriticalSection(&g_billLock);
            g_profile = edited;
            LeaveCriticalSection(&g_billLock);
            if (usb) {
                StopUsb();
                UseProfileUsb();
                if (g_usbState == USB_NO_DRIVER && Confirm(T(UsbDriverQuestion))) OpenLink(USB_HELP);
            }
        }
    } else if (cmd == CMD_DELETE) {
        WCHAR s[240];
        swprintf(s, 240, T(ConfirmDelete),
                 g_profile.name, g_profile.port);
        if (Confirm(s)) {
            if (DeleteProfile(g_profile.slot)) { CloseApp(); return; }
            ShowError(T(SettingsNotSaved));
        }
    } else if (cmd == CMD_SAVE) {
        WCHAR folder[NAME_CHARS];
        FolderName(g_profile.name, folder);
        if (SaveBills()) ShowPictures(folder);
        else ShowError(T(SaveFailed));
    } else if (cmd == CMD_AUTOSAVE) {
        WriteSetting(L"app", L"autosave", g_autoSave ? L"0" : L"1");
        g_autoSaveFailed = FALSE;
        LoadAutoSave();
        AutoSave();
    } else if (cmd == CMD_FOLDER) {
        WCHAR folder[PATH_CHARS];
        if (PickFolder(T(FolderTitle), folder)) {
            if (!WriteSetting(L"app", L"folder", folder)) ShowError(T(SettingsNotSaved));
            g_autoSaveFailed = FALSE; // the new place may work
            LoadAutoSave();
        }
    } else if (cmd == CMD_ONTOP) {
        WCHAR section[12];
        g_onTop = !g_onTop;
        WriteSetting(Section(g_profile.slot, section), L"ontop", g_onTop ? L"1" : L"0");
        ApplyOnTop();
    } else if (cmd >= CMD_LANGUAGE && cmd < CMD_LANGUAGE + LANGUAGE_COUNT)
        WriteSetting(L"app", L"language", g_languages[cmd - CMD_LANGUAGE].code);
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
        Profile initial = {1, 9100, PAPER_80MM, L"Virtual Printer", L"", FALSE};
        WriteProfile(&initial);
        return 1;
    }
    if (!own) OpenProfile(first);
    return own;
}
