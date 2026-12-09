/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Tests of src/settings.c and src/wavfile.c: round trip, hostile files, limits, WAV header and PCM conversion. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/settings.h"
#include "../src/wavfile.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static char buf[65536];

int main(void)
{
    eb_app a, b;
    eb_prefs p, q;
    size_t n;
    int i;
    uint8_t h[44];
    float f[6] = {0.0f, 1.0f, -1.0f, 2.0f, -2.0f, 0.5f};
    uint8_t pcm[12];

    eb_app_init(&a, 0, 1);
    eb_prefs_default(&p);
    eb_app_use_preset(&a, "Fireplace", 0);
    eb_app_set_vol(&a, 0.42);
    eb_app_settle(&a);
    a.sleep_minutes = 95; a.cue_on = 1; a.cue_every_min = 45; a.chime_kind = 2;
    p.light = 1; p.theme_mode = 1; p.topmost = 1; p.hotkey = 3; p.export_min = 30; p.win_x = -20; p.win_y = 300; p.has_pos = 1;
    eb_app_save_user(&a, "Mine", 0);
    eb_app_use_preset(&a, "Rain", 0);
    eb_app_save_user(&a, "Wet", 0);
    eb_app_settle(&a);
    n = eb_settings_format(&a, &p, buf, sizeof buf);
    CHECK(n > 100, "format length %zu", n);
    eb_app_init(&b, 0, 2);
    eb_prefs_default(&q);
    eb_settings_parse(buf, n, &b, &q);
    CHECK(b.vol == a.vol && b.sleep_minutes == 95 && b.cue_on && b.cue_every_min == 45 && b.chime_kind == 2, "scalars");
    CHECK(!strcmp(b.cur, a.cur), "preset name '%s'", b.cur);
    for (i = 0; i < EB_BANDS; i++) CHECK(b.db[i] == a.db[i], "band %d", i);
    CHECK(b.rh.on == a.rh.on && b.rh.pattern == a.rh.pattern && b.rh.tone == a.rh.tone, "rhythm");
    CHECK(b.n_user == 2 && !strcmp(b.user[1].name, "Wet") && b.user[0].sw.on == a.user[0].sw.on && b.user[1].rh.pattern == EB_RH_DROPS, "user presets");
    CHECK(q.light && q.topmost && q.hotkey == 3 && q.export_min == 30 && q.win_x == -20 && q.win_y == 300 && q.has_pos, "prefs");
    { char again[65536]; size_t m = eb_settings_format(&b, &q, again, sizeof again); CHECK(m == n && !memcmp(again, buf, n), "second round trip is identical"); }
    CHECK(eb_settings_format(&a, &p, buf, 50) == 0, "too small a buffer is refused");

    /* hostile or damaged input never crashes and never leaves a value out of range */
    {
        const char *bad = "volume=9e99\r\nbands=1,2,3\r\nbands=100,-500,nan,0,0,0,0,0,0,0\r\nsleep_minutes=-4\r\nhotkey=77\r\nexport_min=7\r\n"
                          "user.0.name=\r\nuser.5.name=x\r\nuser.0.bands=zz\r\nnoequalsign\r\n=novalue\r\n\x01\x02\xff\r\nwindow=1e99,5\r\ntheme=purple\r\n";
        eb_app_init(&b, 0, 3);
        eb_prefs_default(&q);
        eb_settings_parse(bad, strlen(bad), &b, &q);
        CHECK(b.vol == 1.0, "volume clamped: %g", b.vol);
        for (i = 0; i < EB_BANDS; i++) CHECK(b.db[i] == -30.0, "bad band list ignored: %g", b.db[i]);
        CHECK(b.sleep_minutes == 1, "minutes clamped: %d", b.sleep_minutes);
        CHECK(q.hotkey == 3 && q.export_min == 10 && !q.light && b.n_user == 0, "prefs clamped hk=%d em=%d nu=%d", q.hotkey, q.export_min, b.n_user);
    }
    {   /* a very long line and an empty file */
        char *big = (char *)malloc(300000);
        memset(big, 'a', 299999); big[299999] = 0;
        eb_app_init(&b, 0, 4);
        eb_settings_parse(big, strlen(big), &b, &q);
        eb_settings_parse("", 0, &b, &q);
        CHECK(b.vol == 0.35, "defaults survive junk");
        free(big);
    }
    {   /* random garbage and mutated real files: no crash (ASan/UBSan run this), values stay in range */
        eb_rng r;
        static char junk[8192], good[65536];
        size_t gn = eb_settings_format(&a, &p, good, sizeof good);
        int it, k;
        eb_rng_seed(&r, 99);
        for (it = 0; it < 4000; it++) {
            size_t len = (size_t)eb_rng_int(&r, 0, (int)sizeof junk);
            eb_app_init(&b, 0, 5);
            eb_prefs_default(&q);
            if (it % 2) {
                for (k = 0; k < (int)len; k++) junk[k] = (char)eb_rng_int(&r, 0, 256);
                eb_settings_parse(junk, len, &b, &q);
            } else {
                size_t m = gn < sizeof junk ? gn : sizeof junk;
                memcpy(junk, good, m);
                for (k = 0; k < 1 + it % 20; k++) junk[eb_rng_int(&r, 0, (int)m)] = (char)eb_rng_int(&r, 0, 256);
                eb_settings_parse(junk, m, &b, &q);
            }
            if (!(b.vol >= 0 && b.vol <= 1) || b.n_user < 0 || b.n_user > EB_MAX_USER_PRESETS) { CHECK(0, "range after fuzz %d", it); break; }
            for (k = 0; k < EB_BANDS; k++) if (!(b.db[k] >= -60 && b.db[k] <= 0)) { CHECK(0, "band range after fuzz %d", it); break; }
        }
        CHECK(1, "fuzz loop finished");
    }
    /* export file name */
    {
        char nm[128];
        eb_app_init(&b, 0, 6);
        eb_app_use_preset(&b, "Fireplace", 0);
        eb_app_export_name(&b, 10, nm, sizeof nm);
        CHECK(!strcmp(nm, "Fireplace-10min.wav"), "name '%s'", nm);
        eb_app_set_band(&b, 2, -12);
        eb_app_export_name(&b, 30, nm, sizeof nm);
        CHECK(!strcmp(nm, "custom-30min.wav"), "edited preset is custom: '%s'", nm);
        snprintf(b.cur, sizeof b.cur, "a/b:c*?.");
        eb_app_export_name(&b, 5, nm, sizeof nm);
        CHECK(!strcmp(nm, "a_b_c__-5min.wav"), "illegal characters: '%s'", nm);
        CHECK(eb_app_export_name(&b, 5, nm, 8) == 0, "too small a buffer");
    }
    /* WAV */
    CHECK(eb_wav_header(h, 44100, 44100) == 44, "header size");
    CHECK(!memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVEfmt ", 8) && !memcmp(h + 36, "data", 4), "header tags");
    CHECK(h[4] == (uint8_t)((36 + 176400) & 0xFF) && h[40] == (uint8_t)(176400 & 0xFF) && h[41] == (uint8_t)((176400 >> 8) & 0xFF), "sizes");
    CHECK(h[24] == 0x44 && h[25] == 0xAC && h[22] == 2 && h[34] == 16, "rate 44100 stereo 16 bit");
    eb_wav_pcm16(f, 6, pcm);
    {
        int16_t s[6];
        memcpy(s, pcm, 12);          /* little-endian host in the tests */
        CHECK(s[0] == 0 && s[1] == 32767 && s[2] == -32767 && s[3] == 32767 && s[4] == -32768 && s[5] == 16383, "pcm values %d %d %d %d %d %d", s[0], s[1], s[2], s[3], s[4], s[5]);
    }
    {   /* found by the monkey test: a preset name cut at 16 bytes can end in a space, which the next read would strip */
        static const char txt[] = "preset=abcdefghijklmno\x0bxyz\n";
        char out1[4096], out2[4096];
        eb_app a1, a2;
        eb_prefs p1, p2;
        size_t n1, n2;
        eb_app_init(&a1, 0, 1); eb_prefs_default(&p1);
        eb_settings_parse(txt, sizeof txt - 1, &a1, &p1);
        n1 = eb_settings_format(&a1, &p1, out1, sizeof out1);
        eb_app_init(&a2, 0, 1); eb_prefs_default(&p2);
        eb_settings_parse(out1, n1, &a2, &p2);
        n2 = eb_settings_format(&a2, &p2, out2, sizeof out2);
        CHECK(n1 == n2 && !memcmp(out1, out2, n1), "settings with a cut preset name round-trip");
    }
    printf("%d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
