/* Side panels of the GIF, Imagens and Vídeos pages: GIF from the computer, video
 * conversion and the automatic image rotation (slideshow).
 *
 * Every write to the device goes through minitela_send() (one at a time, the vendor's
 * own transfer). Switching among the three images already on the device uses the
 * vendor arrows, which only send a page command. */
#include "minitela.h"
#include "slideshow.h"
#include <glib/gstdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_BYTES (50 * 1024 * 1024)

typedef struct {
    GtkBuilder *builder;
    /* video */
    GtkWidget *video_choose, *video_send, *video_cancel, *video_note, *video_info, *video_spinner;
    GtkWidget *video_preview;          /* GtkImage over the device frame */
    GSubprocess *video_process;
    GCancellable *video_cancellable;
    char *video_gif;                   /* converted animation, ready to send */
    /* slideshow */
    Slideshow *show;
    char *state_path, *store;
    GtkWidget *list, *interval, *play, *previous, *next, *status, *note, *add;
    gboolean slideshow_sending, ignore_vendor_switch;
    gboolean own_transfer_ended;       /* the next "transfer hidden" is our own send */
    guint tick;
} Media;

static char *data_path(const char *name) {
    return g_build_filename(g_get_user_data_dir(), "minitela-images", name, NULL);
}

static void note_set(GtkWidget *note, const char *text, const char *kind) {
    GtkStyleContext *style = gtk_widget_get_style_context(note);
    gtk_style_context_remove_class(style, "mt-error");
    gtk_style_context_remove_class(style, "mt-ok");
    if (kind) gtk_style_context_add_class(style, kind);
    gtk_label_set_text(GTK_LABEL(note), text);
    gtk_widget_set_no_show_all(note, TRUE);   /* survives the vendor's show_all */
    gtk_widget_set_visible(note, text && *text);
}

static GtkWidget *pack(GtkWidget *box, GtkWidget *child) {
    gtk_box_pack_start(GTK_BOX(box), child, FALSE, FALSE, 0);
    return child;
}

static void click_vendor(GtkButton *button, gpointer data) {
    (void)button;
    Media *media = data;
    const char *id = g_object_get_data(G_OBJECT(button), "mt-vendor");
    GObject *target = minitela_get(media->builder, id);
    if (GTK_IS_BUTTON(target)) gtk_button_clicked(GTK_BUTTON(target));
}

static GtkWidget *vendor_button(Media *media, const char *label, const char *icon, const char *id, gboolean primary) {
    GtkWidget *button = minitela_ui_button(label, icon, primary);
    g_object_set_data(G_OBJECT(button), "mt-vendor", (gpointer)id);
    g_signal_connect(button, "clicked", G_CALLBACK(click_vendor), media);
    return button;
}

/* ================================================================ GIF page */

static void build_gif_panel(Media *media, GtkWidget *panel) {
    GtkWidget *section = pack(panel, minitela_ui_section("GIF do computador",
        "Escolha um GIF animado (até 50 MB). Ele é ajustado para 240 × 240 sem distorcer e "
        "aparece na posição 1 de Imagens da MiniTela."));
    GtkWidget *button = minitela_ui_button("Escolher GIF…", "document-open-symbolic", TRUE);
    gtk_widget_set_name(button, "minitela-tab-gif");
    gtk_widget_set_halign(button, GTK_ALIGN_START);
    g_signal_connect(button, "clicked", G_CALLBACK(minitela_choose_gif), media->builder);
    pack(section, button);
    pack(panel, minitela_ui_note(
        "A telinha toca até 5 segundos a 6 quadros por segundo (30 quadros). Trechos mais longos "
        "são cortados; partes transparentes ficam brancas; margens brancas completam GIFs que não são quadrados."));
    GtkWidget *gallery = pack(panel, minitela_ui_section("Galeria da MiniTela", "Os 21 GIFs que vêm com o aplicativo."));
    GtkWidget *open = vendor_button(media, "Abrir galeria", "view-grid-symbolic", "choose_gifs_button", FALSE);
    gtk_widget_set_halign(open, GTK_ALIGN_START);
    pack(gallery, open);
}

/* ============================================================== video page */

static void video_busy(Media *media, gboolean busy) {
    gtk_widget_set_sensitive(media->video_choose, !busy);
    gtk_widget_set_visible(media->video_cancel, busy);
    gtk_widget_set_visible(media->video_spinner, busy);
    if (busy) gtk_spinner_start(GTK_SPINNER(media->video_spinner));
    else gtk_spinner_stop(GTK_SPINNER(media->video_spinner));
    gtk_widget_set_sensitive(media->video_send, !busy && media->video_gif);
}

