/*
 * Built-in Welcome Hub Activator (based on ghost1372/WelcomeHubActivator)
 * with SQLite auto-lock triggers and automatic SceShellUI reload when
 * visible was 0.
 */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <ps5/kernel.h>
#include "remote.h"
#include "sqlite/sqlite3.h"
#include "util.h"
#include "wh_activator.h"

#define WH_DB_PATH    "/system_data/priv/mms/app.db"
#define WH_DB_BACKUP  "/system_data/priv/mms/app.bckdb"
#define WH_TITLE_ID   "NPXS40063"
#define WH_MIN_FW     0x0A000000u

static int copy_file_once(const char *src, const char *dst) {
  char buf[16384];
  struct stat st;
  int sfd = open(src, O_RDONLY);
  int dfd, saved = 0;

  if (sfd < 0) return -1;
  if (fstat(sfd, &st) != 0) { saved = errno; close(sfd); errno = saved; return -1; }

  dfd = open(dst, O_WRONLY | O_CREAT | O_EXCL, st.st_mode & 0777);
  if (dfd < 0) { saved = errno; close(sfd); errno = saved; return -1; }

  for (;;) {
    ssize_t n = read(sfd, buf, sizeof buf);
    ssize_t off = 0;
    if (n < 0) { if (errno == EINTR) continue; saved = errno; break; }
    if (n == 0) break;
    while (off < n) {
      ssize_t w = write(dfd, buf + off, (size_t)(n - off));
      if (w < 0) { if (errno == EINTR) continue; saved = errno; break; }
      if (w == 0) { saved = EIO; break; }
      off += w;
    }
    if (saved) break;
  }

  if (!saved && fchmod(dfd, st.st_mode & 0777) != 0) saved = errno;
  if (close(sfd) != 0 && !saved) saved = errno;
  if (close(dfd) != 0 && !saved) saved = errno;
  if (saved) { unlink(dst); errno = saved; return -1; }
  return 0;
}

static int set_sql_err(char *msg, size_t sz, const char *op, sqlite3 *db) {
  snprintf(msg, sz, "%s: %s", op, sqlite3_errmsg(db));
  return -1;
}

