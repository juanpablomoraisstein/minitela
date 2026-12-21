/* Layout, scaling and look of the MiniTela window.
 *
 * The vendor window is a fixed GtkBuilder layout drawn at 1x. Under compositors that
 * give X11 clients physical pixels (Hyprland force_zero_scaling, for instance) it shows
 * tiny controls in a large window. Here the same widgets (all vendor ids and signal
 * handlers preserved) are re-arranged into sidebar / header / preview / side panel and
 * every size is multiplied by the monitor scale, computed from its real DPI. */
#define _GNU_SOURCE
#include "minitela.h"
#include <math.h>
#include <string.h>

/* Natural size of the new layout at scale 1 (measured: 1153 x 582). */
#define DESIGN_WIDTH 1160.0
#define DESIGN_HEIGHT 600.0

static double ui_scale = 0;

/* Pure computation, unit tested (linux/test-ui.c):
 * screen width in pixels and millimetres, work area in pixels, optional forced value. */
double minitela_ui_scale_compute(int width_px, int width_mm, int area_width, int area_height, double forced) {
    double k = 0;
    if (forced >= 0.5 && forced <= 4) return floor(forced * 20 + 0.5) / 20;
    /* Pixels per logical pixel: real DPI / 96 (never below 1, never above 3). */
    if (width_mm >= 100 && width_px > 0) k = width_px / (width_mm / 25.4) / 96.0;
    if (k < 1) k = 1;
    k = floor(MIN(k, 3) * 20 + 0.5) / 20;          /* steps of 0.05 */
    /* Never larger than what fits on the work area. */
    if (area_width > 0 && area_height > 0) {
        double fit = MIN(area_width * 0.94 / DESIGN_WIDTH, area_height * 0.90 / DESIGN_HEIGHT);
        fit = floor(fit * 20) / 20;
        if (fit < k) k = MAX(0.75, fit);
    }
    return k;
}

double minitela_ui_scale(void) {
    if (ui_scale > 0) return ui_scale;
    const char *forced = g_getenv("MINITELA_UI_SCALE");
    double force = forced ? g_ascii_strtod(forced, NULL) : 0;
    int width = 0, mm = 0, area_width = 0, area_height = 0;
    GdkDisplay *display = gdk_display_get_default();
    GdkMonitor *monitor = display ? gdk_display_get_primary_monitor(display) : NULL;
    if (!monitor && display && gdk_display_get_n_monitors(display) > 0)
        monitor = gdk_display_get_monitor(display, 0);
    if (monitor) {
        GdkRectangle geometry, area;
        gdk_monitor_get_geometry(monitor, &geometry);
        gdk_monitor_get_workarea(monitor, &area);
        width = geometry.width;
        mm = gdk_monitor_get_width_mm(monitor);
        area_width = area.width;
        area_height = area.height;
    }
    ui_scale = minitela_ui_scale_compute(width, mm, area_width, area_height, force);
    g_message("MiniTela: escala da interface %.2f (monitor %d px, %d mm)", ui_scale, width, mm);
    return ui_scale;
}

int minitela_px(double value) {
    return (int)lround(value * minitela_ui_scale());
}

/* --------------------------------------------------------------- scaling */

static void scale_label(GtkLabel *label, double k) {
    PangoAttrList *current = gtk_label_get_attributes(label);
    if (!current) return;
    PangoAttrList *scaled = pango_attr_list_new();
    GSList *attributes = pango_attr_list_get_attributes(current);
    for (GSList *p = attributes; p; p = p->next) {
        PangoAttribute *attribute = p->data;
        if (attribute->klass->type == PANGO_ATTR_FONT_DESC) {
            PangoFontDescription *desc = ((PangoAttrFontDesc *)attribute)->desc;
            int size = pango_font_description_get_size(desc);
            if (size > 0) {
                if (pango_font_description_get_size_is_absolute(desc))
                    pango_font_description_set_absolute_size(desc, size * k);
                else
                    pango_font_description_set_size(desc, (int)lround(size * k));
            }
        } else if (attribute->klass->type == PANGO_ATTR_SIZE ||
                   attribute->klass->type == PANGO_ATTR_ABSOLUTE_SIZE) {
            ((PangoAttrSize *)attribute)->size = (int)lround(((PangoAttrSize *)attribute)->size * k);
        }
        pango_attr_list_insert(scaled, attribute);
    }
    g_slist_free(attributes);
    gtk_label_set_attributes(label, scaled);
    pango_attr_list_unref(scaled);
}

/* Images keep their pixels and are painted scaled, so pictures and animations that the
 * vendor code loads later are covered too, without copies in memory. */
G_GNUC_BEGIN_IGNORE_DEPRECATIONS
typedef struct {
    GdkPixbufAnimation *animation;
    GdkPixbufAnimationIter *iter;
    guint tick;
} ScaledImage;

static void scaled_image_reset(GtkWidget *widget, ScaledImage *state) {
    if (state->tick) gtk_widget_remove_tick_callback(widget, state->tick);
    state->tick = 0;
    g_clear_object(&state->iter);
    g_clear_object(&state->animation);
}

static gboolean scaled_image_tick(GtkWidget *widget, GdkFrameClock *clock, gpointer data) {
    (void)clock;
    ScaledImage *state = data;
    if (state->iter && gdk_pixbuf_animation_iter_advance(state->iter, NULL)) gtk_widget_queue_draw(widget);
    return G_SOURCE_CONTINUE;
}

