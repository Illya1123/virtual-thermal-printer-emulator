// TSPL label printers: commands draw on a label, PRINT outputs it.
#include "printer/printer.h"

#define LABEL_MAX_ROWS 6000
#define DOTS_PER_MM 8

typedef struct {
    BYTE *bits; // ROW_BYTES per row
    int width, height, refX, refY;
    char line[4096]; // current command
    int len;
} Label;

static void LabelDot(Label *l, int x, int y, int on) { // on: 0 clear, 1 set, 2 invert
    if (x < 0 || y < 0 || x >= l->width || y >= l->height) return;
    BYTE *b = &l->bits[y * ROW_BYTES + (x >> 3)], m = 0x80 >> (x & 7);
    if (on == 2) *b ^= m; else if (on) *b |= m; else *b &= ~m;
}

static void LabelBox(Label *l, int x, int y, int w, int h, int on) {
    x += l->refX; y += l->refY;
    for (int j = max(0, y); j < min(l->height, y + h); j++)
        for (int i = max(0, x); i < min(l->width, x + w); i++) LabelDot(l, i, j, on);
}

typedef struct { int x, y, rotation; } Origin; // (0, 0) of an element, turned clockwise around x, y

static void TurnedDot(Label *l, const Origin *o, int dx, int dy) {
    int x = o->x + l->refX, y = o->y + l->refY;
    switch (o->rotation) {
    case 90: LabelDot(l, x - dy, y + dx, 1); break;
    case 180: LabelDot(l, x - dx, y - dy, 1); break;
    case 270: LabelDot(l, x + dy, y - dx, 1); break;
    default: LabelDot(l, x + dx, y + dy, 1);
    }
}

static void ResizeLabel(Label *l, int width, int height) {
    width = max(8, min(PAPER_DOTS, width));
    height = max(8, min(LABEL_MAX_ROWS, height));
    BYTE *bits = calloc(height, ROW_BYTES);
    if (!bits) return;
    free(l->bits);
    l->bits = bits;
    l->width = width;
    l->height = height;
}

// "10 mm", "80 dot" or inches
static int LabelDots(const char *s) {
    char *end;
    double v = strtod(s, &end);
    while (*end == ' ') end++;
    if (*end == 'd' || *end == 'D') return (int)v;
    v *= *end == 'm' || *end == 'M' ? DOTS_PER_MM : 25.4 * DOTS_PER_MM;
    return v > 0 && v < 100000 ? (int)(v + 0.5) : 0;
}

// Splits at commas outside quotes, in place. Quoted arguments lose their quotes.
static int SplitArguments(char *s, char **arg, int most) {
    int n = 0;
    while (n < most) {
        while (*s == ' ') s++;
        char *out = s;
        BOOL quoted = *s == '"', more;
        arg[n++] = s;
        if (quoted) {
            s++;
            while (*s && *s != '"') {
                if (!strncmp(s, "\\[\"]", 4)) { *out++ = '"'; s += 4; }
                else *out++ = *s++;
            }
            while (*s && *s != ',') s++;
        } else {
            while (*s && *s != ',') s++;
            out = s;
        }
        more = *s == ',';
        *out = 0;
        if (!more) break;
        s++;
    }
    return n;
}

static int LabelTextWidth(Printer *prn, const char *s, int step) {
    int n = 0;
    for (; *s; s++) if (prn->codePage != CP_UTF8 || (*s & 0xC0) != 0x80) n++;
    return n * step;
}