static void video_converted(GObject *object, GAsyncResult *result, gpointer data) {
    Media *media = data;
    char *output = NULL, *errors = NULL;
    GError *error = NULL;
    gboolean ok = g_subprocess_communicate_utf8_finish(G_SUBPROCESS(object), result, &output, &errors, &error);
    if (g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
        /* Media may be gone already (window closed) only at exit; nothing to update. */
        g_clear_error(&error);
        g_free(output); g_free(errors);
        return;
    }
    gboolean cancelled = media->video_cancellable && g_cancellable_is_cancelled(media->video_cancellable);
    g_clear_object(&media->video_process);
    g_clear_object(&media->video_cancellable);
    if (ok) ok = g_subprocess_get_if_exited(G_SUBPROCESS(object)) && g_subprocess_get_exit_status(G_SUBPROCESS(object)) == 0;
    if (cancelled) {
        note_set(media->video_note, "Conversão cancelada.", NULL);
    } else if (ok) {
        char *path = g_build_filename(g_get_user_cache_dir(), "minitela", "video.gif", NULL);
        GError *load_error = NULL;
        G_GNUC_BEGIN_IGNORE_DEPRECATIONS
        GdkPixbufAnimation *animation = gdk_pixbuf_animation_new_from_file(path, &load_error);
        G_GNUC_END_IGNORE_DEPRECATIONS
        if (animation) {
            gtk_image_set_from_animation(GTK_IMAGE(media->video_preview), animation);
            g_object_unref(animation);
            g_free(media->video_gif);
            media->video_gif = g_strdup(path);
            /* summary line printed by compile-images.py --prepare-only */
            int frames = 0; double seconds = 0, source = 0; gboolean truncated = FALSE;
            char **fields = g_strsplit_set(output ? output : "", "{},", -1);
            for (char **f = fields; *f; f++) {
                char *value = strchr(*f, ':');
                if (!value) continue;
                value++;
                if (strstr(*f, "\"frames\"")) frames = atoi(value);
                else if (strstr(*f, "\"seconds\"")) seconds = g_ascii_strtod(value, NULL);
                else if (strstr(*f, "\"source_seconds\"")) source = g_ascii_strtod(value, NULL);
                else if (strstr(*f, "\"truncated\"")) truncated = strstr(value, "true") != NULL;
            }
            g_strfreev(fields);
            char *info = g_strdup_printf("Pronto: %d quadros, %.1f s a 6 quadros/s, 240 × 240.", frames, seconds);
            gtk_label_set_text(GTK_LABEL(media->video_info), info);
            gtk_widget_show(media->video_info);
            g_free(info);
            if (truncated) {
                char *text = g_strdup_printf("O vídeo tem %.0f s; só os primeiros %.0f s cabem na telinha.", source, seconds);
                note_set(media->video_note, text, NULL);
                g_free(text);
            } else {
                note_set(media->video_note, "Confira a prévia ao lado e envie quando quiser.", "mt-ok");
            }
        } else {
            note_set(media->video_note, load_error ? load_error->message : "Prévia ilegível.", "mt-error");
        }
        g_clear_error(&load_error);
        g_free(path);
    } else {
        char *reason = NULL;
        if (errors && *errors) {
            char **lines = g_strsplit(g_strstrip(errors), "\n", -1);
            guint n = g_strv_length(lines);
            reason = g_strdup(n ? lines[n - 1] : "");
            g_strfreev(lines);
        }
        note_set(media->video_note, reason && *reason ? reason : error ? error->message : "Falha na conversão.", "mt-error");
        g_free(reason);
    }
    video_busy(media, FALSE);
    g_clear_error(&error);
    g_free(output);
    g_free(errors);
}

static gboolean video_extension(const char *path) {
    static const char *extensions[] = {".mp4", ".m4v", ".mkv", ".webm", ".mov", ".avi", ".mpg", ".mpeg",
                                       ".wmv", ".flv", ".3gp", ".ogv", ".ts", NULL};
    char *lower = g_ascii_strdown(path, -1);
    gboolean ok = FALSE;
    for (int i = 0; extensions[i] && !ok; i++) ok = g_str_has_suffix(lower, extensions[i]);
    g_free(lower);
    return ok;
}

static void video_clear(Media *media) {
    g_clear_pointer(&media->video_gif, g_free);
    gtk_label_set_text(GTK_LABEL(media->video_info), "");
    gtk_widget_hide(media->video_info);
    gtk_widget_set_sensitive(media->video_send, FALSE);
    if (media->video_preview) gtk_image_clear(GTK_IMAGE(media->video_preview));
}

