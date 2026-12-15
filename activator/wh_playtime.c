/*
 * wh_playtime.c - Historical + live PS5/PS4 game playtime aggregator.
 *
 * Combines three sources so playtime always works reliably offline:
 *   1. PS5 sl2_log.db (ApplicationSessionEnd events, read-only with ?immutable=1
 *      fallback for WAL-locked DBs, case-insensitive user matching with
 *      single-console fallback, and tolerance for truncated/corrupt tail pages).
 *   2. Local persistent fallback (/data/wh-widgets/.playtime.tsv) maintained by
 *      the resident daemon in game.c so games played while WelcomeHub.elf runs
 *      are never lost even if sl2_log.db is disabled or empty.
 *   3. Currently running game + live sessionSec from game.c (counted in C while
 *      Welcome Hub is unmounted during gameplay).
 */
#include <ctype.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>

#include "sqlite3.h"
#include "wh_playtime.h"

#ifndef WH_HOST_TEST
#include "game.h"
#include "util.h"
int sceUserServiceInitialize(void *);
int sceUserServiceGetForegroundUser(uint32_t *user_id);
#else
int wh_game_current(char tid_out[10], char name_out[200], int64_t *session_sec_out, int64_t *flushed_sec_out);
void wh_game_resolve_meta_name(const char *tid, char *out, size_t cap);
int wh_game_has_icon(const char *tid);
uint32_t wh_test_fg_uid(void);
void wh_flog(const char *tag, const char *fmt, ...);
#endif

#ifndef SL2_DB_PATH
#define SL2_DB_PATH      "/system_data/priv/system_logger2/nobackup/database/sl2_log.db"
#endif
#ifndef APPINFO_DB_PATH
#define APPINFO_DB_PATH  "/system_data/priv/mms/appinfo.db"
#endif
#ifndef WH_PT_LOCAL_FILE
#define WH_PT_LOCAL_FILE "/data/wh-widgets/.playtime.tsv"
#endif

#define MAX_TRACKED      512
#define MAX_RETURNED     24

typedef struct {
	char tid[10];
	char name[96];
	int64_t sl2_sec;
	int64_t local_sec;
	int64_t sec;
	int sl2_sessions;
	int local_sessions;
	int sessions;
	char last[16];
	int has_icon;
	int active;
	int64_t live_sec;
} pt_game_t;

static int g_cache_dirty = 1;
static time_t g_cached_at = 0;
static uint32_t g_cached_uid = 0;
static int g_logged_diag = 0;
static pt_game_t g_snap[MAX_TRACKED];
static int g_nsnap = 0;

static int is_game_tid(const char *p) {
	if(memcmp(p, "PPSA", 4) && memcmp(p, "PPXA", 4) &&
	   memcmp(p, "CUSA", 4) && memcmp(p, "CUSB", 4)) return 0;
	for(int i = 4; i < 9; i++) {
		if(!isdigit((unsigned char)p[i])) return 0;
	}
	return 1;
}

static int extract_tid(const char *json, char tid[10]) {
	size_t n = strlen(json);
	if(n < 9) return 0;
	for(size_t i = 0; i + 9 <= n; i++) {
		char c = json[i];
		if((c == 'P' || c == 'C') && is_game_tid(json + i)) {
			memcpy(tid, json + i, 9);
			tid[9] = '\0';
			return 1;
		}
	}
	return 0;
}

/* Case-insensitive substring search (portable across FreeBSD/PS5/macOS). */
static const char *ci_strstr(const char *hay, const char *needle) {
	size_t nl;
	if(!hay || !needle || !needle[0]) return NULL;
	nl = strlen(needle);
	for(const char *p = hay; *p; p++) {
		if(tolower((unsigned char)*p) == tolower((unsigned char)needle[0]) &&
		   strncasecmp(p, needle, nl) == 0) {
			return p;
		}
	}
	return NULL;
}

static int64_t extract_num_field(const char *json, const char *key) {
	const char *p = json;
	size_t kl = strlen(key);
	int64_t best = 0;
	while((p = strstr(p, key)) != NULL) {
		const char *q = p + kl;
		p = q;
		while(*q == ' ' || *q == '\t') q++;
		if(*q != ':') continue;
		q++;
		while(*q == ' ' || *q == '\t' || *q == '"') q++;
		if(!isdigit((unsigned char)*q)) continue;
		int64_t v = strtoll(q, NULL, 10);
		if(v > best) best = v;
	}
	return best;
}

