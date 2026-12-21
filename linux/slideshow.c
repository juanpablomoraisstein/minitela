#include "slideshow.h"
#include <stdlib.h>
#include <string.h>

const int slideshow_intervals[] = {5, 10, 15, 20, 30, 40, 50, 60};
const int slideshow_interval_count = G_N_ELEMENTS(slideshow_intervals);

Slideshow *slideshow_new(void) {
    Slideshow *show = g_new0(Slideshow, 1);
    show->items = g_ptr_array_new_with_free_func(g_free);
    show->interval = 5;
    show->loaded_start = -1;
    return show;
}

void slideshow_free(Slideshow *show) {
    if (!show) return;
    g_ptr_array_unref(show->items);
    g_free(show);
}

gboolean slideshow_valid_interval(int minutes) {
    for (int i = 0; i < slideshow_interval_count; i++)
        if (slideshow_intervals[i] == minutes) return TRUE;
    return FALSE;
}

int slideshow_wrap(const Slideshow *show, int index) {
    int n = (int)show->items->len;
    if (n == 0) return 0;
    return ((index % n) + n) % n;
}

int slideshow_group_item(const Slideshow *show, int start, int slot) {
    /* With fewer than three images the spare positions repeat the list. */
    return slideshow_wrap(show, start + slot);
}

SlideshowPlan slideshow_plan(const Slideshow *show, int target) {
    SlideshowPlan plan = {FALSE, 0, 0};
    int n = (int)show->items->len;
    if (n == 0) return plan;
    target = slideshow_wrap(show, target);
    gboolean loaded = show->loaded_start >= 0 && show->loaded_count == n;
    if (n <= SLIDESHOW_SLOTS) {
        /* Every image fits on the device at once: group starts at 0, slot = index. */
        if (!loaded || show->loaded_start != 0) {
            plan.write = TRUE;
            plan.group_start = 0;
        }
        plan.slot = target;
        return plan;
    }
    if (loaded) {
        for (int slot = 0; slot < SLIDESHOW_SLOTS; slot++)
            if (slideshow_group_item(show, show->loaded_start, slot) == target) {
                plan.slot = slot;
                return plan;
            }
    }
    plan.write = TRUE;
    plan.group_start = target;
    plan.slot = 0;
    return plan;
}

gint64 slideshow_interval_us(const Slideshow *show) {
    gint64 us = (gint64)show->interval * 60 * G_USEC_PER_SEC;
    const char *scale = g_getenv("MINITELA_SLIDESHOW_TIME_SCALE");
    if (scale) {
        double factor = g_ascii_strtod(scale, NULL);
        if (factor >= 1 && factor <= 100000) us = (gint64)(us / factor);
    }
    return MAX(us, G_USEC_PER_SEC);
}

gboolean slideshow_due(Slideshow *show, gint64 now) {
    if (!show->running || show->items->len == 0) return FALSE;
    gint64 interval = slideshow_interval_us(show);
    if (show->next_at == 0 || show->next_at - now > interval * 2) {
        /* Never armed, or the clock went backwards: count a full interval from now. */
        show->next_at = now + interval;
        return FALSE;
    }
    return now >= show->next_at;
}

void slideshow_add(Slideshow *show, const char *path) {
    g_ptr_array_add(show->items, g_strdup(path));
}

char *slideshow_remove(Slideshow *show, int index) {
    int n = (int)show->items->len;
    if (index < 0 || index >= n) return NULL;
    char *path = g_strdup(g_ptr_array_index(show->items, index));
    g_ptr_array_remove_index(show->items, index);
    n--;
    if (index < show->current) show->current--;
    if (n == 0) {
        show->current = 0;
        show->running = FALSE;
        show->next_at = 0;
    } else if (show->current >= n) {
        show->current = 0;
    }
    /* The group on the device no longer matches the list. */
    show->loaded_start = -1;
    return path;
}

gboolean slideshow_load(Slideshow *show, const char *path, GError **error) {
    GKeyFile *key = g_key_file_new();
    if (!g_key_file_load_from_file(key, path, G_KEY_FILE_NONE, error)) {
        g_key_file_unref(key);
        return FALSE;
    }
    g_ptr_array_set_size(show->items, 0);
    gsize count = 0;
    char **items = g_key_file_get_string_list(key, "slideshow", "items", &count, NULL);
    for (gsize i = 0; items && i < count; i++)
        if (g_file_test(items[i], G_FILE_TEST_IS_REGULAR)) slideshow_add(show, items[i]);
    g_strfreev(items);
    int interval = g_key_file_get_integer(key, "slideshow", "interval", NULL);
    show->interval = slideshow_valid_interval(interval) ? interval : 5;
    show->current = slideshow_wrap(show, g_key_file_get_integer(key, "slideshow", "current", NULL));
    show->running = g_key_file_get_boolean(key, "slideshow", "running", NULL) && show->items->len > 0;
    gboolean has_loaded = g_key_file_has_key(key, "slideshow", "loaded-start", NULL);
    show->loaded_start = has_loaded ? g_key_file_get_integer(key, "slideshow", "loaded-start", NULL) : -1;
    show->loaded_count = g_key_file_get_integer(key, "slideshow", "loaded-count", NULL);
    /* Items that vanished from disk invalidate the remembered group. */
    if (show->loaded_count != (int)show->items->len) show->loaded_start = -1;
    char *next = g_key_file_get_string(key, "slideshow", "next-at", NULL);
    show->next_at = next ? g_ascii_strtoll(next, NULL, 10) : 0;
    g_free(next);
    g_key_file_unref(key);
    return TRUE;
}

gboolean slideshow_save(const Slideshow *show, const char *path, GError **error) {
    GKeyFile *key = g_key_file_new();
    g_key_file_set_string_list(key, "slideshow", "items",
                               (const char *const *)show->items->pdata, show->items->len);
    g_key_file_set_integer(key, "slideshow", "interval", show->interval);
    g_key_file_set_integer(key, "slideshow", "current", show->current);
    g_key_file_set_boolean(key, "slideshow", "running", show->running);
    if (show->loaded_start >= 0) {
        g_key_file_set_integer(key, "slideshow", "loaded-start", show->loaded_start);
        g_key_file_set_integer(key, "slideshow", "loaded-count", show->loaded_count);
    }
    char *next = g_strdup_printf("%" G_GINT64_FORMAT, show->next_at);
    g_key_file_set_string(key, "slideshow", "next-at", next);
    g_free(next);
    gsize length = 0;
    char *data = g_key_file_to_data(key, &length, NULL);
    char *dir = g_path_get_dirname(path);
    gboolean ok = g_mkdir_with_parents(dir, 0700) == 0 &&
        g_file_set_contents_full(path, data, length,
            G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE, 0600, error);
    if (!ok && error && !*error)
        g_set_error_literal(error, G_FILE_ERROR, G_FILE_ERROR_FAILED, "não foi possível criar a pasta");
    g_free(dir);
    g_free(data);
    g_key_file_unref(key);
    return ok;
}
