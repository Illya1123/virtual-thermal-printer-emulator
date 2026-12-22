// ESC/POS command parsing.
#include "printer/printer.h"

enum { CP_TCVN3 = -1, CP_TCVN3_CAPITALS = -2 };

static void ResetPrinter(Printer *prn) {
    ClearLine(prn);
    prn->codePage = 437;
    prn->fontB = prn->bold = prn->underline = prn->reverse = prn->charSpacing = prn->justify = prn->leftMargin = prn->hri = 0;
    prn->scaleX = prn->scaleY = 1;
    prn->rasterInFeed = prn->rasterRows = 0;
    prn->lineSpacing = 30;
    prn->areaWidth = prn->paperDots;
    prn->tabCount = 0;
    prn->barHeight = 162;
    prn->barModule = 3;
    prn->qrModule = 3;
    prn->qrLevel = 0;
    prn->pdfColumns = prn->pdfRows = prn->pdfTruncated = 0;
    prn->pdfModule = prn->pdfHeight = 3;
    prn->pdfLevel = 10;
}

static int CodePageFromId(int n) {
    static const struct { BYTE n; int cp; } t[] = {
        {0, 437}, {1, 932}, {2, 850}, {3, 860}, {4, 863}, {5, 865}, {13, 857}, {14, 737}, {15, 28597},
        {16, 1252}, {17, 866}, {18, 852}, {19, 858}, {45, 1250}, {46, 1251}, {47, 1253}, {48, 1254},
        {49, 1255}, {50, 1256}, {51, 1257}, {52, 1258}, {30, CP_TCVN3}, {31, CP_TCVN3_CAPITALS}};
    for (int i = 0; i < (int)ARRAYSIZE(t); i++) if (t[i].n == n) return t[i].cp;
    return 437;
}

// TCVN3 has separate fonts for small and capital letters, both use the same codes.
static WCHAR DecodeText(int codePage, const char *s, int n) {
    static const WORD tcvn3[] = { // from 0xA1
        0x0102, 0x00C2, 0x00CA, 0x00D4, 0x01A0, 0x01AF, 0x0110, 0x0103, 0x00E2, 0x00EA, 0x00F4, 0x01A1,
        0x01B0, 0x0111, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x00E0, 0x1EA3, 0x00E3, 0x00E1,
        0x1EA1, 0x0000, 0x1EB1, 0x1EB3, 0x1EB5, 0x1EAF, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
        0x0000, 0x1EB7, 0x1EA7, 0x1EA9, 0x1EAB, 0x1EA5, 0x1EAD, 0x00E8, 0x0000, 0x1EBB, 0x1EBD, 0x00E9,
        0x1EB9, 0x1EC1, 0x1EC3, 0x1EC5, 0x1EBF, 0x1EC7, 0x00EC, 0x1EC9, 0x0000, 0x0000, 0x0000, 0x0129,
        0x00ED, 0x1ECB, 0x00F2, 0x0000, 0x1ECF, 0x00F5, 0x00F3, 0x1ECD, 0x1ED3, 0x1ED5, 0x1ED7, 0x1ED1,
        0x1ED9, 0x1EDD, 0x1EDF, 0x1EE1, 0x1EDB, 0x1EE3, 0x00F9, 0x0000, 0x1EE7, 0x0169, 0x00FA, 0x1EE5,
        0x1EEB, 0x1EED, 0x1EEF, 0x1EE9, 0x1EF1, 0x1EF3, 0x1EF7, 0x1EF9, 0x00FD, 0x1EF5};
    int c = (BYTE)s[0];
    if (codePage != CP_TCVN3 && codePage != CP_TCVN3_CAPITALS) return DecodeChar(codePage, s, n);
    if (c >= 0xA1 && c <= 0xFE) c = tcvn3[c - 0xA1];
    if (codePage == CP_TCVN3 || c < 'a') return c;
    if (c <= 'z' || (c >= 0xE0 && c <= 0xFE)) return c - 32;
    if (c == 0x1B0) return 0x1AF;
    return c >= 0x100 ? c & ~1 : c;
}

static void PrintText(Printer *prn, int c) {
    char s[4] = {(char)c};
    int n = 1;
    if (prn->codePage == CP_UTF8 && c >= 0xC0) {
        int need = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
        while (n < need) {
            c = ReadByte(prn);
            if ((c & 0xC0) != 0x80) { prn->inPos--; break; }
            s[n++] = (char)c;
        }
    }
    WCHAR w = DecodeText(prn->codePage, s, n);
    PutChar(prn, w ? w : L'?');
}

