#include "printer/printer.h"

struct Canvas { cairo_t *cr; };

static void SetColor(Canvas *c, COLORREF color, double alpha) {
    cairo_set_source_rgba(c->cr, (color & 255) / 255.0, (color >> 8 & 255) / 255.0, (color >> 16 & 255) / 255.0, alpha);
}

static void FillBox(Canvas *c, int l, int t, int r, int b, COLORREF color) {
    SetColor(c, color, 1);
    cairo_rectangle(c->cr, l, t, r - l, b - t);
    cairo_fill(c->cr);
}

static void FillRound(Canvas *c, int l, int t, int r, int b, int radius, COLORREF color) {
    SetColor(c, color, 1);
    cairo_new_path(c->cr);
    cairo_arc(c->cr, r - radius, t + radius, radius, -G_PI / 2, 0);
    cairo_arc(c->cr, r - radius, b - radius, radius, 0, G_PI / 2);
    cairo_arc(c->cr, l + radius, b - radius, radius, G_PI / 2, G_PI);
    cairo_arc(c->cr, l + radius, t + radius, radius, G_PI, 3 * G_PI / 2);
    cairo_fill(c->cr);
}

static void FillTriangle(Canvas *c, int x0, int y0, int x1, int y1, int x2, int y2, COLORREF color) {
    SetColor(c, color, 1);
    cairo_move_to(c->cr, x0, y0);
    cairo_line_to(c->cr, x1, y1);
    cairo_line_to(c->cr, x2, y2);
    cairo_fill(c->cr);
}

static void Shade(Canvas *c, int l, int t, int r, int b, int alpha) {
    SetColor(c, 0, alpha / 255.0);
    cairo_rectangle(c->cr, l, t, r - l, b - t);
    cairo_fill(c->cr);
}

static void DrawLabel(Canvas *c, const WCHAR *s, int l, int t, int r, int b, COLORREF color, int style) {
    PangoLayout *layout = pango_cairo_create_layout(c->cr);
    PangoFontDescription *font = pango_font_description_from_string(style & LABEL_TITLE ? "Sans Semi-Bold" : "Sans");
    char *utf8 = ToUtf8(s);
    int h;
    pango_font_description_set_absolute_size(font, (style & LABEL_TITLE ? 18 : 13) * PANGO_SCALE);
    pango_layout_set_font_description(layout, font);
    pango_layout_set_text(layout, utf8 ? utf8 : "", -1);
    pango_layout_set_width(layout, max(0, r - l) * PANGO_SCALE);
    if (style & LABEL_PARAGRAPH) pango_layout_set_alignment(layout, PANGO_ALIGN_CENTER);
    else pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
    if (style & LABEL_RIGHT) pango_layout_set_alignment(layout, PANGO_ALIGN_RIGHT);
    pango_layout_get_pixel_size(layout, NULL, &h);
    SetColor(c, color, 1);
    cairo_move_to(c->cr, l, style & LABEL_PARAGRAPH ? t : t + (b - t - h) / 2);
    pango_cairo_show_layout(c->cr, layout);
    g_free(utf8);
    pango_font_description_free(font);
    g_object_unref(layout);
}

static void DrawRows(Canvas *c, const BYTE *bits, int rows, int x, int y, int w, int h) {
    double x0, y0, x1, y1, scaleX = (double)w / PAPER_DOTS, scaleY = (double)h / rows;
    if (h < 1) return;
    cairo_clip_extents(c->cr, &x0, &y0, &x1, &y1);
    int first = max(0, (int)((y0 - y) / scaleY) - 2), last = min(rows, (int)((y1 - y) / scaleY) + 3);
    if (first >= last) return;
    cairo_surface_t *image = cairo_image_surface_create(CAIRO_FORMAT_A8, PAPER_DOTS, last - first);
    if (cairo_surface_status(image) == CAIRO_STATUS_SUCCESS) {
        BYTE *gray = cairo_image_surface_get_data(image);
        int stride = cairo_image_surface_get_stride(image);
        for (int row = first; row < last; row++)
            for (int dot = 0; dot < PAPER_DOTS; dot++)
                if (bits[row * ROW_BYTES + (dot >> 3)] & (0x80 >> (dot & 7))) gray[(row - first) * stride + dot] = 255;
        cairo_surface_mark_dirty(image);
        cairo_save(c->cr);
        cairo_translate(c->cr, x, y + first * scaleY);
        cairo_scale(c->cr, scaleX, scaleY);
        SetColor(c, RGB(20, 20, 20), 1);
        cairo_mask_surface(c->cr, image, 0, 0);
        cairo_restore(c->cr);
    }
    cairo_surface_destroy(image);
}

static void PushClip(Canvas *c, int l, int t, int r, int b) {
    cairo_save(c->cr);
    cairo_rectangle(c->cr, l, t, r - l, b - t);
    cairo_clip(c->cr);
}

static void PopClip(Canvas *c) { cairo_restore(c->cr); }
