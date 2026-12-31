// virtual-bill        open every saved printer
// virtual-bill <n>    open printer n only
#include "core/app.c"

#define APP_ID "io.github.illya1123.VirtualBill.p%d" // one application per profile

static GtkApplication *g_app;
static GtkWidget *g_window, *g_area, *g_clearButton, *g_menuButton;
static guint g_paperTimer;
static double g_dragY;

static BOOL IsProfileOpen(int slot) {
    char id[64];
    gboolean owned = FALSE;
    GDBusConnection *bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
    if (slot == g_profile.slot) owned = TRUE;
    else if (bus) {
        snprintf(id, sizeof id, APP_ID, slot);
        GVariant *reply = g_dbus_connection_call_sync(bus, "org.freedesktop.DBus", "/org/freedesktop/DBus",
            "org.freedesktop.DBus", "NameHasOwner", g_variant_new("(s)", id), G_VARIANT_TYPE("(b)"), 0, 1000, NULL, NULL);
        if (reply) {
            g_variant_get(reply, "(b)", &owned);
            g_variant_unref(reply);
        }
    }
    if (bus) g_object_unref(bus);
    return owned;
}

// GApplication hands over to the running instance if there is one.
static BOOL OpenProfile(int slot) {
    char number[12], *exe = g_file_read_link("/proc/self/exe", NULL);
    snprintf(number, sizeof number, "%d", slot);
    char *argv[] = {exe, number, NULL};
    BOOL ok = exe && g_spawn_async(NULL, argv, NULL, 0, NULL, NULL, NULL, NULL);
    g_free(exe);
    return ok;
}

static int RunMessage(GtkMessageType type, GtkButtonsType buttons, const WCHAR *text) {
    char *utf8 = ToUtf8(text);
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(g_window), GTK_DIALOG_MODAL, type, buttons, "%s", utf8);
    gtk_dialog_set_default_response(GTK_DIALOG(d), buttons == GTK_BUTTONS_YES_NO ? GTK_RESPONSE_NO : GTK_RESPONSE_CLOSE);
    int answer = gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
    g_free(utf8);
    return answer;
}

static BOOL Confirm(const WCHAR *question) {
    return RunMessage(GTK_MESSAGE_WARNING, GTK_BUTTONS_YES_NO, question) == GTK_RESPONSE_YES;
}
static BOOL PickFolder(const WCHAR *title, WCHAR out[PATH_CHARS]) {
    char *utf8 = ToUtf8(title), *path = NULL;
    GtkFileChooserNative *d = gtk_file_chooser_native_new(utf8, GTK_WINDOW(g_window), GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER, NULL, NULL);
    if (gtk_native_dialog_run(GTK_NATIVE_DIALOG(d)) == GTK_RESPONSE_ACCEPT) path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
    BOOL ok = path && g_utf8_validate(path, -1, NULL) && g_utf8_strlen(path, -1) < PATH_CHARS;
    if (ok) FromUtf8(path, out, PATH_CHARS);
    g_object_unref(d);
    g_free(path); g_free(utf8);
    return ok;
}
static void ShowError(const WCHAR *message) { RunMessage(GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE, message); }
static void CloseApp(void) { gtk_widget_destroy(g_window); }
static void ApplyOnTop(void) { gtk_window_set_keep_above(GTK_WINDOW(g_window), g_onTop); } // Wayland ignores it

static void SetText(GtkWidget *w, void (*set)(GtkWidget *, const char *), const WCHAR *text) {
    char *utf8 = ToUtf8(text);
    set(w, utf8 ? utf8 : "");
    g_free(utf8);
}
static void SetTitle(GtkWidget *w, const char *s) { gtk_window_set_title(GTK_WINDOW(w), s); }
static void SetButton(GtkWidget *w, const char *s) { gtk_button_set_label(GTK_BUTTON(w), s); }
static void SetLabel(GtkWidget *w, const char *s) { gtk_label_set_text(GTK_LABEL(w), s); }
static void SetCaption(GtkWidget *w, const char *s) { // GTK marks the Alt key with _
    char *caption = g_strdelimit(g_strdup(s), "&", '_');
    gtk_label_set_text_with_mnemonic(GTK_LABEL(w), caption);
    g_free(caption);
}
static void AddChoice(GtkWidget *w, const char *s) { gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(w), s); }
static void SetHint(GtkWidget *w, const char *s) { gtk_entry_set_placeholder_text(GTK_ENTRY(w), s); }
static void SetEntry(GtkWidget *w, const char *s) { gtk_entry_set_text(GTK_ENTRY(w), s); }

