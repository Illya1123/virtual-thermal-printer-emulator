// Bills as PNG files in the user's pictures folder.
#include "printer/printer.h"

#define PNG_MARGIN 16 // white dots around the bill, a multiple of 8

typedef struct { FILE *f; unsigned crc; } Png;

static void PngWrite(Png *png, const void *data, size_t n) {
    static unsigned table[256];
    if (!table[1])
        for (unsigned i = 0; i < 256; i++) {
            unsigned c = i;
            for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ c >> 1 : c >> 1;
            table[i] = c;
        }
    for (const BYTE *p = data, *end = p + n; p < end; p++) png->crc = table[(png->crc ^ *p) & 255] ^ png->crc >> 8;
    fwrite(data, 1, n, png->f);
}

static void PngNumber(Png *png, unsigned v) {
    BYTE b[4] = {v >> 24, v >> 16, v >> 8, v};
    PngWrite(png, b, 4);
}

static void PngBegin(Png *png, const char *type, unsigned size) {
    PngNumber(png, size);
    png->crc = ~0u;
    PngWrite(png, type, 4);
}
static void PngEnd(Png *png) { PngNumber(png, ~png->crc); }

// 1 bit grayscale, stored without compression.
static BOOL WritePng(FILE *f, const BYTE *bits, int stride, int dots, int rows) {
    Png png = {f, 0};
    BYTE row[1 + ROW_BYTES + 2 * PNG_MARGIN / 8];
    int bytes = (dots + 7) / 8 + 2 * PNG_MARGIN / 8, line = bytes + 1, height = rows + 2 * PNG_MARGIN;
    unsigned a = 1, b = 0; // Adler-32
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    PngBegin(&png, "IHDR", 13);
    PngNumber(&png, dots + 2 * PNG_MARGIN);
    PngNumber(&png, height);
    PngWrite(&png, "\x01\0\0\0\0", 5);
    PngEnd(&png);
    PngBegin(&png, "IDAT", 2 + height * (5 + line) + 4);
    PngWrite(&png, "\x78\x01", 2);
    for (int y = 0; y < height; y++) { // one deflate block per row
        BYTE head[5] = {y == height - 1, line, line >> 8, ~line, ~line >> 8};
        const BYTE *src = y >= PNG_MARGIN && y < PNG_MARGIN + rows ? bits + (size_t)(y - PNG_MARGIN) * stride : NULL;
        row[0] = 0;
        memset(row + 1, 0xFF, bytes);
        for (int i = 0; src && i < (dots + 7) / 8; i++) row[1 + PNG_MARGIN / 8 + i] = ~src[i];
        for (int i = 0; i < line; i++) { a = (a + row[i]) % 65521; b = (b + a) % 65521; }
        PngWrite(&png, head, 5);
        PngWrite(&png, row, line);
    }
    PngNumber(&png, b << 16 | a);
    PngEnd(&png);
    PngBegin(&png, "IEND", 0);
    PngEnd(&png);
    BOOL ok = !ferror(f);
    return !fclose(f) && ok;
}

static void FolderName(const WCHAR *name, WCHAR out[NAME_CHARS]) {
    int n = 0;
    for (; name[n]; n++) out[n] = name[n] < 32 || wcschr(L"\\/:*?\"<>|", name[n]) ? L'_' : name[n];
    while (n && (out[n - 1] == L'.' || out[n - 1] == L' ')) n--;
    out[n] = 0;
    if (!n) wcscpy(out, L"_");
}

// Call with g_billLock held.
static BOOL SaveBill(Bill *b) {
    WCHAR folder[NAME_CHARS], file[64];
    const struct tm *t = localtime(&b->time);
    FolderName(g_profile.name, folder);
    swprintf(file, 64, L"%04d-%02d-%02d %02d-%02d-%02d #%d.png", t->tm_year + 1900, t->tm_mon + 1, t->tm_mday,
             t->tm_hour, t->tm_min, t->tm_sec, b->number);
    FILE *f = CreatePicture(folder, file);
    return f && (b->saved = WritePng(f, b->bits, ROW_BYTES, b->dots, b->rows));
}

// Finished bills that are not on disk yet. Returns FALSE if one could not be written.
static BOOL SaveBills(void) {
    BOOL ok = TRUE;
    EnterCriticalSection(&g_billLock);
    for (Bill *b = g_bills; ok && b; b = b->next) if (!b->open && !b->saved) ok = SaveBill(b);
    LeaveCriticalSection(&g_billLock);
    return ok;
}
