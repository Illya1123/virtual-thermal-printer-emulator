// GS k barcodes and GS ( k QR codes.
#include "printer/printer.h"

typedef struct { int w[600], n; } Runs; // bar, space, bar... in dots
static void AddRun(Runs *r, int w) { if (r->n < 600) r->w[r->n++] = w; }

static BOOL EncodeEan(Runs *r, const char *d, int n, int m, char *hri) {
    static const char *L[] = {"3211", "2221", "2122", "1411", "1132", "1231", "1114", "1312", "1213", "3112"};
    static const BYTE par[] = {0, 11, 13, 14, 19, 25, 28, 21, 22, 26}; // set bit = G code
    int full = n <= 8 ? 8 : 13, sum = 0;
    char s[14];
    for (int i = 0; i < n; i++) if (!isdigit((BYTE)d[i])) return FALSE;
    if (n != full && n != full - 1) return FALSE;
    memcpy(s, d, full - 1);
    for (int i = full - 2, k = 3; i >= 0; i--, k = 4 - k) sum += (s[i] - '0') * k;
    s[full - 1] = '0' + (10 - sum % 10) % 10;
    s[full] = 0;
    strcpy(hri, s);
    int half = full / 2, first = full == 13, g = first ? par[s[0] - '0'] : 0;
    for (int i = 0; i < 3; i++) AddRun(r, m);
    for (int i = 0; i < 2 * half; i++) {
        const char *c = L[s[i + first] - '0'];
        BOOL G = i < half && (g >> (half - 1 - i) & 1);
        if (i == half) for (int k = 0; k < 5; k++) AddRun(r, m);
        for (int k = 0; k < 4; k++) AddRun(r, (c[G ? 3 - k : k] - '0') * m);
    }
    for (int i = 0; i < 3; i++) AddRun(r, m);
    return TRUE;
}

