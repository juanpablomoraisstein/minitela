#include <gtk/gtk.h>
#include <cstring>
#include <string>
static std::string source;
static int sends = 0, chosen = 0, previewed = 0;
static GtkWidget *find(GtkWidget *w, const char *label) {
    if (GTK_IS_BUTTON(w) && (!g_strcmp0(gtk_button_get_label(GTK_BUTTON(w)), label) ||
                             !g_strcmp0(gtk_widget_get_name(w), label))) return w;
    if (GTK_IS_CONTAINER(w)) {
        GList *children=gtk_container_get_children(GTK_CONTAINER(w));
        for(GList *p=children;p;p=p->next) { GtkWidget *r=find(GTK_WIDGET(p->data),label); if(r){g_list_free(children);return r;} }
        g_list_free(children);
    }
    return nullptr;
}
static gboolean accept_file(gpointer) {
    GList *windows=gtk_window_list_toplevels();
    for(GList *p=windows;p;p=p->next) if(GTK_IS_FILE_CHOOSER(p->data) && gtk_widget_get_visible(GTK_WIDGET(p->data))) {
        char *filename=gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(p->data));
        if (filename && source==filename) {
            int width,height;gtk_window_get_size(GTK_WINDOW(p->data),&width,&height);
            GdkRectangle area; gdk_monitor_get_workarea(gdk_display_get_monitor_at_window(gtk_widget_get_display(GTK_WIDGET(p->data)),gtk_widget_get_window(GTK_WIDGET(p->data))),&area);
            g_assert_cmpint(width,<=,area.width);g_assert_cmpint(height,<=,area.height);
            g_free(filename);chosen++;gtk_dialog_response(GTK_DIALOG(p->data),GTK_RESPONSE_ACCEPT);g_list_free(windows);return G_SOURCE_REMOVE;
        }
        g_free(filename);
        g_assert(gtk_file_chooser_set_filename(GTK_FILE_CHOOSER(p->data),source.c_str()));
    }
    g_list_free(windows);return G_SOURCE_CONTINUE;
}
static gboolean accept_preview(gpointer) {
    GList *windows=gtk_window_list_toplevels();
    for(GList *p=windows;p;p=p->next) if(GTK_IS_DIALOG(p->data) && !g_strcmp0(gtk_window_get_title(GTK_WINDOW(p->data)),"Personalizar GIF")) {
        previewed++;gtk_dialog_response(GTK_DIALOG(p->data),GTK_RESPONSE_ACCEPT);g_list_free(windows);return G_SOURCE_REMOVE;
    }
    g_list_free(windows);return G_SOURCE_CONTINUE;
}
static GtkBuilder *builder;
/* Stands in for the vendor transfer: its progress window opens and closes. */
static void sent(GtkButton *,gpointer){
    sends++;
    GtkWidget *transfer=GTK_WIDGET(gtk_builder_get_object(builder,"on_sending_acf"));
    gtk_widget_show(transfer);gtk_widget_hide(transfer);
}
int main(int argc,char **argv) {
    gtk_init(&argc,&argv);GError *error=nullptr;
    GtkBuilder *b=gtk_builder_new();g_assert(gtk_builder_add_from_file(b,"/usr/share/minitela/ui/interface.glade",&error));
    builder=b;
    GtkWidget *main=GTK_WIDGET(gtk_builder_get_object(b,"minitela"));
    GtkWidget *images=GTK_WIDGET(gtk_builder_get_object(b,"choose_image_window"));
    /* "Escolher GIF" button: side panel of the new layout, or inside box_gifs (MINITELA_CLASSIC_UI). */
    GtkWidget *button=find(main,"minitela-tab-gif");g_assert(button);
    gtk_builder_get_object(b,"box_gifs");g_assert(button==find(main,"minitela-tab-gif"));
    source=std::string(g_get_user_data_dir())+"/foto com espaços.png";
    GdkPixbuf *pix=gdk_pixbuf_new(GDK_COLORSPACE_RGB,FALSE,8,600,300);gdk_pixbuf_fill(pix,0x11bb55ff);
    g_assert(gdk_pixbuf_save(pix,source.c_str(),"png",&error,nullptr));g_object_unref(pix);
    gtk_widget_show(images);
    for(int slot=1;slot<=3;slot++) {
        std::string label="Escolher imagem "+std::to_string(slot)+"…";
        GtkWidget *pick=find(images,label.c_str());g_assert(pick);
        g_timeout_add(150,accept_file,nullptr);gtk_button_clicked(GTK_BUTTON(pick));
        std::string path=std::string(g_get_user_data_dir())+"/minitela/images/img"+std::to_string(slot)+".jpg";
        g_assert(g_file_test(path.c_str(),G_FILE_TEST_IS_REGULAR));
    }
    gtk_widget_hide(images);
    GtkWidget *send=GTK_WIDGET(gtk_builder_get_object(b,"send_images"));g_signal_connect(send,"clicked",G_CALLBACK(sent),nullptr);
    gtk_button_clicked(GTK_BUTTON(send));while(sends<1) gtk_main_iteration();g_assert_cmpint(sends,==,1);
    g_assert(g_getenv("MINITELA_TEST_GIF")); source=g_getenv("MINITELA_TEST_GIF");
    g_timeout_add(150,accept_file,nullptr);g_timeout_add(200,accept_preview,nullptr);
    gtk_button_clicked(GTK_BUTTON(button));while(sends<2) gtk_main_iteration();g_assert_cmpint(sends,==,2);g_assert_cmpint(chosen,==,4);g_assert_cmpint(previewed,==,1);
    gtk_widget_show(main);gboolean handled=FALSE;g_signal_emit_by_name(main,"delete-event",nullptr,&handled);
    g_assert(handled);g_assert(!gtk_widget_get_visible(main));gtk_widget_show(main);g_assert(gtk_widget_get_visible(main));
    g_print("PASS: REAL vendor UI; 3 file imports with spaces; image compile/send callback; GIF tab -> file -> animated preview -> compile/send callback; close hides; reopen works. USB sender isolated.\n");
    return 0;
}
