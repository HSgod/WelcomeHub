/*
 * wh_db.c - Single-source Welcome Hub app.db activator & SQLite auto-lock.
 * Shared by both the standalone headless payload and the all-in-one WHBridge.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "sqlite3.h"
#include "wh_db.h"

static int set_sql_err(char *msg, size_t sz, const char *op, sqlite3 *db) {
	if(msg && sz) {
		snprintf(msg, sz, "%s: %s", op, sqlite3_errmsg(db));
	}
	return -1;
}

static int copy_file_once(const char *src, const char *dst) {
	char buf[16384];
	struct stat st;
	int sfd = open(src, O_RDONLY);
	int dfd;
	int saved = 0;

	if(sfd < 0) {
		return -1;
	}
	if(fstat(sfd, &st) != 0) {
		saved = errno;
		close(sfd);
		errno = saved;
		return -1;
	}

	dfd = open(dst, O_WRONLY | O_CREAT | O_EXCL, st.st_mode & 0777);
	if(dfd < 0) {
		saved = errno;
		close(sfd);
		errno = saved;
		return -1;
	}

	for(;;) {
		ssize_t n = read(sfd, buf, sizeof buf);
		ssize_t off = 0;
		if(n < 0) {
			if(errno == EINTR) continue;
			saved = errno;
			break;
		}
		if(n == 0) break;
		while(off < n) {
			ssize_t w = write(dfd, buf + off, (size_t)(n - off));
			if(w < 0) {
				if(errno == EINTR) continue;
				saved = errno;
				break;
			}
			if(w == 0) {
				saved = EIO;
				break;
			}
			off += w;
		}
		if(saved) break;
	}

	if(!saved && fchmod(dfd, st.st_mode & 0777) != 0) saved = errno;
	if(close(sfd) != 0 && !saved) saved = errno;
	if(close(dfd) != 0 && !saved) saved = errno;
	if(saved) {
		unlink(dst);
		errno = saved;
		return -1;
	}
	return 0;
}

static int table_has_columns(sqlite3 *db, const char *tbl, int *ok,
                             char *err, size_t err_sz) {
	char *sql = sqlite3_mprintf("PRAGMA table_info(\"%w\")", tbl);
	sqlite3_stmt *st = NULL;
	int has_tid = 0, has_vis = 0, rc;

	if(!sql) {
		snprintf(err, err_sz, "Out of memory reading table schema.");
		return -1;
	}
	rc = sqlite3_prepare_v2(db, sql, -1, &st, NULL);
	sqlite3_free(sql);
	if(rc != SQLITE_OK) {
		set_sql_err(err, err_sz, "Read schema failed", db);
		sqlite3_finalize(st);
		return -1;
	}

	while((rc = sqlite3_step(st)) == SQLITE_ROW) {
		const unsigned char *col = sqlite3_column_text(st, 1);
		if(col && sqlite3_stricmp((const char *)col, "titleId") == 0) has_tid = 1;
		if(col && sqlite3_stricmp((const char *)col, "visible") == 0) has_vis = 1;
	}
	if(rc != SQLITE_DONE) {
		set_sql_err(err, err_sz, "Step schema failed", db);
		sqlite3_finalize(st);
		return -1;
	}
	if(sqlite3_finalize(st) != SQLITE_OK) {
		return set_sql_err(err, err_sz, "Finalize schema failed", db);
	}

	*ok = has_tid && has_vis;
	return 0;
}

static int ensure_triggers(sqlite3 *db, const char *tbl, char *err, size_t err_sz) {
	char *sql = sqlite3_mprintf(
		"CREATE TRIGGER IF NOT EXISTS \"trg_wh_keep_visible_upd_%w\" "
		"AFTER UPDATE OF \"visible\" ON \"%w\" "
		"WHEN NEW.\"titleId\" = '" WH_TITLE_ID "' AND NEW.\"visible\" = 0 "
		"BEGIN "
		"  UPDATE \"%w\" SET \"visible\" = 1 WHERE \"titleId\" = '" WH_TITLE_ID "'; "
		"END; "
		"CREATE TRIGGER IF NOT EXISTS \"trg_wh_keep_visible_ins_%w\" "
		"AFTER INSERT ON \"%w\" "
		"WHEN NEW.\"titleId\" = '" WH_TITLE_ID "' AND NEW.\"visible\" = 0 "
		"BEGIN "
		"  UPDATE \"%w\" SET \"visible\" = 1 WHERE \"titleId\" = '" WH_TITLE_ID "'; "
		"END;",
		tbl, tbl, tbl, tbl, tbl, tbl);
	char *errmsg = NULL;
	int rc;

	if(!sql) {
		snprintf(err, err_sz, "Out of memory preparing triggers.");
		return -1;
	}
	rc = sqlite3_exec(db, sql, NULL, NULL, &errmsg);
	sqlite3_free(sql);
	if(rc != SQLITE_OK) {
		snprintf(err, err_sz, "Create triggers failed: %s",
		         errmsg ? errmsg : sqlite3_errmsg(db));
		sqlite3_free(errmsg);
		return -1;
	}
	sqlite3_free(errmsg);
	return 0;
}

static int process_iconinfo(sqlite3 *db, const char *tbl, int *has_target,
                            int *was_updated, char *err, size_t err_sz) {
	char *sql = NULL;
	sqlite3_stmt *st = NULL;
	int has_cols = 0, vis = 0, rc;

	*has_target = 0;
	*was_updated = 0;
	if(table_has_columns(db, tbl, &has_cols, err, err_sz) != 0) return -1;
	if(!has_cols) return 0;

	sql = sqlite3_mprintf("SELECT \"visible\" FROM \"%w\" WHERE \"titleId\" = ?1", tbl);
	if(!sql) {
		snprintf(err, err_sz, "Out of memory querying icon table.");
		return -1;
	}
	rc = sqlite3_prepare_v2(db, sql, -1, &st, NULL);
	sqlite3_free(sql);
	if(rc != SQLITE_OK) { set_sql_err(err, err_sz, "Prepare icon query", db); goto fail; }
	if(sqlite3_bind_text(st, 1, WH_TITLE_ID, -1, SQLITE_STATIC) != SQLITE_OK) {
		set_sql_err(err, err_sz, "Bind titleId", db);
		goto fail;
	}

	rc = sqlite3_step(st);
	if(rc == SQLITE_DONE) {
		rc = sqlite3_finalize(st);
		st = NULL;
		return rc == SQLITE_OK ? 0 : set_sql_err(err, err_sz, "Finalize icon query", db);
	}
	if(rc != SQLITE_ROW) { set_sql_err(err, err_sz, "Read icon query", db); goto fail; }
	vis = sqlite3_column_int(st, 0);
	if(sqlite3_finalize(st) != SQLITE_OK) {
		st = NULL;
		return set_sql_err(err, err_sz, "Finalize icon query", db);
	}
	st = NULL;

	*has_target = 1;
	if(vis == 0) {
		sql = sqlite3_mprintf("UPDATE \"%w\" SET \"visible\" = 1 WHERE \"titleId\" = ?1", tbl);
		if(!sql) {
			snprintf(err, err_sz, "Out of memory updating icon table.");
			return -1;
		}
		rc = sqlite3_prepare_v2(db, sql, -1, &st, NULL);
		sqlite3_free(sql);
		if(rc != SQLITE_OK) { set_sql_err(err, err_sz, "Prepare icon update", db); goto fail; }
		if(sqlite3_bind_text(st, 1, WH_TITLE_ID, -1, SQLITE_STATIC) != SQLITE_OK) {
			set_sql_err(err, err_sz, "Bind titleId", db);
			goto fail;
		}
		if(sqlite3_step(st) != SQLITE_DONE) {
			set_sql_err(err, err_sz, "Update icon table", db);
			goto fail;
		}
		if(sqlite3_finalize(st) != SQLITE_OK) {
			st = NULL;
			return set_sql_err(err, err_sz, "Finalize icon update", db);
		}
		st = NULL;
		*was_updated = 1;
	}

	return ensure_triggers(db, tbl, err, err_sz);

fail:
	if(st) sqlite3_finalize(st);
	return -1;
}

static int ensure_contentinfo(sqlite3 *db, char *err, size_t err_sz) {
	sqlite3_stmt *st = NULL;
	int exists = 0, rc;
	const char *sql;

	rc = sqlite3_prepare_v2(db,
		"SELECT 1 FROM \"tbl_contentinfo\" WHERE \"titleId\" = ?1", -1, &st, NULL);
	if(rc != SQLITE_OK) { set_sql_err(err, err_sz, "Prepare contentinfo", db); goto fail; }
	if(sqlite3_bind_text(st, 1, WH_TITLE_ID, -1, SQLITE_STATIC) != SQLITE_OK) {
		set_sql_err(err, err_sz, "Bind contentinfo", db);
		goto fail;
	}
	rc = sqlite3_step(st);
	if(rc == SQLITE_ROW) exists = 1;
	else if(rc != SQLITE_DONE) { set_sql_err(err, err_sz, "Read contentinfo", db); goto fail; }
	if(sqlite3_finalize(st) != SQLITE_OK) {
		st = NULL;
		set_sql_err(err, err_sz, "Finalize contentinfo", db);
		goto fail;
	}
	st = NULL;

	if(exists) {
		return 0;
	}

	sql = "INSERT INTO \"tbl_contentinfo\" (\"titleId\", \"titleName\", \"installStatus\", "
	      "\"dispLocation\", \"contentStatus\", \"viewCategory\", \"categoryType\", \"localConceptId\") "
	      "VALUES (?1, 'Welcome', 0, 147, 0, 'game', 67108864, 'cid:local:" WH_TITLE_ID "')";

	rc = sqlite3_prepare_v2(db, sql, -1, &st, NULL);
	if(rc != SQLITE_OK) { set_sql_err(err, err_sz, "Prepare contentinfo write", db); goto fail; }
	if(sqlite3_bind_text(st, 1, WH_TITLE_ID, -1, SQLITE_STATIC) != SQLITE_OK) {
		set_sql_err(err, err_sz, "Bind contentinfo write", db);
		goto fail;
	}
	if(sqlite3_step(st) != SQLITE_DONE) {
		set_sql_err(err, err_sz, "Write contentinfo", db);
		goto fail;
	}
	if(sqlite3_finalize(st) != SQLITE_OK) {
		st = NULL;
		set_sql_err(err, err_sz, "Finalize contentinfo write", db);
		goto fail;
	}
	return 0;

fail:
	if(st) sqlite3_finalize(st);
	return -1;
}

static int trigger_exists(sqlite3 *db, const char *name) {
	sqlite3_stmt *st = NULL;
	int found = 0;
	if(sqlite3_prepare_v2(db,
		"SELECT 1 FROM sqlite_master WHERE type = 'trigger' AND name = ?1 LIMIT 1",
		-1, &st, NULL) != SQLITE_OK) return 0;
	if(sqlite3_bind_text(st, 1, name, -1, SQLITE_STATIC) == SQLITE_OK &&
	   sqlite3_step(st) == SQLITE_ROW) {
		found = 1;
	}
	sqlite3_finalize(st);
	return found;
}

/*
 * Strictly lock-free read-only check (?immutable=1) so subsequent runs of
 * WelcomeHub.elf never open live app.db READWRITE, never take a write lock
 * against SceShellUI, and never create root-owned -wal/-shm/-journal files.
 */
