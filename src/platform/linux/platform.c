#include "printer/printer.h"
#include <fcntl.h>
#include <pwd.h>
#include <sys/file.h>

static BOOL StartThread(void (*run)(void *), void *arg) {
    pthread_t t;
    // same calling convention, the return value is never read
    if (pthread_create(&t, NULL, (void *(*)(void *))(void (*)(void))run, arg)) return FALSE;
    pthread_detach(t);
    return TRUE;
}

static unsigned TickCount(void) { return (unsigned)(g_get_monotonic_time() / 1000); }

static char *ToUtf8(const WCHAR *s) { return g_ucs4_to_utf8((const gunichar *)s, -1, NULL, NULL, NULL); }

static void FromUtf8(const char *s, WCHAR *out, int chars) {
    glong n = 0;
    gunichar *w = g_utf8_to_ucs4(s, -1, NULL, &n, NULL);
    n = w ? min((int)n, chars - 1) : 0;
    if (n) memcpy(out, w, n * sizeof *out);
    out[n] = 0;
    g_free(w);
}

static BOOL SameText(const WCHAR *a, const WCHAR *b) {
    char *x = ToUtf8(a), *y = ToUtf8(b), *fx = g_utf8_casefold(x ? x : "", -1), *fy = g_utf8_casefold(y ? y : "", -1);
    BOOL same = !g_utf8_collate(fx, fy);
    g_free(x); g_free(y); g_free(fx); g_free(fy);
    return same;
}

static WCHAR DecodeChar(int codePage, const char *s, int n) {
    char name[16];
    if (codePage == 28597) strcpy(name, "ISO-8859-7");
    else if (codePage == CP_UTF8) strcpy(name, "UTF-8");
    else snprintf(name, sizeof name, "CP%d", codePage);
    gsize bytes = 0;
    char *utf8 = g_convert(s, n, "UTF-8", name, NULL, &bytes, NULL);
    WCHAR c = utf8 && bytes && g_utf8_strlen(utf8, bytes) == 1 ? (WCHAR)g_utf8_get_char(utf8) : 0;
    g_free(utf8);
    return c;
}

static WCHAR ComposeChar(WCHAR base, WCHAR mark) {
    gunichar c;
    return g_unichar_compose(base, mark, &c) ? (WCHAR)c : 0;
}

struct GlyphCell {
    cairo_surface_t *surface;
    cairo_t *cr;
    PangoLayout *layout;
    BYTE bits[LINE_ROWS * GLYPH_STRIDE];
};

static GlyphCell *OpenGlyphCell(void) {
    GlyphCell *cell = calloc(1, sizeof *cell);
    if (!cell) return NULL;
    cell->surface = cairo_image_surface_create(CAIRO_FORMAT_A8, GLYPH_STRIDE * 8, LINE_ROWS);
    cell->cr = cairo_create(cell->surface);
    cell->layout = pango_cairo_create_layout(cell->cr);
    return cell;
}

static const BYTE *DrawGlyphCell(GlyphCell *cell, WCHAR c, int w, int h, BOOL bold) {
    char utf8[8] = {0};
    PangoFontDescription *font = pango_font_description_from_string(bold ? "Monospace Bold" : "Monospace");
    PangoRectangle box;
    g_unichar_to_utf8(c, utf8);
    pango_font_description_set_absolute_size(font, h * PANGO_SCALE);
    pango_layout_set_font_description(cell->layout, font);
    pango_font_description_free(font);
    pango_layout_set_text(cell->layout, utf8, -1);
    pango_layout_get_extents(cell->layout, NULL, &box);

    cairo_save(cell->cr);
    cairo_set_operator(cell->cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cell->cr);
    cairo_set_operator(cell->cr, CAIRO_OPERATOR_OVER);
    if (box.width > 0 && box.height > 0) { // fit whatever font we got into the printer's cell
        cairo_scale(cell->cr, (double)w * PANGO_SCALE / box.width, (double)h * PANGO_SCALE / box.height);
        pango_cairo_show_layout(cell->cr, cell->layout);
    }
    cairo_restore(cell->cr);
    cairo_surface_flush(cell->surface);

    const BYTE *gray = cairo_image_surface_get_data(cell->surface);
    int stride = cairo_image_surface_get_stride(cell->surface);
    memset(cell->bits, 0, sizeof cell->bits);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (gray[y * stride + x] > 110) cell->bits[y * GLYPH_STRIDE + (x >> 3)] |= 0x80 >> (x & 7);
    return cell->bits;
}

static void CloseGlyphCell(GlyphCell *cell) {
    g_object_unref(cell->layout);
    cairo_destroy(cell->cr);
    cairo_surface_destroy(cell->surface);
    free(cell);
}

static char *g_iniPath;
static int g_lockFile = -1;

