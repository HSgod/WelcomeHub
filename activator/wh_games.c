/*
 * wh_games.c - Installed PS5/PS4 game catalog (GET /__games) and safe icon0.png
 * lookup (GET /__appicon/<tid>) for Game Picker, Now Playing, and Playtime Tracker.
 */
#include <ctype.h>
#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "sqlite3.h"
#include "wh_games.h"
#include "wh_playtime.h"

#ifndef WH_HOST_TEST
#include "game.h"
#include "util.h"
#else
void wh_game_resolve_meta_name(const char *tid, char *out, size_t cap);
int wh_game_has_icon(const char *tid);
void wh_flog(const char *tag, const char *fmt, ...);
#endif

#ifndef WH_GAMES_APP_DB
#define WH_GAMES_APP_DB       "/system_data/priv/mms/app.db"
#endif
#ifndef WH_GAMES_APPINFO_DB
#define WH_GAMES_APPINFO_DB   "/system_data/priv/mms/appinfo.db"
#endif
#ifndef WH_GAMES_META_DIR1
#define WH_GAMES_META_DIR1    "/user/appmeta"
#endif
#ifndef WH_GAMES_META_DIR2
#define WH_GAMES_META_DIR2    "/system_data/priv/appmeta"
#endif

#define MAX_INSTALLED 128
#define MAX_EMIT      64

typedef struct {
	char tid[10];
	char name[96];
	int is_ps5;
	int64_t sec;
	int has_icon;
} inst_game_t;