static int64_t extract_fg_sec(const char *json) {
	int64_t fg = extract_num_field(json, "\"fgTime\"");
	int64_t tot = extract_num_field(json, "\"totalFgTime\"");
	int64_t v = fg > 0 ? fg : tot;
	if(v <= 0) return 0;
	/* Sanity cap: single session > 30 days is corrupt/ms noise; ignore bogus values. */
	if(v > 86400LL * 30LL) return 0;
	return v;
}

static void json_escape(char *out, size_t cap, const char *in) {
	size_t o = 0;
	for(const unsigned char *p = (const unsigned char *)in; *p && o + 2 < cap; p++) {
		if(*p == '"' || *p == '\\') { out[o++] = '\\'; out[o++] = (char)*p; }
		else if(*p < 0x20) out[o++] = ' ';
		else out[o++] = (char)*p;
	}
	out[o] = '\0';
}

static int open_ro_db(const char *path, int immutable, sqlite3 **db_out) {
	*db_out = NULL;
	if(!immutable) {
		if(sqlite3_open_v2(path, db_out, SQLITE_OPEN_READONLY | SQLITE_OPEN_FULLMUTEX, NULL) == SQLITE_OK) {
			sqlite3_busy_timeout(*db_out, 1500);
			return 0;
		}
		if(*db_out) { sqlite3_close(*db_out); *db_out = NULL; }
		return -1;
	}
	char uri[320];
	snprintf(uri, sizeof uri, "file:%s?immutable=1", path);
	if(sqlite3_open_v2(uri, db_out, SQLITE_OPEN_READONLY | SQLITE_OPEN_URI | SQLITE_OPEN_FULLMUTEX, NULL) == SQLITE_OK) {
		sqlite3_busy_timeout(*db_out, 1500);
		return 0;
	}
	if(*db_out) { sqlite3_close(*db_out); *db_out = NULL; }
	return -1;
}

static int find_or_add(pt_game_t *games, int *ngames, const char *tid) {
	for(int i = 0; i < *ngames; i++) {
		if(strcmp(games[i].tid, tid) == 0) return i;
	}
	if(*ngames >= MAX_TRACKED) return -1;
	int idx = (*ngames)++;
	memset(&games[idx], 0, sizeof games[idx]);
	snprintf(games[idx].tid, sizeof games[idx].tid, "%s", tid);
	snprintf(games[idx].name, sizeof games[idx].name, "%s", tid);
	return idx;
}

static void update_last(char dst[16], const char *date10) {
	if(!date10 || strlen(date10) < 10) return;
	if(!dst[0] || strncmp(date10, dst, 10) > 0) {
		memcpy(dst, date10, 10);
		dst[10] = '\0';
	}
}

static void today_iso(char out[16]) {
	time_t t = time(0);
	struct tm tmv;
	if(localtime_r(&t, &tmv)) {
		snprintf(out, 16, "%04d-%02d-%02d", tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday);
	} else {
		snprintf(out, 16, "2026-01-01");
	}
}

/* Load local resident fallback store (.playtime.tsv: tid\tsec\tsessions\tlast\tname\n). */
static int load_local_store(pt_game_t *games, int *ngames) {
	FILE *f = fopen(WH_PT_LOCAL_FILE, "r");
	if(!f) return 0;
	int count = 0;
	char line[320];
	while(fgets(line, sizeof line, f)) {
		char *p1 = strchr(line, '\t'); if(!p1) continue; *p1++ = '\0';
		char *p2 = strchr(p1, '\t');   if(!p2) continue; *p2++ = '\0';
		char *p3 = strchr(p2, '\t');   if(!p3) continue; *p3++ = '\0';
		char *p4 = strchr(p3, '\t');   if(!p4) continue; *p4++ = '\0';
		size_t nl = strlen(p4);
		while(nl && (p4[nl - 1] == '\n' || p4[nl - 1] == '\r')) p4[--nl] = '\0';
		if(strlen(line) != 9 || !is_game_tid(line)) continue;
		int idx = find_or_add(games, ngames, line);
		if(idx < 0) continue;
		games[idx].local_sec = strtoll(p1, NULL, 10);
		games[idx].local_sessions = (int)strtol(p2, NULL, 10);
		update_last(games[idx].last, p3);
		if(p4[0]) snprintf(games[idx].name, sizeof games[idx].name, "%s", p4);
		count++;
	}
	fclose(f);
	return count;
}

