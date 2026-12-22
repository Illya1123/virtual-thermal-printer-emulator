// GS ( L graphics and logos uploaded to the printer. Kept on disk, a real printer has them in flash.
#include "printer/printer.h"

#define LOGO_MAX_BYTES (4 << 20)
#define LOGO_MAX_COUNT 512
enum { LOGO_FS = 0, LOGO_GS = 0x10000, LOGO_DOWNLOAD = 0x20000, LOGO_BITMAP = 0x30000 }; // number spaces of the commands

typedef struct Logo {
    struct Logo *next;
    int key, stride, rows;
    BYTE bits[];
} Logo;

static Logo *g_logos; // g_billLock

static Logo *NewLogo(int key, int stride, int rows) {
    if (stride < 1 || rows < 1 || (long long)stride * rows > LOGO_MAX_BYTES) return NULL;
    Logo *logo = calloc(1, sizeof *logo + (size_t)stride * rows);
    if (logo) { logo->key = key; logo->stride = stride; logo->rows = rows; }
    return logo;
}

static void ReadLogoRows(Printer *prn, Logo *logo, long long size) {
    for (long long i = 0; i < size; i++) {
        int c = ReadByte(prn);
        if (logo && i < (long long)logo->stride * logo->rows) logo->bits[i] = c;
    }
}

static void ReadLogoColumns(Printer *prn, Logo *logo, int columns, int columnBytes) {
    for (int x = 0; x < columns; x++)
        for (int b = 0; b < columnBytes; b++) {
            int c = ReadByte(prn);
            for (int k = 0; logo && k < 8; k++)
                if (c & (0x80 >> k) && b * 8 + k < logo->rows)
                    logo->bits[(b * 8 + k) * logo->stride + (x >> 3)] |= 0x80 >> (x & 7);
        }
}

// Call with g_billLock held. first..last are removed.
static void DropLogos(int first, int last) {
    for (Logo **p = &g_logos; *p;) {
        Logo *logo = *p;
        if (logo->key >= first && logo->key <= last) { *p = logo->next; free(logo); }
        else p = &logo->next;
    }
}

// Call with g_billLock held.
static void SaveLogos(void) {
    FILE *f = OpenDataFile("logos", g_profile.slot, "wb");
    if (!f) return;
    for (Logo *logo = g_logos; logo; logo = logo->next) {
        int head[3] = {logo->key, logo->stride, logo->rows};
        if (logo->key >= LOGO_DOWNLOAD) continue; // lost at power off
        fwrite(head, sizeof head, 1, f);
        fwrite(logo->bits, logo->stride, logo->rows, f);
    }
    fclose(f);
}

static void LoadLogos(void) {
    FILE *f = OpenDataFile("logos", g_profile.slot, "rb");
    int head[3];
    if (!f) return;
    while (fread(head, sizeof head, 1, f) == 1) {
        Logo *logo = NewLogo(head[0], head[1], head[2]);
        if (!logo) break;
        if (fread(logo->bits, logo->stride, logo->rows, f) != (size_t)logo->rows) { free(logo); break; }
        logo->next = g_logos;
        g_logos = logo;
    }
    fclose(f);
}

static void StoreLogo(Logo *logo) {
    int count = 0;
    if (!logo) return;
    EnterCriticalSection(&g_billLock);
    DropLogos(logo->key, logo->key);
    for (Logo *l = g_logos; l; l = l->next) count++;
    if (count < LOGO_MAX_COUNT) {
        logo->next = g_logos;
        g_logos = logo;
        if (logo->key < LOGO_DOWNLOAD) SaveLogos();
    } else free(logo);
    LeaveCriticalSection(&g_billLock);
}

static void DeleteLogos(int first, int last) {
    EnterCriticalSection(&g_billLock);
    DropLogos(first, last);
    SaveLogos();
    LeaveCriticalSection(&g_billLock);
}

static void PrintLogo(Printer *prn, int key, int scaleX, int scaleY) {
    Logo *copy = NULL;
    EnterCriticalSection(&g_billLock);
    for (Logo *logo = g_logos; logo; logo = logo->next)
        if (logo->key == key && (copy = NewLogo(key, logo->stride, logo->rows)))
            memcpy(copy->bits, logo->bits, (size_t)logo->stride * logo->rows);
    LeaveCriticalSection(&g_billLock);
    if (!copy) { PrintNote(prn, T(L"[Logo not uploaded to this printer]", L"[Logo chưa nạp vào máy in này]")); return; }
    FlushPending(prn);
    for (int y = 0; y < copy->rows; y++) PrintRasterRow(prn, copy->bits + y * copy->stride, copy->stride, scaleX, scaleY);
    free(copy);
}

