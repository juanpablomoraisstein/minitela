#define _GNU_SOURCE
#include <gtk/gtk.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <glib/gstdio.h>
#include <unistd.h>
#include "minitela.h"
/* JPEG paths are previews; the compiled ACF contains device images. */
static char *image_path(int slot) {
    return g_strdup_printf("%s/minitela/images/img%d.jpg", g_get_user_data_dir(), slot);
}
char *minitela_slot_image_path(int slot) { return image_path(slot); }

GObject *minitela_get(GtkBuilder *builder, const char *id) {
    static GObject *(*get)(GtkBuilder *, const char *);
    if (!get) get = dlsym(RTLD_NEXT, "gtk_builder_get_object");
    return builder ? get(builder, id) : NULL;
}

static char *redirect(const char *path, const char *mode) {
    if (!path || !mode || mode[0] != 'r' || strchr(mode, '+')) return NULL;
    if (!strcmp(path, "/usr/share/minitela/resources/ACF/Texture.acf")) {
        char *custom = g_build_filename(g_get_user_data_dir(), "minitela-images", "Texture.acf", NULL);
        if (g_file_test(custom, G_FILE_TEST_IS_REGULAR)) return custom;
        g_free(custom);
    }
    for (int i = 1; i <= 3; ++i) {
        char *original = g_strdup_printf("/usr/share/minitela/resources/gifs_imagens/img%d.jpg", i);
        gboolean match = !strcmp(path, original);
        g_free(original);
        if (match) {
            char *custom = image_path(i);
            if (g_file_test(custom, G_FILE_TEST_IS_REGULAR)) return custom;
            g_free(custom);
        }
    }
    return NULL;
}

#ifdef MINITELA_TRACE
/* Diagnostic build only (-DMINITELA_TRACE): log AHMI frames written to the device.
 * Read-only observation: the bytes are passed on unchanged. */
ssize_t write(int fd, const void *buffer, size_t count) {
    static ssize_t (*next)(int, const void *, size_t);
    if (!next) next = dlsym(RTLD_NEXT, "write");
    char link[64], target[128];
    snprintf(link, sizeof link, "/proc/self/fd/%d", fd);
    ssize_t n = readlink(link, target, sizeof target - 1);
    if (n > 0) {
        target[n] = 0;
        if (strstr(target, "/dev/ttyACM") && count >= 6) {
            const unsigned char *b = buffer;
            const char *log = g_getenv("MINITELA_TRACE_FILE");
            FILE *(*open_file)(const char *, const char *) = dlsym(RTLD_NEXT, "fopen");
            FILE *out = log ? open_file(log, "a") : NULL;
            if (out) {
                fprintf(out, "%.3f len=%zu cmd=%02x%02x data=", g_get_monotonic_time() / 1e6, count, b[4], b[5]);
                for (size_t i = 6; i < count && i < 40; i++) fprintf(out, "%02x", b[i]);
                fputc('\n', out);
                fclose(out);
            }
        }
    }
    return next(fd, buffer, count);
}
#endif

FILE *fopen(const char *path, const char *mode) {
    FILE *(*next)(const char *, const char *) = dlsym(RTLD_NEXT, "fopen");
    char *custom = redirect(path, mode);
    FILE *file = next(custom ? custom : path, mode);
    g_free(custom);
    return file;
}

FILE *fopen64(const char *path, const char *mode) {
    FILE *(*next)(const char *, const char *) = dlsym(RTLD_NEXT, "fopen64");
    char *custom = redirect(path, mode);
    FILE *file = next(custom ? custom : path, mode);
    g_free(custom);
    return file;
}

GdkPixbuf *gdk_pixbuf_new_from_file(const char *path, GError **error) {
    GdkPixbuf *(*next)(const char *, GError **) = dlsym(RTLD_NEXT, "gdk_pixbuf_new_from_file");
    char *custom = redirect(path, "r");
    GdkPixbuf *pixbuf = next(custom ? custom : path, error);
    g_free(custom);
    return pixbuf;
}

/* Fit on a white square without stretching or cutting off the user's photo. */
gboolean minitela_import_image(const char *source, int slot, GError **error) {
    if (slot < 1 || slot > 3) {
        g_set_error_literal(error, G_FILE_ERROR, G_FILE_ERROR_INVAL, "Posição inválida");
        return FALSE;
    }
    char *path = image_path(slot);
    gboolean ok = minitela_import_image_to(source, path, error);
    g_free(path);
    return ok;
}

gboolean minitela_is_picture(const char *path) {
    GdkPixbufFormat *format = path ? gdk_pixbuf_get_file_info(path, NULL, NULL) : NULL;
    return format != NULL;
}