static BOOL EncodeCode39(Runs *r, const char *d, int n, int m) {
    static const char set[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ-. $/+%*";
    static const WORD pat[] = {
        0x034, 0x121, 0x061, 0x160, 0x031, 0x130, 0x070, 0x025, 0x124, 0x064, 0x109, 0x049, 0x148, 0x019, 0x118,
        0x058, 0x00D, 0x10C, 0x04C, 0x01C, 0x103, 0x043, 0x142, 0x013, 0x112, 0x052, 0x007, 0x106, 0x046, 0x016,
        0x181, 0x0C1, 0x1C0, 0x091, 0x190, 0x0D0, 0x085, 0x184, 0x0C4, 0x0A8, 0x0A2, 0x08A, 0x02A, 0x094};
    if (n && d[0] == '*') d++, n--;
    if (n && d[n - 1] == '*') n--;
    for (int i = -1; i <= n; i++) {
        const char *q = strchr(set, i < 0 || i == n ? '*' : d[i]);
        if (!q || !*q) return FALSE;
        for (int b = 8; b >= 0; b--) AddRun(r, pat[q - set] >> b & 1 ? (5 * m + 1) / 2 : m);
        if (i < n) AddRun(r, m);
    }
    return TRUE;
}

static BOOL EncodeItf(Runs *r, const char *d, int n, int m) {
    static const char *t[] = {"11221", "21112", "12112", "22111", "11212", "21211", "12211", "11122", "21121", "12121"};
    int W = (5 * m + 1) / 2;
    if (n & 1 || !n) return FALSE;
    for (int i = 0; i < n; i++) if (!isdigit((BYTE)d[i])) return FALSE;
    for (int i = 0; i < 4; i++) AddRun(r, m);
    for (int i = 0; i < n; i += 2)
        for (int k = 0; k < 5; k++) {
            AddRun(r, t[d[i] - '0'][k] == '2' ? W : m);
            AddRun(r, t[d[i + 1] - '0'][k] == '2' ? W : m);
        }
    AddRun(r, W); AddRun(r, m); AddRun(r, m);
    return TRUE;
}

static BOOL EncodeCode128(Runs *r, const char *d, int n, int m, char *hri) {
    static const char pat[] =
        "212222222122222221121223121322131222122213122312132212221213221312231212112232122132122231113222123122"
        "123221223211221132221231213212223112312131311222321122321221312212322112322211212123212321232121111323"
        "131123131321112313132113132311211313231113231311112133112331132131113123113321133121313121211331231131"
        "213113213311213131311123311321331121312113312311332111314111221411431111111224111422121124121421141122"
        "141221112214112412122114122411142112142211241211221114413111241112134111111242121142121241114212124112"
        "124211411212421112421211212141214121412121111143111341131141114113114311411113411311113141114131311141"
        "411131211412211214211232";
    int v[300], c = 0, set = 'B', i = 0, sum;
    if (n >= 2 && d[0] == '{' && d[1] >= 'A' && d[1] <= 'C') { set = d[1]; i = 2; }
    v[c++] = 103 + set - 'A';
    for (; i < n; i++) {
        BYTE b = d[i];
        if (b == '{' && i + 1 < n) {
            char k = d[++i];
            if (k >= 'A' && k <= 'C') { if (k != set) v[c++] = k == 'C' ? 99 : k == 'B' ? 100 : 101; set = k; continue; }
            if (k == '1') { v[c++] = 102; continue; }
            if (k != '{') return FALSE;
        }
        if (set == 'C') {
            if (b > 99) return FALSE;
            v[c++] = b;
            hri += sprintf(hri, "%02d", b);
            continue;
        }
        if (b > 127 || (set == 'A' && b > 95) || (set == 'B' && b < 32)) return FALSE;
        v[c++] = b < 32 ? b + 64 : b - 32;
        *hri++ = b < 32 ? ' ' : b;
    }
    *hri = 0;
    sum = v[0];
    for (int k = 1; k < c; k++) sum += k * v[k];
    v[c++] = sum % 103;
    for (int k = 0; k < c; k++)
        for (int j = 0; j < 6; j++) AddRun(r, (pat[v[k] * 6 + j] - '0') * m);
    for (const char *q = "2331112"; *q; q++) AddRun(r, (*q - '0') * m);
    return TRUE;
}

// Number system 0 or 1, six digits. The check digit is that of the full UPC-A number.
static BOOL EncodeUpcE(Runs *r, const char *d, int n, int m, char *hri) {
    static const char *L[] = {"3211", "2221", "2122", "1411", "1132", "1231", "1114", "1312", "1213", "3112"};
    static const BYTE par[] = {0x38, 0x34, 0x32, 0x31, 0x2C, 0x26, 0x23, 0x2A, 0x29, 0x25}; // set bit = G code
    char a[12] = "0", e[7];
    if (n < 6 || n == 9 || n == 10 || n > 12 || strspn(d, "0123456789") != (size_t)n) return FALSE;
    if (n >= 11) {
        memcpy(a, d, 11);
        if (!memcmp(a + 4, "0000", 4) && a[3] <= '2') sprintf(e, "%.2s%.3s%c", a + 1, a + 8, a[3]);
        else if (!memcmp(a + 4, "00000", 5)) sprintf(e, "%.3s%.2s3", a + 1, a + 9);
        else if (!memcmp(a + 5, "00000", 5)) sprintf(e, "%.4s%c4", a + 1, a[10]);
        else if (!memcmp(a + 6, "0000", 4) && a[10] >= '5') sprintf(e, "%.5s%c", a + 1, a[10]);
        else return FALSE;
    } else {
        if (n > 6) a[0] = *d++;
        sprintf(e, "%.6s", d);
        int k = e[5] - '0';
        if (k <= 2) sprintf(a + 1, "%.2s%c0000%.3s", e, e[5], e + 2);
        else if (k == 3) sprintf(a + 1, "%.3s00000%.2s", e, e + 3);
        else if (k == 4) sprintf(a + 1, "%.4s00000%c", e, e[4]);
        else sprintf(a + 1, "%.5s0000%c", e, e[5]);
    }
    if (a[0] > '1') return FALSE;
    int sum = 0;
    for (int i = 0; i < 11; i++) sum += (a[i] - '0') * (i & 1 ? 1 : 3);
    int check = (10 - sum % 10) % 10, g = a[0] == '1' ? ~par[check] : par[check];
    for (int i = 0; i < 3; i++) AddRun(r, m);
    for (int i = 0; i < 6; i++)
        for (int k = 0; k < 4; k++) AddRun(r, (L[e[i] - '0'][g >> (5 - i) & 1 ? 3 - k : k] - '0') * m);
    for (int i = 0; i < 6; i++) AddRun(r, m);
    sprintf(hri, "%c%s%d", a[0], e, check);
    return TRUE;
}

static BOOL EncodeCodabar(Runs *r, const char *d, int n, int m) {
    static const char set[] = "0123456789-$:/.+ABCD";
    static const BYTE pat[] = {0x03, 0x06, 0x09, 0x60, 0x12, 0x42, 0x21, 0x24, 0x30, 0x48,
                               0x0C, 0x18, 0x45, 0x51, 0x54, 0x15, 0x1A, 0x29, 0x0B, 0x0E};
    for (int i = 0; i < n; i++) {
        const char *q = d[i] ? strchr(set, toupper((BYTE)d[i])) : NULL;
        BOOL end = i == 0 || i == n - 1;
        if (n < 3 || !q || end != (q - set >= 16)) return FALSE; // A-D only start and stop
        for (int b = 6; b >= 0; b--) AddRun(r, pat[q - set] >> b & 1 ? (5 * m + 1) / 2 : m);
        if (i < n - 1) AddRun(r, m);
    }
    return n >= 3;
}

static BOOL EncodeCode93(Runs *r, const char *d, int n, int m) {
    static const char set[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ-. $/+%";
    static const WORD pat[] = {
        0x114, 0x148, 0x144, 0x142, 0x128, 0x124, 0x122, 0x150, 0x112, 0x10A, 0x1A8, 0x1A4, 0x1A2, 0x194, 0x192, 0x18A,
        0x168, 0x164, 0x162, 0x134, 0x11A, 0x158, 0x14C, 0x146, 0x12C, 0x116, 0x1B4, 0x1B2, 0x1AC, 0x1A6, 0x196, 0x19A,
        0x16C, 0x166, 0x136, 0x13A, 0x12E, 0x1D4, 0x1D2, 0x1CA, 0x16E, 0x176, 0x1AE, 0x126, 0x1DA, 0x1D6, 0x132, 0x15E};
    enum { DOLLAR = 43, PERCENT, SLASH, PLUS, STOP }; // shifts for the rest of ASCII
    int v[600], c = 0;
    v[c++] = STOP;
    for (int i = 0; i < n; i++) {
        int b = (BYTE)d[i], shift = 0, letter = 0;
        const char *q = b ? strchr(set, b) : NULL;
        if (b > 127) return FALSE;
        if (q) { v[c++] = (int)(q - set); continue; }
        if (b >= 1 && b <= 26) { shift = DOLLAR; letter = b - 1; }
        else if (b >= 'a' && b <= 'z') { shift = PLUS; letter = b - 'a'; }
        else if (b >= '!' && b <= ',') { shift = SLASH; letter = b - '!'; }
        else if (b == ':') { shift = SLASH; letter = 25; }
        else {
            shift = PERCENT;
            letter = b == 0 ? 20 : b <= 31 ? b - 27 : b <= '?' ? b - ';' + 5 : b == '@' ? 21 : b <= '_' ? b - '[' + 10 : b == '`' ? 22 : b - '{' + 15;
        }
        v[c++] = shift;
        v[c++] = 10 + letter;
    }
    for (int most = 20; most >= 15; most -= 5) { // check characters C and K
        int sum = 0;
        for (int i = c - 1, w = 1; i > 0; i--, w = w % most + 1) sum += v[i] * w;
        v[c++] = sum % 47;
    }
    v[c++] = STOP;
    for (int i = 0; i < c; i++)
        for (int b = 8, w = 0, p = pat[v[i]]; b >= 0; b--) {
            w += m;
            if (!b || (p >> b & 1) != (p >> (b - 1) & 1)) { AddRun(r, w); w = 0; }
        }
    AddRun(r, m);
    return TRUE;
}

// type counts from 0 = UPC-A as in GS k. hri needs 600 bytes.
static BOOL EncodeBarcode(Runs *r, int type, const char *d, int n, int m, char *hri) {
    char upc[14] = "0", full[14];
    strcpy(hri, d);
    switch (type) {
    case 0: // UPC-A is EAN-13 with a leading 0
        if (n != 11 && n != 12) return FALSE;
        strcat(upc, d);
        if (!EncodeEan(r, upc, n + 1, m, full)) return FALSE;
        strcpy(hri, full + 1);
        return TRUE;
    case 1: return EncodeUpcE(r, d, n, m, hri);
    case 2: return n >= 12 && n <= 13 && EncodeEan(r, d, n, m, hri);
    case 3: return n >= 7 && n <= 8 && EncodeEan(r, d, n, m, hri);
    case 4: return EncodeCode39(r, d, n, m);
    case 5: return EncodeItf(r, d, n, m);
    case 6: return EncodeCodabar(r, d, n, m);
    case 7: return EncodeCode93(r, d, n, m);
    case 8: return EncodeCode128(r, d, n, m, hri);
    }
    return FALSE;
}

static void PrintHri(Printer *prn, const char *s) {
    int w = prn->scaleX, h = prn->scaleY;
    prn->scaleX = prn->scaleY = 1;
    while (*s) PutChar(prn, (BYTE)*s++);
    FlushLine(prn, prn->lineSpacing);
    prn->scaleX = w; prn->scaleY = h;
}

static void PrintBarcode(Printer *prn, int m) {
    char d[256], hri[600];
    int n = 0;
    if (m >= 65) {
        int len = ReadByte(prn);
        while (n < len) d[n++] = ReadByte(prn);
        m -= 65;
    } else {
        for (int c; (c = ReadByte(prn));) if (n < 255) d[n++] = c;
    }
    d[n] = 0;
    FlushPending(prn);
    Runs r = {.n = 0};
    BOOL ok = EncodeBarcode(&r, m, d, n, prn->barModule, hri);
    if (!ok) { PrintNote(prn, T(L"[Barcode: invalid data]", L"[Mã vạch: dữ liệu không hợp lệ]")); return; }
    int w = 0;
    for (int i = 0; i < r.n; i++) w += r.w[i];
    if (w > prn->areaWidth) { PrintNote(prn, T(L"[Barcode wider than paper]", L"[Mã vạch rộng quá khổ giấy]")); return; }
    if (prn->hri & 1) PrintHri(prn, hri);
    BYTE row[ROW_BYTES] = {0};
    int x = AlignOffset(prn, w);
    for (int i = 0; i < r.n; i++) for (int k = 0; k < r.w[i]; k++, x++) if (!(i & 1)) SetDot(row, x);
    for (int y = 0; y < prn->barHeight; y++) FeedRows(prn, row, 1);
    if (prn->hri & 2) PrintHri(prn, hri);
}

static BOOL EncodeQr(Printer *prn, const BYTE *data, int n, int level) {
    if (n > (int)sizeof prn->qrTemp) return FALSE;
    memcpy(prn->qrTemp, data, n);
    return qrcodegen_encodeBinary(prn->qrTemp, n, prn->qrCode, level, 1, 40, qrcodegen_Mask_AUTO, false);
}

static void PrintPdf417(Printer *prn) {
    Pdf417 pdf;
    int z = prn->pdfModule;
    FlushPending(prn);
    if (!prn->pdfLen) return;
    if (!EncodePdf417(&pdf, prn->pdfData, prn->pdfLen, prn->pdfColumns, prn->pdfRows, prn->pdfLevel, z, z * prn->pdfHeight, prn->areaWidth)) {
        PrintNote(prn, T(L"[PDF417 does not fit]", L"[PDF417 không vừa khổ giấy]"));
        return;
    }
    int w = Pdf417Width(&pdf, prn->pdfTruncated) * z, dx = AlignOffset(prn, w);
    for (int y = 0; y < pdf.rows; y++) {
        BYTE row[80], r[ROW_BYTES] = {0};
        Pdf417Row(&pdf, y, prn->pdfTruncated, row);
        for (int x = 0; x < w; x++) if (row[x / z >> 3] & (0x80 >> (x / z & 7))) SetDot(r, dx + x);
        for (int k = 0; k < z * prn->pdfHeight; k++) FeedRows(prn, r, 1);
    }
}

static void PrintQr(Printer *prn) {
    FlushPending(prn);
    if (!prn->qrLen) return;
    if (!EncodeQr(prn, prn->qrData, prn->qrLen, prn->qrLevel)) {
        PrintNote(prn, T(L"[QR: data too long]", L"[QR: dữ liệu quá dài]"));
        return;
    }
    int n = qrcodegen_getSize(prn->qrCode), z = prn->qrModule;
    if (n * z > prn->areaWidth) { PrintNote(prn, T(L"[QR wider than paper]", L"[QR rộng quá khổ giấy]")); return; }
    int dx = AlignOffset(prn, n * z);
    for (int y = 0; y < n; y++) {
        BYTE r[ROW_BYTES] = {0};
        for (int x = 0; x < n * z; x++) if (qrcodegen_getModule(prn->qrCode, x / z, y)) SetDot(r, dx + x);
        for (int k = 0; k < z; k++) FeedRows(prn, r, 1);
    }
}

static void Code2dCommand(Printer *prn, int len) { // GS ( k
    if (len < 2) { SkipBytes(prn, len); return; }
    int cn = ReadByte(prn), fn = ReadByte(prn);
    len -= 2;
    if (cn == 49 && fn == 80 && len >= 1) {
        ReadByte(prn);
        len--;
        prn->qrLen = 0;
        while (len--) { int c = ReadByte(prn); if (prn->qrLen < (int)sizeof prn->qrData) prn->qrData[prn->qrLen++] = c; }
        return;
    }
    if (cn == 48 && fn == 80 && len >= 1) {
        ReadByte(prn);
        len--;
        prn->pdfLen = 0;
        while (len--) { int c = ReadByte(prn); if (prn->pdfLen < (int)sizeof prn->pdfData) prn->pdfData[prn->pdfLen++] = c; }
        return;
    }
    int a = len ? ReadByte(prn) : 0, b = len > 1 ? ReadByte(prn) : 0;
    SkipBytes(prn, max(0, len - 2));
    if (fn == 81 && cn == 49) PrintQr(prn);
    else if (fn == 81 && cn == 48) PrintPdf417(prn);
    else if (fn == 81) PrintNote(prn, T(L"[2D code: not supported]", L"[Mã 2D: chưa hỗ trợ]"));
    else if (cn == 49 && fn == 67) prn->qrModule = min(16, max(1, a));
    else if (cn == 49 && fn == 69) prn->qrLevel = a >= 48 && a <= 51 ? a - 48 : 0;
    else if (cn == 48 && fn == 65) prn->pdfColumns = min(30, a);
    else if (cn == 48 && fn == 66) prn->pdfRows = min(90, a);
    else if (cn == 48 && fn == 67) prn->pdfModule = min(8, max(2, a));
    else if (cn == 48 && fn == 68) prn->pdfHeight = min(8, max(2, a));
    else if (cn == 48 && fn == 69) prn->pdfLevel = a == 48 ? min(8, max(0, b - 48)) : 10 * min(40, max(1, b));
    else if (cn == 48 && fn == 70) prn->pdfTruncated = a & 1;
}
