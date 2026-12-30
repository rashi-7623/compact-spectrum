#include <gtk/gtk.h>
#include "../meter_core.h"
#include "fft.h"
#include "audio.h"

static GtkWidget *window, *canvas, *menu;
static cairo_surface_t *image;
static const int palettes[] = {0, 1, 2, 5, 6, 3};
static const char *names[] = {"Level", "Ice", "Fire", "Ember", "RGB", "Mono"};
static int palette;

static void preferences(gboolean save) {
    char *dir = g_build_filename(g_get_user_config_dir(), "compact-spectrum", NULL);
    char *file = g_build_filename(dir, "settings.ini", NULL);
    GKeyFile *settings = g_key_file_new();
    int view = mode;
    int *values[] = {&view, &palette, &opt.meters, &display.live, &opt.grid, &opt.light, &hold};
    const char *keys[] = {"view", "palette", "levels", "live", "grid", "light", "peaks"};
    if (save) {
        g_mkdir_with_parents(dir, 0700);
        for (size_t i = 0; i < G_N_ELEMENTS(keys); i++)
            g_key_file_set_integer(settings, "display", keys[i], *values[i]);
        if (!g_key_file_save_to_file(settings, file, NULL)) g_warning("Cannot save preferences");
    } else if (g_key_file_load_from_file(settings, file, G_KEY_FILE_NONE, NULL)) {
        for (size_t i = 0; i < G_N_ELEMENTS(keys); i++) {
            if (!g_key_file_has_key(settings, "display", keys[i], NULL)) continue;
            int v = g_key_file_get_integer(settings, "display", keys[i], NULL);
            if (v >= 0 && v < (i == 0 ? MODE_COUNT : i == 1 ? (int)G_N_ELEMENTS(names) : 2)) *values[i] = v;
        }
        if (view != LEVELS) mode = view;
    }
    g_key_file_unref(settings);
    g_free(file);
    g_free(dir);
}

static void label(cairo_t *cr, Caption *a) {
    cairo_set_font_size(cr, a->small ? 11 : 13);
    cairo_text_extents_t metrics;
    cairo_text_extents(cr, a->text, &metrics);
    double x = a->x - (a->align == CENTER_TEXT ? metrics.x_advance * .5
                       : a->align == END_TEXT  ? metrics.x_advance
                                               : 0);
    cairo_set_source_rgb(cr, (a->color & 255) / 255., ((a->color >> 8) & 255) / 255.,
                         ((a->color >> 16) & 255) / 255.);
    cairo_move_to(cr, round(x), a->y + (a->small ? 10 : 12));
    cairo_show_text(cr, a->text);
}
static gboolean draw(GtkWidget *widget, cairo_t *cr, gpointer data) {
    int w = gtk_widget_get_allocated_width(widget), h = gtk_widget_get_allocated_height(widget);
    if (w < 120 || h < 64) return FALSE;
    if (!image || w != cairo_image_surface_get_width(image) || h != cairo_image_surface_get_height(image)) {
        if (image) cairo_surface_destroy(image);
        image = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
    }
    if (cairo_surface_status(image) != CAIRO_STATUS_SUCCESS) return FALSE;
    updateTrace();
    frameTime = g_get_monotonic_time() / 1000.;
    rate = monitor && pa_stream_get_state(monitor) == PA_STREAM_READY ? SAMPLE_RATE : 0;
    cairo_surface_flush(image);
    plot = (Plot){.data = (uint32_t *)cairo_image_surface_get_data(image),
                  .stride = cairo_image_surface_get_stride(image) / 4,
                  .right = w,
                  .bottom = h};
    plotBox(0, 0, w, h, opt.light ? 0xf9f9f9 : 0x0a0a0a);
    int end = w - (opt.meters ? 34 : 0);
    plot.right = end;
    uint32_t grid = opt.light ? 0xdddddd : 0x242424;
    if (mode == SPECTRUM)
        drawSpectrum(6, 6, end - 12, h - 12, db, N / 2, grid);
    else
        otherView(mode, 6, 6, end - 12, h - 12, db, N / 2, grid);
    resetGraph = 0;
    if (opt.meters) {
        plot.right = w;
        otherView(LEVELS, end + 2, 6, 30, h - 12, db, N / 2, grid);
    }
    if (!rate)
        caption(12, 10, 0, WHITE, "Waiting for desktop audio service...", START_TEXT);
    else if (paused)
        caption(12, 10, 0, WHITE, "Frozen", START_TEXT);
    cairo_surface_mark_dirty(image);
    cairo_set_source_surface(cr, image, 0, 0);
    cairo_paint(cr);
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
    for (int i = 0; i < plot.captions; i++)
        label(cr, &plot.labels[i]);
    return FALSE;
}
static gboolean tick(GtkWidget *widget, GdkFrameClock *clock, gpointer data) {
    if (!paused && (dirty || lastPacket || !rate)) gtk_widget_queue_draw(widget);
    return G_SOURCE_CONTINUE;
}