gboolean minitela_import_image_to(const char *source, const char *path, GError **error) {
    GdkPixbuf *input = gdk_pixbuf_new_from_file_at_scale(source, 215, 215, TRUE, error);
    if (!input) return FALSE;
    GdkPixbuf *oriented = gdk_pixbuf_apply_embedded_orientation(input);
    g_object_unref(input);
    GdkPixbuf *canvas = gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8, 215, 215);
    gdk_pixbuf_fill(canvas, 0xffffffff);
    int width = gdk_pixbuf_get_width(oriented), height = gdk_pixbuf_get_height(oriented);
    int x = (215 - width) / 2, y = (215 - height) / 2;
    gdk_pixbuf_composite(oriented, canvas, x, y, width, height, x, y, 1, 1,
                         GDK_INTERP_BILINEAR, 255);
    g_object_unref(oriented);
    char *bytes = NULL;
    gsize length = 0;
    gboolean ok = gdk_pixbuf_save_to_buffer(canvas, &bytes, &length, "jpeg", error,
                                            "quality", "90", NULL);
    g_object_unref(canvas);
    char *directory = g_path_get_dirname(path);
    if (ok && g_mkdir_with_parents(directory, 0700) != 0) {
        g_set_error_literal(error, G_FILE_ERROR, G_FILE_ERROR_ACCES,
                            "Não foi possível criar a pasta de imagens");
        ok = FALSE;
    }
    if (ok) ok = g_file_set_contents_full(path, bytes, length,
                        G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE, 0600, error);
    g_free(bytes);
    g_free(directory);
    return ok;
}

static void refresh(GtkWidget *widget, gpointer unused) {
    (void)unused;
    if (GTK_IS_IMAGE(widget)) {
        int slot = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(widget), "minitela-slot"));
        if (slot) {
            char *path = image_path(slot);
            if (g_file_test(path, G_FILE_TEST_IS_REGULAR))
                gtk_image_set_from_file(GTK_IMAGE(widget), path);
            g_free(path);
        }
    }
    if (GTK_IS_CONTAINER(widget))
        gtk_container_foreach(GTK_CONTAINER(widget), refresh, NULL);
}

void minitela_size_file_chooser(GtkWidget *dialog);
#define size_file_chooser minitela_size_file_chooser
void minitela_size_file_chooser(GtkWidget *dialog) {
    GdkDisplay *display = gtk_widget_get_display(dialog);
    GdkMonitor *monitor = gdk_display_get_primary_monitor(display);
    int width = 760, height = 500;
    if (monitor) {
        GdkRectangle workarea;
        gdk_monitor_get_workarea(monitor, &workarea);
        width = MIN(width, workarea.width * 85 / 100);
        height = MIN(height, workarea.height * 85 / 100);
    }
    gtk_window_set_default_size(GTK_WINDOW(dialog), width, height);
    gtk_window_set_resizable(GTK_WINDOW(dialog), TRUE);
}

static void choose_image(GtkButton *button, gpointer data) {
    GtkWidget *image = GTK_WIDGET(data);
    int slot = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(image), "minitela-slot"));
    GtkWindow *parent = GTK_WINDOW(gtk_widget_get_toplevel(GTK_WIDGET(button)));
    char *title = g_strdup_printf("Escolher imagem %d", slot);
    GtkWidget *dialog = gtk_file_chooser_dialog_new(title, parent,
        GTK_FILE_CHOOSER_ACTION_OPEN, "Cancelar", GTK_RESPONSE_CANCEL,
        "Usar imagem", GTK_RESPONSE_ACCEPT, NULL);
    size_file_chooser(dialog);
    g_free(title);
    GtkFileFilter *filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, "Imagens (PNG, JPEG e outros formatos compatíveis)");
    gtk_file_filter_add_pixbuf_formats(filter);
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dialog), filter);
    const char *pictures = g_get_user_special_dir(G_USER_DIRECTORY_PICTURES);
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dialog), pictures ? pictures : g_get_home_dir());
    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        char *source = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
        GError *error = NULL;
        if (source && minitela_import_image(source, slot, &error)) {
            refresh(GTK_WIDGET(parent), NULL);
        } else {
            GtkWidget *message = gtk_message_dialog_new(parent, GTK_DIALOG_MODAL,
                GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE, "Não foi possível carregar a imagem");
            gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(message), "%s",
                error ? error->message : "Selecione um arquivo local.");
            gtk_dialog_run(GTK_DIALOG(message));
            gtk_widget_destroy(message);
            g_clear_error(&error);
        }
        g_free(source);
    }
    gtk_widget_destroy(dialog);
}

/* Keep serial workers alive when closing the window; the launcher shows it again. */
static gboolean close_application(GtkWidget *widget, GdkEvent *event, gpointer unused) {
    (void)event;
    (void)unused;
    gtk_widget_hide(widget);
    return TRUE;
}

void minitela_message(GtkWidget *near, GtkMessageType type, const char *title, const char *detail) {
    GtkWidget *top = near ? gtk_widget_get_toplevel(near) : NULL;
    GtkWidget *message = gtk_message_dialog_new(GTK_IS_WINDOW(top) ? GTK_WINDOW(top) : NULL,
        GTK_DIALOG_MODAL, type, GTK_BUTTONS_CLOSE, "%s", title);
    if (detail && *detail)
        gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(message), "%s", detail);
    minitela_ui_scale_tree(message);
    gtk_dialog_run(GTK_DIALOG(message));
    gtk_widget_destroy(message);
}

