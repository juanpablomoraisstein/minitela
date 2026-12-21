/* Shared declarations of the MiniTela GTK extension (libminitela-images.so). */
#pragma once
#include <gtk/gtk.h>

G_BEGIN_DECLS

/* ---------------------------------------------------------------- images.c */

/* The real gtk_builder_get_object (the extension interposes the public one). */
GObject *minitela_get(GtkBuilder *builder, const char *id);
/* Normalised 215x215 JPEG on white, the format of the vendor's image previews. */
gboolean minitela_import_image(const char *source, int slot, GError **error);
gboolean minitela_import_image_to(const char *source, const char *destination, GError **error);
char *minitela_slot_image_path(int slot);
GtkWidget *minitela_gif_preview(GdkPixbufAnimation *animation);
void minitela_choose_gif(GtkButton *button, gpointer builder);
void minitela_message(GtkWidget *near, GtkMessageType type, const char *title, const char *detail);
gboolean minitela_is_picture(const char *path);
void minitela_size_file_chooser(GtkWidget *dialog);

/* Writing a new texture: compile-images.py, then the vendor's own transfer.
 * kind: NULL (the three still images), "gif" or "video" (source = file).
 * `done` runs once, with TRUE when the vendor transfer finished. Only one at a time. */
typedef void (*MinitelaSendDone)(gboolean ok, const char *message, gpointer data);
gboolean minitela_send(GtkBuilder *builder, const char *kind, const char *source,
                       MinitelaSendDone done, gpointer data);
gboolean minitela_busy(GtkBuilder *builder);

/* Device image position 0-2 (page command only, no flash write). */
int minitela_image_slot(GtkBuilder *builder);
void minitela_show_image_slot(GtkBuilder *builder, int slot);
/* After a new texture the device shows image position 1: remember that. */
void minitela_image_slot_reset(GtkBuilder *builder);

/* -------------------------------------------------------------------- ui.c */

double minitela_ui_scale(void);
double minitela_ui_scale_compute(int width_px, int width_mm, int area_width, int area_height, double forced);
int minitela_px(double value);
/* Scales margins, sizes, spacing, label fonts and draws images at the UI scale. */
void minitela_ui_scale_tree(GtkWidget *widget);
/* Rebuilds the main window layout; FALSE if the vendor layout was not recognised. */
gboolean minitela_ui_setup(GtkBuilder *builder);
/* Side panel of a page ("gifs", "imagens", "video", ...), NULL without the new layout. */
GtkWidget *minitela_ui_panel(GtkBuilder *builder, const char *page);
/* Preview area of the extension's own pages (same frame as the vendor previews). */
GtkWidget *minitela_ui_page_preview(GtkBuilder *builder, const char *page);
GtkWidget *minitela_ui_section(const char *title, const char *description);
GtkWidget *minitela_ui_button(const char *label, const char *icon, gboolean primary);
GtkWidget *minitela_ui_note(const char *text);

/* ----------------------------------------------------------------- media.c */

void minitela_media_setup(GtkBuilder *builder);

G_END_DECLS
