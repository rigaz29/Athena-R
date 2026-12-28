#ifndef ATHENA_SAVES_H
#define ATHENA_SAVES_H
/* The copies of the two games' saves (saves.cpp). The runtime makes one of a game's whole save folder each time the game is
 * about to write over it (cellSaveData.c, PS3_SAVEDATA_BACKUPS); here they are listed and put back. */
#include <string>
#include <vector>

enum { SAVES_GOW1, SAVES_GOW2, SAVES_GAMES };

struct SaveCopy {
    std::string dir;
    long long when;   /* when the game wrote it, Unix seconds */
    int in_use;       /* the game's own folder, not a copy */
};

/* The save in use, if there is one, then its copies, the newest first. A copy like the one in use is left out. */
std::vector<SaveCopy> athena_saves_read(int which);

/* Makes the copy the save in use, which becomes a copy itself. Not while the game runs: it holds parts of its save in
 * memory. 0, or -1 and the save in use is what it was. */
int athena_saves_restore(int which, const std::string& copy);

#endif