static void scaled_image_update(GtkImage *image) {
    ScaledImage *state = g_object_get_data(G_OBJECT(image), "mt-scaled-image");
    double k = minitela_ui_scale();
    int width = -1, height = -1;
    scaled_image_reset(GTK_WIDGET(image), state);
    switch (gtk_image_get_storage_type(image)) {
    case GTK_IMAGE_PIXBUF: {
        GdkPixbuf *pixbuf = gtk_image_get_pixbuf(image);
        if (pixbuf) { width = gdk_pixbuf_get_width(pixbuf); height = gdk_pixbuf_get_height(pixbuf); }
        break;
    }
    case GTK_IMAGE_ANIMATION: {
        GdkPixbufAnimation *animation = gtk_image_get_animation(image);
        if (animation) {
            width = gdk_pixbuf_animation_get_width(animation);
            height = gdk_pixbuf_animation_get_height(animation);
            state->animation = g_object_ref(animation);
            state->iter = gdk_pixbuf_animation_get_iter(animation, NULL);
            if (!gdk_pixbuf_animation_is_static_image(animation))
                state->tick = gtk_widget_add_tick_callback(GTK_WIDGET(image), scaled_image_tick, state, NULL);
        }
        break;
    }
    default:
        break;
    }
    if (width > 0) gtk_widget_set_size_request(GTK_WIDGET(image), (int)lround(width * k), (int)lround(height * k));
    else {
        int *original = g_object_get_data(G_OBJECT(image), "mt-original-size");
        gtk_widget_set_size_request(GTK_WIDGET(image), original[0], original[1]);
    }
    gtk_widget_queue_draw(GTK_WIDGET(image));
}

static void scaled_image_changed(GObject *object, GParamSpec *spec, gpointer data) {
    (void)spec; (void)data;
    scaled_image_update(GTK_IMAGE(object));
}

static gboolean scaled_image_draw(GtkWidget *widget, cairo_t *cr, gpointer data) {
    ScaledImage *state = data;
    GtkImage *image = GTK_IMAGE(widget);
    GdkPixbuf *pixbuf = NULL;
    GtkImageType type = gtk_image_get_storage_type(image);
    if (type == GTK_IMAGE_PIXBUF) pixbuf = gtk_image_get_pixbuf(image);
    else if (type == GTK_IMAGE_ANIMATION && state->iter) pixbuf = gdk_pixbuf_animation_iter_get_pixbuf(state->iter);
    if (!pixbuf) return FALSE;
    double k = minitela_ui_scale();
    double width = gdk_pixbuf_get_width(pixbuf) * k, height = gdk_pixbuf_get_height(pixbuf) * k;
    double x = (gtk_widget_get_allocated_width(widget) - width) / 2;
    double y = (gtk_widget_get_allocated_height(widget) - height) / 2;
    cairo_save(cr);
    cairo_translate(cr, floor(x), floor(y));
    cairo_scale(cr, k, k);
    gdk_cairo_set_source_pixbuf(cr, pixbuf, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_GOOD);
    if (gtk_widget_is_sensitive(widget)) cairo_paint(cr);
    else cairo_paint_with_alpha(cr, 0.5);
    cairo_restore(cr);
    return TRUE;
}

static void scaled_image_free(gpointer data) {
    ScaledImage *state = data;
    g_clear_object(&state->iter);
    g_clear_object(&state->animation);
    g_free(state);
}

static void scaled_image_destroyed(GtkWidget *widget, gpointer data) {
    ScaledImage *state = data;
    if (state->tick) gtk_widget_remove_tick_callback(widget, state->tick);
    state->tick = 0;
}
G_GNUC_END_IGNORE_DEPRECATIONS

static void scale_image(GtkImage *image, double k) {
    int pixel_size = gtk_image_get_pixel_size(image);
    if (pixel_size > 0) gtk_image_set_pixel_size(image, (int)lround(pixel_size * k));
    if (g_object_get_data(G_OBJECT(image), "mt-native")) return;
    int *original = g_new(int, 2);
    gtk_widget_get_size_request(GTK_WIDGET(image), &original[0], &original[1]);
    g_object_set_data_full(G_OBJECT(image), "mt-original-size", original, g_free);
    ScaledImage *state = g_new0(ScaledImage, 1);
    g_object_set_data_full(G_OBJECT(image), "mt-scaled-image", state, scaled_image_free);
    g_signal_connect(image, "draw", G_CALLBACK(scaled_image_draw), state);
    g_signal_connect(image, "destroy", G_CALLBACK(scaled_image_destroyed), state);
    const char *properties[] = {"notify::pixbuf", "notify::pixbuf-animation", "notify::file", "notify::storage-type"};
    for (guint i = 0; i < G_N_ELEMENTS(properties); i++)
        g_signal_connect(image, properties[i], G_CALLBACK(scaled_image_changed), NULL);
    scaled_image_update(image);
}

static void scale_one(GtkWidget *widget, gpointer unused);

static void scale_children(GtkWidget *widget) {
    if (GTK_IS_CONTAINER(widget)) gtk_container_foreach(GTK_CONTAINER(widget), scale_one, NULL);
}

