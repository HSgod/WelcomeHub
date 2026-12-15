/* The game running on the console + resident session playtime tracker (see game.c). */
#ifndef WH_GAME_H
#define WH_GAME_H
#include <stddef.h>
#include <stdint.h>

/* Sample the running game process and advance the active session timer.
 * Called periodically (~1 Hz) from the resident server loop so session time
 * keeps counting even while Welcome Hub is unmounted during gameplay. */
void wh_game_tick(void);

/* Copy the currently running game's titleId, resolved name, and live session
 * seconds. Returns 1 if a game is currently running, else 0. */
int wh_game_current(char tid_out[10], char name_out[200], int64_t *session_sec_out,
                    int64_t *flushed_sec_out);

/* Resolve a title name from param.json / param.sfo under appmeta directories.
 * Writes "" into out if not found. */
void wh_game_resolve_meta_name(const char *tid, char *out, size_t cap);

/* Return 1 if icon0.png exists in appmeta for tid, else 0. */
int wh_game_has_icon(const char *tid);

/* {"running":false} or
 * {"running":true,"titleId":"PPSA01325","name":"...","sessionSec":123,"hasIcon":true} */
void wh_game_json(char *out, size_t cap);

#endif
