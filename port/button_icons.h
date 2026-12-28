#ifndef ATHENA_BUTTON_ICONS_H
#define ATHENA_BUTTON_ICONS_H

#include "libs/video/rsx_tex_replace.h"

/* The buttons on the screen follow the controller or the keyboard in use. Before the first frame, after the settings;
 * program: 0 the Collection's menu, 1 and 2 the games. Its pictures: textures.cpp hands them to the backend with the mods'. */
const rsx_tex_hooks* athena_icons_start(int program);

#endif
