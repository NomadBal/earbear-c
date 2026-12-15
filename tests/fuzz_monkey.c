/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Monkey test of the pure modules, built with ASan + UBSan (+ float-cast-overflow). Four monkeys, thousands of random cases each:
 *  1. settings.ini: random, mutated and hostile text must never crash and must leave every value in range; format/parse must round-trip.
 *  2. app: random sequences of every action, with hostile arguments (NaN, inf, huge, negative, bad indexes, odd names, odd time steps).
 *  3. engine: hostile parameters straight into the sound engine; the output must be finite and never louder than full scale (hearing safety).
 *  5. pomodoro timer: hostile numbers into every action, the settings keys pomo_*, durations and progress stay in range.
 *  4. drawing: random view and panel states (long names, full lists, every section) on random canvas sizes; every recorded hit must be valid.
 * Usage: fuzz_monkey [seed] [scale]   (scale 1 = about a minute). Exit code 1 on the first broken invariant, after printing the seed and case. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/panel.h"

static unsigned long long rs;
static unsigned rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (unsigned)(rs >> 11); }
static int ri(int lo, int hi) { return lo + (int)(rnd() % (unsigned)(hi - lo + 1)); }
static double rd(double lo, double hi) { return lo + (hi - lo) * ((rnd() % 1000001) / 1000000.0); }
static int fails;
#define BAD(...) do { fails++; printf("BROKEN (seed %llu, action %d): ", rs0, g_op); printf(__VA_ARGS__); printf("\n"); if (fails > 20) exit(1); } while (0)
static unsigned long long rs0;
static int g_op;                     /* the action being run, printed with a broken invariant */

/* an awkward double: mostly sane, often not */
static double evil(void)
{
    switch (rnd() % 16) {
    case 0: return NAN;
    case 1: return INFINITY;
    case 2: return -INFINITY;
    case 3: return 1e300;
    case 4: return -1e300;
    case 5: return 0.0;
    case 6: return -0.0;
    case 7: return 1e-300;
    case 8: return rd(-1000, 1000);
    case 9: return rd(-1, 2);
    case 10: return (double)ri(-100000, 100000);
    case 11: return 2147483648.0;
    case 12: return -2147483649.0;
    case 13: return 1e19;
    default: return rd(-100, 100);
    }
}
static int evil_int(void)
{
    switch (rnd() % 8) {
    case 0: return 0;
    case 1: return -1;
    case 2: return 2147483647;
    case 3: return (int)0x80000000;
    case 4: return ri(-100, 100);
    case 5: return ri(0, 12);
    default: return ri(-5, 40);
    }
}
static void evil_str(char *out, int cap)
{
    static const char *bits[] = {"Rain", "Sea", "Fireplace", "", " ", "=", "\n", "\r\n", "name", "\xff\xfe", "\xc3\x28", "\xe2\x82", "%s%n", "..\\..\\x", "Random", "Sweep", "custom", "\t"};
    int i, n = ri(0, 6);
    out[0] = 0;
    for (i = 0; i < n; i++)
        if ((int)strlen(out) + 30 < cap)
            strcat(out, bits[rnd() % (sizeof bits / sizeof *bits)]);
    if (rnd() % 5 == 0) {
        int len = ri(0, cap - 1);
        for (i = 0; i < len; i++)
            out[i] = (char)ri(1, 255);
        out[len] = 0;
    }
}