static int wh_db_is_already_ready(const char *db_path) {
	char uri[320];
	sqlite3 *db = NULL;
	sqlite3_stmt *tbl_st = NULL;
	int targets = 0, ready = 0;

	snprintf(uri, sizeof uri, "file:%s?immutable=1", db_path);
	if(sqlite3_open_v2(uri, &db, SQLITE_OPEN_READONLY | SQLITE_OPEN_URI | SQLITE_OPEN_FULLMUTEX, NULL) != SQLITE_OK) {
		if(db) sqlite3_close(db);
		return 0;
	}

	if(sqlite3_prepare_v2(db,
		"SELECT name FROM sqlite_master WHERE type = 'table' AND name GLOB 'tbl_iconinfo_*'",
		-1, &tbl_st, NULL) != SQLITE_OK) {
		sqlite3_close(db);
		return 0;
	}

	int ok = 1;
	while(sqlite3_step(tbl_st) == SQLITE_ROW) {
		const unsigned char *tbl = sqlite3_column_text(tbl_st, 0);
		int has_cols = 0;
		char dummy[64];
		if(!tbl) continue;
		if(table_has_columns(db, (const char *)tbl, &has_cols, dummy, sizeof dummy) != 0) { ok = 0; break; }
		if(!has_cols) continue;

		char *sql = sqlite3_mprintf("SELECT \"visible\" FROM \"%w\" WHERE \"titleId\" = '" WH_TITLE_ID "'", tbl);
		if(!sql) { ok = 0; break; }
		sqlite3_stmt *st = NULL;
		if(sqlite3_prepare_v2(db, sql, -1, &st, NULL) != SQLITE_OK) {
			sqlite3_free(sql); ok = 0; break;
		}
		sqlite3_free(sql);
		int rc = sqlite3_step(st);
		if(rc == SQLITE_ROW) {
			int vis = sqlite3_column_int(st, 0);
			sqlite3_finalize(st);
			targets++;
			if(vis == 0) { ok = 0; break; }

			char t_upd[160], t_ins[160];
			snprintf(t_upd, sizeof t_upd, "trg_wh_keep_visible_upd_%s", (const char *)tbl);
			snprintf(t_ins, sizeof t_ins, "trg_wh_keep_visible_ins_%s", (const char *)tbl);
			if(!trigger_exists(db, t_upd) || !trigger_exists(db, t_ins)) { ok = 0; break; }
		} else {
			sqlite3_finalize(st);
			if(rc != SQLITE_DONE) { ok = 0; break; }
		}
	}
	sqlite3_finalize(tbl_st);

	if(ok && targets > 0) {
		sqlite3_stmt *cst = NULL;
		if(sqlite3_prepare_v2(db,
			"SELECT 1 FROM \"tbl_contentinfo\" WHERE \"titleId\" = '" WH_TITLE_ID "' LIMIT 1",
			-1, &cst, NULL) == SQLITE_OK) {
			if(sqlite3_step(cst) == SQLITE_ROW) ready = 1;
			sqlite3_finalize(cst);
		}
	}

	sqlite3_close(db);
	return ready;
}

