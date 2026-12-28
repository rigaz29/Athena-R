#ifndef ATHENA_OPTIONS_H
#define ATHENA_OPTIONS_H
/* The settings a player can change, in one table (options.cpp): where athena-r.ini has each, its values and its texts. */

enum { OPT_GRAPHICS, OPT_DISPLAY, OPT_CONTROLS, OPT_SYSTEM, OPT_SAVES, OPT_TROPHIES, OPT_TABS,
       OPT_LAUNCHER = OPT_TABS };   /* the launcher's own, not in the menu over a game */

struct Option {
    int tab;
    const char *section, *key, *def;   /* def is what the runtime does without the setting */
    int next_start;                    /* read once, when a game starts */
    const char *label, *desc;          /* English; T() gives the translation */
    const char* const* values;
    const char* const* names;          /* NULL: a switch, off and on */
    int n;
};

int athena_option_count(void);
const Option* athena_option(int i);
const char* athena_option_tab(int tab);
/* Which of the option's values the settings have now, -1 for one that is not among them. */
int athena_option_value(const Option& o);
/* A value's name in English: "On", "Off", or the option's own. */
const char* athena_option_name(const Option& o, int value);

#endif
