/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include "../src/duck.h"
static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL line %d\n", __LINE__); } } while (0)
int main(void)
{
    CHECK(eb_duck_app("chrome.exe") && eb_duck_app("Chrome.EXE") && eb_duck_app("spotify.exe") && eb_duck_app("mpc-hc64.exe"));
    CHECK(!eb_duck_app("game.exe") && !eb_duck_app("discord.exe") && !eb_duck_app("") && !eb_duck_app(NULL) && !eb_duck_app("chrome"));
    CHECK(!eb_duck_app("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa.exe"));
    printf("%d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