static void RefreshWindow(void) {
    SetText(g_window, SetTitle, g_profile.name);
    SetText(g_clearButton, SetButton, T(ClearAll));
    gtk_widget_queue_draw(g_area);
}

static BOOL EditProfile(Profile *profile) {
    GtkWidget *d = gtk_dialog_new(), *box = gtk_dialog_get_content_area(GTK_DIALOG(d));
    GtkWidget *nameLabel = gtk_label_new(NULL), *name = gtk_entry_new();
    GtkWidget *portLabel = gtk_label_new(NULL), *port = gtk_entry_new(), *error = gtk_label_new(NULL);
    GtkWidget *paperLabel = gtk_label_new(NULL), *paper = gtk_combo_box_text_new();
    GtkWidget *allowLabel = gtk_label_new(NULL), *allow = gtk_entry_new(), *usb = gtk_check_button_new_with_mnemonic("");
    GtkWidget *items[] = {nameLabel, name, portLabel, port, paperLabel, paper, allowLabel, allow, usb, error};
    WCHAR number[12];
    BOOL saved = FALSE;
    gtk_window_set_transient_for(GTK_WINDOW(d), GTK_WINDOW(g_window));
    gtk_window_set_modal(GTK_WINDOW(d), TRUE);
    SetText(d, SetTitle, ProfileDialogTitle(profile));
    SetText(gtk_dialog_add_button(GTK_DIALOG(d), "", GTK_RESPONSE_CANCEL), SetButton, T(Cancel));
    SetText(gtk_dialog_add_button(GTK_DIALOG(d), "", GTK_RESPONSE_OK), SetButton, T(Save));
    gtk_dialog_set_default_response(GTK_DIALOG(d), GTK_RESPONSE_OK);
    SetText(nameLabel, SetCaption, T(NameLabel));
    SetText(portLabel, SetCaption, T(PortLabel));
    SetText(paperLabel, SetCaption, T(PaperLabel));
    SetText(allowLabel, SetCaption, T(AllowLabel));
    SetText(allow, SetEntry, profile->allow);
    SetText(allow, SetHint, T(AllowHint));
    gtk_entry_set_max_length(GTK_ENTRY(allow), ALLOW_CHARS - 1);
    gtk_entry_set_activates_default(GTK_ENTRY(allow), TRUE);
    SetText(gtk_bin_get_child(GTK_BIN(usb)), SetCaption, T(UsbLabel));
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(usb), profile->usb);
    for (int i = 0; i < (int)ARRAYSIZE(g_paperChoices); i++) {
        SetText(paper, AddChoice, PaperName(g_paperChoices[i]));
        if (g_paperChoices[i] == profile->paper) gtk_combo_box_set_active(GTK_COMBO_BOX(paper), i);
    }
    swprintf(number, 12, L"%d", profile->port);
    SetText(name, SetEntry, profile->name);
    SetText(port, SetEntry, number);
    gtk_entry_set_max_length(GTK_ENTRY(name), NAME_CHARS - 1);
    gtk_entry_set_max_length(GTK_ENTRY(port), 5);
    gtk_entry_set_input_purpose(GTK_ENTRY(port), GTK_INPUT_PURPOSE_DIGITS);
    gtk_entry_set_activates_default(GTK_ENTRY(name), TRUE);
    gtk_entry_set_activates_default(GTK_ENTRY(port), TRUE);
    gtk_label_set_line_wrap(GTK_LABEL(error), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(error), 40);
    gtk_style_context_add_class(gtk_widget_get_style_context(error), "error");
    gtk_container_set_border_width(GTK_CONTAINER(box), 12);
    gtk_box_set_spacing(GTK_BOX(box), 6);
    for (int i = 0; i < (int)ARRAYSIZE(items); i++) {
        if (GTK_IS_LABEL(items[i])) gtk_label_set_xalign(GTK_LABEL(items[i]), 0);
        gtk_box_pack_start(GTK_BOX(box), items[i], FALSE, FALSE, 0);
    }
    for (int i = 0; i < 8; i += 2) gtk_label_set_mnemonic_widget(GTK_LABEL(items[i]), items[i + 1]);
    gtk_widget_show_all(d);
    while (!saved && gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_OK) {
        Profile edited = *profile;
        WCHAR why[200];
        FromUtf8(gtk_entry_get_text(GTK_ENTRY(name)), edited.name, NAME_CHARS);
        edited.port = atoi(gtk_entry_get_text(GTK_ENTRY(port)));
        edited.paper = g_paperChoices[max(0, gtk_combo_box_get_active(GTK_COMBO_BOX(paper)))];
        FromUtf8(gtk_entry_get_text(GTK_ENTRY(allow)), edited.allow, ALLOW_CHARS);
        edited.usb = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(usb));
        if ((saved = SaveProfile(&edited, &g_profile, why, 200))) *profile = edited;
        else SetText(error, SetLabel, why);
    }
    gtk_widget_destroy(d);
    return saved;
}