static void LabelText(Printer *prn, Label *l, Origin o, const char *s, int w, int h, int sx, int sy, int align) {
    static const int turnX[] = {1, 0, -1, 0}, turnY[] = {0, 1, 0, -1};
    int shift = align == 2 ? LabelTextWidth(prn, s, w * sx) / 2 : align == 3 ? LabelTextWidth(prn, s, w * sx) : 0, q = o.rotation / 90;
    o.x -= shift * turnX[q];
    o.y -= shift * turnY[q];
    while (*s) {
        int n = 1;
        if (prn->codePage == CP_UTF8) while (n < 4 && (s[n] & 0xC0) == 0x80) n++;
        WCHAR c = DecodeText(prn->codePage, s, n);
        s += n;
        if (!c) c = L'?';
        if (*s && !(c >= 0x300 && c < 0x370)) { // look ahead for a CP1258 tone mark
            WCHAR mark = DecodeText(prn->codePage, s, 1), whole = mark >= 0x300 && mark < 0x370 ? ComposeChar(c, mark) : 0;
            if (whole) { c = whole; s++; }
        }
        const BYTE *cell = DrawGlyphCell(prn->glyph, c, w, h, FALSE);
        for (int y = 0; y < h * sy; y++)
            for (int x = 0; x < w * sx; x++)
                if (cell[y / sy * GLYPH_STRIDE + (x / sx >> 3)] & (0x80 >> (x / sx & 7))) TurnedDot(l, &o, x, y);
        o.x += w * sx * turnX[q];
        o.y += w * sx * turnY[q];
    }
}

static int Rotation(const char *s) { return (atoi(s) / 90 % 4 + 4) % 4 * 90; }

// TEXT x,y,"font",rotation,xm,ym,[align,]"text"
static void TextCommand(Printer *prn, Label *l, char **a, int n) {
    static const BYTE fonts[][2] = {{8, 12}, {12, 20}, {16, 24}, {24, 32}, {32, 48}, {14, 19}, {21, 27}, {14, 25}};
    if (n < 7) return;
    Origin o = {atoi(a[0]), atoi(a[1]), Rotation(a[3])};
    int font = a[2][1] ? 0 : a[2][0] - '0', sx = max(1, min(10, atoi(a[4]))), sy = max(1, min(10, atoi(a[5])));
    int w = 24, h = 24;
    if (font >= 1 && font <= 8) { w = fonts[font - 1][0]; h = fonts[font - 1][1]; }
    else if (!strncmp(a[2], "TSS", 3) || !strncmp(a[2], "TST", 3) || !strncmp(a[2], "K", 1)) w = 12; // 24x24 CJK, Latin is half as wide
    else { // scalable, sizes are in points
        h = max(8, min(LINE_ROWS, atoi(a[5]) * 203 / 72));
        w = max(4, min(GLYPH_STRIDE * 8, atoi(a[4]) * 203 / 144));
        sx = sy = 1;
    }
    LabelText(prn, l, o, a[n - 1], w, h, sx, sy, n >= 8 ? atoi(a[6]) : 0);
}

// BARCODE x,y,"type",height,readable,rotation,narrow,wide,[align,]"data"
static void BarcodeCommand(Printer *prn, Label *l, char **a, int n) {
    static const struct { const char *name; int type; } types[] = {
        {"128", 8}, {"128M", 8}, {"EAN128", 8}, {"25", 5}, {"25C", 5}, {"39", 4}, {"39C", 4}, {"93", 7}, {"EAN13", 2},
        {"EAN8", 3}, {"UPCA", 0}, {"UPCE", 1}, {"CODA", 6}};
    int type = -1;
    if (n < 9) return;
    for (int i = 0; i < (int)ARRAYSIZE(types); i++) if (!strcmp(a[2], types[i].name)) type = types[i].type;
    Origin o = {atoi(a[0]), atoi(a[1]), Rotation(a[5])};
    int height = max(1, min(LABEL_MAX_ROWS, atoi(a[3]))), readable = atoi(a[4]), align = n >= 10 ? atoi(a[8]) : 0;
    char data[256], hri[600];
    const char *s = a[n - 1];
    int len = 0, width = 0;
    if (type == 8) { // the printer picks the code set
        BOOL digits = strlen(s) % 2 == 0 && strlen(s) >= 4 && strspn(s, "0123456789") == strlen(s);
        data[len++] = '{';
        data[len++] = digits ? 'C' : 'B';
        if (!strcmp(a[2], "EAN128")) { data[len++] = '{'; data[len++] = '1'; }
        for (; *s && len < 250; s++) {
            if (digits) { data[len++] = (s[0] - '0') * 10 + s[1] - '0'; s++; }
            else { if (*s == '{') data[len++] = '{'; data[len++] = *s; }
        }
    } else for (; *s && len < 250; s++) data[len++] = *s;
    data[len] = 0;
    Runs r = {.n = 0};
    if (type < 0 || !EncodeBarcode(&r, type, data, len, max(1, min(10, atoi(a[6]))), hri)) {
        LabelText(prn, l, o, "[Barcode?]", 12, 20, 1, 1, 0);
        return;
    }
    for (int i = 0; i < r.n; i++) width += r.w[i];
    int x = align == 2 ? -width / 2 : align == 3 ? -width : 0, left = x;
    for (int i = 0; i < r.n; i++)
        for (int k = 0; k < r.w[i]; k++, x++)
            if (!(i & 1)) for (int y = 0; y < height; y++) TurnedDot(l, &o, x, y);
    if (readable) {
        int at = left + (readable == 2 ? width / 2 : readable == 3 ? width : 0), dy = height + 4;
        Origin t = {o.x, o.y, o.rotation};
        switch (o.rotation) {
        case 90: t.x -= dy; t.y += at; break;
        case 180: t.x -= at; t.y -= dy; break;
        case 270: t.x += dy; t.y -= at; break;
        default: t.x += at; t.y += dy;
        }
        LabelText(prn, l, t, hri, 12, 20, 1, 1, readable);
    }
}

