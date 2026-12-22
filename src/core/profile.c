// Saved printers. Each one has its own name, port and process.
#include "printer/printer.h"

#define MAX_PROFILES 32
#define NAME_CHARS 48

typedef struct {
    int slot; // ini section, 0 = not saved yet
    int port;
    WCHAR name[NAME_CHARS];
} Profile;

static WCHAR g_iniPath[MAX_PATH];
static HANDLE g_profileMutex; // several processes write the same ini

static BOOL InitProfiles(const WCHAR *path) {
    if (path) swprintf(g_iniPath, MAX_PATH, L"%ls", path);
    else {
        WCHAR dir[MAX_PATH - 20];
        DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", dir, ARRAYSIZE(dir) - 14);
        if (!n || n >= ARRAYSIZE(dir) - 14) return FALSE;
        wcscat(dir, L"\\VirtualBill");
        CreateDirectoryW(dir, NULL);
        swprintf(g_iniPath, MAX_PATH, L"%ls\\profiles.ini", dir);
    }
    g_profileMutex = CreateMutexW(NULL, FALSE, L"Local\\VirtualBillProfiles");
    // Without a UTF-16 BOM the ini API drops non-ANSI names
    HANDLE f = CreateFileW(g_iniPath, GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD written;
        WriteFile(f, "\xFF\xFE", 2, &written, NULL);
        CloseHandle(f);
    }
    return GetFileAttributesW(g_iniPath) != INVALID_FILE_ATTRIBUTES;
}

static void LoadLanguage(void) {
    WCHAR s[8];
    GetPrivateProfileStringW(L"app", L"language", L"en", s, 8, g_iniPath);
    g_vietnamese = !lstrcmpiW(s, L"vi");
}

static BOOL LoadProfile(int slot, Profile *profile) {
    WCHAR section[12];
    swprintf(section, 12, L"%d", slot);
    profile->slot = slot;
    profile->port = GetPrivateProfileIntW(section, L"port", 0, g_iniPath);
    GetPrivateProfileStringW(section, L"name", L"", profile->name, NAME_CHARS, g_iniPath);
    return profile->port > 0 && profile->port < 65536 && profile->name[0];
}

static BOOL WriteProfile(const Profile *profile) {
    WCHAR section[12], port[12], name[NAME_CHARS + 2];
    swprintf(section, 12, L"%d", profile->slot);
    swprintf(port, 12, L"%d", profile->port);
    swprintf(name, NAME_CHARS + 2, L"\"%ls\"", profile->name); // the ini API strips one pair of quotes
    return WritePrivateProfileStringW(section, L"name", name, g_iniPath) &&
           WritePrivateProfileStringW(section, L"port", port, g_iniPath);
}

static BOOL DeleteProfile(int slot) {
    WCHAR section[12];
    swprintf(section, 12, L"%d", slot);
    WaitForSingleObject(g_profileMutex, INFINITE);
    BOOL ok = WritePrivateProfileStringW(section, NULL, NULL, g_iniPath);
    ReleaseMutex(g_profileMutex);
    return ok;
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
            (other->port == profile->port || (checkName && !lstrcmpiW(other->name, profile->name)))) return TRUE;
    return FALSE;
}

static void SuggestClone(const Profile *source, Profile *clone) {
    Profile other;
    clone->slot = 0;
    for (clone->port = source->port + 1;; clone->port++) {
        if (clone->port > 65535) clone->port = 1024;
        if (!FindConflict(clone, FALSE, &other) && !ProbePort(clone->port)) break;
    }
    for (int n = 2;; n++) {
        swprintf(clone->name, NAME_CHARS, L"%.40ls (%d)", source->name, n);
        BOOL used = FALSE;
        for (int slot = 1; slot <= MAX_PROFILES; slot++)
            used |= LoadProfile(slot, &other) && !lstrcmpiW(other.name, clone->name);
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
    WaitForSingleObject(g_profileMutex, INFINITE);
    BOOL isOwn = own && profile->slot == own->slot;
    if (!profile->name[0]) swprintf(error, errorChars, T(L"Enter a printer name.", L"Hãy nhập tên máy in."));
    else if (profile->port < 1 || profile->port > 65535) swprintf(error, errorChars, T(L"Port must be between 1 and 65535.", L"Cổng phải từ 1 đến 65535."));
    else if (FindConflict(profile, TRUE, &other)) {
        if (other.port == profile->port)
            swprintf(error, errorChars, T(L"Port %d already belongs to \"%ls\". Choose another port.", L"Cổng %d đã thuộc máy in \"%ls\". Hãy chọn cổng khác."), other.port, other.name);
        else swprintf(error, errorChars, T(L"A printer named \"%ls\" already exists. Choose another name.", L"Đã có máy in tên \"%ls\". Hãy đặt tên khác."), other.name);
    } else if (isOwn ? (moved = profile->port != own->port) && (e = ListenOn(profile->port)) : (e = ProbePort(profile->port)))
        swprintf(error, errorChars, T(L"Port %d is in use by another program (error %d).", L"Cổng %d đang bị phần mềm khác dùng (lỗi %d)."), profile->port, e);
    else {
        int slot = profile->slot;
        for (int i = 1; !slot && i <= MAX_PROFILES; i++) if (!LoadProfile(i, &other)) slot = i;
        if (!slot) swprintf(error, errorChars, T(L"The limit of %d printers has been reached.", L"Đã đủ %d máy in."), MAX_PROFILES);
        else {
            Profile saved = *profile;
            saved.slot = slot;
            if ((ok = WriteProfile(&saved))) *profile = saved;
            else {
                swprintf(error, errorChars, T(L"Could not save the settings (error %lu).", L"Không ghi được cấu hình (lỗi %lu)."), GetLastError());
                if (moved) ListenOn(own->port);
            }
        }
    }
    ReleaseMutex(g_profileMutex);
    return ok;
}