/* One texture write at a time, whoever asked for it (the user, the GIF/video pages or
 * the automatic rotation). The vendor transfer ends when its progress window hides. */
static struct {
    gboolean active, compiled;
    MinitelaSendDone done;
    gpointer data;
    guint guard;
} sending;

static void send_finish(gboolean ok, const char *message) {
    if (!sending.active) return;
    MinitelaSendDone done = sending.done;
    gpointer data = sending.data;
    if (sending.guard) g_source_remove(sending.guard);
    memset(&sending, 0, sizeof sending);
    if (done) done(ok, message, data);
}

static gboolean send_guard_expired(gpointer unused) {
    (void)unused;
    sending.guard = 0;
    send_finish(sending.compiled, sending.compiled ?
        "O envio não confirmou o término; confira a MiniTela." : "A preparação não terminou a tempo.");
    return G_SOURCE_REMOVE;
}

/* The vendor opens its progress window as soon as the transfer starts. If it does not
 * (device unplugged, vendor error), do not keep everything else waiting. */
static gboolean transfer_started_check(gpointer data) {
    GtkWidget *transfer = data;
    if (sending.active && sending.compiled && !gtk_widget_get_visible(transfer))
        send_finish(FALSE, "A MiniTela não iniciou a transferência. Confira a conexão USB e tente de novo.");
    return G_SOURCE_REMOVE;
}

static void vendor_transfer_hidden(GtkWidget *window, gpointer unused) {
    (void)window; (void)unused;
    if (sending.active && sending.compiled) send_finish(TRUE, NULL);
}

gboolean minitela_busy(GtkBuilder *builder) {
    /* Also the vendor's own transfers (gallery GIFs), which do not pass through here. */
    GObject *transfer = minitela_get(builder, "on_sending_acf");
    return sending.active || (GTK_IS_WIDGET(transfer) && gtk_widget_get_visible(GTK_WIDGET(transfer)));
}

typedef struct { GtkWidget *button; GtkWidget *progress; } CompileJob;
static void compiled(GObject *object, GAsyncResult *result, gpointer data) {
    CompileJob *job = data;
    char *output = NULL, *errors = NULL;
    GError *error = NULL;
    gboolean ok = g_subprocess_communicate_utf8_finish(G_SUBPROCESS(object), result, &output, &errors, &error);
    if (ok) ok = g_subprocess_get_successful(G_SUBPROCESS(object));
    if (job->progress) gtk_widget_destroy(job->progress);
    gtk_widget_set_sensitive(job->button, TRUE);
    g_object_set_data(G_OBJECT(job->button), "minitela-compiling", NULL);
    if (ok) {
        sending.compiled = TRUE;
        if (sending.guard) g_source_remove(sending.guard);
        sending.guard = g_timeout_add_seconds(240, send_guard_expired, NULL);
        g_object_set_data(G_OBJECT(job->button), "minitela-prepared", GINT_TO_POINTER(1));
        gtk_button_clicked(GTK_BUTTON(job->button));
        g_object_set_data(G_OBJECT(job->button), "minitela-prepared", NULL);
        GtkBuilder *builder = g_object_get_data(G_OBJECT(job->button), "minitela-builder");
        GObject *transfer = builder ? minitela_get(builder, "on_sending_acf") : NULL;
        if (sending.active && GTK_IS_WIDGET(transfer))
            g_timeout_add_full(G_PRIORITY_DEFAULT, 5000, transfer_started_check, g_object_ref(transfer), g_object_unref);
    } else {
        /* The script's last line is the user-facing reason (SystemExit message). */
        char *reason = NULL;
        if (errors && *errors) {
            char **lines = g_strsplit(g_strstrip(errors), "\n", -1);
            guint n = g_strv_length(lines);
            reason = g_strdup(n ? lines[n - 1] : "");
            g_strfreev(lines);
        }
        const char *detail = reason && *reason ? reason : error ? error->message : "Falha na preparação.";
        gboolean quiet = sending.done != NULL;     /* the caller shows its own message */
        char *copy = g_strdup(detail);
        send_finish(FALSE, copy);
        if (!quiet)
            minitela_message(job->button, GTK_MESSAGE_ERROR,
                             "Não foi possível preparar os arquivos. Nada foi enviado.", copy);
        g_free(copy);
        g_free(reason);
    }
    g_clear_error(&error);g_free(output);g_free(errors);
    g_object_unref(job->button);g_free(job);
}
static void compile_before_send(GtkButton *button, gpointer unused) {
    (void)unused;
    if (g_object_get_data(G_OBJECT(button), "minitela-prepared")) return;
    g_signal_stop_emission_by_name(button, "clicked");
    if (g_object_get_data(G_OBJECT(button), "minitela-compiling")) return;
    char *script = g_build_filename(g_get_user_data_dir(), "minitela-images", "compile-images.py", NULL);
    const char *gif = g_object_get_data(G_OBJECT(button), "minitela-gif-source");
    const char *video = g_object_get_data(G_OBJECT(button), "minitela-video-source");
    const char *arguments[] = {"python3", script, gif ? "--gif" : video ? "--video" : NULL,
                               gif ? gif : video, NULL};
    GError *error = NULL;
    GSubprocess *process = g_subprocess_newv(arguments,
        G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE, &error);
    g_free(script);
    if (!process) {
        if (sending.active) send_finish(FALSE, error->message);
        else minitela_message(GTK_WIDGET(button), GTK_MESSAGE_ERROR, "Não foi possível iniciar a preparação", error->message);
        g_clear_error(&error);
        return;
    }
    if (!sending.active) {          /* a send started by the vendor UI itself */
        sending.active = TRUE;
        sending.guard = g_timeout_add_seconds(600, send_guard_expired, NULL);
    }
    g_object_set_data(G_OBJECT(button), "minitela-compiling", GINT_TO_POINTER(1));
    gtk_widget_set_sensitive(GTK_WIDGET(button), FALSE);
    CompileJob *job = g_new0(CompileJob, 1);
    job->button = GTK_WIDGET(g_object_ref(button));
    GtkWidget *parent = gtk_widget_get_toplevel(GTK_WIDGET(button));
    /* Automatic rotation runs in the background: no modal dialog for it. */
    if (!g_object_get_data(G_OBJECT(button), "minitela-quiet")) {
        job->progress = gtk_message_dialog_new(GTK_IS_WINDOW(parent) ? GTK_WINDOW(parent) : NULL,
            GTK_DIALOG_MODAL, GTK_MESSAGE_INFO, GTK_BUTTONS_NONE, "%s",
            video ? "Convertendo o vídeo para a MiniTela…" :
            gif ? "Preparando o GIF animado para a MiniTela…" : "Preparando as três imagens para a MiniTela…");
        minitela_ui_scale_tree(job->progress);
        gtk_widget_show(job->progress);
    }
    g_subprocess_communicate_utf8_async(process, NULL, NULL, compiled, job);
    g_object_unref(process);
}