void wh_playtime_record_local(const char *tid, const char *name,
                              int64_t add_sec, int add_session) {
	if(!tid || strlen(tid) != 9 || !is_game_tid(tid)) return;
	if(add_sec <= 0 && add_session <= 0) return;

	pt_game_t *games = (pt_game_t *)calloc(MAX_TRACKED, sizeof(pt_game_t));
	if(!games) return;
	int ng = 0;
	load_local_store(games, &ng);

	int idx = find_or_add(games, &ng, tid);
	if(idx >= 0) {
		if(add_sec > 0) games[idx].local_sec += add_sec;
		if(add_session > 0) games[idx].local_sessions += add_session;
		if(name && name[0]) snprintf(games[idx].name, sizeof games[idx].name, "%s", name);
		char d[16];
		today_iso(d);
		update_last(games[idx].last, d);
	}

	char tmp[256];
	snprintf(tmp, sizeof tmp, "%s.tmp", WH_PT_LOCAL_FILE);
	FILE *f = fopen(tmp, "w");
	if(f) {
		for(int i = 0; i < ng; i++) {
			char clean[96];
			size_t o = 0;
			for(const char *p = games[i].name; *p && o + 1 < sizeof clean; p++) {
				clean[o++] = (*p == '\t' || *p == '\n' || *p == '\r') ? ' ' : *p;
			}
			clean[o] = '\0';
			fprintf(f, "%s\t%lld\t%d\t%s\t%s\n",
				games[i].tid, (long long)games[i].local_sec,
				games[i].local_sessions, games[i].last[0] ? games[i].last : "0000-00-00",
				clean);
		}
		int ok = (fflush(f) == 0);
		if(fclose(f) != 0) ok = 0;
		if(ok) rename(tmp, WH_PT_LOCAL_FILE);
		else unlink(tmp);
	}
	free(games);
	g_cache_dirty = 1;
}

void wh_playtime_invalidate(void) {
	g_cache_dirty = 1;
}

static int query_sl2(sqlite3 *db, uint32_t uid, int filter_uid,
                     pt_game_t *games, int *ngames, int *rows_out, int *matched_out) {
	char uid_hex[16] = "", uid_hex8[16] = "", uid_dec[16] = "";
	if(uid) {
		snprintf(uid_hex, sizeof uid_hex, "%x", uid);
		snprintf(uid_hex8, sizeof uid_hex8, "%08x", uid);
		snprintf(uid_dec, sizeof uid_dec, "%u", uid);
	}

	sqlite3_stmt *st = NULL;
	const char *sql =
		"SELECT created_date, log, log_header FROM tbl_log "
		"WHERE event_id = 'ApplicationSessionEnd'";
	int rc = sqlite3_prepare_v2(db, sql, -1, &st, NULL);
	if(rc != SQLITE_OK) return rc;

	int rows = 0, matched = 0;
	while((rc = sqlite3_step(st)) == SQLITE_ROW) {
		rows++;
		const char *cdate = (const char *)sqlite3_column_text(st, 0);
		const char *log   = (const char *)sqlite3_column_text(st, 1);
		const char *hdr   = (const char *)sqlite3_column_text(st, 2);
		if(!log) continue;

		if(filter_uid && uid && hdr && hdr[0]) {
			if(!ci_strstr(hdr, uid_hex) && !ci_strstr(hdr, uid_hex8) &&
			   !strstr(hdr, uid_dec) && !ci_strstr(log, uid_hex8)) {
				continue;
			}
		}

		char tid[10];
		if(!extract_tid(log, tid)) continue;
		int64_t sec = extract_fg_sec(log);
		if(sec <= 0) continue;

		int idx = find_or_add(games, ngames, tid);
		if(idx < 0) continue;
		games[idx].sl2_sec += sec;
		games[idx].sl2_sessions++;
		update_last(games[idx].last, cdate);
		matched++;
	}
	sqlite3_finalize(st);
	*rows_out = rows;
	*matched_out = matched;
	/* Note: if rc == SQLITE_CORRUPT after reading rows, keep what we read! */
	if(rc == SQLITE_DONE || matched > 0) return SQLITE_OK;
	return rc;
}

