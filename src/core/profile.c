// Saved printers. Each one has its own name, port and process.
#include "printer/printer.h"

static const WCHAR *Section(int slot, WCHAR out[12]) {
    swprintf(out, 12, L"%d", slot);
    return out;
}

static void LoadLanguage(void) {
    WCHAR s[8];
    ReadSetting(L"app", L"language", L"en", s, 8);
    g_vietnamese = SameText(s, L"vi");
}

static BOOL LoadProfile(int slot, Profile *profile) {
    WCHAR section[12], port[12];
    profile->slot = slot;
    ReadSetting(Section(slot, section), L"port", L"0", port, 12);
    ReadSetting(section, L"name", L"", profile->name, NAME_CHARS);
    profile->port = wcstol(port, NULL, 10);
    ReadSetting(section, L"paper", L"80", port, 12);
    profile->paper = wcstol(port, NULL, 10);
    if (profile->paper != PAPER_58MM && profile->paper != PAPER_LABEL) profile->paper = PAPER_80MM;
    return profile->port > 0 && profile->port < 65536 && profile->name[0];
}

static BOOL WriteProfile(const Profile *profile) {
    WCHAR section[12], port[12], paper[12];
    swprintf(port, 12, L"%d", profile->port);
    swprintf(paper, 12, L"%d", profile->paper);
    return WriteSetting(Section(profile->slot, section), L"name", profile->name) &&
           WriteSetting(section, L"paper", paper) && WriteSetting(section, L"port", port);
}

static BOOL DeleteProfile(int slot) {
    WCHAR section[12];
    LockSettings();
    BOOL ok = WriteSetting(Section(slot, section), NULL, NULL);
    UnlockSettings();
    return ok;
}

static const int g_paperChoices[] = {PAPER_80MM, PAPER_58MM, PAPER_LABEL};
static const WCHAR *PaperName(int paper) {
    return paper == PAPER_LABEL ? T(L"Labels (TSPL)", L"Tem nhãn (TSPL)")
         : paper == PAPER_58MM ? T(L"58mm receipts", L"Bill 58mm") : T(L"80mm receipts", L"Bill 80mm");
}

static const WCHAR *ProfileDialogTitle(const Profile *profile) {
    return profile->slot ? T(L"Printer settings", L"Cài đặt máy in") : T(L"Clone printer", L"Nhân bản máy in");
}

static void PortErrorText(int port, int error, WCHAR *out, int chars) {
    if (PORT_IN_USE(error))
        swprintf(out, chars, T(L"✖ Port %d is in use by another program", L"✖ Cổng %d đang bị phần mềm khác dùng"), port);
    else swprintf(out, chars, T(L"✖ Could not open port %d (error %d)", L"✖ Không mở được cổng %d (lỗi %d)"), port, error);
}

static void TrimName(WCHAR *s) {
    WCHAR *start = s + wcsspn(s, L" \t");
    memmove(s, start, (wcslen(start) + 1) * sizeof *s);
    for (size_t n = wcslen(s); n && (s[n - 1] == L' ' || s[n - 1] == L'\t'); ) s[--n] = 0;
}

// Another profile using the same port (or name).
static BOOL FindConflict(const Profile *profile, BOOL checkName, Profile *other) {
    for (int slot = 1; slot <= MAX_PROFILES; slot++)
        if (slot != profile->slot && LoadProfile(slot, other) &&
            (other->port == profile->port || (checkName && SameText(other->name, profile->name)))) return TRUE;
    return FALSE;
}

static void SuggestClone(const Profile *source, Profile *clone) {
    Profile other;
    clone->slot = 0;
    clone->paper = source->paper;
    for (clone->port = source->port + 1;; clone->port++) {
        if (clone->port > 65535) clone->port = 1024;
        if (!FindConflict(clone, FALSE, &other) && !ProbePort(clone->port)) break;
    }
    for (int n = 2;; n++) {
        swprintf(clone->name, NAME_CHARS, L"%.40ls (%d)", source->name, n);
        BOOL used = FALSE;
        for (int slot = 1; slot <= MAX_PROFILES; slot++)
            used |= LoadProfile(slot, &other) && SameText(other.name, clone->name);
        if (!used) break;
    }
}

// own is the profile of this process: a new port takes effect right away.
// On failure nothing changes and error says why.
static BOOL SaveProfile(Profile *profile, const Profile *own, WCHAR *error, int errorChars) {
    Profile other;
    BOOL ok = FALSE, moved = FALSE;
    int e = 0;
    TrimName(profile->name);
    LockSettings();
    BOOL isOwn = own && profile->slot == own->slot;
    if (!profile->name[0]) swprintf(error, errorChars, T(L"Enter a printer name.", L"Hãy nhập tên máy in."));
    else if (profile->port < 1 || profile->port > 65535) swprintf(error, errorChars, T(L"Port must be between 1 and 65535.", L"Cổng phải từ 1 đến 65535."));
    else if (FindConflict(profile, TRUE, &other)) {
        if (other.port == profile->port)
            swprintf(error, errorChars, T(L"Port %d already belongs to \"%ls\". Choose another port.", L"Cổng %d đã thuộc máy in \"%ls\". Hãy chọn cổng khác."), other.port, other.name);
        else swprintf(error, errorChars, T(L"A printer named \"%ls\" already exists. Choose another name.", L"Đã có máy in tên \"%ls\". Hãy đặt tên khác."), other.name);
    } else if (isOwn ? (moved = profile->port != own->port) && (e = ListenOn(profile->port)) : (e = ProbePort(profile->port)))
        PortErrorText(profile->port, e, error, errorChars);
    else {
        int slot = profile->slot;
        for (int i = 1; !slot && i <= MAX_PROFILES; i++) if (!LoadProfile(i, &other)) slot = i;
        if (!slot) swprintf(error, errorChars, T(L"The limit of %d printers has been reached.", L"Đã đủ %d máy in."), MAX_PROFILES);
        else {
            Profile saved = *profile;
            saved.slot = slot;
            if ((ok = WriteProfile(&saved))) *profile = saved;
            else {
                swprintf(error, errorChars, T(L"Could not write the settings file.", L"Không ghi được file cấu hình."));
                if (moved) ListenOn(own->port);
            }
        }
    }
    UnlockSettings();
    return ok;
}
