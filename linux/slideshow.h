/* Automatic image rotation: scheduling and persistence, without GTK.
 *
 * The device keeps three still images (pages "Imagens" 1-3). Switching among them is a
 * page command (no flash write); showing any other image needs a new texture with a
 * new group of three. The plan functions below decide which of the two is needed. */
#pragma once
#include <glib.h>

G_BEGIN_DECLS

#define SLIDESHOW_SLOTS 3

/* Exactly the intervals offered to the user, in minutes. */
extern const int slideshow_intervals[];
extern const int slideshow_interval_count;

typedef struct {
    GPtrArray *items;        /* owned file paths, in display order */
    int interval;            /* minutes, one of slideshow_intervals */
    int current;             /* index of the image on screen (or to show next) */
    gboolean running;
    int loaded_start;        /* first item of the group on the device, -1 if unknown */
    int loaded_count;        /* list size when that group was written */
    gint64 next_at;          /* wall-clock microseconds of the next switch, 0 if none */
} Slideshow;

typedef struct {
    gboolean write;          /* a new texture is needed */
    int group_start;         /* first item of the group to write (when write) */
    int slot;                /* 0-2: device position that shows the target */
} SlideshowPlan;

Slideshow *slideshow_new(void);
void slideshow_free(Slideshow *show);

gboolean slideshow_valid_interval(int minutes);
int slideshow_wrap(const Slideshow *show, int index);
/* Item shown in device slot `slot` for a group that starts at `start`. */
int slideshow_group_item(const Slideshow *show, int start, int slot);
SlideshowPlan slideshow_plan(const Slideshow *show, int target);
/* Interval in microseconds; MINITELA_SLIDESHOW_TIME_SCALE (tests) divides it. */
gint64 slideshow_interval_us(const Slideshow *show);
/* TRUE when `now` reached the deadline. A clock that jumped backwards by more than one
 * interval re-arms the deadline instead of firing late or never. */
gboolean slideshow_due(Slideshow *show, gint64 now);

void slideshow_add(Slideshow *show, const char *path);
/* Removes item `index`, keeping `current` on the same picture when possible.
 * Returns the removed path (caller frees) or NULL. */
char *slideshow_remove(Slideshow *show, int index);

gboolean slideshow_load(Slideshow *show, const char *path, GError **error);
gboolean slideshow_save(const Slideshow *show, const char *path, GError **error);

G_END_DECLS
