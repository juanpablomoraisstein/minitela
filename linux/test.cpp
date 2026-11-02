#include <gtk/gtk.h>
#include <fstream>
#include <iterator>
#include <string>
#include <cstring>
#include <unistd.h>
extern "C" gboolean minitela_import_image(const char *, int, GError **);

static std::string read(const std::string &path) {
    std::ifstream input(path, std::ios::binary);
    g_assert(input.good());
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}
static gboolean cancel_chooser(gpointer) {
    GList *windows = gtk_window_list_toplevels();
    for (GList *p = windows; p; p = p->next)
        if (GTK_IS_FILE_CHOOSER(p->data))
            gtk_dialog_response(GTK_DIALOG(p->data), GTK_RESPONSE_CANCEL);
    g_list_free(windows);
    return G_SOURCE_REMOVE;
}
int main(int argc, char **argv) {
    GError *error = nullptr;
    std::string root = g_get_user_data_dir();
    std::string source = root + "/foto com espaços.png";
    GdkPixbuf *input = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, 600, 300);
    gdk_pixbuf_fill(input, 0xff0000ff);
    if (!gdk_pixbuf_save(input, source.c_str(), "png", &error, nullptr)) {
        g_printerr("PNG save: %s\n", error->message);
        return 1;
    }
    g_object_unref(input);
    for (int i = 1; i <= 3; ++i) {
        g_assert(minitela_import_image(source.c_str(), i, &error));
        std::string custom = root + "/minitela/images/img" + std::to_string(i) + ".jpg";
        std::string vendor = "/usr/share/minitela/resources/gifs_imagens/img" + std::to_string(i) + ".jpg";
        g_assert(read(custom) == read(vendor)); // C++ USB sender uses ifstream.
        FILE *file = fopen(vendor.c_str(), "rb");
        g_assert(file);
        g_assert(fgetc(file) == 0xff);
        fclose(file);
        GdkPixbuf *output = gdk_pixbuf_new_from_file(vendor.c_str(), &error);
        g_assert(output);
        g_assert_cmpint(gdk_pixbuf_get_width(output), ==, 215);
        g_assert_cmpint(gdk_pixbuf_get_height(output), ==, 215);
        const guchar *pixels = gdk_pixbuf_read_pixels(output);
        g_assert_cmpint(pixels[0], >, 240); // White padding.
        g_assert_cmpint(pixels[1], >, 240);
        int center = 107 * gdk_pixbuf_get_rowstride(output) + 107 * 3;
        g_assert_cmpint(pixels[center], >, 240);
        g_assert_cmpint(pixels[center + 1], <, 20);
        g_object_unref(output);
        std::string previous = read(custom);
        g_assert(!minitela_import_image("/does-not-exist.png", i, &error));
        g_clear_error(&error);
        g_assert(read(custom) == previous);
    }
    g_assert(!minitela_import_image(source.c_str(), 4, &error));
    g_clear_error(&error);
    g_print("PASS: conversion, aspect ratio, all three slots, C/C++ reads, failed import preservation\n");
    if (argc > 1 && !strcmp(argv[1], "--conversion-only")) return 0;
    if (!gtk_init_check(&argc, &argv)) return 77;
    GtkBuilder *builder = gtk_builder_new();
    std::string xml = "<interface><object class='GtkWindow' id='choose_image_window'><child><object class='GtkBox'>";
    for (int i = 1; i <= 3; ++i)
        xml += "<child><object class='GtkBox'><child><object class='GtkImage' id='image" + std::to_string(i) + "'/></child></object></child>";
    xml += "</object></child></object></interface>";
    if (argc > 1 && !strcmp(argv[1], "--vendor-ui")) {
        g_assert(gtk_builder_add_from_file(builder, "/usr/share/minitela/ui/interface.glade", &error));
    } else {
        g_assert(gtk_builder_add_from_string(builder, xml.c_str(), -1, &error));
    }
    GtkWidget *window = GTK_WIDGET(gtk_builder_get_object(builder, "choose_image_window"));
    gtk_builder_get_object(builder, "choose_image_window"); // Must not duplicate buttons.
    for (int i = 1; i <= 3; ++i) {
        std::string id = "image" + std::to_string(i);
        GtkWidget *image = GTK_WIDGET(gtk_builder_get_object(builder, id.c_str()));
        GList *children = gtk_container_get_children(GTK_CONTAINER(gtk_widget_get_parent(image)));
        g_assert_cmpint(g_list_length(children), ==, 2);
        GtkWidget *button = GTK_WIDGET(g_list_last(children)->data);
        g_assert(GTK_IS_BUTTON(button));
        g_assert(gtk_image_get_pixbuf(GTK_IMAGE(image)));
        g_timeout_add(150, cancel_chooser, nullptr);
        gtk_button_clicked(GTK_BUTTON(button));
        g_list_free(children);
    }
    gtk_widget_destroy(window);
    g_object_unref(builder);
    g_print("PASS: three chooser buttons, loaded previews, dialog opens and cancels, no duplicate controls\n");
}