static void OnMenuItem(GtkWidget *item, gpointer cmd) { (void)item; RunCommand(GPOINTER_TO_INT(cmd)); }

static GtkWidget *AppendItem(GtkWidget *menu, GtkWidget *item, int cmd) {
    g_signal_connect(item, "activate", G_CALLBACK(OnMenuItem), GINT_TO_POINTER(cmd));
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
    return item;
}

static GtkWidget *AddMenuItem(GtkWidget *menu, const WCHAR *text, int cmd) {
    char *utf8 = ToUtf8(text);
    GtkWidget *item = gtk_menu_item_new_with_label(utf8);
    g_free(utf8);
    return AppendItem(menu, item, cmd);
}

static void AddCheckItem(GtkWidget *menu, const WCHAR *text, BOOL on, int cmd) {
    char *utf8 = ToUtf8(text);
    GtkWidget *item = gtk_check_menu_item_new_with_label(utf8);
    g_free(utf8);
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(item), on); // emits "activate", so before connecting it
    AppendItem(menu, item, cmd);
}

static void ShowMenu(void) {
    static GtkWidget *menu;
    Profile p;
    int count = 0;
    if (menu) gtk_widget_destroy(menu);
    menu = gtk_menu_new();
    gtk_menu_attach_to_widget(GTK_MENU(menu), g_menuButton, NULL);
    g_signal_connect(menu, "destroy", G_CALLBACK(gtk_widget_destroyed), &menu);
    for (int slot = 1; slot <= MAX_PROFILES; slot++) {
        if (!LoadProfile(slot, &p)) continue;
        WCHAR s[NAME_CHARS + 60], port[24];
        BOOL open = IsProfileOpen(slot);
        swprintf(port, 24, T(PortNumber), p.port);
        swprintf(s, ARRAYSIZE(s), L"%ls   %ls%ls", p.name, port, open ? L"" : T(Closed));
        AddCheckItem(menu, s, open, CMD_OPEN + slot);
        count++;
    }
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
    AddMenuItem(menu, T(MenuClone), CMD_CLONE);
    AddMenuItem(menu, T(MenuSettings), CMD_EDIT);
    gtk_widget_set_sensitive(AddMenuItem(menu, T(MenuDelete), CMD_DELETE), count > 1);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
    AddMenuItem(menu, T(MenuSave), CMD_SAVE);
    AddCheckItem(menu, T(MenuAutoSave), g_autoSave, CMD_AUTOSAVE);
    AddMenuItem(menu, T(MenuFolder), CMD_FOLDER);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
    AddCheckItem(menu, T(MenuOnTop), g_onTop, CMD_ONTOP);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
    for (int i = 0; i < LANGUAGE_COUNT; i++) AddCheckItem(menu, g_languages[i].name, i == g_language, CMD_LANGUAGE + i);
    gtk_widget_show_all(menu);
    gtk_menu_popup_at_widget(GTK_MENU(menu), g_menuButton, GDK_GRAVITY_SOUTH_EAST, GDK_GRAVITY_NORTH_EAST, NULL);
}