static void command(int key) {
    if (key >= '1' && key <= '7' && key != '5') {
        mode = (MeterMode)(key - '1');
        resetGraph = dirty = 1;
    } else
        switch (key) {
        case '5':
            opt.meters = !opt.meters;
            break;
        case 'g':
            opt.grid = !opt.grid;
            break;
        case 'h':
            hold = !hold;
            break;
        case 'l':
            display.live = !display.live;
            break;
        case 't':
            opt.light = !opt.light;
            break;
        case 'c':
            palette = (palette + 1) % G_N_ELEMENTS(names);
            mapPalette(palettes[palette]);
            break;
        case ' ':
            paused = !paused;
            break;
        default:
            return;
        }
    gtk_widget_queue_draw(canvas);
}
static void activated(GtkWidget *item, gpointer key) { command(GPOINTER_TO_INT(key)); }
static void item(const char *name, int key, int checked) {
    GtkWidget *entry =
        checked < 0 ? gtk_menu_item_new_with_label(name) : gtk_check_menu_item_new_with_label(name);
    if (checked >= 0) gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(entry), checked);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), entry);
    g_signal_connect(entry, "activate", G_CALLBACK(activated), GINT_TO_POINTER(key));
}
static void closed(GtkWidget *m, gpointer data) {
    expanded = 0;
    gtk_widget_queue_draw(canvas);
}
static void controls(GdkEvent *event) {
    if (menu) gtk_widget_destroy(menu);
    menu = gtk_menu_new();
    gtk_menu_attach_to_widget(GTK_MENU(menu), canvas, NULL);
    char title[64];
    for (int i = 0; i < MODE_COUNT; i++) {
        if (i == LEVELS) continue;
        snprintf(title, sizeof title, "%d   %s", i + 1, modes[i]);
        item(title, i + '1', (int)mode == i);
    }
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
    item("5   RMS and peak", '5', opt.meters);
    item("L   Live scale", 'l', display.live);
    item("G   Grid", 'g', opt.grid);
    item("H   Spectrum peaks", 'h', hold);
    item("T   Light theme", 't', opt.light);
    snprintf(title, sizeof title, "C   Palette: %s", names[palette]);
    item(title, 'c', -1);
    item(paused ? "Space   Resume" : "Space   Freeze", ' ', -1);
    expanded = 1;
    gtk_widget_queue_draw(canvas);
    g_signal_connect(menu, "deactivate", G_CALLBACK(closed), NULL);
    gtk_widget_show_all(menu);
    if (event->type == GDK_BUTTON_PRESS)
        gtk_menu_popup_at_pointer(GTK_MENU(menu), event);
    else
        gtk_menu_popup_at_widget(GTK_MENU(menu), canvas, GDK_GRAVITY_CENTER, GDK_GRAVITY_CENTER, event);
}
static gboolean click(GtkWidget *widget, GdkEventButton *event, gpointer data) {
    if (event->type != GDK_BUTTON_PRESS || (event->button != 1 && event->button != 3)) return FALSE;
    controls((GdkEvent *)event);
    return TRUE;
}
static gboolean keypress(GtkWidget *widget, GdkEventKey *event, gpointer data) {
    guint key = gdk_keyval_to_lower(event->keyval);
    if (key == GDK_KEY_Tab || key == 's')
        controls((GdkEvent *)event);
    else if (key == 'q')
        gtk_window_close(GTK_WINDOW(window));
    else
        command(key);
    return TRUE;
}
int main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    opt = defaults;
    style = automatic;
    preferences(FALSE);
    mapPalette(palettes[palette]);
    traceFrames = N;
    trace = samples;
    displayRate = SAMPLE_RATE;
    window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(window), "Compact Spectrum");
    gtk_window_set_icon_name(GTK_WINDOW(window), "compact-spectrum");
    gtk_window_set_default_size(GTK_WINDOW(window), opt.width, opt.height);
    canvas = gtk_drawing_area_new();
    gtk_widget_set_size_request(canvas, 300, 108);
    gtk_container_add(GTK_CONTAINER(window), canvas);
    gtk_widget_add_events(canvas, GDK_BUTTON_PRESS_MASK);
    g_signal_connect(canvas, "draw", G_CALLBACK(draw), NULL);
    g_signal_connect(canvas, "button-press-event", G_CALLBACK(click), NULL);
    g_signal_connect(window, "key-press-event", G_CALLBACK(keypress), NULL);
    g_signal_connect(window, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    gtk_widget_add_tick_callback(canvas, tick, NULL, NULL);
    loop = pa_glib_mainloop_new(NULL);
    reconnect(NULL);
    g_timeout_add_seconds(2, reconnect, NULL);
    gtk_widget_show_all(window);
    gtk_main();
    preferences(TRUE);
    disconnectAudio();
    pa_glib_mainloop_free(loop);
    if (image) cairo_surface_destroy(image);
    return 0;
}