static void video_convert(Media *media, const char *source) {
    GStatBuf info;
    video_clear(media);         /* a new choice never leaves the previous video ready to send */
    if (g_stat(source, &info) != 0) {
        note_set(media->video_note, "Não foi possível ler o arquivo escolhido.", "mt-error");
        return;
    }
    if (info.st_size > MAX_BYTES) {
        char *text = g_strdup_printf("O vídeo tem %.1f MB; o limite é 50 MB.", info.st_size / 1048576.0);
        note_set(media->video_note, text, "mt-error");
        g_free(text);
        return;
    }
    if (info.st_size == 0) {
        note_set(media->video_note, "O arquivo está vazio.", "mt-error");
        return;
    }
    char *script = data_path("compile-images.py");
    char *dir = g_build_filename(g_get_user_cache_dir(), "minitela", NULL);
    char *output = g_build_filename(dir, "video.gif", NULL);
    g_mkdir_with_parents(dir, 0700);
    const char *arguments[] = {"python3", script, "--video", source, "--prepare-only", "--output", output, NULL};
    GError *error = NULL;
    GSubprocess *process = g_subprocess_newv(arguments,
        G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE, &error);
    if (!process) {
        note_set(media->video_note, error->message, "mt-error");
        g_clear_error(&error);
    } else {
        char *name = g_path_get_basename(source);
        char *text = g_strdup_printf("Convertendo “%s”…", name);
        note_set(media->video_note, text, NULL);
        g_free(text); g_free(name);
        media->video_process = process;
        media->video_cancellable = g_cancellable_new();
        video_busy(media, TRUE);
        /* The cancellable only stops waiting; Cancelar also ends the process. */
        g_subprocess_communicate_utf8_async(process, NULL, NULL, video_converted, media);
    }
    g_free(script); g_free(dir); g_free(output);
}

static void video_cancel(GtkButton *button, gpointer data) {
    (void)button;
    Media *media = data;
    if (media->video_process) {
        g_cancellable_cancel(media->video_cancellable);
        g_subprocess_force_exit(media->video_process);
    }
}

static void video_choose(GtkButton *button, gpointer data) {
    Media *media = data;
    GtkWidget *top = gtk_widget_get_toplevel(GTK_WIDGET(button));
    GtkWidget *chooser = gtk_file_chooser_dialog_new("Escolha um vídeo de até 50 MB",
        GTK_IS_WINDOW(top) ? GTK_WINDOW(top) : NULL, GTK_FILE_CHOOSER_ACTION_OPEN,
        "_Cancelar", GTK_RESPONSE_CANCEL, "_Abrir", GTK_RESPONSE_ACCEPT, NULL);
    GtkFileFilter *filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, "Vídeos (MP4, MKV, WebM, MOV, AVI…)");
    gtk_file_filter_add_mime_type(filter, "video/*");
    const char *patterns[] = {"*.mp4", "*.m4v", "*.mkv", "*.webm", "*.mov", "*.avi", "*.mpg", "*.mpeg",
                              "*.wmv", "*.flv", "*.3gp", "*.ogv", "*.ts", "*.MP4", "*.MOV", "*.AVI", "*.MKV"};
    for (guint i = 0; i < G_N_ELEMENTS(patterns); i++) gtk_file_filter_add_pattern(filter, patterns[i]);
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(chooser), filter);
    GtkFileFilter *all = gtk_file_filter_new();
    gtk_file_filter_set_name(all, "Todos os arquivos");
    gtk_file_filter_add_pattern(all, "*");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(chooser), all);
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(chooser),
        g_get_user_special_dir(G_USER_DIRECTORY_VIDEOS) ? g_get_user_special_dir(G_USER_DIRECTORY_VIDEOS) : g_get_home_dir());
    minitela_size_file_chooser(chooser);
    char *source = NULL;
    if (gtk_dialog_run(GTK_DIALOG(chooser)) == GTK_RESPONSE_ACCEPT)
        source = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(chooser));
    gtk_widget_destroy(chooser);
    if (!source) return;
    if (!video_extension(source))
        note_set(media->video_note, "Extensão incomum; vou tentar ler o arquivo mesmo assim.", NULL);
    video_convert(media, source);
    g_free(source);
}

static void video_sent(gboolean ok, const char *message, gpointer data) {
    Media *media = data;
    gtk_widget_set_sensitive(media->video_send, media->video_gif != NULL);
    gtk_widget_set_sensitive(media->video_choose, TRUE);
    if (ok) {
        minitela_image_slot_reset(media->builder);
        note_set(media->video_note, "Vídeo enviado. Ele aparece na posição 1 de Imagens.", "mt-ok");
    } else {
        note_set(media->video_note, message ? message : "O envio falhou.", "mt-error");
    }
}

static void video_send(GtkButton *button, gpointer data) {
    (void)button;
    Media *media = data;
    if (!media->video_gif) return;
    if (minitela_busy(media->builder)) {
        note_set(media->video_note, "Já existe um envio em andamento. Aguarde e tente de novo.", "mt-error");
        return;
    }
    /* The animation is already 240x240 at 6 fps: it goes through the GIF path as is. */
    if (minitela_send(media->builder, "gif", media->video_gif, video_sent, media)) {
        gtk_widget_set_sensitive(media->video_send, FALSE);
        gtk_widget_set_sensitive(media->video_choose, FALSE);
        note_set(media->video_note, "Enviando para a MiniTela…", NULL);
    }
}