static void scale_one(GtkWidget *widget, gpointer unused) {
    (void)unused;
    if (!g_object_get_data(G_OBJECT(widget), "mt-scaled")) {
        g_object_set_data(G_OBJECT(widget), "mt-scaled", GINT_TO_POINTER(1));
        double k = minitela_ui_scale();
        gtk_widget_set_margin_start(widget, (int)lround(gtk_widget_get_margin_start(widget) * k));
        gtk_widget_set_margin_end(widget, (int)lround(gtk_widget_get_margin_end(widget) * k));
        gtk_widget_set_margin_top(widget, (int)lround(gtk_widget_get_margin_top(widget) * k));
        gtk_widget_set_margin_bottom(widget, (int)lround(gtk_widget_get_margin_bottom(widget) * k));
        if (!GTK_IS_IMAGE(widget)) {
            int width, height;
            gtk_widget_get_size_request(widget, &width, &height);
            gtk_widget_set_size_request(widget, width > 0 ? (int)lround(width * k) : width,
                                        height > 0 ? (int)lround(height * k) : height);
        }
        if (GTK_IS_BOX(widget))
            gtk_box_set_spacing(GTK_BOX(widget), (int)lround(gtk_box_get_spacing(GTK_BOX(widget)) * k));
        if (GTK_IS_GRID(widget)) {
            gtk_grid_set_row_spacing(GTK_GRID(widget), (guint)lround(gtk_grid_get_row_spacing(GTK_GRID(widget)) * k));
            gtk_grid_set_column_spacing(GTK_GRID(widget), (guint)lround(gtk_grid_get_column_spacing(GTK_GRID(widget)) * k));
        }
        if (GTK_IS_FLOW_BOX(widget)) {
            gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(widget), (guint)lround(gtk_flow_box_get_row_spacing(GTK_FLOW_BOX(widget)) * k));
            gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(widget), (guint)lround(gtk_flow_box_get_column_spacing(GTK_FLOW_BOX(widget)) * k));
        }
        if (GTK_IS_LABEL(widget)) scale_label(GTK_LABEL(widget), k);
        if (GTK_IS_IMAGE(widget)) scale_image(GTK_IMAGE(widget), k);
    }
    scale_children(widget);
}

void minitela_ui_scale_tree(GtkWidget *widget) {
    if (!widget) return;
    if (GTK_IS_DIALOG(widget)) {
        /* Message dialogs build their content lazily; scale what exists now. */
        scale_one(widget, NULL);
        return;
    }
    scale_one(widget, NULL);
}

/* ------------------------------------------------------------------ style */

static char *theme_path(const char *name) {
    return g_build_filename(g_get_user_data_dir(), "minitela-images", name, NULL);
}

static gboolean scale_token(const GMatchInfo *match, GString *result, gpointer unused) {
    (void)unused;
    char *number = g_match_info_fetch(match, 1);
    double value = g_ascii_strtod(number, NULL);
    g_string_append_printf(result, "%dpx", MAX(value > 0 ? 1 : 0, minitela_px(value)));
    g_free(number);
    return FALSE;
}

/* theme.css sizes are written as {{12}} (design pixels) and scaled here. */
static void load_theme(void) {
    static gboolean loaded = FALSE;
    if (loaded) return;
    loaded = TRUE;
    char *path = theme_path("theme.css"), *text = NULL;
    if (g_file_get_contents(path, &text, NULL, NULL)) {
        GRegex *token = g_regex_new("\\{\\{\\s*([0-9.]+)\\s*\\}\\}", 0, 0, NULL);
        char *css = g_regex_replace_eval(token, text, -1, 0, 0, scale_token, NULL, NULL);
        GtkCssProvider *provider = gtk_css_provider_new();
        GError *error = NULL;
        if (css && gtk_css_provider_load_from_data(provider, css, -1, &error))
            gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(provider),
                                                      GTK_STYLE_PROVIDER_PRIORITY_USER);
        else
            g_warning("MiniTela: tema ignorado: %s", error ? error->message : "arquivo inválido");
        g_clear_error(&error);
        g_object_unref(provider);
        g_regex_unref(token);
        g_free(css);
    }
    g_free(text);
    g_free(path);
}

/* Hidden for good: the vendor calls gtk_widget_show_all() on the window later. */
static void conceal(GtkWidget *widget) {
    gtk_widget_set_no_show_all(widget, TRUE);
    gtk_widget_hide(widget);
}

static void add_class(GtkWidget *widget, const char *name) {
    gtk_style_context_add_class(gtk_widget_get_style_context(widget), name);
}

static GtkWidget *label_new(const char *text, const char *style) {
    GtkWidget *label = gtk_label_new(text);
    gtk_label_set_xalign(GTK_LABEL(label), 0);
    gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
    /* Wrapped text must not ask for a wide window: it wraps at the panel width. */
    gtk_label_set_max_width_chars(GTK_LABEL(label), 1);
    if (style) add_class(label, style);
    return label;
}

/* Sidebar icons drawn for the new layout (ui_theme.py), loaded at their final size. */
static GtkWidget *icon_new(const char *file, int design_size) {
    /* The vendor's own icons first; the extension only adds the ones it lacks. */
    char *dir = theme_path("ui-theme"), *path = g_build_filename("/usr/share/minitela/resources/icons", file, NULL);
    if (!g_file_test(path, G_FILE_TEST_EXISTS)) {
        g_free(path);
        path = g_build_filename(dir, "icons", file, NULL);
    }
    GdkPixbuf *pixbuf = gdk_pixbuf_new_from_file_at_size(path, minitela_px(design_size), minitela_px(design_size), NULL);
    g_free(dir); g_free(path);
    if (!pixbuf) return NULL;
    GtkWidget *image = gtk_image_new_from_pixbuf(pixbuf);
    g_object_unref(pixbuf);
    g_object_set_data(G_OBJECT(image), "mt-native", GINT_TO_POINTER(1));
    return image;
}

