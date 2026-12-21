/* Window layout tests (needs a display and the vendor package for the live part).
 *
 *   cc -o /tmp/test-ui linux/test-ui.c linux/images.c linux/ui.c linux/media.c linux/slideshow.c \
 *      $(pkg-config --cflags --libs gtk+-3.0) -ldl -lm
 *   /tmp/test-ui                       # scale computation for simulated screens
 *   MINITELA_UI_SCALE=1.25 /tmp/test-ui --live out.png
 *
 * The live part loads /usr/share/minitela/ui/interface.glade exactly like the vendor
 * program and checks that every vendor control survives the new layout, that sizes
 * follow the scale and that the window fits the screen. No device access. */
#include "minitela.h"
#include <math.h>
#include <string.h>
#include <glib/gstdio.h>

static void test_compute(void) {
    struct { int px, mm, aw, ah; double forced, expected; const char *name; } cases[] = {
        {1920, 340, 1920, 1054, 0, 1.50, "notebook 15,6\" Full HD (143 dpi)"},
        {1366, 344, 1366, 736, 0, 1.05, "notebook 1366x768 (101 dpi)"},
        {1920, 527, 1920, 1040, 0, 1.00, "monitor 24\" Full HD (92 dpi)"},
        {2560, 597, 2560, 1400, 0, 1.15, "monitor 27\" QHD (109 dpi)"},
        {3840, 340, 3840, 2120, 0, 3.00, "notebook 4K (287 dpi), maximum 3"},
        {1280, 300, 1280, 690, 0, 1.00, "1280x720 (108 dpi)"},
        {1024, 270, 1024, 740, 0, 0.80, "1024x768: shrinks to fit"},
        {800, 200, 800, 560, 0, 0.75, "800x600: minimum 0.75 (below 1024x768: scrolls)"},
        {1920, 0, 1920, 1054, 0, 1.00, "unknown physical size"},
        {1920, 340, 1920, 1054, 1.25, 1.25, "MINITELA_UI_SCALE=1.25"},
        {1920, 340, 1920, 1054, 9, 1.50, "invalid forced value ignored"},
    };
    for (guint i = 0; i < G_N_ELEMENTS(cases); i++) {
        double k = minitela_ui_scale_compute(cases[i].px, cases[i].mm, cases[i].aw, cases[i].ah, cases[i].forced);
        if (fabs(k - cases[i].expected) > 0.001)
            g_error("%s: escala %.2f, esperado %.2f", cases[i].name, k, cases[i].expected);
        /* The resulting window always fits the work area (natural size 1153 x 582 at 1x). */
        if (cases[i].forced == 0 && k > 0.75) {
            g_assert_cmpfloat(1153 * k, <=, cases[i].aw);
            g_assert_cmpfloat(582 * k, <=, cases[i].ah);
        }
        g_print("ok  %-44s escala %.2f\n", cases[i].name, k);
    }
}

static GtkBuilder *builder;

static GtkWidget *widget(const char *id) {
    GObject *object = gtk_builder_get_object(builder, id);
    if (!GTK_IS_WIDGET(object)) g_error("controle %s ausente", id);
    return GTK_WIDGET(object);
}

static void assert_inside(GtkWidget *window, const char *id) {
    GtkWidget *child = widget(id);
    g_assert_true(gtk_widget_is_ancestor(child, window));
}

static gboolean pump(gpointer data) {
    (void)data;
    gtk_main_quit();
    return G_SOURCE_REMOVE;
}

static void wait_ms(int ms) {
    g_timeout_add(ms, pump, NULL);
    gtk_main();
}

static int label_font_size(GtkWidget *label) {
    PangoAttrList *list = gtk_label_get_attributes(GTK_LABEL(label));
    if (!list) return 0;
    int size = 0;
    GSList *attributes = pango_attr_list_get_attributes(list);
    for (GSList *p = attributes; p; p = p->next) {
        PangoAttribute *attribute = p->data;
        if (attribute->klass->type == PANGO_ATTR_FONT_DESC)
            size = pango_font_description_get_size(((PangoAttrFontDesc *)attribute)->desc);
        pango_attribute_destroy(attribute);
    }
    g_slist_free(attributes);
    return size;
}