static void build_video_panel(Media *media, GtkWidget *panel) {
    GtkWidget *section = pack(panel, minitela_ui_section("Vídeo do computador",
        "MP4, MKV, WebM, MOV, AVI e outros formatos lidos pelo ffmpeg, até 50 MB."));
    GtkWidget *row = pack(section, gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8));
    media->video_choose = minitela_ui_button("Escolher vídeo…", "document-open-symbolic", FALSE);
    g_signal_connect(media->video_choose, "clicked", G_CALLBACK(video_choose), media);
    pack(row, media->video_choose);
    media->video_cancel = minitela_ui_button("Cancelar", "process-stop-symbolic", FALSE);
    g_signal_connect(media->video_cancel, "clicked", G_CALLBACK(video_cancel), media);
    pack(row, media->video_cancel);
    media->video_spinner = pack(row, gtk_spinner_new());
    media->video_info = pack(section, minitela_ui_note(""));
    media->video_note = pack(panel, minitela_ui_note(""));
    media->video_send = minitela_ui_button("Enviar para a MiniTela", "go-up-symbolic", TRUE);
    gtk_widget_set_halign(media->video_send, GTK_ALIGN_START);
    g_signal_connect(media->video_send, "clicked", G_CALLBACK(video_send), media);
    pack(panel, media->video_send);
    pack(panel, minitela_ui_note(
        "A MiniTela não reproduz vídeo diretamente: o aplicativo converte os primeiros 5 segundos em "
        "uma animação de 240 × 240 a 6 quadros por segundo, sem som, com faixas pretas quando o vídeo não é quadrado. "
        "A conversão roda em segundo plano."));

    GtkWidget *overlay = minitela_ui_page_preview(media->builder, "mt_video");
    if (overlay) {
        media->video_preview = gtk_image_new();
        gtk_widget_set_halign(media->video_preview, GTK_ALIGN_CENTER);
        gtk_widget_set_valign(media->video_preview, GTK_ALIGN_CENTER);
        GtkWidget *empty = gtk_label_new("Nenhum vídeo escolhido");
        gtk_style_context_add_class(gtk_widget_get_style_context(empty), "mt-placeholder");
        gtk_overlay_add_overlay(GTK_OVERLAY(overlay), empty);
        gtk_overlay_add_overlay(GTK_OVERLAY(overlay), media->video_preview);
        gtk_widget_show(empty);
        gtk_widget_show(media->video_preview);
        minitela_ui_scale_tree(overlay);
    }
}

/* ================================================================ slideshow */

static void slideshow_refresh(Media *media);

static void slideshow_persist(Media *media) {
    GError *error = NULL;
    if (!slideshow_save(media->show, media->state_path, &error)) {
        g_warning("MiniTela: apresentação não salva: %s", error->message);
        g_clear_error(&error);
    }
}

static const char *display_name(const char *path) {
    /* Copies are named NNNNNN-<original name>.jpg */
    const char *base = strrchr(path, '/');
    base = base ? base + 1 : path;
    const char *dash = strchr(base, '-');
    return dash ? dash + 1 : base;
}

static void slideshow_apply(Media *media, int target);

static void slideshow_written(gboolean ok, const char *message, gpointer data) {
    Media *media = data;
    media->slideshow_sending = FALSE;
    /* Runs from the vendor window's "hide"; the handler below sees the same signal. */
    media->own_transfer_ended = ok;
    if (ok) {
        minitela_image_slot_reset(media->builder);
        /* A deadline that passed during the transfer would cut this image short. */
        gint64 now = g_get_real_time();
        if (media->show->running && media->show->next_at <= now)
            media->show->next_at = now + slideshow_interval_us(media->show);
        SlideshowPlan plan = slideshow_plan(media->show, media->show->current);
        if (!plan.write && plan.slot) minitela_show_image_slot(media->builder, plan.slot);
        note_set(media->note, "", NULL);
    } else {
        media->show->loaded_start = -1;
        note_set(media->note, message ? message : "O envio da apresentação falhou; nova tentativa na próxima troca.", "mt-error");
    }
    slideshow_persist(media);
    slideshow_refresh(media);
}

/* Shows item `target`: page switch when it is on the device, new texture otherwise. */
static void slideshow_apply(Media *media, int target) {
    Slideshow *show = media->show;
    if (!show->items->len) return;
    show->current = slideshow_wrap(show, target);
    SlideshowPlan plan = slideshow_plan(show, show->current);
    if (!plan.write) {
        minitela_show_image_slot(media->builder, plan.slot);
        slideshow_persist(media);
        slideshow_refresh(media);
        return;
    }
    for (int slot = 0; slot < SLIDESHOW_SLOTS; slot++) {
        const char *source = g_ptr_array_index(show->items, slideshow_group_item(show, plan.group_start, slot));
        char *destination = minitela_slot_image_path(slot + 1);
        GError *error = NULL;
        if (!minitela_import_image_to(source, destination, &error)) {
            note_set(media->note, error ? error->message : "Falha ao preparar as imagens.", "mt-error");
            g_clear_error(&error);
            g_free(destination);
            return;
        }
        g_free(destination);
    }
    /* Remember the group now: the vendor refreshes its preview from these files. */
    show->loaded_start = plan.group_start;
    show->loaded_count = show->items->len;
    media->slideshow_sending = TRUE;
    media->own_transfer_ended = FALSE;
    if (!minitela_send(media->builder, NULL, NULL, slideshow_written, media)) {
        media->slideshow_sending = FALSE;
        show->loaded_start = -1;
        note_set(media->note, "A MiniTela está ocupada; tento de novo em instantes.", NULL);
        return;
    }
    slideshow_refresh(media);
}