static void replace_icon(GtkWidget *row_menu, const char *file) {
    GList *children = gtk_container_get_children(GTK_CONTAINER(row_menu));
    for (GList *p = children; p; p = p->next)
        if (GTK_IS_IMAGE(p->data)) {
            GtkWidget *fresh = icon_new(file, 30);
            if (fresh) {
                gtk_widget_set_name(fresh, gtk_widget_get_name(GTK_WIDGET(p->data)));
                gtk_box_pack_start(GTK_BOX(row_menu), fresh, FALSE, FALSE, 0);
                gtk_box_reorder_child(GTK_BOX(row_menu), fresh, 0);
                gtk_widget_set_margin_start(fresh, 4);
                gtk_widget_set_margin_end(fresh, 2);
                gtk_widget_set_valign(fresh, GTK_ALIGN_CENTER);
                gtk_widget_show(fresh);
                conceal(GTK_WIDGET(p->data));
            }
            break;
        }
    g_list_free(children);
}

GtkWidget *minitela_ui_section(const char *title, const char *description) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    add_class(box, "mt-section");
    gtk_box_pack_start(GTK_BOX(box), label_new(title, "mt-section-title"), FALSE, FALSE, 0);
    if (description) gtk_box_pack_start(GTK_BOX(box), label_new(description, "mt-muted"), FALSE, FALSE, 0);
    return box;
}

GtkWidget *minitela_ui_button(const char *label, const char *icon, gboolean primary) {
    GtkWidget *button = gtk_button_new();
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(box, GTK_ALIGN_CENTER);
    if (icon) {
        GtkWidget *image = gtk_image_new_from_icon_name(icon, GTK_ICON_SIZE_BUTTON);
        gtk_image_set_pixel_size(GTK_IMAGE(image), 16);
        g_object_set_data(G_OBJECT(image), "mt-native", GINT_TO_POINTER(1));
        gtk_box_pack_start(GTK_BOX(box), image, FALSE, FALSE, 0);
        g_object_set_data(G_OBJECT(button), "mt-icon", image);
    }
    GtkWidget *text = gtk_label_new(label);
    gtk_box_pack_start(GTK_BOX(box), text, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(button), box);
    g_object_set_data(G_OBJECT(button), "mt-label", text);
    add_class(button, "mt-button");
    if (primary) add_class(button, "mt-primary");
    return button;
}

GtkWidget *minitela_ui_note(const char *text) {
    GtkWidget *label = label_new(text, "mt-note");
    return label;
}

/* ----------------------------------------------------------------- layout */

typedef struct {
    const char *stack;          /* vendor (or extension) stack child name */
    const char *panel;
    const char *title;
    const char *subtitle;
} PageInfo;

static const PageInfo pages[] = {
    {"page0", "whats", "WhatsApp", "Mostra na telinha as mensagens que chegam no WhatsApp Web."},
    {"page7", "notas", "Notas", "Um lembrete que fica sempre visível na telinha."},
    {"page1", "notas", "Notas", "Um lembrete que fica sempre visível na telinha."},
    {"page2", "monitor", "Monitor do sistema", "Bateria, Wi-Fi e Bluetooth, atualizados automaticamente."},
    {"page3", "clima", "Clima", "Previsão do tempo para a cidade escolhida."},
    {"page6", "clima", "Clima", "Previsão do tempo para a cidade escolhida."},
    {"page4", "gifs", "GIFs animados", "Uma animação do computador ou da galeria, na primeira posição de Imagens."},
    {"page5", "imagens", "Imagens", "Três imagens fixas ou uma apresentação que troca as imagens sozinha."},
    {"mt_video", "video", "Vídeos", "Um trecho de vídeo convertido em animação para a telinha."},
};

static const char *vendor_menus[] = {"whatsapp_menu", "notas_menu", "monitor_menu", "clima_menu",
                                     "gifs_menu", "imagens_menu", NULL};

typedef struct {
    GtkBuilder *builder;
    GtkWidget *stack, *panels, *title, *subtitle, *video_menu;
    GHashTable *previews;       /* extension page name -> overlay */
} Ui;

static Ui *ui_of(GtkBuilder *builder) {
    return builder ? g_object_get_data(G_OBJECT(builder), "mt-ui") : NULL;
}

GtkWidget *minitela_ui_panel(GtkBuilder *builder, const char *page) {
    Ui *ui = ui_of(builder);
    if (!ui) return NULL;
    GtkWidget *scroller = gtk_stack_get_child_by_name(GTK_STACK(ui->panels), page);
    return scroller ? g_object_get_data(G_OBJECT(scroller), "mt-panel-box") : NULL;
}

GtkWidget *minitela_ui_page_preview(GtkBuilder *builder, const char *page) {
    Ui *ui = ui_of(builder);
    return ui ? g_hash_table_lookup(ui->previews, page) : NULL;
}

static void select_menu(Ui *ui, GtkWidget *menu) {
    for (int i = 0; vendor_menus[i]; i++) {
        GtkWidget *item = GTK_WIDGET(minitela_get(ui->builder, vendor_menus[i]));
        if (item && item != menu) gtk_style_context_remove_class(gtk_widget_get_style_context(item), "page_selected");
    }
    if (ui->video_menu != menu)
        gtk_style_context_remove_class(gtk_widget_get_style_context(ui->video_menu), "page_selected");
    if (menu) add_class(menu, "page_selected");
}

