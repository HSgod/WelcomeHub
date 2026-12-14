#ifndef WH_DB_H
#define WH_DB_H

#include <stddef.h>
#include <stdint.h>

#define WH_DB_PATH    "/system_data/priv/mms/app.db"
#define WH_DB_BACKUP  "/system_data/priv/mms/app.bckdb"
#define WH_TITLE_ID   "NPXS40063"
#define WH_MIN_FW     0x0A000000u

/*
 * Activate Welcome Hub in app.db:
 *   1. Creates a one-time backup (if backup_path does not exist yet).
 *   2. Sets visible = 1 for NPXS40063 in every tbl_iconinfo_* table.
 *   3. Installs SQLite AFTER UPDATE / AFTER INSERT triggers to lock visible = 1.
 *   4. Normalizes the NPXS40063 row in tbl_contentinfo.
 *
 * Pass NULL for db_path / backup_path to use WH_DB_PATH / WH_DB_BACKUP.
 * Sets *was_updated = 1 if any table had visible == 0 before activation.
 * Returns 0 on success, -1 on error (with err populated).
 */
int wh_db_ensure(const char *db_path, const char *backup_path, uint32_t fw,
                 int *was_updated, char *err, size_t err_sz);

/* Read current visible flag for NPXS40063. Returns 0 on success, -1 on error. */
int wh_db_get_visible(const char *db_path, int *visible, char *err, size_t err_sz);

#endif