static void resolve_titles(pt_game_t *games, int n) {
	if(n <= 0) return;

	if(access(APPINFO_DB_PATH, R_OK) == 0) {
		sqlite3 *db = NULL;
		if(open_ro_db(APPINFO_DB_PATH, 0, &db) != 0) {
			open_ro_db(APPINFO_DB_PATH, 1, &db);
		}
		if(db) {
			sqlite3_stmt *st = NULL;
			if(sqlite3_prepare_v2(db,
				"SELECT val FROM tbl_appinfo WHERE titleId = ?1 AND key = 'TITLE' LIMIT 1",
				-1, &st, NULL) == SQLITE_OK) {
				for(int i = 0; i < n; i++) {
					sqlite3_reset(st);
					sqlite3_clear_bindings(st);
					sqlite3_bind_text(st, 1, games[i].tid, -1, SQLITE_STATIC);
					if(sqlite3_step(st) == SQLITE_ROW) {
						const unsigned char *v = sqlite3_column_text(st, 0);
						if(v && v[0]) snprintf(games[i].name, sizeof games[i].name, "%s", (const char *)v);
					}
				}
				sqlite3_finalize(st);
			}
			sqlite3_close(db);
		}
	}

	/* Fallback to param.json / param.sfo for any unresolved title, and check icon0.png */
	for(int i = 0; i < n; i++) {
		if(strcmp(games[i].name, games[i].tid) == 0 || !games[i].name[0]) {
			char meta[200];
			wh_game_resolve_meta_name(games[i].tid, meta, sizeof meta);
			if(meta[0]) snprintf(games[i].name, sizeof games[i].name, "%s", meta);
		}
		games[i].has_icon = wh_game_has_icon(games[i].tid);
	}
}

static int cmp_by_sec_desc(const void *a, const void *b) {
	const pt_game_t *ga = (const pt_game_t *)a;
	const pt_game_t *gb = (const pt_game_t *)b;
	if(gb->sec > ga->sec) return 1;
	if(gb->sec < ga->sec) return -1;
	return strcmp(ga->name, gb->name);
}

static uint32_t get_fg_uid(void) {
#ifdef WH_HOST_TEST
	return wh_test_fg_uid();
#else
	static int inited = 0;
	if(!inited) { (void)sceUserServiceInitialize(NULL); inited = 1; }
	uint32_t uid = 0;
	(void)sceUserServiceGetForegroundUser(&uid);
	return uid;
#endif
}

static void refresh_snapshot(uint32_t uid) {
	pt_game_t *games = (pt_game_t *)calloc(MAX_TRACKED, sizeof(pt_game_t));
	if(!games) return;
	int ng = 0;

	int local_cnt = load_local_store(games, &ng);
	int sl2_rows = 0, sl2_matched = 0, sl2_mode = 0;

	if(access(SL2_DB_PATH, R_OK) == 0) {
		sqlite3 *db = NULL;
		for(int imm = 0; imm <= 1; imm++) {
			if(open_ro_db(SL2_DB_PATH, imm, &db) != 0) continue;
			int rc = query_sl2(db, uid, uid != 0, games, &ng, &sl2_rows, &sl2_matched);
			if(rc == SQLITE_OK && sl2_matched == 0 && sl2_rows > 0 && uid != 0) {
				/* User ID format in log_header did not match; retry without UID filter. */
				rc = query_sl2(db, 0, 0, games, &ng, &sl2_rows, &sl2_matched);
			}
			sqlite3_close(db);
			if(rc == SQLITE_OK) { sl2_mode = imm ? 2 : 1; break; }
		}
	}

	/* Merge live running game (tracked in C daemon while Welcome Hub is unmounted). */
	char run_tid[10] = "", run_name[200] = "";
	int64_t live_sec = 0, flushed_sec = 0;
	int is_running = wh_game_current(run_tid, run_name, &live_sec, &flushed_sec);
	if(is_running && run_tid[0]) {
		int idx = find_or_add(games, &ng, run_tid);
		if(idx >= 0) {
			if(run_name[0] && strcmp(games[idx].name, games[idx].tid) == 0) {
				snprintf(games[idx].name, sizeof games[idx].name, "%s", run_name);
			}
			games[idx].active = 1;
			games[idx].live_sec = live_sec;
			char d[16];
			today_iso(d);
			update_last(games[idx].last, d);
		}
	}

	/* Combine sl2_log + local store + live session without double counting. */
	int out_n = 0;
	for(int i = 0; i < ng; i++) {
		int64_t completed_local = games[i].local_sec;
		if(games[i].active) {
			completed_local = completed_local > flushed_sec ? (completed_local - flushed_sec) : 0;
		}
		int64_t base = games[i].sl2_sec >= completed_local ? games[i].sl2_sec : completed_local;
		games[i].sec = base + (games[i].active ? games[i].live_sec : 0);
		int sess = games[i].sl2_sessions >= games[i].local_sessions ? games[i].sl2_sessions : games[i].local_sessions;
		if(sess <= 0 && games[i].sec > 0) sess = 1;
		games[i].sessions = sess;
		if(games[i].sec <= 0 && !games[i].active) continue;
		if(out_n != i) games[out_n] = games[i];
		out_n++;
	}

	resolve_titles(games, out_n);
	if(out_n > 1) qsort(games, (size_t)out_n, sizeof(pt_game_t), cmp_by_sec_desc);

	memcpy(g_snap, games, (size_t)out_n * sizeof(pt_game_t));
	g_nsnap = out_n;
	free(games);

	if(!g_logged_diag) {
		g_logged_diag = 1;
		wh_flog("playtime", "sl2=%s rows=%d matched=%d local=%d total_games=%d uid=%08x running=%s(%llds)",
			sl2_mode == 1 ? "ro" : (sl2_mode == 2 ? "immutable" : "unavailable"),
			sl2_rows, sl2_matched, local_cnt, g_nsnap, uid,
			is_running ? run_tid : "none", (long long)live_sec);
	}
}