static void page_changed(GObject *stack, GParamSpec *spec, gpointer data) {
    (void)spec;
    Ui *ui = data;
    const char *name = gtk_stack_get_visible_child_name(GTK_STACK(stack));
    for (guint i = 0; i < G_N_ELEMENTS(pages); i++)
        if (!g_strcmp0(name, pages[i].stack)) {
            gtk_label_set_text(GTK_LABEL(ui->title), pages[i].title);
            gtk_label_set_text(GTK_LABEL(ui->subtitle), pages[i].subtitle);
            if (gtk_stack_get_child_by_name(GTK_STACK(ui->panels), pages[i].panel))
                gtk_stack_set_visible_child_name(GTK_STACK(ui->panels), pages[i].panel);
            break;
        }
    if (g_strcmp0(name, "mt_video"))
        gtk_style_context_remove_class(gtk_widget_get_style_context(ui->video_menu), "page_selected");
}

static gboolean video_row_pressed(GtkWidget *row, GdkEventButton *event, gpointer data) {
    (void)row; (void)event;
    Ui *ui = data;
    select_menu(ui, ui->video_menu);
    gtk_stack_set_visible_child_name(GTK_STACK(ui->stack), "mt_video");
    return FALSE;
}

static GtkWidget *panel_new(Ui *ui, const char *name) {
    GtkWidget *scroller = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    /* The panel scrolls inside the height given by the sidebar and the preview. */
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    add_class(box, "mt-panel");
    gtk_container_add(GTK_CONTAINER(scroller), box);
    g_object_set_data(G_OBJECT(scroller), "mt-panel-box", box);
    gtk_stack_add_named(GTK_STACK(ui->panels), scroller, name);
    return box;
}

static void info_panel(Ui *ui, const char *name, const char *title, const char *text, const char *tip) {
    GtkWidget *box = panel_new(ui, name);
    gtk_box_pack_start(GTK_BOX(box), minitela_ui_section(title, text), FALSE, FALSE, 0);
    if (tip) gtk_box_pack_start(GTK_BOX(box), minitela_ui_note(tip), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), minitela_ui_note(
        "Para esta tela aparecer na MiniTela, ligue a chave ao lado do nome na barra lateral. "
        "Com \"Alternar as telas sozinho\" ligado, a telinha passa por todas as telas ligadas."), FALSE, FALSE, 0);
}

/* A page of the extension that looks like the vendor previews (empty device frame). */
static GtkWidget *add_page(Ui *ui, const char *name) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_halign(box, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(box, GTK_ALIGN_CENTER);
    GtkWidget *overlay = gtk_overlay_new();
    GtkWidget *frame = gtk_image_new_from_file("/usr/share/minitela/resources/backgrounds/fundo_choose_city.png");
    add_class(frame, "image");
    gtk_container_add(GTK_CONTAINER(overlay), frame);
    gtk_box_pack_start(GTK_BOX(box), overlay, FALSE, FALSE, 0);
    gtk_stack_add_named(GTK_STACK(ui->stack), box, name);
    g_hash_table_insert(ui->previews, g_strdup(name), overlay);
    gtk_widget_show_all(box);
    return overlay;
}

/* Same text style for every sidebar entry (vendor rows and Vídeos). */
static void nav_label(GtkWidget *label, const char *text) {
    PangoAttrList *attributes = pango_attr_list_new();
    PangoFontDescription *font = pango_font_description_from_string("Montserrat SemiBold 12");
    pango_attr_list_insert(attributes, pango_attr_font_desc_new(font));
    pango_font_description_free(font);
    gtk_label_set_attributes(GTK_LABEL(label), attributes);
    pango_attr_list_unref(attributes);
    if (text) gtk_label_set_text(GTK_LABEL(label), text);
}

static GtkWidget *nav_row(const char *icon, const char *text, GtkWidget **menu_out) {
    GtkWidget *events = gtk_event_box_new();
    gtk_widget_set_halign(events, GTK_ALIGN_FILL);
    GtkWidget *menu = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_size_request(menu, 270, -1);
    GtkWidget *image = icon_new(icon, 30);
    if (image) {
        gtk_widget_set_margin_start(image, 4);
        gtk_widget_set_margin_end(image, 2);
        gtk_widget_set_valign(image, GTK_ALIGN_CENTER);
        gtk_box_pack_start(GTK_BOX(menu), image, FALSE, FALSE, 0);
    }
    GtkWidget *label = gtk_label_new(text);
    nav_label(label, NULL);
    gtk_widget_set_margin_start(label, 11);
    gtk_box_pack_start(GTK_BOX(menu), label, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(events), menu);
    *menu_out = menu;
    return events;
}

static int child_index(GtkWidget *container, GtkWidget *child) {
    GList *children = gtk_container_get_children(GTK_CONTAINER(container));
    int index = g_list_index(children, child);
    g_list_free(children);
    return index;
}

static void reparent(GtkWidget *widget, GtkWidget *box, gboolean expand) {
    g_object_ref(widget);
    gtk_container_remove(GTK_CONTAINER(gtk_widget_get_parent(widget)), widget);
    gtk_box_pack_start(GTK_BOX(box), widget, expand, expand, 0);
    g_object_unref(widget);
}

static char *brightness_value(GtkScale *scale, double value, gpointer unused) {
    (void)scale; (void)unused;
    return g_strdup_printf("%d%%", (int)lround(value));
}

/* The vendor window had a fixed 820x490 size: grow it to the new content, within the
 * monitor work area, each time it is shown. Window managers apply the size reliably only
 * after the window is mapped, hence the short delay. */
