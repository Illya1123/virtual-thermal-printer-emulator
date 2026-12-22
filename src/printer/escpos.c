// ESC/POS command parsing.
#include "printer/printer.h"

static void ResetPrinter(Printer *prn) {
    ClearLine(prn);
    prn->codePage = 437;
    prn->fontB = prn->bold = prn->underline = prn->reverse = prn->charSpacing = prn->justify = prn->leftMargin = prn->hri = 0;
    prn->scaleX = prn->scaleY = 1;
    prn->rasterInFeed = prn->rasterRows = 0;
    prn->lineSpacing = 30;
    prn->areaWidth = PAPER_DOTS;
    prn->tabCount = 0;
    prn->barHeight = 162;
    prn->barModule = 3;
    prn->qrModule = 3;
    prn->qrLevel = 0;
}

static int CodePageFromId(int n) {
    static const struct { BYTE n; WORD cp; } t[] = {
        {0, 437}, {1, 932}, {2, 850}, {3, 860}, {4, 863}, {5, 865}, {13, 857}, {14, 737}, {15, 28597},
        {16, 1252}, {17, 866}, {18, 852}, {19, 858}, {45, 1250}, {46, 1251}, {47, 1253}, {48, 1254},
        {49, 1255}, {50, 1256}, {51, 1257}, {52, 1258}};
    for (int i = 0; i < (int)ARRAYSIZE(t); i++) if (t[i].n == n) return t[i].cp;
    return 437;
}

static void PrintText(Printer *prn, int c) {
    char s[4] = {(char)c};
    int n = 1;
    WCHAR w[2];
    if (prn->codePage == CP_UTF8 && c >= 0xC0) {
        int need = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
        while (n < need) {
            c = ReadByte(prn);
            if ((c & 0xC0) != 0x80) { prn->inPos--; break; }
            s[n++] = (char)c;
        }
    }
    PutChar(prn, MultiByteToWideChar(prn->codePage, 0, s, n, w, 2) == 1 ? w[0] : L'?');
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
    case '$': prn->x = min(PAPER_DOTS, ReadWord(prn)); prn->prevChar = 0; break;
    case '\\': prn->x = min(PAPER_DOTS, max(0, prn->x + (short)ReadWord(prn))); prn->prevChar = 0; break;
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
    case 'L': prn->leftMargin = min(PAPER_DOTS - 12, ReadWord(prn)); prn->areaWidth = min(prn->areaWidth, PAPER_DOTS - prn->leftMargin); break;
    case 'W': prn->areaWidth = max(12, min(PAPER_DOTS - prn->leftMargin, ReadWord(prn))); break;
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
    case '*': n = ReadByte(prn); SkipBytes(prn, n * ReadByte(prn) * 8); break;
    case '/': ReadByte(prn); PrintNote(prn, T(L"[Logo stored in printer]", L"[Logo lưu trong máy in]")); break;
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
    case 'p': SkipBytes(prn, 2); PrintNote(prn, T(L"[Logo stored in printer]", L"[Logo lưu trong máy in]")); break;
    case 'q': for (n = ReadByte(prn); n--;) { unsigned x = ReadWord(prn); SkipBytes(prn, x * ReadWord(prn) * 8); } break;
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
