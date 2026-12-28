#ifndef ATHENA_TEXTURES_H
#define ATHENA_TEXTURES_H
/* Mods: the player's own pictures in place of the games' textures (textures.cpp, docs/MODS.md). */
#include <string>
#include <vector>

struct Mod {
    std::wstring name;         /* its folder's */
    bool on;
    int pictures;
    unsigned long long bytes;  /* of their files */
};
/* mods, beside the settings: a folder for each mod. */
std::wstring athena_mods_folder(void);
/* The mods there, by name. */
std::vector<Mod> athena_mods(void);
/* Keeps it in the settings ([mods] off); a game reads that when it starts. */
void athena_mod_switch(const std::wstring& name, bool on);

/* The backend's texture hooks, of the mods and of the button pictures; before the backend starts. program: 1 God of War,
 * 2 God of War II, 0 the Collection's menu. */
extern "C" void athena_textures_start(int program);

#endif