/* ---- checks ---- */
static int fin(double v) { return isfinite(v); }
static void check_app(const eb_app *a, const char *what)
{
    int i;
    for (i = 0; i < EB_BANDS; i++)
        if (!fin(a->db[i]) || a->db[i] < EB_DB_MIN - 1e-9 || a->db[i] > 0.0 + 1e-9) BAD("%s: band %d db = %g", what, i, a->db[i]);
    if (!fin(a->vol) || a->vol < 0 || a->vol > 1) BAD("%s: vol = %g", what, a->vol);
    if (!fin(a->width) || a->width < 0 || a->width > 2.5 + 1e-9) BAD("%s: width = %g", what, a->width);
    if (a->n_user < 0 || a->n_user > EB_MAX_USER_PRESETS) BAD("%s: n_user = %d", what, a->n_user);
    if (a->sleep_minutes < 1 || a->sleep_minutes > 24 * 60) BAD("%s: sleep_minutes = %d", what, a->sleep_minutes);
    if (a->rh.pattern < 0 || a->rh.pattern > EB_RH_STORM) BAD("%s: rhythm pattern %d", what, a->rh.pattern);
    {
        static const char *const nm[] = {"bin.carrier", "bin.beat", "bin.level", "sw.depth", "sw.period", "rh.bpm", "rh.drops", "rh.tone", "rh.decay", "rh.level", "focus_f", "focus_slope", "tape"};
        const double v[] = {a->bin.carrier, a->bin.beat, a->bin.level, a->sw.depth, a->sw.period, a->rh.bpm, a->rh.drops, a->rh.tone, a->rh.decay, a->rh.level, a->focus_f, a->focus_slope, a->tape};
        for (i = 0; i < (int)(sizeof v / sizeof *v); i++)
            if (!fin(v[i])) BAD("%s: %s is not finite (%g)", what, nm[i], v[i]);
    }
    if (a->n_dips < 0 || a->n_dips > EB_MAX_DIPS) BAD("%s: n_dips = %d", what, a->n_dips);
    if (memchr(a->toast, 0, sizeof a->toast) == NULL) BAD("%s: toast not terminated", what);
    if (memchr(a->cur, 0, sizeof a->cur) == NULL) BAD("%s: cur not terminated", what);
    for (i = 0; i < a->n_user; i++)
        if (memchr(a->user[i].name, 0, sizeof a->user[i].name) == NULL || !a->user[i].name[0]) BAD("%s: user preset %d name", what, i);
}
static void check_prefs(const eb_prefs *p, const char *what)
{
    if (p->theme_mode < 0 || p->theme_mode > 3) BAD("%s: theme_mode %d", what, p->theme_mode);
    if (p->topmost < 0 || p->topmost > 2) BAD("%s: topmost %d", what, p->topmost);
    if (p->awake < 0 || p->awake > 2) BAD("%s: awake %d", what, p->awake);
    if (p->hotkey < 0 || p->hotkey > 3) BAD("%s: hotkey %d", what, p->hotkey);
    if (p->export_min != 5 && p->export_min != 10 && p->export_min != 30) BAD("%s: export_min %d", what, p->export_min);
}

/* ---- monkey 1: settings.ini ---- */
static const char *KEYS[] = {"theme", "sections", "advanced", "autostart", "debug", "pause_on_device_change", "topmost", "tray", "media_keys", "awake",
    "hotkey", "export_min", "sleep_minutes", "fade", "wind_down", "duck", "glide", "loudness", "volume", "vol", "width", "tape", "band0", "band9", "bands",
    "preset", "user0", "user1", "user", "binaural", "swell", "rhythm", "anim", "cue", "cycle", "focus", "x", "y", "win_x", "win_y", "chime", "cue_every"};