gboolean minitela_send(GtkBuilder *builder, const char *kind, const char *source,
                       MinitelaSendDone done, gpointer data) {
    GtkWidget *send = GTK_WIDGET(minitela_get(builder, "send_images"));
    if (sending.active || !GTK_IS_BUTTON(send)) return FALSE;
    sending.active = TRUE;
    sending.done = done;
    sending.data = data;
    sending.guard = g_timeout_add_seconds(600, send_guard_expired, NULL);
    const char *key = !g_strcmp0(kind, "gif") ? "minitela-gif-source" :
                      !g_strcmp0(kind, "video") ? "minitela-video-source" : NULL;
    if (key) g_object_set_data(G_OBJECT(send), key, (gpointer)source);
    g_object_set_data(G_OBJECT(send), "minitela-quiet", GINT_TO_POINTER(kind == NULL && done != NULL));
    gtk_button_clicked(GTK_BUTTON(send));
    if (key) g_object_set_data(G_OBJECT(send), key, NULL);
    g_object_set_data(G_OBJECT(send), "minitela-quiet", NULL);
    return TRUE;
}

/* GTK 3's animated GtkImage still uses this GdkPixbufAnimation API. */
G_GNUC_BEGIN_IGNORE_DEPRECATIONS
typedef struct {
    GtkWidget *area;
    GdkPixbufAnimationIter *iterator;
    guint timer;
} GifPreview;

static gboolean draw_gif_preview(GtkWidget *widget, cairo_t *cr, gpointer data) {
    GifPreview *preview = data;
    GdkPixbuf *frame = gdk_pixbuf_animation_iter_get_pixbuf(preview->iterator);
    int width = gtk_widget_get_allocated_width(widget);
    int height = gtk_widget_get_allocated_height(widget);
    double scale = MIN((double)width / gdk_pixbuf_get_width(frame),
                       (double)height / gdk_pixbuf_get_height(frame));
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_paint(cr);
    cairo_translate(cr, (width - gdk_pixbuf_get_width(frame) * scale) / 2,
                        (height - gdk_pixbuf_get_height(frame) * scale) / 2);
    cairo_scale(cr, scale, scale);
    gdk_cairo_set_source_pixbuf(cr, frame, 0, 0);
    cairo_paint(cr);
    return FALSE;
}

static gboolean advance_gif_preview(gpointer data) {
    GifPreview *preview = data;
    gdk_pixbuf_animation_iter_advance(preview->iterator, NULL);
    gtk_widget_queue_draw(preview->area);
    return G_SOURCE_CONTINUE;
}

static void destroy_gif_preview(GtkWidget *widget, gpointer data) {
    (void)widget;
    GifPreview *preview = data;
    g_source_remove(preview->timer);
    g_object_unref(preview->iterator);
    g_free(preview);
}

