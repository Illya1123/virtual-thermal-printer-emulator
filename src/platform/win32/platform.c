#include "printer/printer.h"
#include <process.h>
#include <shellapi.h>
#include <shlobj.h>

static BOOL StartThread(void (*run)(void *), void *arg) { return _beginthread(run, 0, arg) != (uintptr_t)-1; }
static unsigned TickCount(void) { return GetTickCount(); }
static BOOL SameText(const WCHAR *a, const WCHAR *b) { return !lstrcmpiW(a, b); }

static WCHAR DecodeChar(int codePage, const char *s, int n) {
    WCHAR out[2];
    return MultiByteToWideChar(codePage, 0, s, n, out, 2) == 1 ? out[0] : 0;
}

static WCHAR ComposeChar(WCHAR base, WCHAR mark) {
    WCHAR in[2] = {base, mark}, out[4];
    return NormalizeString(NormalizationC, in, 2, out, 4) == 1 ? out[0] : 0;
}

struct GlyphCell {
    HDC dc;
    HBITMAP bitmap;
    HGDIOBJ oldBitmap;
    BYTE *bits;
    HFONT font;
    int fontKey;
};

static GlyphCell *OpenGlyphCell(void) {
    struct { BITMAPINFOHEADER h; RGBQUAD c[2]; } bi = {
        {sizeof(BITMAPINFOHEADER), GLYPH_STRIDE * 8, -LINE_ROWS, 1, 1}, {{255, 255, 255, 0}, {0, 0, 0, 0}}};
    GlyphCell *cell = calloc(1, sizeof *cell);
    if (!cell) return NULL;
    cell->dc = CreateCompatibleDC(NULL);
    cell->bitmap = CreateDIBSection(cell->dc, (BITMAPINFO *)&bi, DIB_RGB_COLORS, (void **)&cell->bits, NULL, 0);
    if (!cell->bitmap) {
        DeleteDC(cell->dc);
        free(cell);
        return NULL;
    }
    cell->oldBitmap = SelectObject(cell->dc, cell->bitmap);
    return cell;
}

static const BYTE *DrawGlyphCell(GlyphCell *cell, WCHAR c, int w, int h, BOOL bold) {
    int key = w << 16 | h << 1 | bold;
    if (key != cell->fontKey) {
        HFONT f = CreateFontW(h, w, 0, 0, bold ? FW_BOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                              0, 0, NONANTIALIASED_QUALITY, FIXED_PITCH, L"Consolas");
        SelectObject(cell->dc, f);
        if (cell->font) DeleteObject(cell->font);
        cell->font = f;
        cell->fontKey = key;
    }
    PatBlt(cell->dc, 0, 0, GLYPH_STRIDE * 8, LINE_ROWS, WHITENESS);
    TextOutW(cell->dc, 0, 0, &c, 1);
    GdiFlush();
    return cell->bits;
}

static void CloseGlyphCell(GlyphCell *cell) {
    SelectObject(cell->dc, cell->oldBitmap);
    DeleteDC(cell->dc);
    DeleteObject(cell->bitmap);
    if (cell->font) DeleteObject(cell->font);
    free(cell);
}

static WCHAR g_iniPath[MAX_PATH];
static HANDLE g_settingsMutex;

static BOOL OpenSettings(const char *path) {
    if (path) {
        WCHAR relative[MAX_PATH];
        swprintf(relative, MAX_PATH, L"%hs", path);
        GetFullPathNameW(relative, MAX_PATH, g_iniPath, NULL); // the ini API looks in C:\Windows otherwise
    } else {
        WCHAR dir[MAX_PATH - 20];
        DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", dir, ARRAYSIZE(dir) - 14);
        if (!n || n >= ARRAYSIZE(dir) - 14) return FALSE;
        wcscat(dir, L"\\VirtualBill");
        CreateDirectoryW(dir, NULL);
        swprintf(g_iniPath, MAX_PATH, L"%ls\\profiles.ini", dir);
    }
    g_settingsMutex = CreateMutexW(NULL, FALSE, L"Local\\VirtualBillProfiles");
    // Without a UTF-16 BOM the ini API drops non-ANSI names
    HANDLE f = CreateFileW(g_iniPath, GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD written;
        WriteFile(f, "\xFF\xFE", 2, &written, NULL);
        CloseHandle(f);
    }
    return GetFileAttributesW(g_iniPath) != INVALID_FILE_ATTRIBUTES;
}

static void ReadSetting(const WCHAR *section, const WCHAR *key, const WCHAR *fallback, WCHAR *out, int chars) {
    GetPrivateProfileStringW(section, key, fallback, out, chars, g_iniPath);
}

static BOOL WriteSetting(const WCHAR *section, const WCHAR *key, const WCHAR *value) {
    WCHAR quoted[200];
    swprintf(quoted, 200, L"\"%ls\"", value ? value : L""); // the ini API strips one pair of quotes
    return WritePrivateProfileStringW(section, key, value ? quoted : NULL, g_iniPath);
}

static void LockSettings(void) { WaitForSingleObject(g_settingsMutex, INFINITE); }
static void UnlockSettings(void) { ReleaseMutex(g_settingsMutex); }

static FILE *OpenDataFile(const char *name, int slot, const char *mode) {
    WCHAR path[MAX_PATH + 40], wideMode[8];
    if (!g_iniPath[0]) return NULL;
    int dir = (int)(wcsrchr(g_iniPath, L'\\') - g_iniPath) + 1;
    swprintf(path, MAX_PATH + 40, L"%.*ls%hs-%d.bin", dir, g_iniPath, name, slot);
    swprintf(wideMode, 8, L"%hs", mode);
    return _wfopen(path, wideMode);
}

static BOOL PicturePath(const WCHAR *folder, WCHAR out[MAX_PATH]) {
    WCHAR *pictures;
    if (FAILED(SHGetKnownFolderPath(&FOLDERID_Pictures, 0, NULL, &pictures))) return FALSE;
    int n = swprintf(out, MAX_PATH, L"%ls\\Virtual Bill\\%ls", pictures, folder);
    CoTaskMemFree(pictures);
    if (n < 0) return FALSE;
    int e = SHCreateDirectoryExW(NULL, out, NULL);
    return e == ERROR_SUCCESS || e == ERROR_ALREADY_EXISTS || e == ERROR_FILE_EXISTS;
}

static FILE *CreatePicture(const WCHAR *folder, const WCHAR *file) {
    WCHAR dir[MAX_PATH], path[MAX_PATH + 80];
    if (!PicturePath(folder, dir)) return NULL;
    swprintf(path, MAX_PATH + 80, L"%ls\\%ls", dir, file);
    return _wfopen(path, L"wb");
}

static void ShowPictures(const WCHAR *folder) {
    WCHAR dir[MAX_PATH];
    if (PicturePath(folder, dir)) ShellExecuteW(NULL, L"open", dir, NULL, NULL, SW_SHOWNORMAL);
}
