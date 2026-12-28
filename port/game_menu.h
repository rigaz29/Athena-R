#ifndef ATHENA_GAME_MENU_H
#define ATHENA_GAME_MENU_H
#include <stddef.h>
/* The menu over the running game (game_menu.cpp). */

/* Once, after the settings are loaded and before the title starts. Takes the pad's reports and the window's keys, and
 * hands back_to_menu.cpp those that are not its own. */
void athena_menu_start(int program);
/* An English text in the menu's language, for other threads. */
void athena_menu_text(const char* en, char* out, size_t cap);
/* It is up: the title is to be held still. */
int athena_menu_open(void);
/* The process is about to end: keeps a change made a moment ago. */
void athena_menu_quit(void);

#endif
