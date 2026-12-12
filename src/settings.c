/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "settings.h"

void eb_prefs_default(eb_prefs *p)
{
    memset(p, 0, sizeof *p);
    p->tray = 0;
    p->media_keys = 1;
    p->awake = 2;
    p->hotkey = 1;
    p->export_min = 10;
    eb_pomo_init(&p->pomo);
}

/* parses up to n doubles separated by commas; returns how many were read */
static int read_list(const char *s, double *out, int n)
{
    int k = 0;
    while (k < n) {
        char *end;
        double v = strtod(s, &end);
        if (end == s || !isfinite(v))
            break;
        out[k++] = v;
        s = end;
        if (*s == ',')
            s++;
        else
            break;
    }
    return k;
}

static void parse_layers(const char *key, const char *val, eb_binaural *bin, eb_swell *sw, eb_rhythm *rh, eb_anim *an, double *width)
{
    double v[8];
    if (!strcmp(key, "bin") && read_list(val, v, 4) == 4) {
        bin->on = v[0] != 0; bin->carrier = eb_clamp(v[1], 40, 1000); bin->beat = eb_clamp(v[2], 0.5, 40); bin->level = eb_clamp(v[3], -60, 0);
    } else if (!strcmp(key, "sw") && read_list(val, v, 3) == 3) {
        sw->on = v[0] != 0; sw->depth = eb_clamp(v[1], 0, 1); sw->period = eb_clamp(v[2], 2, 60);
    } else if (!strcmp(key, "rh") && read_list(val, v, 7) == 7) {
        rh->on = v[0] != 0; rh->pattern = (int)eb_clamp(v[1], 0, 6); rh->bpm = eb_clamp(v[2], 5, 240); rh->drops = eb_clamp(v[3], 0, 300);
        rh->tone = eb_clamp(v[4], 30, 8000); rh->decay = eb_clamp(v[5], 2, 600); rh->level = eb_clamp(v[6], -60, 0);
    } else if (!strcmp(key, "anim") && read_list(val, v, 7) == 7) {
        an->on = v[0] != 0; an->wave = v[1] != 0; an->depth = eb_clamp(v[2], 1, 30); an->count = (int)eb_clamp(v[3], 1, 10);
        an->speed = eb_clamp(v[4], 0.2, 5); an->down = v[5] != 0; an->up = v[6] != 0;
        if (!an->down && !an->up)
            an->down = 1;
    } else if (!strcmp(key, "width") && read_list(val, v, 1) == 1) {
        *width = eb_clamp(v[0], 0, 2.5);
    }
}