int wh_db_ensure(const char *db_path, const char *backup_path, uint32_t fw,
                 int *was_updated, char *err, size_t err_sz) {
	sqlite3 *db = NULL;
	sqlite3_stmt *st = NULL;
	int tx = 0, tables = 0, targets = 0, updated = 0, rc;

	if(!db_path) db_path = WH_DB_PATH;
	if(!backup_path) backup_path = WH_DB_BACKUP;
	if(was_updated) *was_updated = 0;
	if(err && err_sz) err[0] = '\0';

	if(fw < WH_MIN_FW) {
		snprintf(err, err_sz, "Firmware 10.00+ required for Welcome Hub.");
		return -1;
	}

	/* Fast lock-free check: if Welcome Hub is already visible with triggers &
	 * tbl_contentinfo intact, do NOT open live app.db for writing at all. */
	if(wh_db_is_already_ready(db_path)) {
		return 0;
	}

	/* Best-effort one-time backup (EEXIST means backup is already present). */
	(void)copy_file_once(db_path, backup_path);

	rc = sqlite3_open_v2(db_path, &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_FULLMUTEX, NULL);
	if(rc != SQLITE_OK) {
		if(db) { set_sql_err(err, err_sz, "Open app.db", db); sqlite3_close(db); }
		else snprintf(err, err_sz, "Open app.db failed (%d).", rc);
		return -1;
	}
	sqlite3_busy_timeout(db, 5000);

	if(sqlite3_exec(db, "BEGIN IMMEDIATE", NULL, NULL, NULL) != SQLITE_OK) {
		set_sql_err(err, err_sz, "Begin transaction", db);
		goto fail;
	}
	tx = 1;

	rc = sqlite3_prepare_v2(db,
		"SELECT name FROM sqlite_master WHERE type = 'table' AND name GLOB 'tbl_iconinfo_*'",
		-1, &st, NULL);
	if(rc != SQLITE_OK) { set_sql_err(err, err_sz, "Find icon tables", db); goto fail; }

	while((rc = sqlite3_step(st)) == SQLITE_ROW) {
		const unsigned char *tbl = sqlite3_column_text(st, 0);
		int has_t = 0, tbl_upd = 0;
		if(!tbl) continue;
		tables++;
		if(process_iconinfo(db, (const char *)tbl, &has_t, &tbl_upd, err, err_sz) != 0) goto fail;
		targets += has_t;
		updated += tbl_upd;
	}
	if(rc != SQLITE_DONE) { set_sql_err(err, err_sz, "Read icon tables", db); goto fail; }
	sqlite3_finalize(st);
	st = NULL;

	if(tables == 0 || targets == 0) {
		snprintf(err, err_sz, WH_TITLE_ID " was not found in app.db.");
		goto fail;
	}
	if(ensure_contentinfo(db, err, err_sz) != 0) goto fail;

	if(sqlite3_exec(db, "COMMIT", NULL, NULL, NULL) != SQLITE_OK) {
		set_sql_err(err, err_sz, "Commit app.db", db);
		goto fail;
	}
	tx = 0;
	(void)sqlite3_exec(db, "PRAGMA wal_checkpoint(PASSIVE)", NULL, NULL, NULL);
	sqlite3_close(db);
	if(was_updated) *was_updated = updated > 0;
	return 0;

fail:
	if(st) sqlite3_finalize(st);
	if(tx) sqlite3_exec(db, "ROLLBACK", NULL, NULL, NULL);
	if(db) sqlite3_close(db);
	return -1;
}

