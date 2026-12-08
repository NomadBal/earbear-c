/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Detects that a browser or media player is making sound on the default output, so the noise can halve its volume meanwhile.
 * Only the programs in the list of duck.c count (games, chat and system sounds do not), EarBear itself never does. A sound must last
 * 0.9 s to count (blips are ignored) and the flag drops after 4 s of silence, as in the Python version. */
#ifndef EB_DUCK_H
#define EB_DUCK_H

void eb_duck_start(void);
void eb_duck_stop(void);
void eb_duck_enable(int on);        /* the "volume down for videos and music" option; off also clears the flag */
int eb_duck_active(void);           /* 1 while another program is playing */

/* pure helper, tested without Windows: is this executable name one of the programs that duck the noise (case-insensitive) */
int eb_duck_app(const char *exe);

#endif
