#ifndef WELCOMEHUB_DB_H
#define WELCOMEHUB_DB_H

#include <stddef.h>

/* Read the Welcome Hub visible flag. Returns 0 on success. */
int welcomehub_get_visible(const char *database_path, int *visible,
                           char *error_message, size_t error_message_size);

/* Set the visible flag in every tbl_iconinfo_* table. Returns 0 on success. */
int welcomehub_set_visible(const char *database_path, int visible,
                           char *error_message, size_t error_message_size);

/*
 * Activate Welcome Hub: ensure tbl_contentinfo entry exists, force visible=1
 * in every tbl_iconinfo_* table, and install SQLite triggers to keep visible=1.
 * Sets *was_updated to 1 if any table had visible != 1 before the update.
 * Returns 0 on success.
 */
int welcomehub_activate(const char *database_path, int *was_updated,
                        char *error_message, size_t error_message_size);

#endif