static gboolean fit_window_now(gpointer data) {
    GtkWidget *window = data;
    GtkWidget *child = gtk_bin_get_child(GTK_BIN(window));
    int attempt = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(window), "mt-fit"));
    if (!child || !gtk_widget_get_mapped(window)) {
        g_object_set_data(G_OBJECT(window), "mt-fit", NULL);
        return G_SOURCE_REMOVE;
    }
    GtkRequisition minimum, natural;
    gtk_widget_get_preferred_size(child, &minimum, &natural);
    int width = natural.width, height = natural.height;
    GdkDisplay *display = gtk_widget_get_display(window);
    GdkWindow *surface = gtk_widget_get_window(window);
    GdkMonitor *monitor = surface ? gdk_display_get_monitor_at_window(display, surface) : NULL;
    if (!monitor) monitor = gdk_display_get_primary_monitor(display);
    if (monitor) {
        GdkRectangle area;
        gdk_monitor_get_workarea(monitor, &area);
        width = MIN(width, area.width * 96 / 100);
        height = MIN(height, area.height * 94 / 100);
    }
    /* The real X window size (gtk_window_get_size reports what was requested). */
    int current_width = gdk_window_get_width(surface), current_height = gdk_window_get_height(surface);
    if (ABS(current_width - width) <= 2 && ABS(current_height - height) <= 2) {
        g_object_set_data(G_OBJECT(window), "mt-fit", NULL);
        return G_SOURCE_REMOVE;
    }
    if (attempt == 1)
        g_message("MiniTela: janela %dx%d (conteúdo %dx%d, escala %.2f)", width, height,
                  natural.width, natural.height, minitela_ui_scale());
    /* GTK skips a request equal to its previous one, even when the window manager
     * overrode it, so retries go to the X window directly. */
    gtk_window_resize(GTK_WINDOW(window), width, height);
    if (attempt > 1) gdk_window_resize(surface, width, height);
    /* Some window managers apply their own size right after mapping: check again. */
    if (attempt >= 12) {
        g_object_set_data(G_OBJECT(window), "mt-fit", NULL);
        return G_SOURCE_REMOVE;
    }
    g_object_set_data(G_OBJECT(window), "mt-fit", GINT_TO_POINTER(attempt + 1));
    return G_SOURCE_CONTINUE;
}

static void fit_window(GtkWidget *window, gpointer unused) {
    (void)unused;
    if (g_object_get_data(G_OBJECT(window), "mt-fit")) return;
    g_object_set_data(G_OBJECT(window), "mt-fit", GINT_TO_POINTER(1));
    g_timeout_add_full(G_PRIORITY_DEFAULT, 250, fit_window_now, g_object_ref(window), g_object_unref);
}

static void ui_free(gpointer data) {
    Ui *ui = data;
    g_hash_table_unref(ui->previews);
    g_free(ui);
}