static void DefineFsLogos(Printer *prn) { // FS q replaces all of them
    int count = ReadByte(prn);
    DeleteLogos(LOGO_FS, LOGO_FS + 255);
    for (int n = 1; n <= count; n++) {
        int x = ReadWord(prn), y = ReadWord(prn);
        Logo *logo = NewLogo(LOGO_FS + n, x, y * 8);
        ReadLogoColumns(prn, logo, x * 8, y);
        StoreLogo(logo);
    }
}

static void DefineBitmapLogo(Printer *prn) { // GS *
    int x = ReadByte(prn), y = ReadByte(prn);
    Logo *logo = NewLogo(LOGO_BITMAP, x, y * 8);
    ReadLogoColumns(prn, logo, x * 8, y);
    StoreLogo(logo);
}

// GS ( L functions that work with stored logos. len bytes are left. Returns FALSE if fn is not one of them.
static BOOL LogoCommand(Printer *prn, int fn, unsigned len) {
    int space = fn >= 80 ? LOGO_DOWNLOAD : LOGO_GS, f = fn >= 80 ? fn - 16 : fn;
    if (f < 65 || f > 69 || fn == 70) return FALSE;
    if (f == 65) { // delete all, guarded by "CLR"
        SkipBytes(prn, len);
        DeleteLogos(space, space + 0xFFFF);
        return TRUE;
    }
    if ((f == 67 || f == 68) && len) { ReadByte(prn); len--; } // color type
    if (len < 2) { SkipBytes(prn, len); return TRUE; }
    int key = ReadByte(prn) << 8;
    key |= space | ReadByte(prn);
    len -= 2;
    if (f == 66) DeleteLogos(key, key);
    if (f == 69 && len >= 2) {
        int x = ReadByte(prn), y = ReadByte(prn);
        len -= 2;
        PrintLogo(prn, key, x == 2 ? 2 : 1, y == 2 ? 2 : 1);
    }
    if ((f == 67 || f == 68) && len >= 6) {
        ReadByte(prn); // only the first color is used
        int w = ReadWord(prn), h = ReadWord(prn);
        ReadByte(prn);
        len -= 6;
        Logo *logo = NewLogo(key, (w + 7) / 8, h);
        unsigned size = f == 67 ? (unsigned)(w + 7) / 8 * h : (unsigned)(h + 7) / 8 * w;
        if (size > len) { free(logo); SkipBytes(prn, len); return TRUE; }
        if (f == 67) ReadLogoRows(prn, logo, size); else ReadLogoColumns(prn, logo, w, (h + 7) / 8);
        len -= size;
        StoreLogo(logo);
    }
    SkipBytes(prn, len);
    return TRUE;
}

static void GraphicsCommand(Printer *prn, unsigned len) { // GS ( L, GS 8 L
    if (len < 2) { SkipBytes(prn, len); return; }
    ReadByte(prn);
    int fn = ReadByte(prn);
    len -= 2;
    if ((fn == 112 || fn == 113) && len >= 8) {
        ReadByte(prn);
        int sx = ReadByte(prn), sy = ReadByte(prn);
        ReadByte(prn);
        int w = ReadWord(prn), h = ReadWord(prn);
        len -= 8;
        free(prn->graphic);
        prn->graphicStride = (w + 7) / 8;
        prn->graphicRows = min(h, MAX_BILL_ROWS);
        prn->graphicScaleX = min(2, max(1, sx));
        prn->graphicScaleY = min(2, max(1, sy));
        prn->graphic = w <= 4 * PAPER_DOTS ? calloc((size_t)prn->graphicStride * prn->graphicRows + 1, 1) : NULL;
        int hb = (h + 7) / 8;
        for (unsigned i = 0; i < len; i++) {
            int c = ReadByte(prn);
            if (!prn->graphic) continue;
            if (fn == 112) {
                if (i < (unsigned)prn->graphicStride * prn->graphicRows) prn->graphic[i] = c;
            } else if (hb) { // column format
                int x = i / hb, y = i % hb * 8;
                for (int k = 0; k < 8; k++)
                    if (c & (0x80 >> k) && x < w && y + k < prn->graphicRows)
                        prn->graphic[(y + k) * prn->graphicStride + (x >> 3)] |= 0x80 >> (x & 7);
            }
        }
        return;
    }
    if (LogoCommand(prn, fn, len)) return;
    SkipBytes(prn, len);
    if ((fn == 2 || fn == 50) && prn->graphic) {
        FlushPending(prn);
        for (int y = 0; y < prn->graphicRows; y++) PrintRasterRow(prn, prn->graphic + y * prn->graphicStride, prn->graphicStride, prn->graphicScaleX, prn->graphicScaleY);
        free(prn->graphic);
        prn->graphic = NULL;
    }
}
