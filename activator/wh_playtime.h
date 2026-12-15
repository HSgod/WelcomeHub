#ifndef WH_PLAYTIME_H
#define WH_PLAYTIME_H

#include <stddef.h>
#include <stdint.h>

/*
 * Read historical per-game playtime from PS5's local system logger database
 * (sl2_log.db) merged with local resident session tracking (.playtime.tsv) and
 * the live running game from game.c, resolve game names, and write JSON.
 */
void wh_playtime_json(char *out, size_t cap);

/* Record completed/flushed playtime seconds & session increments into the
 * local fallback store (/data/wh-widgets/.playtime.tsv). */
void wh_playtime_record_local(const char *tid, const char *name,
                              int64_t add_sec, int add_session);

/* Force next wh_playtime_json() call to refresh from SQLite. */
void wh_playtime_invalidate(void);

/* Look up total recorded playtime seconds for a single titleId (0 if unknown). */
int64_t wh_playtime_lookup_sec(const char *tid);

#endif
