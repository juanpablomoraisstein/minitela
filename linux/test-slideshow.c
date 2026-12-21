/* Unit tests for the rotation scheduler (no GTK, no device).
 *   cc -o /tmp/t linux/test-slideshow.c linux/slideshow.c $(pkg-config --cflags --libs glib-2.0) && /tmp/t */
#include "slideshow.h"
#include <glib/gstdio.h>

#define MIN_US ((gint64)60 * G_USEC_PER_SEC)

static Slideshow *with_items(int n) {
    Slideshow *show = slideshow_new();
    for (int i = 0; i < n; i++) {
        char *name = g_strdup_printf("/tmp/item%d.jpg", i);
        slideshow_add(show, name);
        g_free(name);
    }
    return show;
}

static void test_intervals(void) {
    const int expected[] = {5, 10, 15, 20, 30, 40, 50, 60};
    g_assert_cmpint(slideshow_interval_count, ==, 8);
    for (int i = 0; i < 8; i++) g_assert_cmpint(slideshow_intervals[i], ==, expected[i]);
    g_assert_false(slideshow_valid_interval(1));
    g_assert_false(slideshow_valid_interval(45));
    Slideshow *show = with_items(1);
    for (int i = 0; i < 8; i++) {
        show->interval = expected[i];
        g_assert_cmpint(slideshow_interval_us(show), ==, expected[i] * MIN_US);
    }
    slideshow_free(show);
}

static void test_small_lists_never_rewrite(void) {
    for (int n = 1; n <= 3; n++) {
        Slideshow *show = with_items(n);
        SlideshowPlan first = slideshow_plan(show, 0);
        g_assert_true(first.write);
        g_assert_cmpint(first.group_start, ==, 0);
        show->loaded_start = 0;
        show->loaded_count = n;
        /* Two full cycles: only page switches. */
        for (int step = 0; step < 2 * n; step++) {
            SlideshowPlan plan = slideshow_plan(show, step);
            g_assert_false(plan.write);
            g_assert_cmpint(plan.slot, ==, step % n);
        }
        slideshow_free(show);
    }
}

static void test_large_lists_write_groups(void) {
    Slideshow *show = with_items(7);
    int writes = 0;
    for (int target = 0; target < 14; target++) {
        SlideshowPlan plan = slideshow_plan(show, target);
        if (plan.write) {
            writes++;
            show->loaded_start = plan.group_start;
            show->loaded_count = 7;
        }
        /* The slot always shows the requested picture. */
        g_assert_cmpint(slideshow_group_item(show, show->loaded_start, plan.slot), ==, target % 7);
    }
    /* 14 switches over groups of three: one write per three images. */
    g_assert_cmpint(writes, ==, 5);
    /* Going back to the previous picture inside the group needs no write. */
    show->loaded_start = 3;
    SlideshowPlan back = slideshow_plan(show, 4);
    g_assert_false(back.write);
    g_assert_cmpint(back.slot, ==, 1);
    /* A group that wraps around the end of the list (5, 6, 0). */
    show->loaded_start = 5;
    SlideshowPlan wrap = slideshow_plan(show, 0);
    g_assert_false(wrap.write);
    g_assert_cmpint(wrap.slot, ==, 2);
    slideshow_free(show);
}

static void test_list_change_invalidates_group(void) {
    Slideshow *show = with_items(5);
    show->loaded_start = 0;
    show->loaded_count = 5;
    slideshow_add(show, "/tmp/new.jpg");
    g_assert_true(slideshow_plan(show, 0).write);
    show->loaded_count = 6;
    show->current = 4;
    g_free(slideshow_remove(show, 1));
    g_assert_cmpint(show->current, ==, 3);           /* same picture stays current */
    g_assert_cmpint(show->loaded_start, ==, -1);
    show->current = 4;
    g_free(slideshow_remove(show, 4));               /* removing the last wraps to 0 */
    g_assert_cmpint(show->current, ==, 0);
    while (show->items->len) g_free(slideshow_remove(show, 0));
    g_assert_false(show->running);
    g_assert_null(slideshow_remove(show, 0));
    slideshow_free(show);
}