static void monkey_settings(int n)
{
    static char text[70000], out[70000], out2[70000];
    int it;
    for (it = 0; it < n; it++) {
        eb_app a, b;
        eb_prefs p, q;
        size_t len = 0, l1, l2;
        int mode = (int)(rnd() % 4);
        eb_app_init(&a, 0, rnd());
        eb_prefs_default(&p);
        if (mode == 0) {                       /* raw bytes */
            len = (size_t)ri(0, 4000);
            for (size_t i = 0; i < len; i++) text[i] = (char)rnd();
        } else if (mode == 1) {                /* known keys with hostile values */
            int lines = ri(1, 60);
            for (int i = 0; i < lines; i++) {
                char v[160];
                switch (rnd() % 6) {
                case 0: snprintf(v, sizeof v, "%g", evil()); break;
                case 1: snprintf(v, sizeof v, "%d", evil_int()); break;
                case 2: evil_str(v, sizeof v); break;
                case 3: snprintf(v, sizeof v, "%d,%d,%g,%s", evil_int(), evil_int(), evil(), "x"); break;
                case 4: snprintf(v, sizeof v, "%d;%d;%d;%d;%d;%d;%d;%d;%d;%d", evil_int(), evil_int(), evil_int(), evil_int(), evil_int(), evil_int(), evil_int(), evil_int(), evil_int(), evil_int()); break;
                default: v[0] = 0; break;
                }
                len += (size_t)snprintf(text + len, sizeof text - len - 200, "%s%s=%s%s", (rnd() % 9 == 0) ? " " : "", KEYS[rnd() % (sizeof KEYS / sizeof *KEYS)], v, (rnd() % 4 == 0) ? "\r\n" : "\n");
            }
        } else if (mode == 2) {                /* a valid file with a few bytes flipped */
            eb_app c;
            eb_prefs cp;
            eb_app_init(&c, 0, rnd()); eb_prefs_default(&cp);
            eb_app_randomize(&c, 0); eb_app_settle(&c);
            if (rnd() % 2) eb_app_save_user(&c, "mine", 0);
            len = eb_settings_format(&c, &cp, text, sizeof text);
            for (int k = ri(1, 12); k > 0 && len; k--) text[rnd() % len] = (char)rnd();
        } else {                               /* one huge line / no newline / NUL inside */
            len = (size_t)ri(1000, 60000);
            memset(text, 'a' + (int)(rnd() % 20), len);
            if (rnd() % 2) { text[len / 2] = '='; }
            if (rnd() % 2) { text[len / 3] = 0; }
        }
        rs0 = rs;
        eb_settings_parse(text, len, &a, &p);
        check_app(&a, "settings parse"); check_prefs(&p, "settings parse");
        l1 = eb_settings_format(&a, &p, out, sizeof out);
        if (!l1) { BAD("format failed after parse"); continue; }
        eb_app_init(&b, 0, 1); eb_prefs_default(&q);
        eb_settings_parse(out, l1, &b, &q);
        l2 = eb_settings_format(&b, &q, out2, sizeof out2);
        if (l1 != l2 || memcmp(out, out2, l1)) {
            size_t k = 0, ls = 0;
            while (k < l1 && k < l2 && out[k] == out2[k]) { if (out[k] == '\n') ls = k + 1; k++; }
            BAD("settings do not round-trip (case %d, mode %d); byte %zu of its line: 0x%02x became 0x%02x, lengths %zu and %zu", it, mode, k - ls, (unsigned char)out[k], (unsigned char)out2[k], l1, l2);
        }
        /* a tiny buffer must be refused, never overrun */
        { char tiny[16]; (void)eb_settings_format(&a, &p, tiny, sizeof tiny); }
    }
}