gboolean minitela_ui_setup(GtkBuilder *builder) {
    if (ui_of(builder)) return TRUE;
    GtkWidget *window = GTK_WIDGET(minitela_get(builder, "minitela"));
    GtkWidget *stack = GTK_WIDGET(minitela_get(builder, "menu_stack"));
    GtkWidget *first_row = GTK_WIDGET(minitela_get(builder, "whatsapp_event_box"));
    GtkWidget *last_row = GTK_WIDGET(minitela_get(builder, "image_event_box"));
    GtkWidget *brightness = GTK_WIDGET(minitela_get(builder, "brightness_scale"));
    GtkWidget *rotate = GTK_WIDGET(minitela_get(builder, "auto_rotate_switch"));
    GtkWidget *doubts = GTK_WIDGET(minitela_get(builder, "doubts_about_use"));
    if (!GTK_IS_WINDOW(window) || !GTK_IS_STACK(stack) || !GTK_IS_EVENT_BOX(first_row) ||
        !GTK_IS_EVENT_BOX(last_row) || !GTK_IS_SCALE(brightness) || !GTK_IS_SWITCH(rotate) || !GTK_IS_BUTTON(doubts))
        return FALSE;
    GtkWidget *sidebar = gtk_widget_get_parent(first_row);
    GtkWidget *root = sidebar ? gtk_widget_get_parent(sidebar) : NULL;
    GtkWidget *stack_box = gtk_widget_get_parent(stack);
    GtkWidget *right = stack_box ? gtk_widget_get_parent(stack_box) : NULL;
    GtkWidget *brightness_box = gtk_widget_get_parent(gtk_widget_get_parent(brightness));
    GtkWidget *rotate_row = gtk_widget_get_parent(rotate);
    if (!GTK_IS_BOX(sidebar) || !GTK_IS_BOX(root) || !GTK_IS_BOX(stack_box) || !GTK_IS_BOX(right) ||
        gtk_widget_get_parent(right) != root || gtk_widget_get_parent(last_row) != sidebar ||
        !GTK_IS_BOX(brightness_box) || gtk_widget_get_parent(rotate_row) != sidebar)
        return FALSE;

    minitela_ui_scale();
    load_theme();
    Ui *ui = g_new0(Ui, 1);
    ui->builder = builder;
    ui->stack = stack;
    ui->previews = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    g_object_set_data_full(G_OBJECT(builder), "mt-ui", ui, ui_free);

    gtk_window_set_title(GTK_WINDOW(window), "MiniTela");
    gtk_window_set_resizable(GTK_WINDOW(window), TRUE);
    g_signal_connect(window, "map", G_CALLBACK(fit_window), NULL);
    add_class(window, "mt-window");
    gtk_widget_set_halign(root, GTK_ALIGN_FILL);
    gtk_widget_set_valign(root, GTK_ALIGN_FILL);
    gtk_widget_set_hexpand(root, TRUE);
    gtk_widget_set_vexpand(root, TRUE);
    gtk_box_set_spacing(GTK_BOX(root), 0);

    /* ---- sidebar: brand, screens, media, options */
    add_class(sidebar, "mt-sidebar");
    gtk_widget_set_valign(sidebar, GTK_ALIGN_FILL);
    gtk_widget_set_margin_start(sidebar, 0);
    gtk_widget_set_margin_top(sidebar, 0);
    gtk_box_set_spacing(GTK_BOX(sidebar), 2);
    GList *children = gtk_container_get_children(GTK_CONTAINER(sidebar));
    if (children && GTK_IS_LABEL(children->data)) conceal(GTK_WIDGET(children->data));
    g_list_free(children);

    GtkWidget *brand = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    add_class(brand, "mt-brand");
    GdkPixbuf *logo = gdk_pixbuf_new_from_file_at_size("/usr/share/minitela/resources/minitelaIcon.png",
                                                       minitela_px(40), minitela_px(40), NULL);
    if (logo) {
        GtkWidget *image = gtk_image_new_from_pixbuf(logo);
        g_object_set_data(G_OBJECT(image), "mt-native", GINT_TO_POINTER(1));
        gtk_box_pack_start(GTK_BOX(brand), image, FALSE, FALSE, 0);
        g_object_unref(logo);
    }
    GtkWidget *brand_text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_valign(brand_text, GTK_ALIGN_CENTER);
    GtkWidget *name = label_new("MiniTela", "mt-brand-name"), *model = label_new("Positivo Vision R15M", "mt-muted");
    gtk_label_set_line_wrap(GTK_LABEL(name), FALSE);
    gtk_label_set_line_wrap(GTK_LABEL(model), FALSE);
    gtk_box_pack_start(GTK_BOX(brand_text), name, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(brand_text), model, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(brand), brand_text, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sidebar), brand, FALSE, FALSE, 0);
    gtk_box_reorder_child(GTK_BOX(sidebar), brand, 0);
    GtkWidget *screens = label_new("TELAS", "mt-caption");
    gtk_box_pack_start(GTK_BOX(sidebar), screens, FALSE, FALSE, 0);
    gtk_box_reorder_child(GTK_BOX(sidebar), screens, child_index(sidebar, first_row));

    static const char *icons[][3] = {
        {"whatsapp_menu", "whats.png", "WhatsApp"}, {"notas_menu", "lembretes.png", "Notas"},
        {"monitor_menu", "monitor.png", "Monitor"}, {"clima_menu", "clima.png", "Clima"},
        {"gifs_menu", "gifs.png", "GIFs"}, {"imagens_menu", "imagens.png", "Imagens"}};
    for (guint i = 0; i < G_N_ELEMENTS(icons); i++) {
        GtkWidget *menu = GTK_WIDGET(minitela_get(builder, icons[i][0]));
        if (GTK_IS_BOX(menu)) {
            replace_icon(menu, icons[i][1]);
            add_class(menu, "mt-nav");
            GList *items = gtk_container_get_children(GTK_CONTAINER(menu));
            for (GList *p = items; p; p = p->next)
                if (GTK_IS_LABEL(p->data)) nav_label(GTK_WIDGET(p->data), icons[i][2]);
            g_list_free(items);
        }
    }

    int position = child_index(sidebar, last_row) + 1;
    GtkWidget *media = label_new("MÍDIA", "mt-caption");
    gtk_box_pack_start(GTK_BOX(sidebar), media, FALSE, FALSE, 0);
    gtk_box_reorder_child(GTK_BOX(sidebar), media, position++);
    GtkWidget *video_row = nav_row("video.png", "Vídeos", &ui->video_menu);
    add_class(ui->video_menu, "mt-nav");
    gtk_box_pack_start(GTK_BOX(sidebar), video_row, FALSE, FALSE, 0);
    gtk_box_reorder_child(GTK_BOX(sidebar), video_row, position++);
    g_signal_connect(video_row, "button-press-event", G_CALLBACK(video_row_pressed), ui);

    GtkWidget *options = label_new("OPÇÕES", "mt-caption");
    gtk_box_pack_start(GTK_BOX(sidebar), options, FALSE, FALSE, 0);
    gtk_box_reorder_child(GTK_BOX(sidebar), options, child_index(sidebar, rotate_row));
    gtk_widget_set_halign(rotate_row, GTK_ALIGN_FILL);
    add_class(rotate_row, "mt-option");
    children = gtk_container_get_children(GTK_CONTAINER(rotate_row));
    for (GList *p = children; p; p = p->next)
        if (GTK_IS_LABEL(p->data)) {
            gtk_label_set_attributes(GTK_LABEL(p->data), NULL);
            gtk_label_set_text(GTK_LABEL(p->data), "Alternar as telas sozinho");
            gtk_widget_set_hexpand(GTK_WIDGET(p->data), TRUE);
            gtk_widget_set_halign(GTK_WIDGET(p->data), GTK_ALIGN_START);
            add_class(GTK_WIDGET(p->data), "mt-option-label");
        }
    g_list_free(children);
    gtk_widget_set_margin_start(rotate, 0);
    gtk_widget_set_halign(rotate, GTK_ALIGN_END);

    /* brightness: from under the preview to the sidebar, with a live percentage */
    GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(spacer, TRUE);
    gtk_box_pack_start(GTK_BOX(sidebar), spacer, TRUE, TRUE, 0);
    gtk_box_reorder_child(GTK_BOX(sidebar), spacer, child_index(sidebar, doubts));
    reparent(brightness_box, sidebar, FALSE);
    gtk_box_reorder_child(GTK_BOX(sidebar), brightness_box, child_index(sidebar, doubts));
    gtk_orientable_set_orientation(GTK_ORIENTABLE(brightness_box), GTK_ORIENTATION_VERTICAL);
    gtk_widget_set_halign(brightness_box, GTK_ALIGN_FILL);
    add_class(brightness_box, "mt-option");
    children = gtk_container_get_children(GTK_CONTAINER(brightness_box));
    for (GList *p = children; p; p = p->next)
        if (GTK_IS_LABEL(p->data)) {
            gtk_label_set_attributes(GTK_LABEL(p->data), NULL);
            gtk_label_set_text(GTK_LABEL(p->data), "Brilho da tela");
            gtk_widget_set_halign(GTK_WIDGET(p->data), GTK_ALIGN_START);
            add_class(GTK_WIDGET(p->data), "mt-option-label");
        } else if (GTK_IS_BOX(p->data)) {
            gtk_widget_set_hexpand(GTK_WIDGET(p->data), TRUE);
            GList *inner = gtk_container_get_children(GTK_CONTAINER(p->data));
            for (GList *q = inner; q; q = q->next)
                if (GTK_IS_LABEL(q->data)) conceal(GTK_WIDGET(q->data));   /* fixed tick text */
            g_list_free(inner);
        }
    g_list_free(children);
    gtk_widget_set_size_request(brightness, -1, -1);
    gtk_widget_set_hexpand(brightness, TRUE);
    gtk_scale_set_draw_value(GTK_SCALE(brightness), TRUE);
    gtk_scale_set_value_pos(GTK_SCALE(brightness), GTK_POS_RIGHT);
    g_signal_connect(brightness, "format-value", G_CALLBACK(brightness_value), NULL);
    gtk_widget_set_halign(doubts, GTK_ALIGN_FILL);
    gtk_widget_set_size_request(doubts, -1, -1);

    /* ---- main area: header, preview card, side panel */
    GtkWidget *main = gtk_box_new(GTK_ORIENTATION_VERTICAL, 18);
    add_class(main, "mt-main");
    gtk_widget_set_hexpand(main, TRUE);
    gtk_widget_set_vexpand(main, TRUE);
    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    ui->title = label_new("", "mt-title");
    ui->subtitle = label_new("", "mt-subtitle");
    gtk_box_pack_start(GTK_BOX(header), ui->title, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(header), ui->subtitle, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(main), header, FALSE, FALSE, 0);

    GtkWidget *body = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 22);
    gtk_widget_set_vexpand(body, TRUE);
    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    add_class(card, "mt-card");
    gtk_widget_set_valign(card, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(card), label_new("PRÉVIA DA TELINHA", "mt-caption"), FALSE, FALSE, 0);
    reparent(stack_box, card, FALSE);
    gtk_widget_set_size_request(stack_box, -1, -1);
    gtk_widget_set_margin_top(stack_box, 0);
    gtk_widget_set_vexpand(stack_box, FALSE);
    gtk_widget_set_hexpand(stack_box, FALSE);
    gtk_box_pack_start(GTK_BOX(body), card, FALSE, FALSE, 0);

    ui->panels = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(ui->panels), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_vhomogeneous(GTK_STACK(ui->panels), FALSE);
    gtk_widget_set_hexpand(ui->panels, TRUE);
    gtk_widget_set_size_request(ui->panels, 380, -1);
    add_class(ui->panels, "mt-panels");
    gtk_box_pack_start(GTK_BOX(body), ui->panels, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(main), body, TRUE, TRUE, 0);

    gtk_widget_destroy(right);          /* emptied: its preview and brightness moved */
    gtk_box_pack_start(GTK_BOX(root), main, TRUE, TRUE, 0);

    info_panel(ui, "whats", "Notificações do WhatsApp",
               "Clique em \"Clique para ativar seu Whatsapp\" na prévia e leia o QR code com o celular. "
               "As mensagens recebidas aparecem na telinha com remetente e texto.", NULL);
    info_panel(ui, "notas", "Lembrete",
               "Clique na área de texto da prévia, escreva o lembrete e use Aplicar.",
               "O texto aparece na telinha como uma nota fixa.");
    info_panel(ui, "monitor", "Informações do computador",
               "Mostra a carga da bateria, a rede Wi-Fi conectada e o dispositivo Bluetooth.", NULL);
    info_panel(ui, "clima", "Previsão do tempo",
               "Use Escolher cidade na prévia para definir a cidade. A telinha mostra hoje e os próximos dias.", NULL);
    panel_new(ui, "gifs");
    panel_new(ui, "imagens");
    panel_new(ui, "video");
    add_page(ui, "mt_video");

    g_signal_connect(stack, "notify::visible-child-name", G_CALLBACK(page_changed), ui);
    gtk_widget_show_all(main);
    gtk_widget_show_all(video_row);
    gtk_widget_show(brand); gtk_widget_show_all(brand);
    gtk_widget_show(screens); gtk_widget_show(media); gtk_widget_show(options); gtk_widget_show(spacer);
    page_changed(G_OBJECT(stack), NULL, ui);
    minitela_ui_scale_tree(window);
    if (gtk_widget_get_mapped(window)) fit_window(window, NULL);
    return TRUE;
}
