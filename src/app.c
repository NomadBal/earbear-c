/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Logic of the program (port of the pure parts of class App in earbear.py). See app.h. */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define MINDB EB_DB_MIN
#define WIND_PART 0.2
#define WIND_MIN (30 * 60)

typedef struct {
    const char *name;
    double db[EB_BANDS];
    int has_sw, has_rh;
    eb_swell sw;
    eb_rhythm rh;
} builtin;

#define M MINDB
static const builtin BUILTIN[] = {
    {"Brown", {0, -6, -12, -18, -24, -30, -36, -42, -48, -54}, 0, 0, {0}, {0}},
    {"Pink", {0, -3, -6, -9, -12, -15, -18, -21, -24, -27}, 0, 0, {0}, {0}},
    {"White", {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0, 0, {0}, {0}},
    {"Grey", {0, -8, -15, -20, -24, -27, -29, -31, -31, -30}, 0, 0, {0}, {0}},
    {"Infra", {0, -4, -14, -40, M, M, M, M, M, M}, 0, 0, {0}, {0}},
    {"Ultra", {M, M, M, M, M, M, -40, -12, -3, 0}, 0, 0, {0}, {0}},
    {"Voice mask", {-40, -30, -15, 0, 0, 0, 0, -5, -30, -45}, 0, 0, {0}, {0}},
    {"Sea", {-2, -3, -5, -9, -14, -21, -28, -38, -50, M}, 1, 0, {1, 0.65, 9.0}, {0}},
    {"Rain", {M, -48, -34, -20, -9, -3, -1, -2, -6, -14}, 0, 1, {0}, {1, EB_RH_DROPS, 54.0, 70.0, 2400.0, 16.0, -25.0}},
    {"Train", {0, -3, -7, -13, -21, -31, -43, -58, M, M}, 1, 1, {1, 0.14, 6.0}, {1, EB_RH_TRAIN, 46.0, 40.0, 64.0, 42.0, -6.0}},
    {"Airplane", {0, -2, -4, -7, -11, -16, -23, -31, -42, -54}, 1, 0, {1, 0.12, 16.0}, {0}},
    {"Fireplace", {-3, -5, -8, -12, -17, -24, -33, -44, -58, M}, 1, 1, {1, 0.2, 8.0}, {1, EB_RH_CRACKLE, 54.0, 9.0, 2200.0, 9.0, -6.0}},
    {"Heartbeat", {0, -5, -11, -18, -26, -36, -48, M, M, M}, 0, 1, {0}, {1, EB_RH_HEARTBEAT, 64.0, 40.0, 58.0, 110.0, -8.0}},
    {"Storm", {-1, -3, -6, -10, -15, -22, -30, -40, -52, M}, 1, 1, {1, 0.15, 12.0}, {1, EB_RH_STORM, 54.0, 38.0, 1900.0, 14.0, -29.0}},
};
#undef M
#define N_BUILTIN ((int)(sizeof BUILTIN / sizeof BUILTIN[0]))

static double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void def_layers(eb_app *a)
{
    a->bin.on = 0; a->bin.carrier = 220.0; a->bin.beat = 10.0; a->bin.level = -22.0;
    a->sw.on = 0; a->sw.depth = 0.5; a->sw.period = 10.0;
    a->rh.on = 0; a->rh.pattern = EB_RH_TRAIN; a->rh.bpm = 54.0; a->rh.drops = 40.0; a->rh.tone = 160.0; a->rh.decay = 70.0; a->rh.level = -10.0;
}

static void neutral(eb_app *a)
{
    def_layers(a);
    a->anim.on = 0;
    a->n_dips = 0;
    memset(a->mod, 0, sizeof a->mod);
    a->width = 1.0;
    a->tape = 0.0;
}

void eb_app_init(eb_app *a, double now, uint64_t seed)
{
    int i;
    memset(a, 0, sizeof *a);
    eb_rng_seed(&a->rng, seed);
    for (i = 0; i < EB_BANDS; i++)
        a->db[i] = -30.0;
    a->vol = 0.35;
    a->width = 1.0;
    a->fade_on = 1;
    a->wind_on = 1;
    a->glide_on = 1;
    a->loud_on = 1;
    a->duck = 1;
    a->anim.depth = 8; a->anim.count = 2; a->anim.speed = 1.0; a->anim.down = 1;
    def_layers(a);
    a->sleep_minutes = 60;
    a->timer_end = -1.0;
    a->t_start = now;
    a->te_seen = -1.0;
    a->last_sec = -1;
    a->cue_every_min = 30;
    a->focus_f = 1000.0; a->focus_slope = 24.0; a->cycle_every = 120; a->t_alt = now;
    a->dirty = a->trim_dirty = 1;
}

void eb_app_say(eb_app *a, const char *text, double secs, int level, double now)
{
    snprintf(a->toast, sizeof a->toast, "%s", text);
    a->toast_level = level;
    a->toast_until = now + secs;
    a->dirty = 1;
}

const double *eb_app_goal(const eb_app *a) { return a->gl_on ? a->goal : a->db; }

void eb_app_settle(eb_app *a)
{
    if (a->gl_on) {
        memcpy(a->db, a->goal, sizeof a->db);
        a->gl_on = 0;
        a->trim_dirty = a->dirty = 1;
    }
}

static void apply(eb_app *a, const char *name, const double *vals, int reset, double now)
{
    int i;
    a->cycle = 0;
    if (reset)
        neutral(a);
    for (i = 0; i < EB_BANDS; i++) {
        a->gl_old[i] = a->db[i];            /* from where it is now, even in the middle of another glide */
        a->goal[i] = vals[i];
    }
    {
        double far = 0;
        for (i = 0; i < EB_BANDS; i++)
            far = fmax(far, fabs(a->goal[i] - a->gl_old[i]));
        a->gl_dur = fmax(EB_GLIDE_MIN_S, far / EB_GLIDE_MAX_DBS);
    }
    a->gl_on = 1;
    a->gl_t0 = now;
    if (!a->playing || !a->glide_on) {                      /* nothing is heard while stopped: arrive at once, so playing starts from the final sound */
        memcpy(a->db, a->goal, sizeof a->db);
        a->gl_on = 0;
    }
    snprintf(a->cur, sizeof a->cur, "%s", name ? name : "");
    a->trim_dirty = a->dirty = 1;
}

int eb_app_use_preset(eb_app *a, const char *name, double now)
{
    int i;
    for (i = 0; i < N_BUILTIN; i++) {
        if (!strcmp(BUILTIN[i].name, name)) {
            apply(a, name, BUILTIN[i].db, 1, now);
            if (BUILTIN[i].has_sw) a->sw = BUILTIN[i].sw;
            if (BUILTIN[i].has_rh) {
                a->rh = BUILTIN[i].rh;
                a->rh.bpm = BUILTIN[i].rh.bpm;
            }
            return 0;
        }
    }
    for (i = 0; i < a->n_user; i++) {
        if (!strcmp(a->user[i].name, name)) {
            const eb_user_preset *u = &a->user[i];
            apply(a, name, u->db, 1, now);
            a->bin = u->bin; a->sw = u->sw; a->rh = u->rh; a->anim = u->anim; a->width = u->width;
            return 0;
        }
    }
    return 1;
}

void eb_app_reset(eb_app *a, double now)
{
    double d[EB_BANDS];
    int i;
    for (i = 0; i < EB_BANDS; i++)
        d[i] = -30.0;
    apply(a, NULL, d, 0, now);
}

void eb_app_randomize(eb_app *a, double now)
{
    double d[EB_BANDS];
    int i;
    for (i = 0; i < EB_BANDS; i++)
        d[i] = clampd(-3.0 * i + eb_rng_uniform(&a->rng, -14, 6), MINDB, 0.0);
    apply(a, "Random", d, 1, now);
}

void eb_app_sweep(eb_app *a, double now)
{
    eb_app_use_preset(a, "Pink", now);
    snprintf(a->cur, sizeof a->cur, "Sweep");
    a->anim.on = 1; a->anim.wave = 1; a->anim.depth = 8; a->anim.speed = 1.0;
    a->t_start = now;
}

void eb_app_level(eb_app *a, int dir, double size, double now)
{
    double d[EB_BANDS], step = size * dir;
    const double *g = eb_app_goal(a);
    int live[EB_BANDS], any = 0, i;
    for (i = 0; i < EB_BANDS; i++) {
        live[i] = g[i] > MINDB;
        any |= live[i];
    }
    if (dir > 0 && !any)
        for (i = 0; i < EB_BANDS; i++)
            live[i] = 1;
    for (i = 0; i < EB_BANDS; i++)
        d[i] = live[i] ? clampd(g[i] + step, MINDB, 0.0) : MINDB;
    apply(a, NULL, d, 0, now);
}

void eb_app_set_vol(eb_app *a, double v)
{
    a->vol = clampd(v, 0.0, 1.0);
    a->dirty = 1;
}

void eb_app_set_band(eb_app *a, int band, double db)
{
    if (band < 0 || band >= EB_BANDS)
        return;
    eb_app_settle(a);                       /* a hand drag wins over a glide: the other bands stay where the glide had them */
    a->db[band] = clampd(db, MINDB, 0.0);
    a->cur[0] = 0;
    a->cycle = 0;
    a->trim_dirty = a->dirty = 1;
}

void eb_app_set_play(eb_app *a, int playing)
{
    if (playing != a->playing)
        a->playing = playing;
    if (!playing)
        a->timer_end = -1.0;
    a->dirty = 1;
}

void eb_app_toggle_anim(eb_app *a)
{
    a->anim.on = !a->anim.on;
    a->n_dips = 0;
    memset(a->mod, 0, sizeof a->mod);
    a->trim_dirty = 1;
    a->dirty = 1;
}

void eb_app_toggle_sleep(eb_app *a, double now)
{
    a->timer_end = a->timer_end >= 0 ? -1.0 : now + a->sleep_minutes * 60.0;
    a->dirty = 1;
}

void eb_app_add_sleep(eb_app *a, int minutes, double now)
{
    int m = a->sleep_minutes + minutes;
    a->sleep_minutes = m < 1 ? 1 : (m > 720 ? 720 : m);
    if (a->timer_end >= 0)
        a->timer_end = fmax(now + 60.0, a->timer_end + minutes * 60.0);
    a->dirty = 1;
}

void eb_app_reset_sleep(eb_app *a, double now)
{
    a->sleep_minutes = 60;
    if (a->timer_end >= 0)
        a->timer_end = now + 3600.0;
    a->dirty = 1;
}

void eb_app_set_sleep_minutes(eb_app *a, int minutes, double now)
{
    a->sleep_minutes = minutes < 1 ? 1 : (minutes > 720 ? 720 : minutes);
    if (a->timer_end >= 0)
        a->timer_end = now + a->sleep_minutes * 60.0;
    a->dirty = 1;
}

int eb_app_save_user(eb_app *a, const char *name_in, double now)
{
    char name[EB_MAX_NAME + 1];
    size_t b = 0, e = strlen(name_in);
    int i, slot = -1;
    while (b < e && isspace((unsigned char)name_in[b])) b++;
    while (e > b && isspace((unsigned char)name_in[e - 1])) e--;
    if (e - b > EB_MAX_NAME) e = b + EB_MAX_NAME;     /* names are ASCII-safe cut at 16 bytes; UTF-8 tail trimmed below */
    memcpy(name, name_in + b, e - b);
    name[e - b] = 0;
    {   /* never leave half a UTF-8 sequence at the cut */
        size_t n = strlen(name);
        if (e - b == EB_MAX_NAME && ((unsigned char)name_in[b + EB_MAX_NAME] & 0xC0) == 0x80) {
            while (n > 0 && ((unsigned char)name[n - 1] & 0xC0) == 0x80)
                n--;
            if (n > 0)
                n--;
            name[n] = 0;
        }
    }
    if (!name[0]) {
        eb_app_say(a, "", 0, 0, now);
        return 1;
    }
    for (i = 0; i < N_BUILTIN; i++)
        if (!strcmp(name, BUILTIN[i].name))
            goto invalid;
    if (!strcmp(name, "Sweep") || !strcmp(name, "Random"))
        goto invalid;
    for (i = 0; i < a->n_user; i++)
        if (!strcmp(a->user[i].name, name))
            slot = i;
    if (slot < 0) {
        if (a->n_user >= EB_MAX_USER_PRESETS) {
            eb_app_say(a, "You can keep up to 10 presets: delete one to save a new one", 6, 1, now);
            return 2;
        }
        slot = a->n_user++;
    }
    snprintf(a->user[slot].name, sizeof a->user[slot].name, "%s", name);
    memcpy(a->user[slot].db, eb_app_goal(a), sizeof a->db);
    a->user[slot].bin = a->bin; a->user[slot].sw = a->sw; a->user[slot].rh = a->rh;
    a->user[slot].anim = a->anim; a->user[slot].width = a->width;
    snprintf(a->cur, sizeof a->cur, "%s", name);
    {
        char msg[64];
        snprintf(msg, sizeof msg, "Preset saved: %s", name);
        eb_app_say(a, msg, 4, 0, now);
    }
    return 0;
invalid:
    eb_app_say(a, "Invalid name", 3, 1, now);
    return 1;
}

void eb_app_delete_user(eb_app *a, const char *name, double now)
{
    int i;
    for (i = 0; i < a->n_user; i++) {
        if (!strcmp(a->user[i].name, name)) {
            char msg[64];
            memmove(&a->user[i], &a->user[i + 1], (size_t)(a->n_user - i - 1) * sizeof a->user[0]);
            a->n_user--;
            if (!strcmp(a->cur, name))
                a->cur[0] = 0;
            snprintf(msg, sizeof msg, "Preset deleted: %s", name);
            eb_app_say(a, msg, 4, 0, now);
            return;
        }
    }
}

size_t eb_app_export_name(const eb_app *a, int minutes, char *out, size_t cap)
{
    char base[EB_MAX_NAME * 4 + 1];
    size_t i, n = 0;
    int w;
    const char *src = a->cur[0] ? a->cur : "custom";
    for (i = 0; src[i] && n < sizeof base - 1; i++) {
        unsigned char ch = (unsigned char)src[i];
        base[n++] = (ch < 32 || strchr("\\/:*?\"<>|", ch)) ? '_' : (char)ch;
    }
    while (n > 0 && (base[n - 1] == '.' || base[n - 1] == ' '))
        n--;
    if (n == 0) {
        memcpy(base, "custom", 6);
        n = 6;
    }
    base[n] = 0;
    w = snprintf(out, cap, "%s-%dmin.wav", base, minutes);
    return w > 0 && (size_t)w < cap ? (size_t)w : 0;
}

void eb_app_set_focus(eb_app *a, double freq, double slope, double now)
{
    static const double F[EB_BANDS] = {32, 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000};
    double d[EB_BANDS];
    int i;
    a->focus_f = clampd(freq, 40.0, 12000.0);
    a->focus_slope = clampd(slope, 12.0, 36.0);
    for (i = 0; i < EB_BANDS; i++)
        d[i] = fmax(MINDB, -a->focus_slope * fabs(log2(F[i] / a->focus_f)));
    apply(a, "Focus", d, 0, now);
}

void eb_app_set_tape_mode(eb_app *a, int mode, double now)
{
    a->tape_mode = mode;
    if (mode == 0)
        a->tape = 0.0;
    a->t_alt = now;
    a->dirty = 1;
}

void eb_app_set_cycle(eb_app *a, int on, double now)
{
    a->cycle = on != 0;
    a->cycle_next = now + a->cycle_every;
    a->dirty = 1;
}

void eb_app_set_cycle_every(eb_app *a, int secs, double now)
{
    a->cycle_every = secs < 60 ? 60 : (secs > 600 ? 600 : secs);
    a->cycle_next = now + a->cycle_every;
    a->dirty = 1;
}

void eb_app_toggle_cue(eb_app *a)
{
    a->cue_on = !a->cue_on;
    a->cue_acc = 0.0;
    a->dirty = 1;
}

void eb_app_add_cue(eb_app *a, int minutes)
{
    int m = a->cue_every_min + minutes;
    a->cue_every_min = m < 1 ? 1 : (m > 720 ? 720 : m);
    a->cue_acc = 0.0;
    a->dirty = 1;
}

void eb_app_reset_cue(eb_app *a)
{
    a->cue_every_min = 30;
    a->cue_acc = 0.0;
    a->dirty = 1;
}

/* next preset of the rotation: built-in presets, scenes, then the user's, one after the other, glided in */
static void next_cycle(eb_app *a, double now)
{
    int n = N_BUILTIN + a->n_user, i, cur = -1;
    for (i = 0; i < n; i++) {
        const char *nm = i < N_BUILTIN ? BUILTIN[i].name : a->user[i - N_BUILTIN].name;
        if (!strcmp(nm, a->cur)) { cur = i; break; }
    }
    i = (cur + 1) % n;
    {
        const char *nm = i < N_BUILTIN ? BUILTIN[i].name : a->user[i - N_BUILTIN].name;
        char keep[EB_MAX_NAME + 1];
        snprintf(keep, sizeof keep, "%s", nm);
        eb_app_use_preset(a, keep, now);
        a->cycle = 1;                               /* use_preset stops the rotation: it goes on */
        a->cycle_next = now + (a->cycle_every < 20 ? 20 : a->cycle_every);
    }
}

/* ---- parse_minutes: 1:30, 1:30:00, 90, 90m, 2h, 1h30, 1h 30m ---- */
static int read_num(const char **p, double *out)
{
    const char *s = *p;
    char *end;
    double v;
    if (!isdigit((unsigned char)*s))
        return 0;
    v = strtod(s, &end);
    if (end == s)
        return 0;
    *out = v;
    *p = end;
    return 1;
}

int eb_parse_minutes(const char *text)
{
    char t[64];
    size_t n = 0, i;
    const char *p;
    double h = 0, m = 0;
    int have = 0;
    for (i = 0; text[i] && n < sizeof t - 1; i++)
        t[n++] = text[i] == ',' ? '.' : (char)tolower((unsigned char)text[i]);
    t[n] = 0;
    while (n > 0 && isspace((unsigned char)t[n - 1])) t[--n] = 0;
    p = t;
    while (isspace((unsigned char)*p)) p++;
    if (!*p)
        return -1;
    {   /* clock form h:mm[:ss] */
        const char *q = p;
        int a = 0, b = 0, c = 0, d1 = 0, d2 = 0, d3 = 0;
        while (isdigit((unsigned char)*q)) { a = a * 10 + (*q - '0'); q++; d1++; if (a > 100000) return -1; }
        if (d1 && *q == ':') {
            q++;
            while (isdigit((unsigned char)*q)) { b = b * 10 + (*q - '0'); q++; d2++; }
            if (d2 >= 1 && d2 <= 2) {
                if (*q == ':') {
                    q++;
                    while (isdigit((unsigned char)*q)) { c = c * 10 + (*q - '0'); q++; d3++; }
                    if (d3 < 1 || d3 > 2)
                        return -1;
                }
                if (!*q)
                    return a * 60 + b + (c >= 30 ? 1 : 0);
            }
            return -1;
        }
    }
    {   /* [N h] [N [m|min]] */
        const char *q = p;
        double v;
        if (read_num(&q, &v)) {
            while (isspace((unsigned char)*q)) q++;
            if (*q == 'h') {
                h = v; have = 1; q++;
                while (isspace((unsigned char)*q)) q++;
                if (read_num(&q, &v)) {
                    m = v; have = 1;
                    while (isspace((unsigned char)*q)) q++;
                    if (!strcmp(q, "m") || !strcmp(q, "min") || !*q)
                        q = "";
                }
            } else {
                m = v; have = 1;
                if (!strcmp(q, "m") || !strcmp(q, "min") || !*q)
                    q = "";
            }
            if (have && !*q) {
                double r = h * 60 + m;
                if (r > 1e6) return -1;
                return (int)floor(r + 0.5);
            }
        }
    }
    return -1;
}

/* ---- periodic work ---- */
static double wind_gain(const eb_app *a, double now)
{
    double len = a->timer_len;
    if (a->wind_on && a->timer_end >= 0 && len > WIND_MIN) {
        double f = clampd((a->timer_end - now) / (WIND_PART * len), 0.0, 1.0);
        return f * f;
    }
    return 1.0;
}

int eb_app_tick(eb_app *a, double now, double dt)
{
    int ev = 0, i;
    if (a->timer_end != a->te_seen) {                  /* the timer was started, extended or retyped: its length from now */
        a->te_seen = a->timer_end;
        a->timer_len = a->timer_end >= 0 ? a->timer_end - now : 0.0;
    }
    if (a->gl_on) {
        double u = (now - a->gl_t0) / a->gl_dur, k;
        if (u >= 1.0) {
            eb_app_settle(a);
        } else {
            k = u * u * (3 - 2 * u);
            for (i = 0; i < EB_BANDS; i++)
                a->db[i] = a->gl_old[i] + (a->goal[i] - a->gl_old[i]) * k;
            a->trim_dirty = 1;              /* the master level follows the spectrum while it moves */
            a->dirty = 1;
        }
    }
    if (a->timer_end >= 0 && now >= a->timer_end) {
        a->timer_end = -1.0;
        a->te_seen = -1.0;
        eb_app_set_play(a, 0);
        ev |= EB_EV_TIMER_ENDED;
    }
    if (a->tape_mode == 1)
        a->tape = fmax(-1.0, a->tape - 0.02 * dt);
    else if (a->tape_mode == 2)
        a->tape = fmin(1.0, a->tape + 0.02 * dt);
    else if (a->tape_mode == 3)
        a->tape = 0.8 * sin(2 * M_PI * (now - a->t_alt) / 60.0);
    if (a->cycle) {
        if (a->playing && !a->gl_on) {
            if (now >= a->cycle_next)
                next_cycle(a, now);
        } else if (!a->playing) {
            a->cycle_next += dt;
        }
    }
    if (a->cue_on && a->playing) {
        a->cue_acc += dt;
        if (a->cue_acc >= a->cue_every_min * 60.0) {
            a->cue_acc = 0.0;
            ev |= EB_EV_CUE;
        }
    }
    if (a->anim.on && a->playing) {
        if (!a->anim.wave) {
            if (now >= a->next_pulse) {
                double longest = 0.0;
                int c, n = a->anim.count < 1 ? 1 : (a->anim.count > 10 ? 10 : a->anim.count), pick[10] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
                for (c = 0; c < n; c++) {               /* partial shuffle: n distinct bands */
                    int j = c + eb_rng_int(&a->rng, 0, 10 - c), tmp = pick[c];
                    pick[c] = pick[j]; pick[j] = tmp;
                }
                for (c = 0; c < n && a->n_dips < EB_MAX_DIPS; c++) {
                    double T = eb_rng_uniform(&a->rng, 5, 14) / fmax(0.1, a->anim.speed);
                    int sign = (a->anim.down && a->anim.up) ? (eb_rng_int(&a->rng, 0, 2) ? 1 : -1) : (a->anim.up ? 1 : -1);
                    eb_dip *d = &a->dips[a->n_dips++];
                    d->band = pick[c]; d->t0 = now; d->len = T; d->strength = sign * a->anim.depth;
                    if (T > longest) longest = T;
                }
                a->next_pulse = now + longest * 0.6;
            }
            memset(a->mod, 0, sizeof a->mod);
            {
                int keep = 0;
                for (i = 0; i < a->n_dips; i++) {
                    double u = (now - a->dips[i].t0) / a->dips[i].len;
                    if (u < 1) {
                        a->mod[a->dips[i].band] += a->dips[i].strength * pow(sin(M_PI * u), 2);
                        a->dips[keep++] = a->dips[i];
                    }
                }
                a->n_dips = keep;
            }
        } else {
            double p = 4.5 + 4.5 * sin(2 * M_PI * (now - a->t_start) * a->anim.speed / 40);
            for (i = 0; i < EB_BANDS; i++)
                a->mod[i] = a->anim.depth * exp(-((i - p) * (i - p)) / 2.6);
        }
        a->trim_dirty = 1;
        a->dirty = 1;
    } else {
        int any = 0;
        for (i = 0; i < EB_BANDS; i++)
            any |= a->mod[i] != 0.0;
        if (any) {
            memset(a->mod, 0, sizeof a->mod);
            a->n_dips = 0;
            a->trim_dirty = a->dirty = 1;
        }
    }
    if (a->toast[0] && now > a->toast_until) {
        a->toast[0] = 0;
        a->dirty = 1;
    }
    if (a->timer_end >= 0) {
        int s = (int)(a->timer_end - now);
        if (s != a->last_sec) {
            a->last_sec = s;
            a->dirty = 1;
        }
    }
    return ev;
}

/* level of a band as heard and shown: the animation moves only bands that are on, and only while playing */
double eb_app_shown_db(const eb_app *a, int i)
{
    double v = a->db[i];
    if (a->anim.on && a->playing && v > MINDB)
        v += a->mod[i];
    return clampd(v, MINDB, 0.0);
}

/* ---- views ---- */
void eb_app_view_state(const eb_app *a, double now, const eb_theme *th, eb_view_state *st)
{
    int i;
    eb_hit *h = st->hits;
    int mh = st->max_hits;
    eb_view_state_default(st, th);
    st->hits = h;
    st->max_hits = mh;
    st->vol = a->vol;
    st->playing = a->playing;
    for (i = 0; i < EB_BANDS; i++)
        st->db[i] = eb_app_shown_db(a, i);
    st->n_user = a->n_user;
    for (i = 0; i < a->n_user; i++)
        snprintf(st->user[i], sizeof st->user[i], "%s", a->user[i].name);
    st->cur_preset = a->cur[0] ? a->cur : NULL;
    st->anim_on = a->anim.on;
    st->timer_secs = a->timer_end >= 0 ? (int)fmax(0.0, a->timer_end - now) : -1;
    st->sleep_minutes = a->sleep_minutes;
    st->toast = a->toast[0] ? a->toast : NULL;
    st->toast_level = a->toast_level;
}

void eb_app_engine_params(const eb_app *a, double now, eb_engine_params *p)
{
    int i;
    for (i = 0; i < EB_BANDS; i++) {
        double v = eb_app_shown_db(a, i);
        p->target_db[i] = v <= MINDB ? EB_DB_OFF : v;
    }
    p->vol = a->vol;
    p->width = a->width;
    p->tape = a->tape;
    p->wind = wind_gain(a, now);
    p->playing = a->playing;
    p->fade_on = a->fade_on;
    p->loud = a->loud_on;
    p->duck_media = 0;                   /* set by the caller when another program is playing (not detected yet) */
    p->slew_active = now < a->slew_until;
    p->safe_active = 0;
    p->bin = a->bin; p->sw = a->sw; p->rh = a->rh;
}
