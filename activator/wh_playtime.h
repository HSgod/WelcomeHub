#ifndef WH_PLAYTIME_H
#define WH_PLAYTIME_H

#include <stddef.h>

/*
 * Read historical per-game playtime from PS5's local system logger database
 * (/system_data/priv/system_logger2/nobackup/database/sl2_log.db) in read-only
 * mode, resolve game names from appinfo.db, and write JSON into `out`.
 */
void wh_playtime_json(char *out, size_t cap);

#endif