void eb_settings_parse(const char *text, size_t len, eb_app *a, eb_prefs *p)
{
    char line[1024];
    size_t pos = 0;
    int user_idx = -1;
    int dbs_set[EB_MAX_USER_PRESETS] = {0};
    while (pos < len) {
        size_t n = 0;
        char *eq, *key, *val;
        double v[EB_BANDS];
        while (pos < len && text[pos] != '\n' && n < sizeof line - 1)
            line[n++] = text[pos++];
        while (pos < len && text[pos] != '\n')
            pos++;                                  /* over-long line: rest skipped */
        pos++;
        while (n > 0 && (line[n - 1] == '\r' || isspace((unsigned char)line[n - 1])))
            n--;
        line[n] = 0;
        key = line;
        while (isspace((unsigned char)*key))
            key++;
        if (*key == '#' || *key == ';' || !*key)
            continue;
        eq = strchr(key, '=');
        if (!eq)
            continue;
        *eq = 0;
        val = eq + 1;
        {
            size_t kl = strlen(key);
            while (kl > 0 && isspace((unsigned char)key[kl - 1]))
                key[--kl] = 0;
        }
        if (!strcmp(key, "volume")) a->vol = eb_clamp(atof(val), 0, 1);
        else if (!strcmp(key, "bands") && read_list(val, v, EB_BANDS) == EB_BANDS) { int i; for (i = 0; i < EB_BANDS; i++) a->db[i] = eb_clamp(v[i], EB_DB_MIN, 0); }
        else if (!strncmp(key, "pomo_", 5)) (void)eb_pomo_set_key(&p->pomo, key + 5, atof(val));
        else if (!strcmp(key, "preset")) {
            size_t k;
            snprintf(a->cur, sizeof a->cur, "%s", val);
            for (k = strlen(a->cur); k > 0 && isspace((unsigned char)a->cur[k - 1]); k--)      /* the cut to 16 bytes may leave a space at the end */
                a->cur[k - 1] = 0;
        }
        else if (!strcmp(key, "sleep_minutes")) a->sleep_minutes = (int)eb_clamp(atof(val), 1, 720);
        else if (!strcmp(key, "fade")) a->fade_on = atoi(val) != 0;
        else if (!strcmp(key, "wind_down")) a->wind_on = atoi(val) != 0;
        else if (!strcmp(key, "duck")) a->duck = atoi(val) != 0;
        else if (!strcmp(key, "glide")) a->glide_on = atoi(val) != 0;
        else if (!strcmp(key, "loudness")) a->loud_on = atoi(val) != 0;
        else if (!strcmp(key, "chime_on")) a->cue_on = atoi(val) != 0;
        else if (!strcmp(key, "chime_every")) a->cue_every_min = (int)eb_clamp(atof(val), 1, 240);
        else if (!strcmp(key, "chime_kind")) a->chime_kind = (int)eb_clamp(atof(val), 0, 3);
        else if (!strcmp(key, "theme")) { p->theme_mode = !strcmp(val, "light") ? 1 : (!strcmp(val, "auto") ? 3 : (!strcmp(val, "oled") ? 2 : 0)); p->light = p->theme_mode == 1; }
        else if (!strcmp(key, "autostart")) p->autostart = atoi(val) != 0;
        else if (!strcmp(key, "debug")) p->debug = atoi(val) != 0;
        else if (!strcmp(key, "pause_on_device_change")) p->pause_dev = atoi(val) != 0;
        else if (!strcmp(key, "sections")) p->open = (unsigned)eb_clamp(atof(val), 0, 511);
        else if (!strcmp(key, "advanced")) p->advx = atoi(val) != 0;
        else if (!strcmp(key, "topmost")) p->topmost = (int)eb_clamp(atof(val), 0, 2);
        else if (!strcmp(key, "tray")) p->tray = atoi(val) != 0;
        else if (!strcmp(key, "media_keys")) p->media_keys = atoi(val) != 0;
        else if (!strcmp(key, "awake")) p->awake = (int)eb_clamp(atof(val), 0, 2);
        else if (!strcmp(key, "hotkey")) p->hotkey = (int)eb_clamp(atof(val), 0, 3);
        else if (!strcmp(key, "export_min")) { int m = atoi(val); p->export_min = m == 5 || m == 30 ? m : 10; }
        else if (!strcmp(key, "mini_window") && read_list(val, v, 2) == 2) { p->mini_x = (int)eb_clamp(v[0], -32000, 32000); p->mini_y = (int)eb_clamp(v[1], -32000, 32000); p->has_mini = 1; }
        else if (!strcmp(key, "window") && read_list(val, v, 2) == 2) { p->win_x = (int)eb_clamp(v[0], -32000, 32000); p->win_y = (int)eb_clamp(v[1], -32000, 32000); p->has_pos = 1; }
        else if (!strncmp(key, "user.", 5)) {
            int idx = atoi(key + 5);
            const char *sub = strchr(key + 5, '.');
            if (!sub || idx < 0 || idx >= EB_MAX_USER_PRESETS)
                continue;
            sub++;
            if (idx >= a->n_user) {
                if (idx != a->n_user)
                    continue;                       /* entries must come in order, no holes */
                memset(&a->user[idx], 0, sizeof a->user[idx]);
                a->user[idx].width = 1.0;
                a->user[idx].bin.carrier = 220; a->user[idx].bin.beat = 10; a->user[idx].bin.level = -22;
                a->user[idx].sw.depth = 0.5; a->user[idx].sw.period = 10;
                a->user[idx].rh = a->rh; a->user[idx].rh.on = 0;
                a->user[idx].anim.depth = 8; a->user[idx].anim.count = 2; a->user[idx].anim.speed = 1; a->user[idx].anim.down = 1;
                a->n_user = idx + 1;
                dbs_set[idx] = 0;
            }
            user_idx = idx;
            if (!strcmp(sub, "name")) {
                snprintf(a->user[idx].name, sizeof a->user[idx].name, "%s", val);
            } else if (!strcmp(sub, "bands") && read_list(val, v, EB_BANDS) == EB_BANDS) {
                int i;
                for (i = 0; i < EB_BANDS; i++) a->user[idx].db[i] = eb_clamp(v[i], EB_DB_MIN, 0);
                dbs_set[idx] = 1;
            } else {
                parse_layers(sub, val, &a->user[idx].bin, &a->user[idx].sw, &a->user[idx].rh, &a->user[idx].anim, &a->user[idx].width);
            }
        } else if (!strcmp(key, "anim") || !strcmp(key, "bin") || !strcmp(key, "sw") || !strcmp(key, "rh") || !strcmp(key, "width")) {
            parse_layers(key, val, &a->bin, &a->sw, &a->rh, &a->anim, &a->width);
        }
    }
    (void)user_idx;
    {   /* drop entries that have no name or no bands (damaged file) */
        int i, k = 0;
        for (i = 0; i < a->n_user; i++) {
            if (a->user[i].name[0] && dbs_set[i]) {
                if (k != i)
                    a->user[k] = a->user[i];
                k++;
            }
        }
        a->n_user = k;
    }
    a->dirty = 1;
}