static GtkWidget *find_label(GtkWidget *root, const char *text) {
    if (GTK_IS_LABEL(root) && !g_strcmp0(gtk_label_get_text(GTK_LABEL(root)), text)) return root;
    if (!GTK_IS_CONTAINER(root)) return NULL;
    GList *children = gtk_container_get_children(GTK_CONTAINER(root));
    GtkWidget *found = NULL;
    for (GList *p = children; p && !found; p = p->next) found = find_label(p->data, text);
    g_list_free(children);
    return found;
}

static void test_live(const char *screenshot) {
    GError *error = NULL;
    g_assert_true(g_chdir("/usr/share/minitela/ui") == 0);
    builder = gtk_builder_new();
    if (!gtk_builder_add_from_file(builder, "/usr/share/minitela/ui/interface.glade", &error))
        g_error("glade: %s", error->message);
    GtkWidget *window = widget("minitela");        /* builds the new layout */
    double k = minitela_ui_scale();

    /* every vendor control is still there, inside the main window */
    const char *ids[] = {"whatsapp_event_box", "task_event_box", "system_event_box", "weather_event_box",
                         "gif_event_box", "image_event_box", "checkbutton1", "checkbutton2", "checkbutton3",
                         "checkbutton4", "checkbutton5", "checkbutton6", "auto_rotate_switch", "doubts_about_use",
                         "menu_stack", "choose_image_button", "next_image", "last_image", "auto_rotate_img",
                         "choose_gifs_button", "brightness_scale", "image", "gif"};
    for (guint i = 0; i < G_N_ELEMENTS(ids); i++) assert_inside(window, ids[i]);
    g_assert_nonnull(minitela_ui_panel(builder, "gifs"));
    g_assert_nonnull(minitela_ui_panel(builder, "imagens"));
    g_assert_nonnull(minitela_ui_panel(builder, "video"));
    g_assert_nonnull(minitela_ui_page_preview(builder, "mt_video"));
    g_assert_true(gtk_window_get_resizable(GTK_WINDOW(window)));

    /* sizes follow the scale: vendor menu rows were 270 px wide */
    int width, height;
    gtk_widget_get_size_request(widget("whatsapp_menu"), &width, &height);
    g_assert_cmpint(width, ==, (int)lround(270 * k));
    GtkWidget *videos = find_label(window, "Vídeos");
    g_assert_nonnull(videos);
    g_assert_cmpint(label_font_size(videos), ==, (int)lround(12 * PANGO_SCALE * k));

    gtk_widget_show_all(window);
    wait_ms(900);
    /* every page of the stack, including the new Vídeos page */
    const char *pages[] = {"page0", "page7", "page2", "page3", "page4", "page5", "mt_video"};
    for (guint i = 0; i < G_N_ELEMENTS(pages); i++) {
        gtk_stack_set_visible_child_name(GTK_STACK(widget("menu_stack")), pages[i]);
        wait_ms(80);
        GtkRequisition minimum, natural;
        gtk_widget_get_preferred_size(gtk_bin_get_child(GTK_BIN(window)), &minimum, &natural);
        g_assert_cmpint(natural.width, <=, (int)ceil(1180 * k));
        g_assert_cmpint(natural.height, <=, (int)ceil(610 * k));
    }
    gtk_stack_set_visible_child_name(GTK_STACK(widget("menu_stack")), "page5");
    wait_ms(600);
    GdkWindow *surface = gtk_widget_get_window(window);
    GdkMonitor *monitor = gdk_display_get_monitor_at_window(gdk_display_get_default(), surface);
    GdkRectangle area;
    gdk_monitor_get_workarea(monitor, &area);
    int window_width = gdk_window_get_width(surface), window_height = gdk_window_get_height(surface);
    g_print("ok  escala %.2f: janela %dx%d, área útil %dx%d\n", k, window_width, window_height, area.width, area.height);
    g_assert_cmpint(window_width, <=, area.width);
    g_assert_cmpint(window_height, <=, area.height);
    if (screenshot) {
        GdkPixbuf *shot = gdk_pixbuf_get_from_window(surface, 0, 0, window_width, window_height);
        if (shot) {
            gdk_pixbuf_save(shot, screenshot, "png", NULL, NULL);
            g_object_unref(shot);
        }
    }
    gtk_widget_destroy(window);
}

int main(int argc, char **argv) {
    gboolean live = argc > 1 && !strcmp(argv[1], "--live");
    if (!live) {
        test_compute();
        return 0;
    }
    gtk_init(&argc, &argv);
    test_live(argc > 2 ? argv[2] : NULL);
    return 0;
}
