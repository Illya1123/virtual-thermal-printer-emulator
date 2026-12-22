#pragma once
#include "platform/platform.h"
#include <ctype.h>
#include <limits.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wchar.h>
#include "third_party/qrcodegen/qrcodegen.h"

// Not the usual macros: those evaluate twice, which breaks min(n, ReadByte(prn)).
static inline int min(int a, int b) { return a < b ? a : b; }
static inline int max(int a, int b) { return a > b ? a : b; }


#define PAPER_DOTS 864 // widest supported, 108mm at 203 dpi
#define DOTS_80MM 576
#define DOTS_58MM 384
#define ROW_BYTES (PAPER_DOTS / 8)
#define MAX_BILL_ROWS 30000
#define MAX_BILLS 100
#define LINE_ROWS 192 // tallest text, 24 dots x8
#define GLYPH_STRIDE 12 // widest character, 12 dots x8

typedef struct Bill {
    struct Bill *next;
    BYTE *bits; // 1 = black, ROW_BYTES per row
    int rows, capacity, number, dots; // dots: paper width
    int shown, lift; // rows out of the slot, then dp lifted after the cut
    BOOL saved;
    BOOL open, dead; // dead: cleared by the user while still printing
    time_t time;
    char ip[46];
} Bill;

typedef struct {
    SOCKET sock;
    jmp_buf eof;
    BYTE inBuf[8192];
    int inLen, inPos;
    char ip[46];
    BOOL usb;
    Bill *bill;
    int blankRows; // paper fed before the first ink

    GlyphCell *glyph;
    int paperDots;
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
    int pdfColumns, pdfRows, pdfModule, pdfHeight, pdfLevel, pdfTruncated, pdfLen;
    BYTE pdfData[1900];
    BYTE qrData[qrcodegen_BUFFER_LEN_MAX];
    BYTE qrTemp[qrcodegen_BUFFER_LEN_MAX], qrCode[qrcodegen_BUFFER_LEN_MAX];

    BYTE *graphic; // stored by GS ( L until printed
    int graphicStride, graphicRows, graphicScaleX, graphicScaleY;
} Printer;

enum { PAPER_80MM = 80, PAPER_58MM = 58, PAPER_LABEL = 1 };
#define MAX_PROFILES 32
#define NAME_CHARS 48
#define ALLOW_CHARS 200

typedef struct {
    int slot; // settings section, 0 = not saved yet
    int port;
    int paper; // PAPER_...
    WCHAR name[NAME_CHARS];
    WCHAR allow[ALLOW_CHARS]; // who may print, see network/allow.c
    BOOL usb;                 // also plugged in as a USB printer
} Profile;

static Profile g_profile; // the printer of this process
