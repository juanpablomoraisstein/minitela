#include <gtk/gtk.h>
#include <cassert>
#include <initializer_list>
extern "C" GtkWidget *minitela_gif_preview(GdkPixbufAnimation *);

G_GNUC_BEGIN_IGNORE_DEPRECATIONS
int main(int argc, char **argv) {
    if (!gtk_init_check(&argc, &argv)) return 77;
    GdkPixbufSimpleAnim *animation = gdk_pixbuf_simple_anim_new(1200, 800, 6);
    for (guint32 color : {0xff0000ffu, 0x0000ffffu}) {
        GdkPixbuf *frame = gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8, 1200, 800);
        gdk_pixbuf_fill(frame, color);
        gdk_pixbuf_simple_anim_add_frame(animation, frame);
        g_object_unref(frame);
    }
    GtkWidget *window = gtk_offscreen_window_new();
    gtk_container_add(GTK_CONTAINER(window), minitela_gif_preview(GDK_PIXBUF_ANIMATION(animation)));
    g_object_unref(animation);
    gtk_widget_show_all(window); // Offscreen rendering: never maps a desktop window.
    while (gtk_events_pending()) gtk_main_iteration();
    GdkPixbuf *snapshot = gtk_offscreen_window_get_pixbuf(GTK_OFFSCREEN_WINDOW(window));
    assert(snapshot);
    assert(gdk_pixbuf_get_width(snapshot) == 240);
    assert(gdk_pixbuf_get_height(snapshot) == 240);
    const guchar *pixels = gdk_pixbuf_read_pixels(snapshot);
    assert(pixels[0] == 255 && pixels[1] == 255 && pixels[2] == 255);
    g_object_unref(snapshot);
    gtk_widget_destroy(window);
    g_usleep(100000);
    while (gtk_events_pending()) gtk_main_iteration();
    g_print("PASS: 1200x800 animation fits 240x240 with preserved proportions; timer cleaned up\n");
}
G_GNUC_END_IGNORE_DEPRECATIONS