static size_t put(char *buf, size_t cap, size_t pos, const char *fmt, ...);
#include <stdarg.h>
static size_t put(char *buf, size_t cap, size_t pos, const char *fmt, ...)
{
    va_list ap;
    int n;
    if (pos == (size_t)-1 || pos >= cap)
        return (size_t)-1;
    va_start(ap, fmt);
    n = vsnprintf(buf + pos, cap - pos, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= cap - pos)
        return (size_t)-1;
    return pos + (size_t)n;
}

static size_t put_layers(char *buf, size_t cap, size_t pos, const char *pre, const eb_binaural *b, const eb_swell *s, const eb_rhythm *r, const eb_anim *an, double width)
{
    pos = put(buf, cap, pos, "%sbin=%d,%g,%g,%g\n", pre, b->on, b->carrier, b->beat, b->level);
    pos = put(buf, cap, pos, "%ssw=%d,%g,%g\n", pre, s->on, s->depth, s->period);
    pos = put(buf, cap, pos, "%srh=%d,%d,%g,%g,%g,%g,%g\n", pre, r->on, r->pattern, r->bpm, r->drops, r->tone, r->decay, r->level);
    pos = put(buf, cap, pos, "%sanim=%d,%d,%g,%d,%g,%d,%d\n", pre, an->on, an->wave, an->depth, an->count, an->speed, an->down, an->up);
    pos = put(buf, cap, pos, "%swidth=%g\n", pre, width);
    return pos;
}

static void bands_text(const double *db, char *out, size_t cap)
{
    int i;
    size_t pos = 0;
    out[0] = 0;
    for (i = 0; i < EB_BANDS; i++)
        pos = put(out, cap, pos, "%s%g", i ? "," : "", db[i]);
}

size_t eb_settings_format(const eb_app *a, const eb_prefs *p, char *buf, size_t cap)
{
    size_t pos = 0;
    char bt[160];
    int i;
    pos = put(buf, cap, pos, "# EarBear settings. Plain text: edit at your own risk, a damaged line is ignored.\n# glide=1 smooth transitions between presets, loudness=1 even out loudness between presets (0 = off, no menu entry).\n");
    pos = put(buf, cap, pos, "volume=%g\n", a->vol);
    bands_text(eb_app_goal(a), bt, sizeof bt);
    pos = put(buf, cap, pos, "bands=%s\n", bt);
    pos = put(buf, cap, pos, "preset=%s\n", a->cur);
    pos = put(buf, cap, pos, "sleep_minutes=%d\nfade=%d\nwind_down=%d\nduck=%d\nglide=%d\nloudness=%d\n", a->sleep_minutes, a->fade_on, a->wind_on, a->duck, a->glide_on, a->loud_on);
    pos = put(buf, cap, pos, "chime_on=%d\nchime_every=%d\nchime_kind=%d\n", a->cue_on, a->cue_every_min, a->chime_kind);
    pos = put(buf, cap, pos, "theme=%s\nsections=%u\nadvanced=%d\nautostart=%d\ndebug=%d\npause_on_device_change=%d\ntopmost=%d\ntray=%d\nmedia_keys=%d\nawake=%d\nhotkey=%d\nexport_min=%d\n", p->theme_mode == 1 ? "light" : (p->theme_mode == 3 ? "auto" : (p->theme_mode == 2 ? "oled" : "dark")), p->open, p->advx, p->autostart, p->debug, p->pause_dev, p->topmost, p->tray, p->media_keys, p->awake, p->hotkey, p->export_min);
    {
        char pb[700];
        if (eb_pomo_format(&p->pomo, pb, sizeof pb))
            pos = put(buf, cap, pos, "%s", pb);
    }
    if (p->has_pos)
        pos = put(buf, cap, pos, "window=%d,%d\n", p->win_x, p->win_y);
    if (p->has_mini)
        pos = put(buf, cap, pos, "mini_window=%d,%d\n", p->mini_x, p->mini_y);
    pos = put_layers(buf, cap, pos, "", &a->bin, &a->sw, &a->rh, &a->anim, a->width);
    for (i = 0; i < a->n_user; i++) {
        char pre[24];
        snprintf(pre, sizeof pre, "user.%d.", i);
        bands_text(a->user[i].db, bt, sizeof bt);
        pos = put(buf, cap, pos, "%sname=%s\n%sbands=%s\n", pre, a->user[i].name, pre, bt);
        pos = put_layers(buf, cap, pos, pre, &a->user[i].bin, &a->user[i].sw, &a->user[i].rh, &a->user[i].anim, a->user[i].width);
    }
    return pos == (size_t)-1 ? 0 : pos;
}
