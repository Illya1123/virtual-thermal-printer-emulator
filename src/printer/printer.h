#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <ctype.h>
#include <limits.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "third_party/qrcodegen/qrcodegen.h"

// Not the usual macros: those evaluate twice, which breaks min(n, ReadByte(prn)).
static inline int min(int a, int b) { return a < b ? a : b; }
static inline int max(int a, int b) { return a > b ? a : b; }

static BOOL g_vietnamese;
static inline const WCHAR *T(const WCHAR *en, const WCHAR *vi) { return g_vietnamese ? vi : en; }

// shortcut: 80mm paper only (576 dots at 203 dpi), make it a setting when 58mm bills are needed
#define PAPER_DOTS 576
#define ROW_BYTES (PAPER_DOTS / 8)
#define MAX_BILL_ROWS 30000
#define MAX_BILLS 100
#define LINE_ROWS 192 // tallest text, 24 dots x8

typedef struct Bill {
    struct Bill *next;
    BYTE *bits; // 1 = black, ROW_BYTES per row
    int rows, capacity, number;
    int shown, lift; // rows out of the slot, then dp lifted after the cut
    BOOL open, dead; // dead: cleared by the user while still printing
    SYSTEMTIME time;
    char ip[46];
} Bill;

typedef struct {
    SOCKET sock;
    jmp_buf eof;
    BYTE inBuf[8192];
    int inLen, inPos;
    char ip[46];
    Bill *bill;
    int blankRows; // paper fed before the first ink

    HDC dc;
    HBITMAP cellBitmap;
    BYTE *cellBits; // one glyph, 96x192, 12 bytes per row
    HFONT font;
    int fontKey;

    BYTE line[LINE_ROWS][ROW_BYTES]; // bottom aligned
    int x, lineWidth, lineHeight;
    WCHAR prevChar; // for combining marks
    int prevX;

    // Reset by ESC @
    int codePage, fontB, bold, underline, reverse, scaleX, scaleY, charSpacing;
    int rasterInFeed, rasterRows; // GS U B: the next ESC J already includes the image height
    int lineSpacing, justify, leftMargin, areaWidth;
    BYTE tabs[32];
    int tabCount;
    int barHeight, barModule, hri;
    int qrModule, qrLevel, qrLen;
    BYTE qrData[qrcodegen_BUFFER_LEN_MAX];
    BYTE qrTemp[qrcodegen_BUFFER_LEN_MAX], qrCode[qrcodegen_BUFFER_LEN_MAX];

    BYTE *graphic; // stored by GS ( L until printed
    int graphicStride, graphicRows, graphicScaleX, graphicScaleY;
} Printer;