GtkWidget *minitela_gif_preview(GdkPixbufAnimation *animation) {
    GifPreview *preview = g_new0(GifPreview, 1);
    preview->area = gtk_drawing_area_new();
    gtk_widget_set_size_request(preview->area, 240, 240);
    gtk_widget_set_halign(preview->area, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(preview->area, GTK_ALIGN_CENTER);
    preview->iterator = gdk_pixbuf_animation_get_iter(animation, NULL);
    g_signal_connect(preview->area, "draw", G_CALLBACK(draw_gif_preview), preview);
    g_signal_connect(preview->area, "destroy", G_CALLBACK(destroy_gif_preview), preview);
    preview->timer = g_timeout_add(40, advance_gif_preview, preview);
    return preview->area;
}

#define remember_custom_media minitela_image_slot_reset
void minitela_choose_gif(GtkButton *button, gpointer data) {
    GtkBuilder *builder = GTK_BUILDER(data);
    GtkWidget *toplevel = gtk_widget_get_toplevel(GTK_WIDGET(button));
    GtkWindow *parent = GTK_IS_WINDOW(toplevel) ? GTK_WINDOW(toplevel) : NULL;
    GtkWidget *chooser = gtk_file_chooser_dialog_new("Escolher GIF animado", parent,
        GTK_FILE_CHOOSER_ACTION_OPEN, "Cancelar", GTK_RESPONSE_CANCEL,
        "Ver prévia", GTK_RESPONSE_ACCEPT, NULL);
    size_file_chooser(chooser);
    GtkFileFilter *filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, "GIFs animados");
    gtk_file_filter_add_mime_type(filter, "image/gif");
    gtk_file_filter_add_pattern(filter, "*.gif");
    gtk_file_filter_add_pattern(filter, "*.GIF");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(chooser), filter);
    const char *downloads = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
    if (downloads) gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(chooser), downloads);
    char *source = NULL;
    if (gtk_dialog_run(GTK_DIALOG(chooser)) == GTK_RESPONSE_ACCEPT)
        source = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(chooser));
    gtk_widget_destroy(chooser);
    if (!source) return;
    GError *error = NULL;
    GStatBuf file_stat;
    GdkPixbufAnimation *animation = NULL;
    if (g_stat(source, &file_stat) != 0 || file_stat.st_size > 50 * 1024 * 1024)
        g_set_error_literal(&error, G_FILE_ERROR, G_FILE_ERROR_INVAL, "Escolha um GIF de até 50 MB.");
    else
        animation = gdk_pixbuf_animation_new_from_file(source, &error);
    if (!animation || gdk_pixbuf_animation_is_static_image(animation)) {
        GtkWidget *message = gtk_message_dialog_new(parent, GTK_DIALOG_MODAL,
            GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE, "Não foi possível abrir a animação");
        gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(message), "%s",
            error ? error->message : "Este arquivo não tem animação. Use o seletor de imagens.");
        gtk_dialog_run(GTK_DIALOG(message));
        gtk_widget_destroy(message);
        g_clear_error(&error);
        if (animation) g_object_unref(animation);
        g_free(source);
        return;
    }
    GtkWidget *preview = gtk_dialog_new_with_buttons("Personalizar GIF", parent, GTK_DIALOG_MODAL,
        "Cancelar", GTK_RESPONSE_CANCEL, "Enviar GIF", GTK_RESPONSE_ACCEPT, NULL);
    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(preview));
    GtkWidget *animation_preview = minitela_gif_preview(animation);
    g_object_unref(animation);
    gtk_box_pack_start(GTK_BOX(content), animation_preview, FALSE, FALSE, 8);
    GtkWidget *label = gtk_label_new("O GIF será exibido na primeira posição de Imagens.\n"
        "Até 5 segundos, com 6 quadros por segundo.\nAs outras duas imagens serão preservadas.");
    gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
    gtk_box_pack_start(GTK_BOX(content), label, FALSE, FALSE, 8);
    minitela_ui_scale_tree(preview);
    gtk_widget_show_all(preview);
    int response = gtk_dialog_run(GTK_DIALOG(preview));
    gtk_widget_destroy(preview);
    if (response == GTK_RESPONSE_ACCEPT) {
        if (minitela_busy(builder)) {
            minitela_message(GTK_WIDGET(button), GTK_MESSAGE_WARNING, "Já existe um envio em andamento",
                             "Aguarde o término e tente novamente.");
        } else {
            remember_custom_media(builder);
            minitela_send(builder, "gif", source, NULL, NULL);
        }
    }
    g_free(source);
}
G_GNUC_END_IGNORE_DEPRECATIONS