static void EscCommand(Printer *prn) {
    int c = ReadByte(prn), n;
    switch (c) {
    case '@': ResetPrinter(prn); break;
    case '!':
        n = ReadByte(prn);
        prn->fontB = n & 1; prn->bold = n >> 3 & 1; prn->underline = n >> 7 & 1;
        prn->scaleY = n & 16 ? 2 : 1; prn->scaleX = n & 32 ? 2 : 1;
        break;
    case 'M': n = ReadByte(prn) & 0xF; prn->fontB = n == 1; break;
    case 'E': case 'G': prn->bold = ReadByte(prn) & 1; break;
    case '-': n = ReadByte(prn); prn->underline = n >= 48 ? min(2, n - 48) : min(2, n); break;
    case 'a': n = ReadByte(prn); prn->justify = n >= 48 ? n - 48 : n; break;
    case 't': prn->codePage = CodePageFromId(ReadByte(prn)); break;
    case ' ': prn->charSpacing = ReadByte(prn); break;
    case '2': prn->lineSpacing = 30; break;
    case '3': prn->lineSpacing = ReadByte(prn); break;
    case 'J':
        n = ReadByte(prn);
        if (prn->rasterInFeed && !prn->lineHeight) n -= prn->rasterRows;
        prn->rasterRows = 0;
        FlushLine(prn, n);
        break;
    case 'd': n = ReadByte(prn); if (n || prn->lineHeight) FlushLine(prn, n * prn->lineSpacing); break;
    case '$': prn->x = min(prn->paperDots, ReadWord(prn)); prn->prevChar = 0; break;
    case '\\': prn->x = min(prn->paperDots, max(0, prn->x + (short)ReadWord(prn))); prn->prevChar = 0; break;
    case '*': n = ReadByte(prn); PrintBitImage(prn, n, ReadWord(prn)); break;
    case 'D':
        prn->tabCount = 0;
        while ((n = ReadByte(prn))) if (prn->tabCount < 32) prn->tabs[prn->tabCount++] = n;
        break;
    case 'r': ReadOptional(prn); break;
    case 'i': case 'm': CutPaper(prn); break;
    case 'v': case 'u': if (c == 'u') ReadByte(prn); ReplyByte(prn, 0); break;
    case '&': {
        int y = ReadByte(prn), c1 = ReadByte(prn), c2 = ReadByte(prn);
        for (; c1 <= c2; c1++) SkipBytes(prn, y * ReadByte(prn));
        break;
    }
    case '(': ReadByte(prn); SkipBytes(prn, ReadWord(prn)); break;
    case 'p': SkipBytes(prn, 3); break;
    case 'c': case 'B': SkipBytes(prn, 2); break;
    case 'W': SkipBytes(prn, 8); break;
    case '%': case '=': case '?': case 'K': case 'R': case 'T': case 'V':
    case 'e': case '{': case 'U': ReadByte(prn); break;
    }
}

