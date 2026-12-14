#ifndef WH_TROPHIES_H
#define WH_TROPHIES_H

#include <stddef.h>

/*
 * Read local PS5/PS4 trophy SQLite databases (read-only) for the foreground
 * user and write a summary JSON payload into `out`.
 */
void wh_trophies_json(char *out, size_t cap);

#endif