static gboolean OnPaperTimer(gpointer data) {
    (void)data;
    BOOL more = StepPaper();
    gtk_widget_queue_draw(g_area);
    if (!more) g_paperTimer = 0;
    return more;
}

static gboolean OnPaperIdle(gpointer data) {
    (void)data;
    __atomic_store_n(&g_paperPending, 0, __ATOMIC_RELEASE);
    if (g_window && !g_paperTimer) g_paperTimer = g_timeout_add(16, OnPaperTimer, NULL);
    return G_SOURCE_REMOVE;
}
static void OnPaper(void) { g_idle_add(OnPaperIdle, NULL); }

static gboolean OnStatusTimer(gpointer data) {
    (void)data;
    if (UpdateStatus()) RefreshWindow();
    return G_SOURCE_CONTINUE;
}

static gboolean OnDraw(GtkWidget *w, cairo_t *cr, gpointer data) {
    (void)data;
    Canvas c = {cr};
    g_viewWidth = gtk_widget_get_allocated_width(w);
    g_viewHeight = gtk_widget_get_allocated_height(w);
    ClampScroll();
    DrawScreen(&c);
    return TRUE;
}

static gboolean OnKey(GtkWidget *w, GdkEventKey *e, gpointer data) {
    (void)w; (void)data;
    int page = SlotY() - Scale(BAR);
    switch (e->keyval) {
    case GDK_KEY_Up: ScrollBy(60); break;
    case GDK_KEY_Down: ScrollBy(-60); break;
    case GDK_KEY_Page_Up: ScrollBy(page); break;
    case GDK_KEY_Page_Down: ScrollBy(-page); break;
    case GDK_KEY_Home: ScrollBy(INT_MAX / 2); break;
    case GDK_KEY_End: ScrollBy(-g_scroll); break;
    default: return FALSE;
    }
    gtk_widget_queue_draw(g_area);
    return TRUE;
}

static gboolean OnPointer(GtkWidget *w, GdkEvent *e, gpointer data) {
    (void)data;
    if (e->type == GDK_BUTTON_PRESS) g_dragY = e->button.y;
    else if (e->type == GDK_MOTION_NOTIFY) {
        ScrollBy((int)e->motion.y - (int)g_dragY);
        g_dragY = e->motion.y;
    } else if (e->type == GDK_SCROLL) {
        double dx, dy;
        if (!gdk_event_get_scroll_deltas(e, &dx, &dy))
            dy = e->scroll.direction == GDK_SCROLL_UP ? -1 : e->scroll.direction == GDK_SCROLL_DOWN ? 1 : 0;
        ScrollBy((int)(-90 * dy));
    }
    gtk_widget_queue_draw(w);
    return TRUE;
}

static gboolean OnWindowState(GtkWidget *w, GdkEventWindowState *e, gpointer data) {
    (void)data;
    if (e->new_window_state & GDK_WINDOW_STATE_MAXIMIZED) gtk_window_unmaximize(GTK_WINDOW(w));
    if (e->new_window_state & GDK_WINDOW_STATE_FULLSCREEN) gtk_window_unfullscreen(GTK_WINDOW(w));
    return FALSE;
}

static void OnClear(void) { ClearBills(); gtk_widget_queue_draw(g_area); }

static GtkWidget *AddBarButton(GtkWidget *overlay, const char *text, int width, int right, GCallback clicked) {
    GtkWidget *b = gtk_button_new_with_label(text);
    gtk_widget_set_name(b, "bar");
    gtk_widget_set_size_request(b, width, 30);
    gtk_widget_set_halign(b, GTK_ALIGN_END);
    gtk_widget_set_valign(b, GTK_ALIGN_START);
    gtk_widget_set_margin_end(b, right);
    gtk_widget_set_margin_top(b, 8);
    g_signal_connect(b, "clicked", clicked, NULL);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), b);
    return b;
}