static void GsCommand(Printer *prn) {
    int c = ReadByte(prn), n;
    switch (c) {
    case '!': n = ReadByte(prn); prn->scaleX = (n >> 4 & 7) + 1; prn->scaleY = (n & 7) + 1; break;
    case 'B': prn->reverse = ReadByte(prn) & 1; break;
    case 'L': prn->leftMargin = min(prn->paperDots - 12, ReadWord(prn)); prn->areaWidth = min(prn->areaWidth, prn->paperDots - prn->leftMargin); break;
    case 'W': prn->areaWidth = max(12, min(prn->paperDots - prn->leftMargin, ReadWord(prn))); break;
    case 'V':
        n = ReadByte(prn);
        FlushPending(prn);
        if (n >= 65) FeedRows(prn, NULL, ReadByte(prn));
        CutPaper(prn);
        break;
    case 'v': {
        ReadByte(prn);
        n = ReadByte(prn);
        int wb = ReadWord(prn), h = ReadWord(prn);
        PrintRaster(prn, wb, h, n & 1 ? 2 : 1, n & 2 ? 2 : 1);
        break;
    }
    case '(':
        c = ReadByte(prn);
        n = ReadWord(prn);
        if (c == 'k') Code2dCommand(prn, n);
        else if (c == 'L') GraphicsCommand(prn, n);
        else if (c == 'H' && n == 6) { // "print finished?" query
            BYTE r[7] = {0x37, 0x22};
            SkipBytes(prn, 2);
            for (int i = 0; i < 4; i++) r[2 + i] = ReadByte(prn);
            Reply(prn, r, 7);
        } else SkipBytes(prn, n);
        break;
    case '8': {
        ReadByte(prn);
        unsigned len = ReadWord(prn);
        len |= (unsigned)ReadWord(prn) << 16;
        GraphicsCommand(prn, len);
        break;
    }
    case 'k': PrintBarcode(prn, ReadByte(prn)); break;
    case 'h': prn->barHeight = max(1, ReadByte(prn)); break;
    case 'w': prn->barModule = min(6, max(1, ReadByte(prn))); break;
    case 'H': prn->hri = ReadByte(prn) & 3; break;
    case 'a': if (ReadByte(prn)) Reply(prn, "\x14\0\0\x0F", 4); break; // automatic status back: ready
    case 'r': ReadByte(prn); ReplyByte(prn, 0); break;
    case 'I':
        n = ReadByte(prn);
        if (n >= 65) Reply(prn, n == 66 ? "_VIRTUAL" : "_Virtual Bill", n == 66 ? 9 : 14);
        else ReplyByte(prn, n == 1 ? 0x20 : 0x02);
        break;
    case '*': DefineBitmapLogo(prn); break;
    case '/': n = ReadByte(prn); PrintLogo(prn, LOGO_BITMAP, n & 1 ? 2 : 1, n & 2 ? 2 : 1); break;
    case 'T': ReadOptional(prn); break;
    case 'U': // undocumented, seen in CPP-3100 driver output
        if (ReadByte(prn) == 'B') prn->rasterInFeed = ReadByte(prn) == 2;
        break;
    case '^': case 'z': SkipBytes(prn, 3); break;
    case '$': case '\\': case 'P': SkipBytes(prn, 2); break;
    case 'g': SkipBytes(prn, 4); break;
    case 'E': case 'b': case 'f': case 'j': ReadByte(prn); break;
    }
}

static void FsCommand(Printer *prn) {
    int c = ReadByte(prn), n;
    switch (c) {
    case '(':
        c = ReadByte(prn);
        n = ReadWord(prn);
        if (c == 'C' && n == 2 && ReadByte(prn) == 48) { n = ReadByte(prn); prn->codePage = n == 2 || n == 50 ? CP_UTF8 : 437; }
        else SkipBytes(prn, c == 'C' && n == 2 ? 1 : n);
        break;
    case 'p': n = ReadByte(prn); c = ReadByte(prn); PrintLogo(prn, LOGO_FS + n, c & 1 ? 2 : 1, c & 2 ? 2 : 1); break;
    case 'q': DefineFsLogos(prn); break;
    case '2': SkipBytes(prn, 74); break;
    case 'S': case '?': SkipBytes(prn, 2); break;
    case '!': case '-': case 'C': case 'W': ReadByte(prn); break;
    }
}

static void DleCommand(Printer *prn) {
    int c = ReadByte(prn);
    if (c == 4) {
        int n = ReadByte(prn);
        if (n == 7 || n == 8) ReadByte(prn);
        ReplyByte(prn, n == 1 ? 0x16 : 0x12); // online, paper ok, no error
    } else if (c == 5) ReadByte(prn);
    else if (c == 20) SkipBytes(prn, ReadByte(prn) == 8 ? 7 : 2);
}

static void PrintTab(Printer *prn) {
    int cw = (prn->fontB ? 9 : 12) * prn->scaleX + prn->charSpacing, col = prn->x / cw, to = (col / 8 + 1) * 8;
    for (int i = 0; prn->tabCount && i < prn->tabCount; i++) if (prn->tabs[i] > col) { to = prn->tabs[i]; break; }
    if (to * cw < prn->areaWidth) prn->x = to * cw;
    prn->prevChar = 0;
}

static void RunReceiptPrinter(Printer *prn) {
    for (;;) {
        int c = ReadByte(prn);
        switch (c) {
        case 0x1B: EscCommand(prn); break;
        case 0x1D: GsCommand(prn); break;
        case 0x1C: FsCommand(prn); break;
        case 0x10: DleCommand(prn); break;
        case '\n': FlushLine(prn, prn->lineSpacing); break;
        case '\t': PrintTab(prn); break;
        default: if (c >= 32) PrintText(prn, c);
        }
    }
}