int wh_db_get_visible(const char *db_path, int *visible, char *err, size_t err_sz) {
	sqlite3 *db = NULL;
	sqlite3_stmt *tbl_st = NULL;
	int rc, found = 0;

	if(!db_path) db_path = WH_DB_PATH;
	*visible = 0;
	if(err && err_sz) err[0] = '\0';

	char uri[320];
	snprintf(uri, sizeof uri, "file:%s?immutable=1", db_path);
	rc = sqlite3_open_v2(uri, &db, SQLITE_OPEN_READONLY | SQLITE_OPEN_URI | SQLITE_OPEN_FULLMUTEX, NULL);
	if(rc != SQLITE_OK) {
		if(db) { set_sql_err(err, err_sz, "Open app.db", db); sqlite3_close(db); }
		else snprintf(err, err_sz, "Open app.db failed (%d).", rc);
		return -1;
	}

	rc = sqlite3_prepare_v2(db,
		"SELECT name FROM sqlite_master WHERE type = 'table' AND name GLOB 'tbl_iconinfo_*' ORDER BY name",
		-1, &tbl_st, NULL);
	if(rc != SQLITE_OK) {
		set_sql_err(err, err_sz, "Find icon tables", db);
		sqlite3_close(db);
		return -1;
	}

	while((rc = sqlite3_step(tbl_st)) == SQLITE_ROW && !found) {
		const unsigned char *tbl = sqlite3_column_text(tbl_st, 0);
		sqlite3_stmt *st = NULL;
		char *sql;
		if(!tbl) continue;
		sql = sqlite3_mprintf(
			"SELECT \"visible\" FROM \"%w\" WHERE \"titleId\" = '" WH_TITLE_ID "' LIMIT 1", tbl);
		if(!sql) continue;
		if(sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK && sqlite3_step(st) == SQLITE_ROW) {
			*visible = sqlite3_column_int(st, 0);
			found = 1;
		}
		sqlite3_free(sql);
		if(st) sqlite3_finalize(st);
	}

	sqlite3_finalize(tbl_st);
	sqlite3_close(db);
	if(!found) {
		snprintf(err, err_sz, WH_TITLE_ID " not found.");
		return -1;
	}
	return 0;
}