static int is_game_tid(const char *p) {
	if(!p || strlen(p) != 9) return 0;
	if(memcmp(p, "PPSA", 4) && memcmp(p, "PPXA", 4) &&
	   memcmp(p, "CUSA", 4) && memcmp(p, "CUSB", 4)) return 0;
	for(int i = 4; i < 9; i++) {
		if(!isdigit((unsigned char)p[i])) return 0;
	}
	return 1;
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

static int open_ro(const char *path, sqlite3 **db_out) {
	*db_out = NULL;
	if(sqlite3_open_v2(path, db_out, SQLITE_OPEN_READONLY | SQLITE_OPEN_FULLMUTEX, NULL) == SQLITE_OK) {
		sqlite3_busy_timeout(*db_out, 1500);
		return 0;
	}
	if(*db_out) { sqlite3_close(*db_out); *db_out = NULL; }
	char uri[320];
	snprintf(uri, sizeof uri, "file:%s?immutable=1", path);
	if(sqlite3_open_v2(uri, db_out, SQLITE_OPEN_READONLY | SQLITE_OPEN_URI | SQLITE_OPEN_FULLMUTEX, NULL) == SQLITE_OK) {
		sqlite3_busy_timeout(*db_out, 1500);
		return 0;
	}
	if(*db_out) { sqlite3_close(*db_out); *db_out = NULL; }
	return -1;
}

static int add_game(inst_game_t *list, int *n, const char *tid, const char *name) {
	if(!is_game_tid(tid)) return -1;
	for(int i = 0; i < *n; i++) {
		if(strcmp(list[i].tid, tid) == 0) {
			if(name && name[0] && (strcmp(list[i].name, tid) == 0 || !list[i].name[0])) {
				snprintf(list[i].name, sizeof list[i].name, "%s", name);
			}
			return i;
		}
	}
	if(*n >= MAX_INSTALLED) return -1;
	int idx = (*n)++;
	memset(&list[idx], 0, sizeof list[idx]);
	memcpy(list[idx].tid, tid, 10);
	snprintf(list[idx].name, sizeof list[idx].name, "%s", (name && name[0]) ? name : tid);
	list[idx].is_ps5 = (tid[0] == 'P');
	return idx;
}

static int has_col(sqlite3 *db, const char *table, const char *col) {
	char sql[128];
	sqlite3_stmt *st = NULL;
	int found = 0;
	snprintf(sql, sizeof sql, "PRAGMA table_info(\"%s\")", table);
	if(sqlite3_prepare_v2(db, sql, -1, &st, NULL) != SQLITE_OK) return 0;
	while(sqlite3_step(st) == SQLITE_ROW) {
		const unsigned char *nm = sqlite3_column_text(st, 1);
		if(nm && sqlite3_stricmp((const char *)nm, col) == 0) { found = 1; break; }
	}
	sqlite3_finalize(st);
	return found;
}

static void load_from_app_db(inst_game_t *list, int *n) {
	if(access(WH_GAMES_APP_DB, R_OK) != 0) return;
	sqlite3 *db = NULL;
	if(open_ro(WH_GAMES_APP_DB, &db) != 0) return;

	if(has_col(db, "tbl_contentinfo", "titleId")) {
		int has_name = has_col(db, "tbl_contentinfo", "titleName");
		int has_inst = has_col(db, "tbl_contentinfo", "installStatus");
		int has_cat  = has_col(db, "tbl_contentinfo", "viewCategory");
		char sql[384];
		snprintf(sql, sizeof sql,
			"SELECT titleId, %s FROM tbl_contentinfo WHERE "
			"(titleId GLOB 'PPSA[0-9][0-9][0-9][0-9][0-9]' OR "
			" titleId GLOB 'PPXA[0-9][0-9][0-9][0-9][0-9]' OR "
			" titleId GLOB 'CUSA[0-9][0-9][0-9][0-9][0-9]' OR "
			" titleId GLOB 'CUSB[0-9][0-9][0-9][0-9][0-9]')%s%s",
			has_name ? "titleName" : "''",
			has_inst ? " AND installStatus = 0" : "",
			has_cat  ? " AND (viewCategory = 'game' OR viewCategory IS NULL OR viewCategory = '')" : "");
		sqlite3_stmt *st = NULL;
		if(sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK) {
			while(sqlite3_step(st) == SQLITE_ROW) {
				const char *tid = (const char *)sqlite3_column_text(st, 0);
				const char *nm  = (const char *)sqlite3_column_text(st, 1);
				if(tid) add_game(list, n, tid, nm);
			}
			sqlite3_finalize(st);
		}
	}
	sqlite3_close(db);
}

static void scan_appmeta_fallback(inst_game_t *list, int *n) {
	DIR *d = opendir(WH_GAMES_META_DIR1);
	if(!d) return;
	struct dirent *e;
	while((e = readdir(d)) != NULL) {
		if(!is_game_tid(e->d_name)) continue;
		char p[256];
		struct stat st;
		snprintf(p, sizeof p, "%s/%s/param.json", WH_GAMES_META_DIR1, e->d_name);
		int ok = (stat(p, &st) == 0);
		if(!ok) {
			snprintf(p, sizeof p, "%s/%s/param.sfo", WH_GAMES_META_DIR1, e->d_name);
			ok = (stat(p, &st) == 0);
		}
		if(!ok) {
			snprintf(p, sizeof p, "%s/%s/icon0.png", WH_GAMES_META_DIR1, e->d_name);
			ok = (stat(p, &st) == 0);
		}
		if(ok) add_game(list, n, e->d_name, NULL);
	}
	closedir(d);
}

static void fill_missing_titles(inst_game_t *list, int n) {
	int need_db = 0;
	for(int i = 0; i < n; i++) {
		if(strcmp(list[i].name, list[i].tid) == 0) { need_db = 1; break; }
	}
	if(need_db && access(WH_GAMES_APPINFO_DB, R_OK) == 0) {
		sqlite3 *db = NULL;
		if(open_ro(WH_GAMES_APPINFO_DB, &db) == 0) {
			sqlite3_stmt *st = NULL;
			if(sqlite3_prepare_v2(db,
				"SELECT val FROM tbl_appinfo WHERE titleId = ?1 AND key = 'TITLE' LIMIT 1",
				-1, &st, NULL) == SQLITE_OK) {
				for(int i = 0; i < n; i++) {
					if(strcmp(list[i].name, list[i].tid) != 0) continue;
					sqlite3_reset(st);
					sqlite3_clear_bindings(st);
					sqlite3_bind_text(st, 1, list[i].tid, -1, SQLITE_STATIC);
					if(sqlite3_step(st) == SQLITE_ROW) {
						const unsigned char *v = sqlite3_column_text(st, 0);
						if(v && v[0]) snprintf(list[i].name, sizeof list[i].name, "%s", (const char *)v);
					}
				}
				sqlite3_finalize(st);
			}
			sqlite3_close(db);
		}
	}
	for(int i = 0; i < n; i++) {
		if(strcmp(list[i].name, list[i].tid) == 0) {
			char meta[200];
			wh_game_resolve_meta_name(list[i].tid, meta, sizeof meta);
			if(meta[0]) snprintf(list[i].name, sizeof list[i].name, "%s", meta);
		}
		list[i].sec = wh_playtime_lookup_sec(list[i].tid);
		list[i].has_icon = wh_appicon_path(list[i].tid, NULL, 0);
	}
}

static int cmp_name(const void *a, const void *b) {
	const inst_game_t *ga = (const inst_game_t *)a;
	const inst_game_t *gb = (const inst_game_t *)b;
	return strcasecmp(ga->name, gb->name);
}

int wh_appicon_path(const char *tid, char *out, size_t cap) {
	if(!is_game_tid(tid)) return 0;
	static const char *const dirs[2] = { WH_GAMES_META_DIR1, WH_GAMES_META_DIR2 };
	for(int i = 0; i < 2; i++) {
		char p[256];
		struct stat st;
		snprintf(p, sizeof p, "%s/%s/icon0.png", dirs[i], tid);
		if(stat(p, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0 && st.st_size <= 2 * 1024 * 1024) {
			if(out && cap) snprintf(out, cap, "%s", p);
			return 1;
		}
	}
	return 0;
}

void wh_games_json(char *out, size_t cap) {
	static time_t cached_at = 0;
	static char cached[12288];
	time_t now = time(0);

	if(cached[0] && now - cached_at < 30) {
		snprintf(out, cap, "%s", cached);
		return;
	}

	inst_game_t *list = (inst_game_t *)calloc(MAX_INSTALLED, sizeof(inst_game_t));
	if(!list) {
		snprintf(out, cap, "{\"ok\":false,\"error\":\"OOM\",\"games\":[]}");
		return;
	}
	int n = 0;
	load_from_app_db(list, &n);
	if(n == 0) scan_appmeta_fallback(list, &n);

	fill_missing_titles(list, n);
	if(n > 1) qsort(list, (size_t)n, sizeof(inst_game_t), cmp_name);

	int emit = n < MAX_EMIT ? n : MAX_EMIT;
	size_t o = (size_t)snprintf(cached, sizeof cached, "{\"ok\":true,\"count\":%d,\"games\":[", n);
	for(int i = 0; i < emit && o + 220 < sizeof cached; i++) {
		char esc[160];
		json_escape(esc, sizeof esc, list[i].name);
		o += (size_t)snprintf(cached + o, sizeof cached - o,
			"%s{\"id\":\"%s\",\"name\":\"%s\",\"platform\":\"%s\",\"sec\":%lld,\"hasIcon\":%s}",
			i ? "," : "", list[i].tid, esc,
			list[i].is_ps5 ? "PS5" : "PS4",
			(long long)list[i].sec,
			list[i].has_icon ? "true" : "false");
	}
	snprintf(cached + o, sizeof cached - o, "]}");
	free(list);

	cached_at = now;
	snprintf(out, cap, "%s", cached);
}
