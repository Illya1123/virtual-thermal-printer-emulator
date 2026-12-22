// PDF417 encoder: text compaction when it fits, bytes otherwise.
#include "printer/printer.h"
#include "third_party/pdf417/patterns.h"

#define PDF_MAX 928 // codewords in the largest symbol

static int PdfText(const BYTE *d, int n, int *out) {
    static const char mixed[] = "0123456789&\r\t,:#-.$/+%*=^";
    static const char punct[] = ";<>@[\\]_`~!\r\t,:\n-.$/\"|*()?{}'";
    enum { ALPHA, LOWER, MIXED };
    int count = 0, mode = ALPHA, high = -1;
#define EMIT(v) do { int v_ = (v); if (high < 0) high = v_; else { if (count >= PDF_MAX) return -1; out[count++] = high * 30 + v_; high = -1; } } while (0)
    for (int i = 0; i < n; i++) {
        int c = d[i];
        const char *m = c ? strchr(mixed, c) : NULL, *p = c ? strchr(punct, c) : NULL;
        if (c >= 'A' && c <= 'Z') {
            if (mode == LOWER) {
                if (i + 1 < n && d[i + 1] >= 'A' && d[i + 1] <= 'Z') { EMIT(28); EMIT(28); mode = ALPHA; }
                else EMIT(27); // for one letter
            } else if (mode == MIXED) { EMIT(28); mode = ALPHA; }
            EMIT(c - 'A');
        } else if (c >= 'a' && c <= 'z') {
            if (mode != LOWER) { EMIT(27); mode = LOWER; }
            EMIT(c - 'a');
        } else if (c == ' ') EMIT(26);
        else if (m) {
            if (mode != MIXED) { EMIT(28); mode = MIXED; }
            EMIT((int)(m - mixed));
        } else if (p) { EMIT(29); EMIT((int)(p - punct)); } // for one character
        else return -1;
    }
    if (high >= 0) EMIT(29);
#undef EMIT
    return count;
}

static int PdfBytes(const BYTE *d, int n, int *out) {
    int count = 0;
    if (n / 6 * 5 + n % 6 + 1 > PDF_MAX) return -1;
    out[count++] = n % 6 ? 901 : 924;
    for (; n >= 6; n -= 6, d += 6) {
        unsigned long long v = 0;
        for (int i = 0; i < 6; i++) v = v << 8 | d[i];
        for (int i = 4; i >= 0; i--, v /= 900) out[count + i] = v % 900;
        count += 5;
    }
    while (n--) out[count++] = *d++;
    return count;
}

static void PdfErrorCorrection(const int *words, int n, int k, int *ecc) {
    int g[513] = {1}, root = 1;
    for (int i = 1; i <= k; i++) { // g(x) = (x - 3)(x - 9)... , highest power first
        root = root * 3 % 929;
        for (int j = i; j > 0; j--) g[j] = (g[j] + (929 - root) * g[j - 1]) % 929;
    }
    memset(ecc, 0, k * sizeof *ecc);
    for (int i = 0; i < n; i++) {
        int t = (words[i] + ecc[0]) % 929;
        for (int j = 0; j < k; j++) ecc[j] = ((j + 1 < k ? ecc[j + 1] : 0) + (929 - t) * g[j + 1]) % 929;
    }
    for (int j = 0; j < k; j++) ecc[j] = (929 - ecc[j]) % 929;
}

typedef struct { int columns, rows, level; int words[PDF_MAX + 1]; } Pdf417;

// columns, rows: 0 = choose. ecc: 0-8 = level, above that a percentage of the data.
static BOOL EncodePdf417(Pdf417 *pdf, const BYTE *d, int n, int columns, int rows, int ecc, int module, int height, int maxWidth) {
    int *w = pdf->words, data, level = ecc, most = min(30, (maxWidth / module - 1) / 17 - 4);
    if (n < 1 || most < 1 || columns > most) return FALSE;
    if ((data = PdfText(d, n, w + 1)) < 0 && (data = PdfBytes(d, n, w + 1)) < 0) return FALSE;
    if (ecc > 8) for (level = 0; level < 8 && (2 << level) < (data + 1) * ecc / 100; level++) {}
    int k = 2 << level, total = data + 1 + k;
    if (!columns && rows) columns = (total + rows - 1) / rows;
    if (!columns) // about twice as wide as high
        for (columns = 1; columns < most && (17 * columns + 69) * module < 2 * height * ((total + columns - 1) / columns); columns++) {}
    while (columns < most && (total + columns - 1) / columns > 90) columns++;
    rows = max(max(rows, 3), (total + columns - 1) / columns);
    if (columns > most || rows > 90 || rows * columns > PDF_MAX) return FALSE;
    w[0] = rows * columns - k;
    for (int i = data + 1; i < w[0]; i++) w[i] = 900;
    PdfErrorCorrection(w, w[0], k, w + w[0]);
    pdf->columns = columns;
    pdf->rows = rows;
    pdf->level = level;
    return TRUE;
}

static int Pdf417Width(const Pdf417 *pdf, BOOL truncated) { return 17 * (pdf->columns + (truncated ? 2 : 4)) + 1; }

static void SetPattern(BYTE *row, int *x, unsigned pattern, int bits) {
    for (int b = bits - 1; b >= 0; b--, ++*x) if (pattern >> b & 1) row[*x >> 3] |= 0x80 >> (*x & 7);
}

// One bit per module.
static void Pdf417Row(const Pdf417 *pdf, int y, BOOL truncated, BYTE row[80]) {
    int cluster = y % 3, x = 0, r = (pdf->rows - 1) / 3, c = pdf->columns - 1, l = pdf->level * 3 + (pdf->rows - 1) % 3;
    int left[] = {r, l, c}, right[] = {c, r, l};
    const unsigned *t = g_pdf417Patterns[cluster];
    memset(row, 0, 80);
    SetPattern(row, &x, 0x1fea8, 17);
    SetPattern(row, &x, t[30 * (y / 3) + left[cluster]], 17);
    for (int i = 0; i < pdf->columns; i++) SetPattern(row, &x, t[pdf->words[y * pdf->columns + i]], 17);
    if (truncated) { SetPattern(row, &x, 1, 1); return; }
    SetPattern(row, &x, t[30 * (y / 3) + right[cluster]], 17);
    SetPattern(row, &x, 0x3fa29, 18);
}