/* ---- monkey 2: app actions ---- */
static void monkey_app(int n_seq, int n_ops)
{
    static const char *NAMES[] = {"Sea", "Rain", "Train", "Airplane", "Fireplace", "Heartbeat", "Storm", "Sweep", "Random", "Infra", "Nope", "", "mine"};
    int s;
    eb_engine *e = eb_engine_new(44100, 7);
    static float out[EB_HOP * 2];
    for (s = 0; s < n_seq; s++) {
        eb_app a;
        double now = rd(0, 1e5);
        int op;
        rs0 = rs;
        eb_app_init(&a, now, rnd());
        for (op = 0; op < n_ops; op++) {
            char nm[200];
            int k = (int)(rnd() % 34);
            g_op = k;
            switch (k) {
            case 0: eb_app_set_focus(&a, evil(), evil(), now); break;
            case 1: eb_app_set_tape_mode(&a, evil_int(), now); break;
            case 2: eb_app_set_cycle(&a, evil_int(), now); break;
            case 3: eb_app_set_cycle_every(&a, evil_int(), now); break;
            case 4: eb_app_toggle_cue(&a); break;
            case 5: eb_app_add_cue(&a, evil_int()); break;
            case 6: eb_app_reset_cue(&a); break;
            case 7: (void)eb_app_use_preset(&a, NAMES[rnd() % (sizeof NAMES / sizeof *NAMES)], now); break;
            case 8: eb_app_reset(&a, now); break;
            case 9: eb_app_randomize(&a, now); break;
            case 10: eb_app_sweep(&a, now); break;
            case 11: eb_app_level(&a, evil_int(), evil(), now); break;
            case 12: eb_app_set_vol(&a, evil()); break;
            case 13: eb_app_set_band(&a, evil_int(), evil()); break;
            case 14: eb_app_set_play(&a, evil_int()); break;
            case 15: eb_app_toggle_anim(&a); break;
            case 16: eb_app_toggle_sleep(&a, now); break;
            case 17: eb_app_add_sleep(&a, evil_int(), now); break;
            case 18: eb_app_reset_sleep(&a, now); break;
            case 19: eb_app_set_sleep_minutes(&a, evil_int(), now); break;
            case 20: evil_str(nm, sizeof nm); (void)eb_app_save_user(&a, nm, now); break;
            case 21: evil_str(nm, sizeof nm); eb_app_delete_user(&a, nm, now); break;
            case 22: evil_str(nm, sizeof nm); eb_app_say(&a, nm, evil(), evil_int(), now); break;
            case 23: case 24: case 25: case 26: {   /* time moves, sometimes strangely */
                double dt = (rnd() % 10 == 0) ? evil() : rd(0, 0.1);
                now += (rnd() % 20 == 0) ? rd(-5, 5) : (dt > 0 && dt < 1e6 ? dt : 0.05);
                (void)eb_app_tick(&a, now, dt);
                break;
            }
            case 27: { int b; for (b = 0; b < EB_BANDS; b++) eb_app_set_band(&a, b, evil()); break; }
            case 29: eb_app_settle(&a); break;
            case 30: (void)eb_parse_minutes(NAMES[rnd() % 13]); evil_str(nm, sizeof nm); (void)eb_parse_minutes(nm); break;
            case 31: { char nb[64]; (void)eb_app_export_name(&a, evil_int(), nb, rnd() % 2 ? sizeof nb : (size_t)ri(0, 5)); break; }
            default: break;
            }
            check_app(&a, "app action");
            if (op % 12 == 0) {                                  /* the sound the actions produce */
                eb_engine_params p;
                eb_view_state st;
                int i;
                memset(&p, 0, sizeof p);
                eb_app_engine_params(&a, now, &p);
                eb_app_view_state(&a, now, &EB_THEME_DARK, &st);
                if (!fin(st.vol)) BAD("view state vol");
                eb_engine_step(e, &p, out);
                for (i = 0; i < EB_HOP * 2; i++)
                    if (!fin(out[i]) || fabsf(out[i]) > 1.0f) { BAD("engine output %g at %d after app actions", out[i], i); break; }
            }
        }
    }
    eb_engine_free(e);
}

/* ---- monkey 3: hostile engine parameters ---- */
static void monkey_engine(int n)
{
    static float out[EB_HOP * 2];
    int it;
    eb_engine *e = eb_engine_new(44100, 99);
    for (it = 0; it < n; it++) {
        eb_engine_params p;
        int b, i, blocks = ri(1, 3);
        rs0 = rs;
        memset(&p, 0, sizeof p);
        for (b = 0; b < EB_BANDS; b++) p.target_db[b] = (rnd() % 3) ? evil() : rd(-90, 6);
        p.vol = evil(); p.width = evil(); p.tape = evil(); p.wind = evil();
        p.playing = evil_int(); p.fade_on = evil_int(); p.duck_media = evil_int(); p.loud = evil_int(); p.slew_active = evil_int(); p.safe_active = evil_int();
        p.bin.on = evil_int(); p.bin.carrier = evil(); p.bin.beat = evil(); p.bin.level = evil();
        p.sw.on = evil_int(); p.sw.depth = evil(); p.sw.period = evil();
        p.rh.on = evil_int(); p.rh.pattern = evil_int(); p.rh.bpm = evil(); p.rh.drops = evil(); p.rh.tone = evil(); p.rh.decay = evil(); p.rh.level = evil();
        if (rnd() % 20 == 0) (void)eb_engine_set_rate(e, evil_int());
        if (rnd() % 20 == 0) (void)eb_engine_set_chime_kind(e, evil_int());
        if (rnd() % 10 == 0) eb_engine_request_chime(e);
        if (rnd() % 30 == 0) eb_engine_reset_layers(e);
        for (b = 0; b < blocks; b++) {
            int r = eb_engine_step(e, &p, out);
            if (r > 0)
                for (i = 0; i < EB_HOP * 2; i++)
                    if (!fin(out[i]) || fabsf(out[i]) > 1.0f) { BAD("engine output %g (vol %g)", out[i], p.vol); b = blocks; break; }
        }
    }
    eb_engine_free(e);
}

