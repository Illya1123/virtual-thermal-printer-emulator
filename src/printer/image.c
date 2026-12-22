// GS v 0, ESC * and GS ( L / GS 8 L images.
#include "printer/printer.h"

static void PrintRasterRow(Printer *prn, const BYTE *src, int wb, int sx, int sy) {
    BYTE r[ROW_BYTES] = {0};
    int dx = AlignOffset(prn, wb * 8 * sx);
    for (int x = 0; x < min(wb * 8, PAPER_DOTS); x++)
        if (src[x >> 3] & (0x80 >> (x & 7)))
            for (int k = 0; k < sx; k++) SetDot(r, dx + x * sx + k);
    while (sy--) FeedRows(prn, r, 1);
}

static void PrintRaster(Printer *prn, int wb, int h, int sx, int sy) {
    FlushPending(prn);
    prn->rasterRows = h * sy;
    while (h--) {
        BYTE r[ROW_BYTES] = {0};
        for (int i = 0; i < wb; i++) { int c = ReadByte(prn); if (i < ROW_BYTES) r[i] = c; }
        PrintRasterRow(prn, r, min(wb, ROW_BYTES), sx, sy);
    }
}

static void PrintBitImage(Printer *prn, int m, int n) { // ESC *
    int bytes = m >= 32 ? 3 : 1, sx = m & 1 ? 1 : 2;
    for (int c = 0; c < n; c++) {
        for (int b = 0; b < bytes; b++) {
            int d = ReadByte(prn);
            for (int y = 0; y < 24 / bytes; y++)
                if (d & (0x80 >> (bytes == 3 ? y : y / 3)))
                    for (int k = 0; k < sx; k++) SetDot(prn->line[LINE_ROWS - 24 + b * 8 + y], prn->x + k);
        }
        prn->x = min(PAPER_DOTS, prn->x + sx);
    }
    prn->prevChar = 0;
    prn->lineWidth = max(prn->lineWidth, prn->x);
    prn->lineHeight = max(prn->lineHeight, 24);
}
