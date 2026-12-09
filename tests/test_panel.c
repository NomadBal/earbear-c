/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Tests of src/panel.c without a window: every option button the panel can draw must have a value (an action button crashed the
 * program once), sliders convert both ways, and every hit the layout records refers to a valid option or slider. Uses a fake text
 * backend with fixed metrics. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/panel.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int t_measure(void *ctx, int font, const char *s) { (void)ctx; (void)font; return (int)strlen(s) * 7; }
static int t_height(void *ctx, int font) { (void)ctx; (void)font; return 15; }
static void t_draw(void *ctx, eb_canvas *cv, int font, int x, int top, const char *s, eb_rgb c) { (void)ctx; (void)cv; (void)font; (void)x; (void)top; (void)s; (void)c; }

int main(void)
{
    static eb_hit hits[600];
    eb_text_ops ops = {NULL, t_measure, t_height, t_draw};
    int kind, mode, opt, i;
    for (opt = 0; opt <= EB_OPT_ABOUT_TOOL; opt++)
        for (i = 0; i < 4; i++)
            (void)eb_opt_value(opt, i);          /* must not crash for any button */
    CHECK(eb_opt_value(EB_OPT_EXPORT_GO, 0) == 0.0 && eb_opt_value(EB_OPT_ABOUT_TOOL, 3) == 3.0, "action buttons give their index");
    CHECK(eb_opt_value(EB_OPT_EXPORT_MIN, 2) == 30.0 && eb_opt_value(EB_OPT_HOTKEY, 3) == 3.0, "table values");
    for (i = 0; i < EB_SL_COUNT; i++) {
        double lo = eb_slider_value(i, 0), hi = eb_slider_value(i, 1), mid = eb_slider_value(i, 0.5);
        CHECK(lo < hi && mid > lo && mid < hi, "slider %d range", i);
        CHECK(fabs(eb_slider_pos(i, mid) - 0.5) < 1e-9 && eb_slider_pos(i, lo - 1000) == 0.0 && eb_slider_pos(i, hi + 1000) == 1.0, "slider %d round trip", i);
    }
    for (kind = EB_PANEL_EXT; kind <= EB_PANEL_TIMER; kind++)
        for (mode = 0; mode < 2; mode++) {
            eb_panel_state st;
            eb_canvas *cv;
            int h, k;
            memset(&st, 0, sizeof st);
            st.th = &EB_THEME_DARK; st.kind = kind; st.main_h = 772; st.hits = hits; st.max_hits = 600;
            st.open = mode ? (1u << EB_SEC_COUNT) - 1 : 0; st.advx = mode;
            st.focus_f = 1000; st.focus_slope = 24; st.spread = 1; st.cycle_every = 120; st.anim.count = 2; st.anim.speed = 1; st.anim.depth = 8;
            st.bin.carrier = 220; st.bin.beat = 10; st.bin.level = -22; st.sw.depth = 0.2; st.sw.period = 8;
            st.rh.pattern = EB_RH_DROPS; st.rh.drops = 40; st.rh.tone = 2400; st.rh.decay = 16; st.rh.level = -25; st.rh.bpm = 54;
            st.cue_secs = 1800; st.version = "x"; st.log_text = "a\nb\n";
            st.pomo_feature = 1;
            st.tm.on = 1; st.tm.show_numbers = !mode; st.tm.running = mode; st.tm.sound = 2; st.tm.nphases = 8; st.tm.index = 2 + mode * 3; st.tm.permille = 400;
            st.tm.vals[0] = 25; st.tm.vals[1] = 5; st.tm.vals[2] = 15; st.tm.vals[3] = 4; st.tm.session = 2; st.tm.phase = 1;
            strcpy(st.tm.clock, "24:59"); strcpy(st.tm.preset_text[0], "25 / 5 / 15 x 4"); strcpy(st.tm.preset_text[1], "50 / 10 / 30 x 3");
            h = eb_panel_height(&ops, &st);
            CHECK(h >= 772 && h < 4000, "height %d", h);
            cv = eb_cv_new(EB_PANEL_W, h, &ops);
            CHECK(cv != NULL, "canvas");
            if (!cv) continue;
            eb_panel_draw(cv, &st);
            CHECK(st.n_hits > 0 && st.n_hits <= 600, "hits %d", st.n_hits);
            for (k = 0; k < st.n_hits; k++) {
                const eb_hit *x = &hits[k];
                CHECK(x->x0 >= 0 && x->x1 <= EB_PANEL_W && x->y0 >= 0 && x->y1 <= h && x->x0 <= x->x1 && x->y0 <= x->y1, "hit %d rect", k);
                if (x->kind == EB_PH_OPT) {
                    CHECK(x->a >= 0 && x->a <= EB_OPT_ABOUT_TOOL, "hit %d opt id %d", k, x->a);
                    if (eb_opt_count(x->a) > 0)
                        CHECK(x->b >= 0 && x->b < eb_opt_count(x->a), "hit %d opt %d index %d of %d", k, x->a, x->b, eb_opt_count(x->a));
                }
                if (x->kind == EB_PH_OPT) {          /* the timer's action buttons carry their meaning in b */
                    if (x->a == EB_OPT_POMO_STEP) CHECK(x->b >= 0 && x->b < EB_POMO_FIELDS * 2, "step button %d", x->b);
                    if (x->a == EB_OPT_POMO_TYPE) CHECK(x->b >= 0 && x->b < EB_POMO_FIELDS, "type field %d", x->b);
                    if (x->a == EB_OPT_POMO_PRESET) CHECK(x->b >= 0 && x->b < 4, "preset button %d", x->b);
                    if (x->a == EB_OPT_POMO_ACT) CHECK(x->b >= 0 && x->b < 4, "action button %d", x->b);
                }
                if (x->kind == EB_PH_SLIDER)
                    CHECK(x->a >= 0 && x->a < EB_SL_COUNT, "hit %d slider id", k);
            }
            eb_cv_free(cv);
        }
    printf("%d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