static void help_style(GtkWidget *widget) {
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css, "* { color: #333333; font-size: 12px; }", -1, NULL);
    gtk_style_context_add_provider(gtk_widget_get_style_context(widget), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 10);
    g_object_unref(css);
}
/* Persist UI selection separately from the vendor's enabled-screen flags. */
typedef struct {
    GtkBuilder *builder;
    char *path;
    char *page;
    int slot;
    gboolean rotate, rotate_images, ready, restoring;
} SavedProfile;
static const char *profile_pages[] = {
    "whatsapp_event_box", "task_event_box", "system_event_box",
    "weather_event_box", "gif_event_box", "image_event_box", NULL
};
static GObject *profile_get(SavedProfile *profile, const char *id) {
    GObject *(*get)(GtkBuilder *, const char *) = dlsym(RTLD_NEXT, "gtk_builder_get_object");
    return get(profile->builder, id);
}
static void profile_save(SavedProfile *profile) {
    if (!profile->ready || profile->restoring) return;
    GKeyFile *key = g_key_file_new();
    g_key_file_set_string(key, "display", "page", profile->page);
    g_key_file_set_integer(key, "display", "image-slot", profile->slot);
    g_key_file_set_boolean(key, "display", "rotate-pages", profile->rotate);
    g_key_file_set_boolean(key, "display", "rotate-images", profile->rotate_images);
    gsize length = 0;
    char *contents = g_key_file_to_data(key, &length, NULL);
    char *dir = g_path_get_dirname(profile->path);
    GError *error = NULL;
    if (g_mkdir_with_parents(dir, 0700) != 0 ||
        !g_file_set_contents_full(profile->path, contents, length,
            G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE, 0600, &error))
        g_warning("MiniTela: não foi possível salvar a página: %s", error ? error->message : "falha ao criar pasta");
    g_clear_error(&error);g_free(dir);g_free(contents);g_key_file_unref(key);
}
void minitela_image_slot_reset(GtkBuilder *builder) {
    SavedProfile *profile = g_object_get_data(G_OBJECT(builder), "minitela-profile");
    if (!profile) return;
    g_free(profile->page);profile->page = g_strdup("image_event_box");profile->slot = 0;
    profile_save(profile);
}
static gboolean profile_page_clicked(GtkWidget *widget, GdkEventButton *event, gpointer data) {
    (void)event;
    SavedProfile *profile = data;
    if (profile->ready && !profile->restoring) {
        const char *page = g_object_get_data(G_OBJECT(widget), "minitela-profile-page");
        g_free(profile->page);profile->page = g_strdup(page);profile_save(profile);
    }
    return FALSE;
}
static void profile_slot_clicked(GtkButton *button, gpointer data) {
    SavedProfile *profile = data;
    if (!profile->ready || profile->restoring) return;
    int step = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button), "minitela-profile-step"));
    profile->slot = (profile->slot + step + 3) % 3;
    profile_save(profile);
}
static void profile_rotation_changed(GObject *object, GParamSpec *spec, gpointer data) {
    (void)spec;
    SavedProfile *profile = data;
    if (!profile->ready || profile->restoring) return;
    if (object == profile_get(profile, "auto_rotate_switch"))
        profile->rotate = gtk_switch_get_active(GTK_SWITCH(object));
    else profile->rotate_images = gtk_switch_get_active(GTK_SWITCH(object));
    profile_save(profile);
}
int minitela_image_slot(GtkBuilder *builder) {
    SavedProfile *profile = g_object_get_data(G_OBJECT(builder), "minitela-profile");
    return profile ? profile->slot : 0;
}

/* The vendor arrows send the page command for positions 1-3 (verified on the USB
 * traffic: pages 5, 6, 7) without touching the flash. */
void minitela_show_image_slot(GtkBuilder *builder, int slot) {
    SavedProfile *profile = g_object_get_data(G_OBJECT(builder), "minitela-profile");
    if (!profile) return;
    slot = ((slot % 3) + 3) % 3;
    int forward = (slot - profile->slot + 3) % 3;
    const char *id = forward == 2 ? "last_image" : "next_image";
    int clicks = forward == 2 ? 1 : forward;
    GtkWidget *arrow = GTK_WIDGET(profile_get(profile, id));
    for (int i = 0; i < clicks && GTK_IS_BUTTON(arrow); i++) gtk_button_clicked(GTK_BUTTON(arrow));
}