// QRCODE x,y,ecc,cell,mode,rotation,[options,]"data"
static void QrCommand(Printer *prn, Label *l, char **a, int n) {
    if (n < 7) return;
    Origin o = {atoi(a[0]), atoi(a[1]), Rotation(a[5])};
    const char *levels = "LMQH", *level = strchr(levels, a[2][0] ? a[2][0] : 'L');
    int cell = max(1, min(10, atoi(a[3])));
    const char *data = a[n - 1];
    if (!EncodeQr(prn, (const BYTE *)data, (int)strlen(data), level ? (int)(level - levels) : 0)) return;
    int size = qrcodegen_getSize(prn->qrCode) * cell;
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) if (qrcodegen_getModule(prn->qrCode, x / cell, y / cell)) TurnedDot(l, &o, x, y);
}

// PDF417 x,y,width,height,rotation,[options,]"data"
static void Pdf417Command(Label *l, char **a, int n) {
    Pdf417 pdf;
    if (n < 6) return;
    Origin o = {atoi(a[0]), atoi(a[1]), Rotation(a[4])};
    int module = 2, height = 8, ecc = 10;
    for (int i = 5; i < n - 1; i++) {
        if (a[i][0] == 'W') module = max(2, min(9, atoi(a[i] + 1)));
        if (a[i][0] == 'H') height = max(4, min(99, atoi(a[i] + 1)));
        if (a[i][0] == 'E') ecc = max(0, min(8, atoi(a[i] + 1)));
    }
    if (!EncodePdf417(&pdf, (const BYTE *)a[n - 1], (int)strlen(a[n - 1]), 0, 0, ecc, module, height, max(1, atoi(a[2])))) return;
    for (int y = 0; y < pdf.rows; y++) {
        BYTE row[80];
        Pdf417Row(&pdf, y, FALSE, row);
        for (int x = 0; x < Pdf417Width(&pdf, FALSE) * module; x++)
            if (row[x / module >> 3] & (0x80 >> (x / module & 7)))
                for (int k = 0; k < height; k++) TurnedDot(l, &o, x, y * height + k);
    }
}

// BITMAP x,y,bytes,rows,mode, followed by the data. A 0 bit is black.
static void BitmapCommand(Printer *prn, Label *l) {
    int v[5] = {0};
    for (int i = 0; i < 5; i++) {
        int c, digits = 0, sign = 1;
        while ((c = ReadByte(prn)) != ',') {
            if (c == '-') sign = -1;
            if (c >= '0' && c <= '9' && ++digits < 7) v[i] = v[i] * 10 + c - '0';
        }
        v[i] *= sign;
    }
    for (int y = 0; y < v[3]; y++)
        for (int i = 0; i < v[2]; i++) {
            int c = ReadByte(prn);
            for (int k = 0; k < 8; k++) {
                int black = !(c >> (7 - k) & 1), x = v[0] + l->refX + i * 8 + k;
                if (v[4] == 0) LabelDot(l, x, v[1] + l->refY + y, black);
                else if (black) LabelDot(l, x, v[1] + l->refY + y, v[4] == 2 ? 2 : 1);
            }
        }
}