static void arm(Media *media) {
    media->show->next_at = media->show->running ? g_get_real_time() + slideshow_interval_us(media->show) : 0;
}

static gboolean slideshow_tick(gpointer data) {
    Media *media = data;
    Slideshow *show = media->show;
    gint64 now = g_get_real_time();
    gint64 before = show->next_at;
    gboolean due = slideshow_due(show, now);
    if (before != show->next_at) slideshow_persist(media);       /* (re)armed */
    if (due && !minitela_busy(media->builder)) {
        /* Keep the schedule anchored to the deadline (no drift from slow sends); after a
         * long sleep start counting again from now instead of firing several times. */
        gint64 interval = slideshow_interval_us(show);
        show->next_at += interval;
        if (show->next_at <= now) show->next_at = now + interval;
        slideshow_apply(media, show->current + 1);
        slideshow_persist(media);
    }
    /* the status line shows a countdown */
    static int counter;
    if (++counter % 5 == 0 || due) slideshow_refresh(media);
    return G_SOURCE_CONTINUE;
}

static void vendor_rotation_off(Media *media) {
    GObject *vendor = minitela_get(media->builder, "auto_rotate_img");
    if (GTK_IS_SWITCH(vendor) && gtk_switch_get_active(GTK_SWITCH(vendor))) {
        media->ignore_vendor_switch = TRUE;
        gtk_switch_set_active(GTK_SWITCH(vendor), FALSE);
        media->ignore_vendor_switch = FALSE;
    }
}

static void slideshow_play(GtkButton *button, gpointer data) {
    (void)button;
    Media *media = data;
    Slideshow *show = media->show;
    if (!show->items->len) return;
    show->running = !show->running;
    if (show->running) {
        /* Only one rotation at a time: the vendor's three-image rotation is turned off. */
        vendor_rotation_off(media);
        arm(media);
        if (!minitela_busy(media->builder)) slideshow_apply(media, show->current);
    } else {
        show->next_at = 0;
    }
    slideshow_persist(media);
    slideshow_refresh(media);
}

static void slideshow_step(GtkButton *button, gpointer data) {
    Media *media = data;
    if (minitela_busy(media->builder)) {
        note_set(media->note, "Aguarde o envio em andamento terminar.", NULL);
        return;
    }
    int step = button == GTK_BUTTON(media->previous) ? -1 : 1;
    arm(media);
    slideshow_apply(media, media->show->current + step);
}

static void slideshow_interval_changed(GtkComboBox *combo, gpointer data) {
    Media *media = data;
    int index = gtk_combo_box_get_active(combo);
    if (index < 0 || index >= slideshow_interval_count) return;
    if (media->show->interval == slideshow_intervals[index]) return;
    media->show->interval = slideshow_intervals[index];
    arm(media);
    slideshow_persist(media);
    slideshow_refresh(media);
}

static void slideshow_remove_clicked(GtkButton *button, gpointer data) {
    Media *media = data;
    int index = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button), "mt-index"));
    if (media->slideshow_sending) {
        note_set(media->note, "Aguarde o envio em andamento terminar.", NULL);
        return;
    }
    char *path = slideshow_remove(media->show, index);
    if (path && media->store && g_str_has_prefix(path, media->store)) g_unlink(path);
    g_free(path);
    slideshow_persist(media);
    slideshow_refresh(media);
}