static int table_has_columns(sqlite3 *db, const char *tbl, int *ok,
                             char *err, size_t err_sz) {
  char *sql = sqlite3_mprintf("PRAGMA table_info(\"%w\")", tbl);
  sqlite3_stmt *st = NULL;
  int has_tid = 0, has_vis = 0, rc;

  if (!sql) { snprintf(err, err_sz, "OOM reading table schema"); return -1; }
  rc = sqlite3_prepare_v2(db, sql, -1, &st, NULL);
  sqlite3_free(sql);
  if (rc != SQLITE_OK) { set_sql_err(err, err_sz, "Read schema", db); sqlite3_finalize(st); return -1; }

  while ((rc = sqlite3_step(st)) == SQLITE_ROW) {
    const unsigned char *col = sqlite3_column_text(st, 1);
    if (col && sqlite3_stricmp((const char *)col, "titleId") == 0) has_tid = 1;
    if (col && sqlite3_stricmp((const char *)col, "visible") == 0) has_vis = 1;
  }
  if (rc != SQLITE_DONE) { set_sql_err(err, err_sz, "Step schema", db); sqlite3_finalize(st); return -1; }
  if (sqlite3_finalize(st) != SQLITE_OK) return set_sql_err(err, err_sz, "Finalize schema", db);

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

  if (!sql) { snprintf(err, err_sz, "OOM preparing triggers"); return -1; }
  rc = sqlite3_exec(db, sql, NULL, NULL, &errmsg);
  sqlite3_free(sql);
  if (rc != SQLITE_OK) {
    snprintf(err, err_sz, "Create triggers failed: %s", errmsg ? errmsg : sqlite3_errmsg(db));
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
  if (table_has_columns(db, tbl, &has_cols, err, err_sz) != 0) return -1;
  if (!has_cols) return 0;

  sql = sqlite3_mprintf("SELECT \"visible\" FROM \"%w\" WHERE \"titleId\" = ?1", tbl);
  if (!sql) { snprintf(err, err_sz, "OOM checking icon table"); return -1; }
  rc = sqlite3_prepare_v2(db, sql, -1, &st, NULL);
  sqlite3_free(sql);
  if (rc != SQLITE_OK) { set_sql_err(err, err_sz, "Prepare icon query", db); goto fail; }
  if (sqlite3_bind_text(st, 1, WH_TITLE_ID, -1, SQLITE_STATIC) != SQLITE_OK) {
    set_sql_err(err, err_sz, "Bind titleId", db); goto fail;
  }
  rc = sqlite3_step(st);
  if (rc == SQLITE_DONE) {
    rc = sqlite3_finalize(st); st = NULL;
    return rc == SQLITE_OK ? 0 : set_sql_err(err, err_sz, "Finalize icon query", db);
  }
  if (rc != SQLITE_ROW) { set_sql_err(err, err_sz, "Read icon query", db); goto fail; }
  vis = sqlite3_column_int(st, 0);
  if (sqlite3_finalize(st) != SQLITE_OK) { st = NULL; return set_sql_err(err, err_sz, "Finalize icon query", db); }
  st = NULL;

  *has_target = 1;
  if (vis == 0) {
    sql = sqlite3_mprintf("UPDATE \"%w\" SET \"visible\" = 1 WHERE \"titleId\" = ?1", tbl);
    if (!sql) { snprintf(err, err_sz, "OOM updating icon table"); return -1; }
    rc = sqlite3_prepare_v2(db, sql, -1, &st, NULL);
    sqlite3_free(sql);
    if (rc != SQLITE_OK) { set_sql_err(err, err_sz, "Prepare icon update", db); goto fail; }
    if (sqlite3_bind_text(st, 1, WH_TITLE_ID, -1, SQLITE_STATIC) != SQLITE_OK) {
      set_sql_err(err, err_sz, "Bind titleId", db); goto fail;
    }
    if (sqlite3_step(st) != SQLITE_DONE) { set_sql_err(err, err_sz, "Update icon table", db); goto fail; }
    if (sqlite3_finalize(st) != SQLITE_OK) { st = NULL; return set_sql_err(err, err_sz, "Finalize icon update", db); }
    st = NULL;
    *was_updated = 1;
  }

  return ensure_triggers(db, tbl, err, err_sz);

fail:
  if (st) sqlite3_finalize(st);
  return -1;
}

static int ensure_contentinfo(sqlite3 *db, char *err, size_t err_sz) {
  sqlite3_stmt *st = NULL;
  int exists = 0, rc;
  const char *sql;

  rc = sqlite3_prepare_v2(db, "SELECT 1 FROM \"tbl_contentinfo\" WHERE \"titleId\" = ?1", -1, &st, NULL);
  if (rc != SQLITE_OK) { set_sql_err(err, err_sz, "Prepare contentinfo", db); goto fail; }
  if (sqlite3_bind_text(st, 1, WH_TITLE_ID, -1, SQLITE_STATIC) != SQLITE_OK) {
    set_sql_err(err, err_sz, "Bind contentinfo", db); goto fail;
  }
  rc = sqlite3_step(st);
  if (rc == SQLITE_ROW) exists = 1;
  else if (rc != SQLITE_DONE) { set_sql_err(err, err_sz, "Read contentinfo", db); goto fail; }
  if (sqlite3_finalize(st) != SQLITE_OK) { st = NULL; set_sql_err(err, err_sz, "Finalize contentinfo", db); goto fail; }
  st = NULL;

  sql = exists
      ? "UPDATE \"tbl_contentinfo\" SET \"titleName\" = 'Welcome', \"installStatus\" = 0, "
        "\"dispLocation\" = 147, \"contentStatus\" = 0, \"viewCategory\" = 'game', "
        "\"categoryType\" = 67108864, \"localConceptId\" = 'cid:local:" WH_TITLE_ID "' "
        "WHERE \"titleId\" = ?1"
      : "INSERT INTO \"tbl_contentinfo\" (\"titleId\", \"titleName\", \"installStatus\", "
        "\"dispLocation\", \"contentStatus\", \"viewCategory\", \"categoryType\", \"localConceptId\") "
        "VALUES (?1, 'Welcome', 0, 147, 0, 'game', 67108864, 'cid:local:" WH_TITLE_ID "')";

  rc = sqlite3_prepare_v2(db, sql, -1, &st, NULL);
  if (rc != SQLITE_OK) { set_sql_err(err, err_sz, "Prepare contentinfo write", db); goto fail; }
  if (sqlite3_bind_text(st, 1, WH_TITLE_ID, -1, SQLITE_STATIC) != SQLITE_OK) {
    set_sql_err(err, err_sz, "Bind contentinfo write", db); goto fail;
  }
  if (sqlite3_step(st) != SQLITE_DONE) { set_sql_err(err, err_sz, "Write contentinfo", db); goto fail; }
  if (sqlite3_finalize(st) != SQLITE_OK) { st = NULL; set_sql_err(err, err_sz, "Finalize contentinfo write", db); goto fail; }
  return 0;

fail:
  if (st) sqlite3_finalize(st);
  return -1;
}

int wh_activator_ensure(uint32_t fw, int *was_updated, char *err, size_t err_sz) {
  sqlite3 *db = NULL;
  sqlite3_stmt *st = NULL;
  int tx = 0, tables = 0, targets = 0, updated = 0, rc;

  if (was_updated) *was_updated = 0;
  if (err && err_sz) err[0] = '\0';

  if (fw < WH_MIN_FW) {
    snprintf(err, err_sz, "Firmware 10.00+ required for Welcome Hub");
    return -1;
  }

  /* Best-effort one-time backup (EEXIST if already backed up). */
  (void)copy_file_once(WH_DB_PATH, WH_DB_BACKUP);

  rc = sqlite3_open_v2(WH_DB_PATH, &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_FULLMUTEX, NULL);
  if (rc != SQLITE_OK) {
    if (db) { set_sql_err(err, err_sz, "Open app.db", db); sqlite3_close(db); }
    else snprintf(err, err_sz, "Open app.db failed (%d)", rc);
    return -1;
  }
  sqlite3_busy_timeout(db, 5000);

  if (sqlite3_exec(db, "BEGIN IMMEDIATE", NULL, NULL, NULL) != SQLITE_OK) {
    set_sql_err(err, err_sz, "Begin tx", db); goto fail;
  }
  tx = 1;

  rc = sqlite3_prepare_v2(db,
      "SELECT name FROM sqlite_master WHERE type = 'table' AND name GLOB 'tbl_iconinfo_*'",
      -1, &st, NULL);
  if (rc != SQLITE_OK) { set_sql_err(err, err_sz, "Find icon tables", db); goto fail; }

  while ((rc = sqlite3_step(st)) == SQLITE_ROW) {
    const unsigned char *tbl = sqlite3_column_text(st, 0);
    int has_t = 0, tbl_upd = 0;
    if (!tbl) continue;
    tables++;
    if (process_iconinfo(db, (const char *)tbl, &has_t, &tbl_upd, err, err_sz) != 0) goto fail;
    targets += has_t;
    updated += tbl_upd;
  }
  if (rc != SQLITE_DONE) { set_sql_err(err, err_sz, "Read icon tables", db); goto fail; }
  sqlite3_finalize(st);
  st = NULL;

  if (tables == 0 || targets == 0) {
    snprintf(err, err_sz, WH_TITLE_ID " not found in app.db");
    goto fail;
  }
  if (ensure_contentinfo(db, err, err_sz) != 0) goto fail;

  if (sqlite3_exec(db, "COMMIT", NULL, NULL, NULL) != SQLITE_OK) {
    set_sql_err(err, err_sz, "Commit app.db", db); goto fail;
  }
  tx = 0;
  sqlite3_close(db);
  if (was_updated) *was_updated = updated > 0;
  return 0;

fail:
  if (st) sqlite3_finalize(st);
  if (tx) sqlite3_exec(db, "ROLLBACK", NULL, NULL, NULL);
  if (db) sqlite3_close(db);
  return -1;
}

pid_t wh_activator_reload_shellui(pid_t old_pid) {
  int mk = open(WH_KILL_MARK, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0644);
  if (mk >= 0) { (void)!write(mk, "kill\n", 5); close(mk); }

  pid_t me = getpid();
  uint8_t caps[16], priv[16];
  memset(priv, 0xff, sizeof priv);
  uint64_t authid = kernel_get_ucred_authid(me);
  kernel_get_ucred_caps(me, caps);
  kernel_set_ucred_authid(me, 0x4800000000010003l);
  kernel_set_ucred_caps(me, priv);
  int r = kill(old_pid, SIGKILL);
  kernel_set_ucred_authid(me, authid);
  kernel_set_ucred_caps(me, caps);
  if (r != 0) return -1;

  /* Wait up to 15s for SceShellUI to respawn with a new PID. */
  for (int i = 0; i < 60; i++) {
    usleep(250000);
    pid_t npid = find_pid("SceShellUI");
    if (npid > 0 && npid != old_pid) {
      sleep(2);
      return npid;
    }
  }
  return -1;
}