/* ---- monkey 4: drawing ---- */
static int t_measure(void *ctx, int font, const char *s) { (void)ctx; (void)font; return (int)strlen(s) * 7; }
static int t_height(void *ctx, int font) { (void)ctx; (void)font; return 15; }
static void t_draw(void *ctx, eb_canvas *cv, int font, int x, int top, const char *s, eb_rgb c) { (void)ctx; (void)cv; (void)font; (void)x; (void)top; (void)s; (void)c; }

static void monkey_draw(int n)
{
    static eb_hit hits[800];
    eb_text_ops ops = {NULL, t_measure, t_height, t_draw};
    static const eb_theme *TH[3] = {&EB_THEME_DARK, &EB_THEME_LIGHT, &EB_THEME_OLED};
    int it;
    for (it = 0; it < n; it++) {
        eb_app a;
        eb_view_state st;
        eb_canvas *cv;
        char name[100], dlg[200];
        int h, k, w = EB_VIEW_W + (int)(rnd() % 2) * EB_PANEL_W;
        rs0 = rs;
        eb_app_init(&a, 0, rnd());
        for (k = ri(0, 14); k > 0; k--) { evil_str(name, sizeof name); (void)eb_app_save_user(&a, name, 0); }
        if (rnd() % 2) eb_app_randomize(&a, 0);
        eb_app_view_state(&a, 0, TH[rnd() % 3], &st);
        st.hits = hits; st.max_hits = (int)(rnd() % 3 == 0 ? ri(0, 5) : 800);
        st.naming = evil_int() & 1; evil_str(name, sizeof name); st.name_text = (rnd() % 3) ? name : NULL;
        st.mini = (int)(rnd() % 4 == 0);
        st.timer_secs = (rnd() % 2) ? evil_int() % 100000 : -1;
        st.sleep_minutes = ri(1, 1440);
        st.vol = rd(0, 1); st.playing = (int)(rnd() % 2);
        st.tip = (rnd() % 3 == 0) ? name : NULL; st.tip_x0 = evil_int() % 2000; st.tip_y0 = evil_int() % 2000; st.tip_w = evil_int() % 2000;
        evil_str(dlg, sizeof dlg);
        if (rnd() % 4 == 0) { st.dlg_title = "Delete"; st.dlg_text = dlg; st.dlg_yes = "Delete"; }
        st.msg = (rnd() % 3 == 0) ? dlg : NULL;
        for (k = 0; k <= EB_BANDS; k++) st.squash_u[k] = rd(0, 1);
        h = eb_view_height(&ops, &st);
        if (h <= 0 || h > 3000) { BAD("view height %d", h); continue; }
        if (st.mini) w = EB_MINI_W;
        cv = eb_cv_new(w, h, &ops);
        if (!cv) { BAD("canvas %dx%d", w, h); continue; }
        st.n_hits = 0;
        eb_view_player(cv, &st);
        if (st.n_hits < 0 || st.n_hits > st.max_hits) BAD("view hits %d of %d", st.n_hits, st.max_hits);
        for (k = 0; k < st.n_hits && k < st.max_hits; k++)
            if (hits[k].x0 > hits[k].x1 || hits[k].y0 > hits[k].y1) BAD("view hit %d inverted", k);
        eb_cv_free(cv);

        {   /* the panel */
            eb_panel_state ps;
            eb_canvas *pc;
            int ph;
            memset(&ps, 0, sizeof ps);
            ps.th = TH[rnd() % 3]; ps.kind = ri(EB_PANEL_EXT, EB_PANEL_ABOUT); ps.main_h = ri(100, 1200);
            ps.hits = hits; ps.max_hits = 800;
            ps.open = rnd() & ((1u << EB_SEC_COUNT) - 1); ps.advx = (int)(rnd() % 2);
            ps.focus_f = rd(20, 20000); ps.focus_slope = rd(-48, 48); ps.spread = rd(0, 2.5);
            ps.cycle = (int)(rnd() % 2); ps.cycle_every = ri(1, 100000); ps.tape_mode = ri(0, 3);
            ps.anim = a.anim; ps.bin = a.bin; ps.sw = a.sw; ps.rh = a.rh;
            ps.cue_on = (int)(rnd() % 2); ps.cue_secs = ri(0, 90000); ps.chime_kind = ri(0, 3); ps.playing = (int)(rnd() % 2);
            ps.theme_light = ri(0, 3); ps.export_min = (rnd() % 2) ? 5 : 30; ps.hotkey = ri(0, 3); ps.topmost = ri(0, 2);
            ps.version = name; ps.log_text = dlg; ps.log_scroll = ri(-5, 100000); ps.n_about = ri(0, 6);
            for (k = 0; k < 6; k++) ps.about_lines[k] = (rnd() % 3) ? name : "";
            if (rnd() % 3 == 0) { ps.growing = 1; ps.grow_e = evil(); ps.grow_oy = evil_int() % 1000; }
            ph = eb_panel_height(&ops, &ps);
            if (ph <= 0 || ph > 8000) { BAD("panel height %d", ph); continue; }
            pc = eb_cv_new(EB_PANEL_W, ph, &ops);
            if (!pc) { BAD("panel canvas"); continue; }
            eb_panel_draw(pc, &ps);
            if (ps.n_hits < 0 || ps.n_hits > 800) BAD("panel hits %d", ps.n_hits);
            for (k = 0; k < ps.n_hits; k++) {
                const eb_hit *x = &hits[k];
                if (x->x0 > x->x1 || x->y0 > x->y1 || x->x0 < 0 || x->x1 > EB_PANEL_W || x->y1 > ph) BAD("panel hit %d rect (%d,%d,%d,%d)", k, x->x0, x->y0, x->x1, x->y1);
                if (x->kind == EB_PH_OPT && x->a < EB_OPT_EXPORT_GO && (x->b < 0 || x->b >= eb_opt_count(x->a))) BAD("panel hit %d option %d index %d", k, x->a, x->b);
            }
            eb_cv_free(pc);
            /* ids come from the program's own hit lists, so they are always valid; the values can be anything */
            for (k = 0; k < 20; k++) (void)eb_opt_value(ri(0, EB_OPT_ABOUT_TOOL), evil_int());
            for (k = 0; k < 20; k++) {
                int id = ri(0, EB_SL_COUNT - 1);
                double v = eb_slider_value(id, evil());
                if (!fin(v)) BAD("slider %d value not finite", id);
                if (!fin(eb_slider_pos(id, evil()))) BAD("slider %d position not finite", id);
            }
        }
    }
}

