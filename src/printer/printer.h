// Kiểu dữ liệu chung của máy in ảo.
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

// Hàm thay cho macro min/max: macro tính đối số hai lần, sai khi đối số là ReadByte().
static inline int min(int a, int b) { return a < b ? a : b; }
static inline int max(int a, int b) { return a > b ? a : b; }

// shortcut: khổ giấy cố định 80mm (576 dot, 203dpi), thêm lựa chọn khi cần kiểm tra bill 58mm
#define PAPER_DOTS 576
#define ROW_BYTES (PAPER_DOTS / 8)
#define MAX_BILL_ROWS 30000
#define MAX_BILLS 100
#define LINE_ROWS 192 // chữ cao nhất: 24 dot x8

typedef struct Bill {
    struct Bill *next;
    BYTE *bits; // 1 = đen, ROWB byte mỗi hàng
    int rows, capacity, shown, number;
    BOOL open, dead; // dead: người dùng đã xóa trong khi luồng in còn giữ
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
    int blankRows; // giấy trắng đã đẩy trước khi có mực

    HDC dc;
    HBITMAP cellBitmap;
    BYTE *cellBits; // vùng vẽ 1 ký tự: 96x192, 12 byte mỗi hàng
    HFONT font;
    int fontKey;

    BYTE line[LINE_ROWS][ROW_BYTES]; // dòng đang chờ in, canh theo đáy
    int x, lineWidth, lineHeight;
    WCHAR prevChar; // để ghép dấu thanh tới sau
    int prevX;

    // Thiết lập hiện hành, về mặc định khi nhận ESC @
    int codePage, fontB, bold, underline, reverse, scaleX, scaleY, charSpacing;
    int rasterInFeed, rasterRows; // GS U B: ESC J kế tiếp đã gồm chiều cao ảnh vừa in
    int lineSpacing, justify, leftMargin, areaWidth;
    BYTE tabs[32];
    int tabCount;
    int barHeight, barModule, hri;
    int qrModule, qrLevel, qrLen;
    BYTE qrData[qrcodegen_BUFFER_LEN_MAX];
    BYTE qrTemp[qrcodegen_BUFFER_LEN_MAX], qrCode[qrcodegen_BUFFER_LEN_MAX];

    BYTE *graphic; // GS ( L: ảnh lưu tạm chờ lệnh in
    int graphicStride, graphicRows, graphicScaleX, graphicScaleY;
} Printer;