static void PrintLabels(Printer *prn, Label *l, int copies) {
    prn->paperDots = l->width;
    for (int i = 0; i < copies; i++) {
        for (int y = 0; y < l->height; y++) FeedRows(prn, l->bits + y * ROW_BYTES, 1);
        CutPaper(prn);
    }
}

static void RunLabelCommand(Printer *prn, Label *l) {
    char *a[24], *s = l->line, name[16];
    int n = 0, v[6] = {0};
    while (*s == ' ') s++;
    while (n < 15 && *s && *s != ' ' && *s != ',') name[n++] = toupper((BYTE)*s++);
    name[n] = 0;
    n = SplitArguments(s, a, ARRAYSIZE(a));
    for (int i = 0; i < min(n, 6); i++) v[i] = max(-LABEL_MAX_ROWS, min(LABEL_MAX_ROWS, atoi(a[i])));
    if (!strcmp(name, "SIZE")) {
        int width = LabelDots(a[0]), height = n > 1 ? LabelDots(a[1]) : l->height;
        if (width && height) ResizeLabel(l, width, height);
    } else if (!strcmp(name, "CLS")) memset(l->bits, 0, (size_t)l->height * ROW_BYTES);
    else if (!strcmp(name, "REFERENCE") && n > 1) { l->refX = v[0]; l->refY = v[1]; }
    else if (!strcmp(name, "CODEPAGE")) {
        int cp = atoi(a[0]);
        prn->codePage = !strncmp(a[0], "UTF-8", 5) || !strncmp(a[0], "utf-8", 5) ? CP_UTF8 : cp > 0 ? cp : 437;
    } else if (!strcmp(name, "TEXT")) TextCommand(prn, l, a, n);
    else if (!strcmp(name, "BARCODE")) BarcodeCommand(prn, l, a, n);
    else if (!strcmp(name, "QRCODE")) QrCommand(prn, l, a, n);
    else if (!strcmp(name, "PDF417")) Pdf417Command(l, a, n);
    else if (!strcmp(name, "BAR") && n > 3) LabelBox(l, v[0], v[1], v[2], v[3], 1);
    else if (!strcmp(name, "REVERSE") && n > 3) LabelBox(l, v[0], v[1], v[2], v[3], 2);
    else if (!strcmp(name, "ERASE") && n > 3) LabelBox(l, v[0], v[1], v[2], v[3], 0);
    else if (!strcmp(name, "BOX") && n > 4) {
        int w = v[2] - v[0], h = v[3] - v[1], t = v[4];
        LabelBox(l, v[0], v[1], w, t, 1);
        LabelBox(l, v[0], v[3] - t, w, t, 1);
        LabelBox(l, v[0], v[1], t, h, 1);
        LabelBox(l, v[2] - t, v[1], t, h, 1);
    } else if (!strcmp(name, "PRINT")) PrintLabels(prn, l, max(1, min(MAX_BILLS, max(1, v[0]) * (n > 1 ? max(1, v[1]) : 1))));
}

static void RunLabelPrinter(Printer *prn, Label *l) {
    for (;;) {
        int c = ReadByte(prn);
        if (c == 0x1B && !l->len) { // <ESC>!? asks for the status, the other ones need no answer
            ReadByte(prn);
            if (ReadByte(prn) == '?') ReplyByte(prn, 0);
        } else if (c == '\r' || c == '\n') {
            l->line[l->len] = 0;
            if (l->len) RunLabelCommand(prn, l);
            l->len = 0;
        } else {
            if (l->len < (int)sizeof l->line - 1) l->line[l->len++] = c;
            if (l->len == 7 && !memcmp(l->line, "BITMAP ", 7)) { BitmapCommand(prn, l); l->len = 0; }
        }
    }
}
