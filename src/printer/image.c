// Ảnh: GS v 0, ESC *, GS ( L / GS 8 L.
#include "printer/printer.h"

// Một hàng ảnh raster wb byte, phóng sx/sy.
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

static void GraphicsCommand(Printer *prn, unsigned len) { // GS ( L, GS 8 L
    if (len < 2) { SkipBytes(prn, len); return; }
    ReadByte(prn);
    int fn = ReadByte(prn);
    len -= 2;
    if ((fn == 112 || fn == 113) && len >= 8) {
        ReadByte(prn);
        int sx = ReadByte(prn), sy = ReadByte(prn);
        ReadByte(prn);
        int w = ReadWord(prn), h = ReadWord(prn);
        len -= 8;
        free(prn->graphic);
        prn->graphicStride = (w + 7) / 8;
        prn->graphicRows = min(h, MAX_BILL_ROWS);
        prn->graphicScaleX = min(2, max(1, sx));
        prn->graphicScaleY = min(2, max(1, sy));
        prn->graphic = w <= 4 * PAPER_DOTS ? calloc((size_t)prn->graphicStride * prn->graphicRows + 1, 1) : NULL;
        int hb = (h + 7) / 8;
        for (unsigned i = 0; i < len; i++) {
            int c = ReadByte(prn);
            if (!prn->graphic) continue;
            if (fn == 112) {
                if (i < (unsigned)prn->graphicStride * prn->graphicRows) prn->graphic[i] = c;
            } else if (hb) { // dữ liệu theo cột
                int x = i / hb, y = i % hb * 8;
                for (int k = 0; k < 8; k++)
                    if (c & (0x80 >> k) && x < w && y + k < prn->graphicRows)
                        prn->graphic[(y + k) * prn->graphicStride + (x >> 3)] |= 0x80 >> (x & 7);
            }
        }
        return;
    }
    SkipBytes(prn, len);
    if ((fn == 2 || fn == 50) && prn->graphic) {
        FlushPending(prn);
        for (int y = 0; y < prn->graphicRows; y++) PrintRasterRow(prn, prn->graphic + y * prn->graphicStride, prn->graphicStride, prn->graphicScaleX, prn->graphicScaleY);
        free(prn->graphic);
        prn->graphic = NULL;
    } else if (fn == 69 || fn == 85) PrintNote(prn, L"[Logo lưu trong máy in]");
}