static void slideshow_add_clicked(GtkButton *button, gpointer data) {
    Media *media = data;
    GtkWidget *top = gtk_widget_get_toplevel(GTK_WIDGET(button));
    GtkWidget *chooser = gtk_file_chooser_dialog_new("Adicionar imagens à apresentação",
        GTK_IS_WINDOW(top) ? GTK_WINDOW(top) : NULL, GTK_FILE_CHOOSER_ACTION_OPEN,
        "_Cancelar", GTK_RESPONSE_CANCEL, "_Adicionar", GTK_RESPONSE_ACCEPT, NULL);
    gtk_file_chooser_set_select_multiple(GTK_FILE_CHOOSER(chooser), TRUE);
    GtkFileFilter *filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, "Imagens");
    gtk_file_filter_add_pixbuf_formats(filter);
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(chooser), filter);
    const char *pictures = g_get_user_special_dir(G_USER_DIRECTORY_PICTURES);
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(chooser), pictures ? pictures : g_get_home_dir());
    minitela_size_file_chooser(chooser);
    GSList *files = NULL;
    if (gtk_dialog_run(GTK_DIALOG(chooser)) == GTK_RESPONSE_ACCEPT)
        files = gtk_file_chooser_get_filenames(GTK_FILE_CHOOSER(chooser));
    gtk_widget_destroy(chooser);
    int added = 0, failed = 0;
    g_mkdir_with_parents(media->store, 0700);
    for (GSList *p = files; p; p = p->next) {
        char *base = g_path_get_basename(p->data);
        char *dot = strrchr(base, '.');
        if (dot) *dot = 0;
        char *name = g_strdup_printf("%06d-%s.jpg", g_random_int_range(0, 1000000), base);
        char *destination = g_build_filename(media->store, name, NULL);
        GError *error = NULL;
        if (minitela_import_image_to(p->data, destination, &error)) {
            slideshow_add(media->show, destination);
            added++;
        } else {
            failed++;
            g_clear_error(&error);
        }
        g_free(destination); g_free(name); g_free(base);
    }
    g_slist_free_full(files, g_free);
    if (failed) {
        char *text = g_strdup_printf("%d arquivo(s) não são imagens legíveis e foram ignorados.", failed);
        note_set(media->note, text, "mt-error");
        g_free(text);
    } else if (added) {
        note_set(media->note, "", NULL);
    }
    if (added) {
        slideshow_persist(media);
        slideshow_refresh(media);
    }
}

static GtkWidget *list_row(Media *media, int index) {
    const char *path = g_ptr_array_index(media->show->items, index);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    int size = minitela_px(44);
    GdkPixbuf *pixbuf = gdk_pixbuf_new_from_file_at_size(path, size, size, NULL);
    GtkWidget *thumb = pixbuf ? gtk_image_new_from_pixbuf(pixbuf) : gtk_image_new_from_icon_name("image-missing", GTK_ICON_SIZE_DND);
    g_object_set_data(G_OBJECT(thumb), "mt-native", GINT_TO_POINTER(1));
    if (pixbuf) g_object_unref(pixbuf);
    gtk_box_pack_start(GTK_BOX(row), thumb, FALSE, FALSE, 0);
    GtkWidget *text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_valign(text, GTK_ALIGN_CENTER);
    char *title = g_strdup_printf("%d. %s", index + 1, display_name(path));
    GtkWidget *name = gtk_label_new(title);
    g_free(title);
    gtk_label_set_xalign(GTK_LABEL(name), 0);
    gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_MIDDLE);
    gtk_label_set_max_width_chars(GTK_LABEL(name), 26);
    gtk_box_pack_start(GTK_BOX(text), name, FALSE, FALSE, 0);
    if (index == media->show->current) {
        gboolean shown = !media->slideshow_sending && !slideshow_plan(media->show, index).write;
        GtkWidget *now = gtk_label_new(shown ? "● na telinha" : "● próxima a exibir");
        gtk_label_set_xalign(GTK_LABEL(now), 0);
        gtk_style_context_add_class(gtk_widget_get_style_context(now), "mt-now");
        gtk_box_pack_start(GTK_BOX(text), now, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(row), text, TRUE, TRUE, 0);
    GtkWidget *remove = gtk_button_new_from_icon_name("list-remove-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_widget_set_tooltip_text(remove, "Remover da apresentação");
    gtk_button_set_relief(GTK_BUTTON(remove), GTK_RELIEF_NONE);
    gtk_widget_set_valign(remove, GTK_ALIGN_CENTER);
    g_object_set_data(G_OBJECT(remove), "mt-index", GINT_TO_POINTER(index));
    g_signal_connect(remove, "clicked", G_CALLBACK(slideshow_remove_clicked), media);
    gtk_box_pack_end(GTK_BOX(row), remove, FALSE, FALSE, 0);
    return row;
}

static void slideshow_refresh(Media *media) {
    Slideshow *show = media->show;
    GList *rows = gtk_container_get_children(GTK_CONTAINER(media->list));
    guint count = g_list_length(rows);
    int marked = -1;
    if (rows) marked = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(media->list), "mt-marked")) - 1;
    gboolean rebuild = count != MAX(show->items->len, 1) || marked != show->current ||
        GPOINTER_TO_INT(g_object_get_data(G_OBJECT(media->list), "mt-state")) != (show->running ? 2 : 1) + (slideshow_plan(show, show->current).write ? 0 : 4) + (media->slideshow_sending ? 8 : 0);
    if (rebuild) {
        for (GList *p = rows; p; p = p->next) gtk_widget_destroy(p->data);
        if (!show->items->len) {
            GtkWidget *empty = gtk_label_new("Nenhuma imagem ainda. Use Adicionar imagens.");
            gtk_style_context_add_class(gtk_widget_get_style_context(empty), "mt-muted");
            gtk_widget_set_margin_top(empty, minitela_px(14));
            gtk_widget_set_margin_bottom(empty, minitela_px(14));
            gtk_list_box_insert(GTK_LIST_BOX(media->list), empty, -1);
        }
        for (guint i = 0; i < show->items->len; i++)
            gtk_list_box_insert(GTK_LIST_BOX(media->list), list_row(media, i), -1);
        g_object_set_data(G_OBJECT(media->list), "mt-marked", GINT_TO_POINTER(show->current + 1));
        g_object_set_data(G_OBJECT(media->list), "mt-state",
                          GINT_TO_POINTER((show->running ? 2 : 1) + (slideshow_plan(show, show->current).write ? 0 : 4) + (media->slideshow_sending ? 8 : 0)));
        GList *fresh = gtk_container_get_children(GTK_CONTAINER(media->list));
        for (GList *p = fresh; p; p = p->next) {
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(p->data), FALSE);
            gtk_list_box_row_set_selectable(GTK_LIST_BOX_ROW(p->data), FALSE);
        }
        g_list_free(fresh);
        gtk_widget_show_all(media->list);
    }
    g_list_free(rows);

    gboolean any = show->items->len > 0;
    gboolean sending = media->slideshow_sending;
    gtk_widget_set_sensitive(media->play, any);
    gtk_widget_set_sensitive(media->previous, any && show->items->len > 1 && !sending);
    gtk_widget_set_sensitive(media->next, any && show->items->len > 1 && !sending);
    GtkWidget *label = g_object_get_data(G_OBJECT(media->play), "mt-label");
    gtk_label_set_text(GTK_LABEL(label), show->running ? "Pausar" : "Iniciar");
    GtkWidget *icon = g_object_get_data(G_OBJECT(media->play), "mt-icon");
    if (icon) gtk_image_set_from_icon_name(GTK_IMAGE(icon), show->running ?
        "media-playback-pause-symbolic" : "media-playback-start-symbolic", GTK_ICON_SIZE_BUTTON);
    char *status;
    if (!any) {
        status = g_strdup("Adicione imagens para começar.");
    } else if (sending) {
        status = g_strdup_printf("Enviando o grupo com a imagem %d…", show->current + 1);
    } else if (show->running && show->next_at > 0) {
        GDateTime *at = g_date_time_new_from_unix_local(show->next_at / G_USEC_PER_SEC);
        char *clock = g_date_time_format(at, "%H:%M:%S");
        gint64 left = MAX(0, (show->next_at - g_get_real_time()) / G_USEC_PER_SEC);
        status = g_strdup_printf("Exibindo %d de %u · próxima às %s (em %" G_GINT64_FORMAT ":%02" G_GINT64_FORMAT ")",
                                 show->current + 1, show->items->len, clock, left / 60, left % 60);
        g_free(clock);
        g_date_time_unref(at);
    } else {
        status = g_strdup_printf("Pausada · imagem %d de %u", show->current + 1, show->items->len);
    }
    gtk_label_set_text(GTK_LABEL(media->status), status);
    g_free(status);
}

