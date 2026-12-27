#ifndef ATHENA_BACK_TO_MENU_H
#define ATHENA_BACK_TO_MENU_H
/* From a game back to the Collection's menu (back_to_menu.cpp). */

/* Once, in a game, after the settings are loaded and before the title starts. */
void athena_back_start(void);
/* The question is up: the title is to be held still. */
int athena_back_asking(void);

/* In the menu, before it starts: a game went back to it, so it comes up without its logos. */
void athena_menu_skip_logos(void);

#endif