/* 5. the Pomodoro timer: random actions with hostile numbers, then the settings keys; durations stay in range, the clock text fits, the
 * progress is 0..1000, the phase index is valid, no time is lost or invented by the sub-millisecond carry. */
static void check_pomo(const eb_pomo *p, int op)
{
    char t[32];
    int f, perm, n;
    for (f = 0; f < EB_POMO_FIELDS; f++) {
        int v = eb_pomo_field(p, f);
        int lo = f == EB_POMO_FOCUS ? EB_CY_FOCUS_MIN : (f == EB_POMO_SHORT ? EB_CY_SHORT_MIN : (f == EB_POMO_LONG ? EB_CY_LONG_MIN : EB_CY_SESS_MIN));
        int hi = f == EB_POMO_FOCUS ? EB_CY_FOCUS_MAX : (f == EB_POMO_SHORT ? EB_CY_SHORT_MAX : (f == EB_POMO_LONG ? EB_CY_LONG_MAX : EB_CY_SESS_MAX));
        if (v < lo || v > hi) BAD("pomo field %d = %d out of %d..%d after op %d", f, v, lo, hi, op);
    }
    perm = eb_cycle_progress_permille(&p->cy);
    if (perm < 0 || perm > 1000) BAD("pomo progress %d after op %d", perm, op);
    n = eb_cycle_phase_count(&p->cy.cfg);
    if (p->cy.index < 0 || p->cy.index >= n) BAD("pomo phase index %d of %d after op %d", p->cy.index, n, op);
    if (p->cy.remaining_ms < 0 || p->cy.remaining_ms > eb_cycle_duration_ms(&p->cy)) BAD("pomo remaining %lld after op %d", (long long)p->cy.remaining_ms, op);
    eb_pomo_clock(p, t, sizeof t);
    if (strlen(t) < 5 || strlen(t) > 8 || !strchr(t, ':')) BAD("pomo clock '%s' after op %d", t, op);
    if (!(p->sound >= 0 && p->sound <= 2)) BAD("pomo sound %d after op %d", p->sound, op);
}

