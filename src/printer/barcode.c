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
    strcpy(hri, d);
    FlushPending(prn);
    Runs r = {.n = 0};
    BOOL ok = FALSE;
    if (m == 0 && (n == 11 || n == 12)) { // UPC-A is EAN-13 with a leading 0
        char e[14] = "0", eh[14];
        strcat(e, d);
        if ((ok = EncodeEan(&r, e, n + 1, prn->barModule, eh))) strcpy(hri, eh + 1);
    }
    else if (m == 2 && n >= 12 && n <= 13) ok = EncodeEan(&r, d, n, prn->barModule, hri);
    else if (m == 3 && n >= 7 && n <= 8) ok = EncodeEan(&r, d, n, prn->barModule, hri);
    else if (m == 4) ok = EncodeCode39(&r, d, n, prn->barModule);
    else if (m == 5) ok = EncodeItf(&r, d, n, prn->barModule);
    else if (m == 8) ok = EncodeCode128(&r, d, n, prn->barModule, hri);
    else if (m == 1 || m == 6 || m == 7) { PrintNote(prn, T(L"[Barcode UPC-E/CODABAR/CODE93: not supported]", L"[Mã vạch UPC-E/CODABAR/CODE93: chưa hỗ trợ]")); return; }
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

static void PrintQr(Printer *prn) {
    FlushPending(prn);
    if (!prn->qrLen) return;
    memcpy(prn->qrTemp, prn->qrData, prn->qrLen);
    if (!qrcodegen_encodeBinary(prn->qrTemp, prn->qrLen, prn->qrCode, prn->qrLevel, 1, 40, qrcodegen_Mask_AUTO, false)) {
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
    int a = len ? ReadByte(prn) : 0;
    if (len) SkipBytes(prn, len - 1);
    if (fn == 81 && cn == 49) PrintQr(prn);
    else if (fn == 81) PrintNote(prn, T(L"[2D code (PDF417...): not supported]", L"[Mã 2D (PDF417...): chưa hỗ trợ]"));
    else if (cn == 49 && fn == 67) prn->qrModule = min(16, max(1, a));
    else if (cn == 49 && fn == 69) prn->qrLevel = a >= 48 && a <= 51 ? a - 48 : 0;
}