static void test_due_with_simulated_clock(void) {
    Slideshow *show = with_items(4);
    show->interval = 60;                              /* 1 hour */
    show->running = TRUE;
    gint64 t = (gint64)1700000000 * G_USEC_PER_SEC;
    g_assert_false(slideshow_due(show, t));           /* arms the deadline */
    g_assert_cmpint(show->next_at, ==, t + 60 * MIN_US);
    g_assert_false(slideshow_due(show, t + 59 * MIN_US));
    g_assert_true(slideshow_due(show, t + 60 * MIN_US));
    /* Simulate 24 h of ticks every 5 s: exactly 24 switches. */
    show->next_at = t + 60 * MIN_US;
    int switches = 0;
    for (gint64 now = t; now <= t + 24 * 60 * MIN_US; now += 5 * G_USEC_PER_SEC)
        if (slideshow_due(show, now)) {
            switches++;
            show->next_at = now + slideshow_interval_us(show);
        }
    g_assert_cmpint(switches, ==, 24);
    /* Clock moved back a day: re-armed, not stuck. */
    g_assert_false(slideshow_due(show, t - 24 * 60 * MIN_US));
    g_assert_cmpint(show->next_at, ==, t - 23 * 60 * MIN_US);
    /* Paused never fires. */
    show->running = FALSE;
    g_assert_false(slideshow_due(show, show->next_at + MIN_US));
    slideshow_free(show);
}

static void test_time_scale_for_live_tests(void) {
    Slideshow *show = with_items(1);
    show->interval = 5;
    g_setenv("MINITELA_SLIDESHOW_TIME_SCALE", "60", TRUE);
    g_assert_cmpint(slideshow_interval_us(show), ==, 5 * G_USEC_PER_SEC);
    g_setenv("MINITELA_SLIDESHOW_TIME_SCALE", "abc", TRUE);
    g_assert_cmpint(slideshow_interval_us(show), ==, 5 * MIN_US);
    g_unsetenv("MINITELA_SLIDESHOW_TIME_SCALE");
    slideshow_free(show);
}

static void test_persistence(void) {
    char *dir = g_dir_make_tmp("slideshow-XXXXXX", NULL);
    char *a = g_build_filename(dir, "a.jpg", NULL), *b = g_build_filename(dir, "b é.jpg", NULL);
    char *state = g_build_filename(dir, "state.ini", NULL);
    g_assert_true(g_file_set_contents(a, "x", 1, NULL));
    g_assert_true(g_file_set_contents(b, "y", 1, NULL));
    Slideshow *show = slideshow_new();
    slideshow_add(show, a);
    slideshow_add(show, b);
    show->interval = 40;
    show->current = 1;
    show->running = TRUE;
    show->loaded_start = 0;
    show->loaded_count = 2;
    show->next_at = G_GINT64_CONSTANT(1766250000123456);
    GError *error = NULL;
    g_assert_true(slideshow_save(show, state, &error));
    g_assert_no_error(error);
    Slideshow *again = slideshow_new();
    g_assert_true(slideshow_load(again, state, &error));
    g_assert_cmpint(again->items->len, ==, 2);
    g_assert_cmpstr(g_ptr_array_index(again->items, 1), ==, b);
    g_assert_cmpint(again->interval, ==, 40);
    g_assert_cmpint(again->current, ==, 1);
    g_assert_true(again->running);
    g_assert_cmpint(again->loaded_start, ==, 0);
    g_assert_cmpint(again->next_at, ==, show->next_at);
    /* A file deleted behind our back is dropped and the device group is forgotten. */
    g_remove(b);
    g_assert_true(slideshow_load(again, state, &error));
    g_assert_cmpint(again->items->len, ==, 1);
    g_assert_cmpint(again->loaded_start, ==, -1);
    g_assert_cmpint(again->current, ==, 0);
    /* Invalid interval in the file falls back to 5 minutes. */
    g_assert_true(g_file_set_contents(state, "[slideshow]\ninterval=7\n", -1, NULL));
    g_assert_true(slideshow_load(again, state, &error));
    g_assert_cmpint(again->interval, ==, 5);
    g_assert_false(again->running);
    slideshow_free(show);
    slideshow_free(again);
    g_remove(a); g_remove(state); g_rmdir(dir);
    g_free(a); g_free(b); g_free(state); g_free(dir);
}

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/slideshow/intervals", test_intervals);
    g_test_add_func("/slideshow/small-lists", test_small_lists_never_rewrite);
    g_test_add_func("/slideshow/large-lists", test_large_lists_write_groups);
    g_test_add_func("/slideshow/list-change", test_list_change_invalidates_group);
    g_test_add_func("/slideshow/due", test_due_with_simulated_clock);
    g_test_add_func("/slideshow/time-scale", test_time_scale_for_live_tests);
    g_test_add_func("/slideshow/persistence", test_persistence);
    return g_test_run();
}