static void monkey_pomo(int cases)
{
    int c, i;
    for (c = 0; c < cases; c++) {
        eb_pomo p;
        char buf[1800];
        eb_prefs a, b;
        eb_app app;
        eb_phase done;
        rs0 = rs;
        eb_pomo_init(&p);
        for (i = 0; i < 120; i++) {
            g_op = (int)(rnd() % 13);
            switch (g_op) {
            case 0: eb_pomo_toggle(&p); break;
            case 1: eb_pomo_skip(&p); break;
            case 2: eb_pomo_reset(&p); break;
            case 3: eb_pomo_set_on(&p, evil_int()); break;
            case 4: eb_pomo_set_field(&p, evil_int(), evil()); break;
            case 5: eb_pomo_step_field(&p, evil_int(), evil_int()); break;
            case 6: eb_pomo_set_auto(&p, evil_int()); break;
            case 7: eb_pomo_set_sound(&p, evil_int()); break;
            case 8: eb_pomo_load_preset(&p, evil_int()); break;
            case 9: eb_pomo_save_preset(&p, evil_int()); break;
            case 10: eb_pomo_defaults(&p); break;
            case 11: { int k = ri(1, 400), tot = 0; double dt = evil(); while (k-- > 0) tot += eb_pomo_tick(&p, dt, &done); if (tot < 0 || tot > 400) BAD("pomo tick returned %d", tot); break; }
            default: { int k; for (k = 0; k < 50; k++) (void)eb_pomo_tick(&p, rd(0.0, 2.0) * 30.0, &done); break; }   /* long runs: phases end */
            }
            check_pomo(&p, g_op);
        }
        /* settings round trip and hostile keys */
        eb_prefs_default(&a);
        a.pomo = p;
        eb_app_init(&app, 0, rnd());
        {
            size_t n = eb_settings_format(&app, &a, buf, sizeof buf);
            if (n == 0 || n >= sizeof buf) BAD("pomo settings did not fit: %zu", n);
            eb_prefs_default(&b);
            eb_settings_parse(buf, n, &app, &b);
            check_pomo(&b.pomo, -1);
            if (eb_pomo_field(&b.pomo, EB_POMO_FOCUS) != eb_pomo_field(&p, EB_POMO_FOCUS) || eb_pomo_field(&b.pomo, EB_POMO_SESSIONS) != eb_pomo_field(&p, EB_POMO_SESSIONS))
                BAD("pomo durations did not round-trip");
        }
        {
            static const char *keys[] = {"focus", "short", "long", "sessions", "auto", "on", "numbers", "sound", "repeat", "p1_focus", "p2_long", "p1_", "", "p3_x", "zzz"};
            char line[160];
            int k;
            buf[0] = 0;
            for (k = 0; k < 30; k++) {
                char v[40];
                double d = evil();
                snprintf(v, sizeof v, rnd() % 5 ? "%g" : "%.0f", d);
                snprintf(line, sizeof line, "pomo_%s=%s\n", keys[rnd() % 15], rnd() % 6 ? v : "nan");
                if (strlen(buf) + strlen(line) < sizeof buf) strcat(buf, line);
            }
            eb_prefs_default(&b);
            eb_settings_parse(buf, strlen(buf), &app, &b);
            check_pomo(&b.pomo, -2);
        }
    }
}

int main(int argc, char **argv)
{
    unsigned long long seed = argc > 1 ? strtoull(argv[1], NULL, 10) : 12345;
    int scale = argc > 2 ? atoi(argv[2]) : 1;
    const char *only = getenv("FUZZ_ONLY");      /* settings, app, engine, draw or pomo: run just that monkey */
#define RUN(name, call) do { if (!only || !strcmp(only, name)) { call; printf(name " done, %d problems so far\n", fails); } } while (0)
    setvbuf(stdout, NULL, _IOLBF, 0);
    rs = seed * 2654435761ULL + 88172645463325252ULL;
    rs0 = rs;
    printf("monkey seed %llu scale %d\n", seed, scale);
    RUN("settings", monkey_settings(4000 * scale));
    RUN("app", monkey_app(60 * scale, 250));
    RUN("engine", monkey_engine(2500 * scale));
    RUN("draw", monkey_draw(500 * scale));
    RUN("pomo", monkey_pomo(300 * scale));
    printf("%d problems\n", fails);
    return fails ? 1 : 0;
}