static void OnActivate(GtkApplication *app, gpointer data) {
    (void)data;
    if (g_window) { gtk_window_present(GTK_WINDOW(g_window)); return; }
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css,
        "#bar { background: #00897b; color: white; border: none; border-radius: 2px; box-shadow: none; text-shadow: none;"
        " padding: 0 6px; min-width: 0; min-height: 0; font-size: 13px; }"
        "#bar:hover, #bar:focus, #bar:active { background: #004d40; }", -1, NULL);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(css),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);
    g_window = gtk_application_window_new(app);
    g_signal_connect(g_window, "destroy", G_CALLBACK(gtk_widget_destroyed), &g_window);
    g_signal_connect(g_window, "key-press-event", G_CALLBACK(OnKey), NULL);
    g_signal_connect(g_window, "window-state-event", G_CALLBACK(OnWindowState), NULL);
    GdkDisplay *display = gdk_display_get_default();
    int most = 640; // height that fits the tallest monitor
    for (int i = 0; i < gdk_display_get_n_monitors(display); i++) {
        GdkRectangle work;
        gdk_monitor_get_workarea(gdk_display_get_monitor(display, i), &work);
        most = max(most, work.height - 40); // 40 for the title bar
    }
    int height = min(860, most);
    GdkGeometry shape = {.min_width = 320, .min_height = 640, .max_width = most / 2, .max_height = most,
                         .min_aspect = 0.5, .max_aspect = 0.5}; // like a phone
    gtk_window_set_geometry_hints(GTK_WINDOW(g_window), NULL, &shape, GDK_HINT_MIN_SIZE | GDK_HINT_MAX_SIZE | GDK_HINT_ASPECT);
    gtk_window_set_default_size(GTK_WINDOW(g_window), height / 2, height);
    GtkWidget *overlay = gtk_overlay_new();
    g_area = gtk_drawing_area_new();
    gtk_widget_set_size_request(g_area, 320, 640);
    gtk_widget_add_events(g_area, GDK_BUTTON_PRESS_MASK | GDK_BUTTON1_MOTION_MASK | GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK);
    g_signal_connect(g_area, "draw", G_CALLBACK(OnDraw), NULL);
    g_signal_connect(g_area, "button-press-event", G_CALLBACK(OnPointer), NULL);
    g_signal_connect(g_area, "motion-notify-event", G_CALLBACK(OnPointer), NULL);
    g_signal_connect(g_area, "scroll-event", G_CALLBACK(OnPointer), NULL);
    gtk_container_add(GTK_CONTAINER(g_window), overlay);
    gtk_container_add(GTK_CONTAINER(overlay), g_area);
    g_clearButton = AddBarButton(overlay, "", 72, 52, G_CALLBACK(OnClear));
    g_menuButton = AddBarButton(overlay, "⋮", 32, 12, G_CALLBACK(ShowMenu));
    atk_object_set_name(gtk_widget_get_accessible(g_menuButton), "Menu");

    g_serverError = StartServer(g_profile.port);
    UseProfileUsb();
    g_onPaper = OnPaper;
    UpdateStatus();
    RefreshWindow();
    g_timeout_add_seconds(1, OnStatusTimer, NULL);
    LoadOnTop();
    ApplyOnTop();
    gtk_widget_show_all(g_window);
}

int main(int argc, char **argv) {
    int slot = argc > 1 ? atoi(argv[1]) : 0;
    char id[64];
    if (!OpenSettings(NULL)) {
        fprintf(stderr, "virtual-bill: cannot create the settings file\n");
        return 1;
    }
    LoadLanguage();
    if (!slot) slot = OpenSavedProfiles();
    if (slot < 1 || slot > MAX_PROFILES || !LoadProfile(slot, &g_profile)) return 0;
    snprintf(id, sizeof id, APP_ID, slot);
    g_app = gtk_application_new(id, 0);
    g_signal_connect(g_app, "activate", G_CALLBACK(OnActivate), NULL);
    int status = g_application_run(G_APPLICATION(g_app), 1, argv);
    if (g_autoSave) SaveBills();
    g_object_unref(g_app);
    return status;
}