static BOOL OpenSettings(const char *path) {
    if (path) g_iniPath = g_strdup(path);
    else {
        char *dir = g_build_filename(g_get_user_config_dir(), "virtual-bill", NULL);
        g_mkdir_with_parents(dir, 0700);
        g_iniPath = g_build_filename(dir, "profiles.ini", NULL);
        g_free(dir);
    }
    char *lock = g_strconcat(g_iniPath, ".lock", NULL);
    g_lockFile = open(lock, O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    g_free(lock);
    return g_lockFile >= 0;
}

static void ReadSetting(const WCHAR *section, const WCHAR *key, const WCHAR *fallback, WCHAR *out, int chars) {
    GKeyFile *file = g_key_file_new();
    char *s = ToUtf8(section), *k = ToUtf8(key), *value = NULL;
    if (g_key_file_load_from_file(file, g_iniPath, 0, NULL)) value = g_key_file_get_string(file, s, k, NULL);
    if (value) FromUtf8(value, out, chars);
    else swprintf(out, chars, L"%ls", fallback);
    g_free(value); g_free(k); g_free(s);
    g_key_file_free(file);
}

static BOOL WriteSetting(const WCHAR *section, const WCHAR *key, const WCHAR *value) {
    GKeyFile *file = g_key_file_new();
    GError *error = NULL;
    char *s = ToUtf8(section), *k = key ? ToUtf8(key) : NULL, *v = value ? ToUtf8(value) : NULL;
    BOOL ok = g_key_file_load_from_file(file, g_iniPath, G_KEY_FILE_KEEP_COMMENTS, &error) ||
              g_error_matches(error, G_FILE_ERROR, G_FILE_ERROR_NOENT); // never overwrite a file we could not read
    g_clear_error(&error);
    if (ok) {
        if (!k) g_key_file_remove_group(file, s, NULL);
        else if (v) g_key_file_set_string(file, s, k, v);
        else g_key_file_remove_key(file, s, k, NULL);
        ok = g_key_file_save_to_file(file, g_iniPath, NULL);
    }
    g_free(v); g_free(k); g_free(s);
    g_key_file_free(file);
    return ok;
}

static void LockSettings(void) { flock(g_lockFile, LOCK_EX); }
static void UnlockSettings(void) { flock(g_lockFile, LOCK_UN); }

static FILE *OpenDataFile(const char *name, int slot, const char *mode) {
    if (!g_iniPath) return NULL;
    char *dir = g_path_get_dirname(g_iniPath), *path = g_strdup_printf("%s/%s-%d.bin", dir, name, slot);
    FILE *f = fopen(path, mode);
    g_free(path); g_free(dir);
    return f;
}

static char *PicturePath(const WCHAR *folder) {
    const char *pictures = g_get_user_special_dir(G_USER_DIRECTORY_PICTURES);
    char *utf8 = ToUtf8(folder), *home = g_build_filename(g_get_home_dir(), "Pictures", NULL);
    WCHAR base[PATH_CHARS];
    ReadSetting(L"app", L"folder", L"", base, PATH_CHARS);
    char *chosen = ToUtf8(base);
    char *dir = base[0] ? g_build_filename(chosen, utf8, NULL)
                        : g_build_filename(pictures ? pictures : home, "Virtual Bill", utf8, NULL);
    g_free(chosen);
    g_mkdir_with_parents(dir, 0755);
    g_free(home); g_free(utf8);
    return dir;
}

static FILE *CreatePicture(const WCHAR *folder, const WCHAR *file) {
    char *dir = PicturePath(folder), *name = ToUtf8(file), *path = g_build_filename(dir, name, NULL);
    FILE *f = fopen(path, "wb");
    g_free(path); g_free(name); g_free(dir);
    return f;
}

static void ShowPictures(const WCHAR *folder) {
    char *dir = PicturePath(folder), *uri = g_filename_to_uri(dir, NULL, NULL);
    if (uri) g_app_info_launch_default_for_uri(uri, NULL, NULL);
    g_free(uri); g_free(dir);
}

static BOOL SocketPair(SOCKET pair[2]) {
    return !socketpair(AF_UNIX, SOCK_STREAM, 0, pair) && !fcntl(pair[0], F_SETFL, O_NONBLOCK);
}

// CUPS sends jobs as the user "lp".
static BOOL IsDriverConnection(const struct sockaddr_in *peer, const struct sockaddr_in *local) {
    char line[256];
    struct passwd *lp = getpwnam("lp");
    FILE *f = fopen("/proc/net/tcp", "r");
    BOOL found = FALSE;
    while (f && lp && fgets(line, sizeof line, f)) {
        unsigned fromIp, fromPort, toIp, toPort, uid;
        if (sscanf(line, " %*d: %x:%x %x:%x %*x %*x:%*x %*x:%*x %*x %u", &fromIp, &fromPort, &toIp, &toPort, &uid) == 5)
            found |= uid == lp->pw_uid && fromIp == peer->sin_addr.s_addr && fromPort == ntohs(peer->sin_port) &&
                     toIp == local->sin_addr.s_addr && toPort == ntohs(local->sin_port);
    }
    if (f) fclose(f);
    return found;
}

static BOOL HasUsbDriver(void) {
    return !access("/usr/sbin/usbip", X_OK) || !access("/usr/bin/usbip", X_OK) || !access("/sbin/usbip", X_OK);
}

static BOOL AttachUsb(int port, const char *busId) { // the kernel only lets root plug it in
    char *script = g_strdup_printf("modprobe vhci-hcd && exec usbip --tcp-port %d attach -r 127.0.0.1 -b %s", port, busId);
    char *argv[] = {"pkexec", "sh", "-c", script, NULL};
    int status = 1;
    BOOL ok = g_spawn_sync(NULL, geteuid() ? argv : argv + 1, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL, &status, NULL);
    g_free(script);
    return ok && !status;
}

static void OpenLink(const char *url) { g_app_info_launch_default_for_uri(url, NULL, NULL); }
