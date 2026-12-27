#ifndef COLLECTION_BACK_TO_MENU_H
#define COLLECTION_BACK_TO_MENU_H
/* From a game back to the Collection's menu (back_to_menu.cpp). */

/* Once, in a game, after the settings are loaded and before the title starts. */
void collection_back_start(void);
/* The question is up: the title is to be held still. */
int collection_back_asking(void);

/* In the menu, before it starts: a game went back to it, so it comes up without its logos. */
void collection_menu_skip_logos(void);

#endif