static void vendor_rotation_changed(GObject *object, GParamSpec *spec, gpointer data) {
    (void)spec;
    Media *media = data;
    if (media->ignore_vendor_switch || !gtk_switch_get_active(GTK_SWITCH(object)) || !media->show->running) return;
    media->show->running = FALSE;
    media->show->next_at = 0;
    slideshow_persist(media);
    slideshow_refresh(media);
    note_set(media->note, "Apresentação pausada: a rotação das três imagens da MiniTela foi ligada.", NULL);
}

static void vendor_transfer_hidden(GtkWidget *window, gpointer data) {
    (void)window;
    Media *media = data;
    if (media->own_transfer_ended || media->slideshow_sending) {
        media->own_transfer_ended = FALSE;
        return;
    }
    /* Someone else changed the texture (GIF, video, fixed images): the group is gone. */
    if (media->show->loaded_start >= 0) {
        media->show->loaded_start = -1;
        slideshow_persist(media);
        slideshow_refresh(media);
    }
}

static void build_images_panel(Media *media, GtkWidget *panel) {
    GtkWidget *fixed = pack(panel, minitela_ui_section("Três imagens fixas",
        "Escolha até três fotos; as setas da prévia alternam entre elas na telinha."));
    GtkWidget *choose = vendor_button(media, "Escolher imagens…", "document-open-symbolic", "choose_image_button", FALSE);
    gtk_widget_set_halign(choose, GTK_ALIGN_START);
    pack(fixed, choose);

    GtkWidget *section = pack(panel, minitela_ui_section("Rotação automática",
        "Uma lista de imagens que se revezam na telinha no intervalo escolhido."));
    GtkWidget *toolbar = pack(section, gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8));
    media->add = minitela_ui_button("Adicionar imagens…", "list-add-symbolic", FALSE);
    g_signal_connect(media->add, "clicked", G_CALLBACK(slideshow_add_clicked), media);
    gtk_box_pack_start(GTK_BOX(toolbar), media->add, FALSE, FALSE, 0);
    GtkWidget *timing = pack(section, gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8));
    GtkWidget *every = gtk_label_new("Trocar a cada");
    gtk_box_pack_start(GTK_BOX(timing), every, FALSE, FALSE, 0);
    media->interval = gtk_combo_box_text_new();
    for (int i = 0; i < slideshow_interval_count; i++) {
        char *text = slideshow_intervals[i] == 60 ? g_strdup("1 hora") : g_strdup_printf("%d minutos", slideshow_intervals[i]);
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(media->interval), text);
        g_free(text);
        if (slideshow_intervals[i] == media->show->interval) gtk_combo_box_set_active(GTK_COMBO_BOX(media->interval), i);
    }
    gtk_style_context_add_class(gtk_widget_get_style_context(media->interval), "mt-combo");
    g_signal_connect(media->interval, "changed", G_CALLBACK(slideshow_interval_changed), media);
    gtk_box_pack_start(GTK_BOX(timing), media->interval, FALSE, FALSE, 0);

    GtkWidget *scroller = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroller), minitela_px(150));
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scroller), minitela_px(230));
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroller), TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(scroller), "mt-list");
    media->list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(media->list), GTK_SELECTION_NONE);
    gtk_container_add(GTK_CONTAINER(scroller), media->list);
    pack(section, scroller);

    GtkWidget *controls = pack(section, gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8));
    media->previous = minitela_ui_button("Anterior", "media-skip-backward-symbolic", FALSE);
    media->play = minitela_ui_button("Iniciar", "media-playback-start-symbolic", TRUE);
    media->next = minitela_ui_button("Próxima", "media-skip-forward-symbolic", FALSE);
    g_signal_connect(media->previous, "clicked", G_CALLBACK(slideshow_step), media);
    g_signal_connect(media->next, "clicked", G_CALLBACK(slideshow_step), media);
    g_signal_connect(media->play, "clicked", G_CALLBACK(slideshow_play), media);
    gtk_box_pack_start(GTK_BOX(controls), media->previous, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(controls), media->play, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(controls), media->next, TRUE, TRUE, 0);
    media->status = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(media->status), 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(media->status), "mt-status");
    pack(section, media->status);
    media->note = pack(panel, minitela_ui_note(""));
    pack(panel, minitela_ui_note(
        "Até 3 imagens: a troca é só um comando de página, instantâneo. Com mais de 3, a cada três trocas o "
        "aplicativo grava um novo grupo de três na MiniTela (cerca de 40 s, com a tela de envio). "
        "A rotação usa as três posições de Imagens e substitui as imagens fixas e o GIF da posição 1."));

    GObject *vendor = minitela_get(media->builder, "auto_rotate_img");
    if (GTK_IS_SWITCH(vendor)) g_signal_connect(vendor, "notify::active", G_CALLBACK(vendor_rotation_changed), media);
    GObject *transfer = minitela_get(media->builder, "on_sending_acf");
    if (GTK_IS_WIDGET(transfer)) g_signal_connect(transfer, "hide", G_CALLBACK(vendor_transfer_hidden), media);
}