static void ensure_snapshot(void) {
	time_t now = time(0);
	uint32_t uid = get_fg_uid();
	/* Tick game detector first so any start/exit sets g_cache_dirty before we check it. */
	char run_tid[10] = "", run_name[200] = "";
	int64_t live_sec = 0, flushed_sec = 0;
	int is_running = wh_game_current(run_tid, run_name, &live_sec, &flushed_sec);

	if(!g_cache_dirty && uid == g_cached_uid && now - g_cached_at < 15) {
		if(is_running && run_tid[0]) {
			for(int i = 0; i < g_nsnap; i++) {
				if(strcmp(g_snap[i].tid, run_tid) == 0) {
					int64_t completed_local = g_snap[i].local_sec > flushed_sec ? (g_snap[i].local_sec - flushed_sec) : 0;
					int64_t base = g_snap[i].sl2_sec >= completed_local ? g_snap[i].sl2_sec : completed_local;
					g_snap[i].active = 1;
					g_snap[i].live_sec = live_sec;
					g_snap[i].sec = base + live_sec;
					return;
				}
			}
			/* Newly launched game not yet in snapshot: fall through to full refresh. */
		} else {
			return;
		}
	}
	refresh_snapshot(uid);
	g_cached_uid = uid;
	g_cached_at = now;
	g_cache_dirty = 0;
}

int64_t wh_playtime_lookup_sec(const char *tid) {
	if(!tid || !tid[0]) return 0;
	ensure_snapshot();
	for(int i = 0; i < g_nsnap; i++) {
		if(strcmp(g_snap[i].tid, tid) == 0) return g_snap[i].sec;
	}
	return 0;
}

void wh_playtime_json(char *out, size_t cap) {
	ensure_snapshot();

	char buf[6144];
	int64_t total_all = 0;
	int active_idx = -1;
	for(int i = 0; i < g_nsnap; i++) {
		total_all += g_snap[i].sec;
		if(g_snap[i].active) active_idx = i;
	}

	size_t o = (size_t)snprintf(buf, sizeof buf,
		"{\"ok\":true,\"totalSec\":%lld,\"count\":%d,",
		(long long)total_all, g_nsnap);

	if(active_idx >= 0) {
		char esc[160];
		json_escape(esc, sizeof esc, g_snap[active_idx].name);
		o += (size_t)snprintf(buf + o, sizeof buf - o,
			"\"running\":{\"id\":\"%s\",\"name\":\"%s\",\"sessionSec\":%lld,\"totalSec\":%lld,\"sessions\":%d,\"hasIcon\":%s},",
			g_snap[active_idx].tid, esc,
			(long long)g_snap[active_idx].live_sec,
			(long long)g_snap[active_idx].sec,
			g_snap[active_idx].sessions,
			g_snap[active_idx].has_icon ? "true" : "false");
	} else {
		o += (size_t)snprintf(buf + o, sizeof buf - o, "\"running\":null,");
	}

	o += (size_t)snprintf(buf + o, sizeof buf - o, "\"games\":[");
	int emit = g_nsnap < MAX_RETURNED ? g_nsnap : MAX_RETURNED;
	for(int i = 0; i < emit && o + 240 < sizeof buf; i++) {
		char esc[160];
		json_escape(esc, sizeof esc, g_snap[i].name);
		o += (size_t)snprintf(buf + o, sizeof buf - o,
			"%s{\"id\":\"%s\",\"name\":\"%s\",\"sec\":%lld,\"sessions\":%d,\"last\":\"%s\",\"active\":%s,\"sessionSec\":%lld,\"hasIcon\":%s}",
			i ? "," : "", g_snap[i].tid, esc,
			(long long)g_snap[i].sec, g_snap[i].sessions,
			g_snap[i].last,
			g_snap[i].active ? "true" : "false",
			(long long)g_snap[i].live_sec,
			g_snap[i].has_icon ? "true" : "false");
	}
	snprintf(buf + o, sizeof buf - o, "]}");
	snprintf(out, cap, "%s", buf);
}