static gboolean profile_restore(gpointer data) {
    GtkBuilder *builder = data;
    SavedProfile *profile = g_object_get_data(G_OBJECT(builder), "minitela-profile");
    profile->restoring = TRUE;
    GtkWidget *main = GTK_WIDGET(profile_get(profile, "minitela"));
    gboolean visible = main && gtk_widget_get_visible(main);
    GtkWidget *all = GTK_WIDGET(profile_get(profile, "auto_rotate_switch"));
    GtkWidget *images = GTK_WIDGET(profile_get(profile, "auto_rotate_img"));
    /* Select a stable page before enabling any saved automatic rotation. */
    if (GTK_IS_SWITCH(all)) gtk_switch_set_active(GTK_SWITCH(all), FALSE);
    if (GTK_IS_SWITCH(images)) gtk_switch_set_active(GTK_SWITCH(images), FALSE);
    GtkWidget *page = GTK_WIDGET(profile_get(profile, profile->page));
    if (GTK_IS_EVENT_BOX(page)) {
        gboolean handled = FALSE;
        GdkEvent *event = gdk_event_new(GDK_BUTTON_PRESS);
        event->button.button = 1;
        if (gtk_widget_get_window(page)) event->button.window = g_object_ref(gtk_widget_get_window(page));
        g_signal_emit_by_name(page, "button-press-event", event, &handled);
        gdk_event_free(event);
        if (!strcmp(profile->page, "image_event_box")) {
            GtkWidget *next = GTK_WIDGET(profile_get(profile, "next_image"));
            for (int i = 0; i < profile->slot && GTK_IS_BUTTON(next); i++) gtk_button_clicked(GTK_BUTTON(next));
        }
    }
    if (GTK_IS_SWITCH(all)) gtk_switch_set_active(GTK_SWITCH(all), profile->rotate);
    if (GTK_IS_SWITCH(images)) gtk_switch_set_active(GTK_SWITCH(images), profile->rotate_images);
    if (main && !visible) gtk_widget_hide(main);
    profile->restoring = FALSE;profile->ready = TRUE;
    profile_save(profile);
    g_message("MiniTela: página restaurada: %s; posição %d", profile->page, profile->slot + 1);
    return G_SOURCE_REMOVE;
}
static void profile_free(gpointer data) {
    SavedProfile *profile = data;g_free(profile->path);g_free(profile->page);g_free(profile);
}
static void attach_profile(GtkBuilder *builder) {
    if (g_getenv("MINITELA_DISABLE_RESTORE") || g_object_get_data(G_OBJECT(builder), "minitela-profile")) return;
    SavedProfile *profile = g_new0(SavedProfile, 1);
    profile->builder = builder;
    profile->path = g_build_filename(g_get_user_data_dir(), "minitela-images", "display.ini", NULL);
    profile->page = g_strdup("image_event_box");
    GKeyFile *key = g_key_file_new();
    if (g_key_file_load_from_file(key, profile->path, G_KEY_FILE_NONE, NULL)) {
        char *page = g_key_file_get_string(key, "display", "page", NULL);
        for (int i = 0; profile_pages[i]; i++) if (!g_strcmp0(page, profile_pages[i])) {
            g_free(profile->page);profile->page = g_strdup(page);break;
        }
        g_free(page);
        profile->slot = CLAMP(g_key_file_get_integer(key, "display", "image-slot", NULL), 0, 2);
        profile->rotate = g_key_file_get_boolean(key, "display", "rotate-pages", NULL);
        profile->rotate_images = g_key_file_get_boolean(key, "display", "rotate-images", NULL);
    }
    g_key_file_unref(key);
    g_object_set_data_full(G_OBJECT(builder), "minitela-profile", profile, profile_free);
    for (int i = 0; profile_pages[i]; i++) {
        GObject *page = profile_get(profile, profile_pages[i]);
        if (page) {
            g_object_set_data(page, "minitela-profile-page", (gpointer)profile_pages[i]);
            g_signal_connect(page, "button-press-event", G_CALLBACK(profile_page_clicked), profile);
        }
    }
    const char *arrows[] = {"last_image", "next_image"};
    for (int i = 0; i < 2; i++) {
        GObject *button = profile_get(profile, arrows[i]);
        if (button) {
            g_object_set_data(button, "minitela-profile-step", GINT_TO_POINTER(i == 0 ? -1 : 1));
            g_signal_connect(button, "clicked", G_CALLBACK(profile_slot_clicked), profile);
        }
    }
    const char *rotations[] = {"auto_rotate_switch", "auto_rotate_img"};
    for (int i = 0; i < 2; i++) {
        GObject *control = profile_get(profile, rotations[i]);
        if (control) g_signal_connect(control, "notify::active", G_CALLBACK(profile_rotation_changed), profile);
    }
    g_timeout_add_seconds_full(G_PRIORITY_DEFAULT, 2, profile_restore, g_object_ref(builder), g_object_unref);
}

/* Every send of the three images goes through compile-images.py first. Attached here
 * and on the vendor's own lookup, whichever comes first, before its handler. */
static void attach_send_hook(GtkBuilder *builder) {
    GObject *object = minitela_get(builder, "send_images");
    if (!GTK_IS_BUTTON(object) || g_object_get_data(object, "minitela-compile-ready")) return;
    g_object_set_data(object, "minitela-compile-ready", GINT_TO_POINTER(1));
    g_object_set_data(object, "minitela-builder", builder);
    g_signal_connect(object, "clicked", G_CALLBACK(compile_before_send), NULL);
}

