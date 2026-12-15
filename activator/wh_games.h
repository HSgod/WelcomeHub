#ifndef WH_GAMES_H
#define WH_GAMES_H

#include <stddef.h>

/* List installed PS5/PS4 games (from app.db / appmeta + playtime) as JSON. */
void wh_games_json(char *out, size_t cap);

/* Resolve the on-disk icon0.png path for a validated game titleId.
 * Returns 1 and writes the path if found, else 0. */
int wh_appicon_path(const char *tid, char *out, size_t cap);

#endif