static void media_free(gpointer data) {
    Media *media = data;
    if (media->tick) g_source_remove(media->tick);
    if (media->video_process) g_subprocess_force_exit(media->video_process);
    g_clear_object(&media->video_process);
    g_clear_object(&media->video_cancellable);
    slideshow_free(media->show);
    g_free(media->state_path);
    g_free(media->store);
    g_free(media->video_gif);
    g_free(media);
}

void minitela_media_setup(GtkBuilder *builder) {
    if (g_object_get_data(G_OBJECT(builder), "mt-media")) return;
    GtkWidget *gifs = minitela_ui_panel(builder, "gifs");
    GtkWidget *images = minitela_ui_panel(builder, "imagens");
    GtkWidget *video = minitela_ui_panel(builder, "video");
    if (!gifs || !images || !video) return;       /* classic layout: no new panels */
    Media *media = g_new0(Media, 1);
    media->builder = builder;
    media->show = slideshow_new();
    media->state_path = data_path("slideshow.ini");
    media->store = data_path("slideshow");
    slideshow_load(media->show, media->state_path, NULL);
    g_object_set_data_full(G_OBJECT(builder), "mt-media", media, media_free);
    build_gif_panel(media, gifs);
    build_images_panel(media, images);
    build_video_panel(media, video);
    GtkWidget *panels[] = {gifs, images, video};
    for (int i = 0; i < 3; i++) {
        minitela_ui_scale_tree(panels[i]);
        gtk_widget_show_all(panels[i]);
    }
    note_set(media->note, "", NULL);
    note_set(media->video_note, "", NULL);
    GtkWidget *optional[] = {media->video_info, media->video_cancel, media->video_spinner};
    for (int i = 0; i < 3; i++) {
        gtk_widget_set_no_show_all(optional[i], TRUE);
        gtk_widget_hide(optional[i]);
    }
    gtk_widget_set_sensitive(media->video_send, FALSE);
    slideshow_refresh(media);
    media->tick = g_timeout_add_seconds(1, slideshow_tick, media);
}