/* Previous placement, kept for vendor layouts the new UI does not recognise. */
static void add_classic_controls(GtkBuilder *builder) {
    GtkWidget *gifs = GTK_WIDGET(minitela_get(builder, "box_gifs"));
    GtkWidget *images = GTK_WIDGET(minitela_get(builder, "box_imagens"));
    GtkWidget *button = gtk_button_new_with_label("Escolher GIF do computador…");
    gtk_widget_set_name(button, "minitela-tab-gif");
    gtk_box_pack_start(GTK_BOX(gifs), button, FALSE, FALSE, 6);
    gtk_box_reorder_child(GTK_BOX(gifs), button, 0);
    g_signal_connect_object(button, "clicked", G_CALLBACK(minitela_choose_gif), builder, 0);
    gtk_widget_show(button);
    GtkWidget *help = gtk_label_new("GIFs: escolha um arquivo .gif animado do computador.\nApós enviar, ele aparece na primeira posição de Imagens da MiniTela.");
    gtk_label_set_line_wrap(GTK_LABEL(help), TRUE);
    help_style(help);
    gtk_box_pack_start(GTK_BOX(gifs), help, FALSE, FALSE, 6);
    gtk_widget_show(help);
    GtkWidget *hint = gtk_label_new("Imagens: clique em Carregar novas imagens e depois\nem Escolher imagem 1, 2 ou 3 para selecionar fotos do computador.");
    gtk_label_set_line_wrap(GTK_LABEL(hint), TRUE);
    help_style(hint);
    gtk_box_pack_start(GTK_BOX(images), hint, FALSE, FALSE, 6);
    gtk_box_reorder_child(GTK_BOX(images), hint, 0);
    gtk_widget_show(hint);
}

static void add_tab_controls(GtkBuilder *builder) {
    if (g_object_get_data(G_OBJECT(builder), "minitela-tabs-ready")) return;
    GtkWidget *gifs = GTK_WIDGET(minitela_get(builder, "box_gifs"));
    GtkWidget *images = GTK_WIDGET(minitela_get(builder, "box_imagens"));
    if (!GTK_IS_BOX(gifs) || !GTK_IS_BOX(images)) return;
    g_object_set_data(G_OBJECT(builder), "minitela-tabs-ready", GINT_TO_POINTER(1));
    attach_send_hook(builder);
    attach_profile(builder);
    GObject *transfer = minitela_get(builder, "on_sending_acf");
    if (GTK_IS_WIDGET(transfer)) g_signal_connect(transfer, "hide", G_CALLBACK(vendor_transfer_hidden), NULL);
    if (g_getenv("MINITELA_CLASSIC_UI") || !minitela_ui_setup(builder)) add_classic_controls(builder);
    minitela_media_setup(builder);
}

GObject *gtk_builder_get_object(GtkBuilder *builder, const char *name) {
    GObject *(*next)(GtkBuilder *, const char *) = dlsym(RTLD_NEXT, "gtk_builder_get_object");
    GObject *object = next(builder, name);
    add_tab_controls(builder);
    if (object && !strcmp(name, "choose_gifs_window") && GTK_IS_BIN(object) &&
        !g_object_get_data(object, "minitela-custom-gif-ready")) {
        GtkWidget *box = gtk_bin_get_child(GTK_BIN(object));
        if (GTK_IS_BOX(box)) {
            GtkWidget *button = gtk_button_new_with_label("Personalizar GIF…");
            gtk_widget_set_name(button, "minitela-custom-gif");
            gtk_widget_set_margin_top(button, 10);
            gtk_widget_set_margin_bottom(button, 10);
            gtk_box_pack_start(GTK_BOX(box), button, FALSE, FALSE, 0);
            gtk_box_reorder_child(GTK_BOX(box), button, 0);
            g_signal_connect_object(button, "clicked", G_CALLBACK(minitela_choose_gif), builder, 0);
            gtk_widget_show(button);
            g_object_set_data(object, "minitela-custom-gif-ready", GINT_TO_POINTER(1));
        }
    }
    if (object && !strcmp(name, "send_images")) attach_send_hook(builder);
    if (object && !strcmp(name, "minitela") && GTK_IS_WINDOW(object) &&
        !g_object_get_data(object, "minitela-close-ready")) {
        g_object_set_data(object, "minitela-close-ready", GINT_TO_POINTER(1));
        g_signal_connect(object, "delete-event", G_CALLBACK(close_application), NULL);
    }
    if (object && !strcmp(name, "choose_image_window") &&
        !g_object_get_data(object, "minitela-images-ready")) {
        g_object_set_data(object, "minitela-images-ready", GINT_TO_POINTER(1));
        for (int i = 1; i <= 3; ++i) {
            char *id = g_strdup_printf("image%d", i);
            GObject *image = next(builder, id);
            g_free(id);
            if (!image || !GTK_IS_IMAGE(image)) continue;
            GtkWidget *box = gtk_widget_get_parent(GTK_WIDGET(image));
            if (!GTK_IS_BOX(box)) continue;
            g_object_set_data(image, "minitela-slot", GINT_TO_POINTER(i));
            char *label = g_strdup_printf("Escolher imagem %d…", i);
            GtkWidget *button = gtk_button_new_with_label(label);
            g_free(label);
            gtk_widget_set_margin_top(button, 10);
            gtk_box_pack_start(GTK_BOX(box), button, FALSE, FALSE, 0);
            g_signal_connect_object(button, "clicked", G_CALLBACK(choose_image), image, 0);
            gtk_widget_show(button);
        }
        g_signal_connect(object, "show", G_CALLBACK(refresh), NULL);
        refresh(GTK_WIDGET(object), NULL);
    }
    return object;
}
