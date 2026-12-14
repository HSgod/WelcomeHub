/*
 * wh_playtime.c - Read historical PS5/PS4 game playtime from sl2_log.db
 * (ApplicationSessionEnd events) and resolve titles from appinfo.db.
 */
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "sqlite3.h"
#include "wh_playtime.h"

int sceUserServiceInitialize(void *);
int sceUserServiceGetForegroundUser(uint32_t *user_id);

#define SL2_DB_PATH      "/system_data/priv/system_logger2/nobackup/database/sl2_log.db"
#define APPINFO_DB_PATH  "/system_data/priv/mms/appinfo.db"
#define MAX_TRACKED      64
#define MAX_RETURNED     16

typedef struct {
	char tid[10];
	char name[96];
	int64_t sec;
	int sessions;
	char last[16];
} pt_game_t;

static int is_game_tid(const char *p) {
	if(memcmp(p, "PPSA", 4) && memcmp(p, "PPXA", 4) &&
	   memcmp(p, "CUSA", 4) && memcmp(p, "CUSB", 4)) return 0;
	for(int i = 4; i < 9; i++) {
		if(!isdigit((unsigned char)p[i])) return 0;
	}
	return 1;
}

static int extract_tid(const char *json, char tid[10]) {
	for(const char *p = json; *p; p++) {
		if((p[0] == 'P' || p[0] == 'C') && strlen(p) >= 9 && is_game_tid(p)) {
			memcpy(tid, p, 9);
			tid[9] = '\0';
			return 1;
		}
	}
	return 0;
}

static int64_t extract_fg_sec(const char *json) {
	const char *p = strstr(json, "\"fgTime\"");
	if(!p) p = strstr(json, "\"totalFgTime\"");
	if(!p) return 0;
	p = strchr(p, ':');
	if(!p) return 0;
	p++;
	while(*p == ' ' || *p == '\t') p++;
	if(!isdigit((unsigned char)*p)) return 0;
	return strtoll(p, NULL, 10);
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

static void resolve_titles(pt_game_t *games, int n) {
	if(n <= 0 || access(APPINFO_DB_PATH, R_OK) != 0) return;
	sqlite3 *db = NULL;
	if(sqlite3_open_v2(APPINFO_DB_PATH, &db, SQLITE_OPEN_READONLY | SQLITE_OPEN_FULLMUTEX, NULL) != SQLITE_OK) {
		if(db) sqlite3_close(db);
		return;
	}
	sqlite3_busy_timeout(db, 2000);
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

static int cmp_by_sec_desc(const void *a, const void *b) {
	const pt_game_t *ga = (const pt_game_t *)a;
	const pt_game_t *gb = (const pt_game_t *)b;
	if(gb->sec > ga->sec) return 1;
	if(gb->sec < ga->sec) return -1;
	return 0;
}

void wh_playtime_json(char *out, size_t cap) {
	static time_t cached_at;
	static char cached[4096];
	time_t now = time(0);

	if(cached[0] && now - cached_at < 30) {
		snprintf(out, cap, "%s", cached);
		return;
	}

	if(access(SL2_DB_PATH, R_OK) != 0) {
		snprintf(out, cap, "{\"ok\":false,\"error\":\"sl2_log.db not found\"}");
		return;
	}

	static int inited = 0;
	if(!inited) { (void)sceUserServiceInitialize(NULL); inited = 1; }
	uint32_t uid = 0;
	(void)sceUserServiceGetForegroundUser(&uid);
	char uid_hex[16] = "", uid_hex8[16] = "";
	if(uid) {
		snprintf(uid_hex, sizeof uid_hex, "%x", uid);
		snprintf(uid_hex8, sizeof uid_hex8, "%08x", uid);
	}

	sqlite3 *db = NULL;
	if(sqlite3_open_v2(SL2_DB_PATH, &db, SQLITE_OPEN_READONLY | SQLITE_OPEN_FULLMUTEX, NULL) != SQLITE_OK) {
		if(db) sqlite3_close(db);
		snprintf(out, cap, "{\"ok\":false,\"error\":\"Cannot open sl2_log.db\"}");
		return;
	}
	sqlite3_busy_timeout(db, 2000);

	pt_game_t *games = (pt_game_t *)calloc(MAX_TRACKED, sizeof(pt_game_t));
	if(!games) {
		sqlite3_close(db);
		snprintf(out, cap, "{\"ok\":false,\"error\":\"OOM\"}");
		return;
	}
	int ngames = 0;

	sqlite3_stmt *st = NULL;
	const char *sql =
		"SELECT created_date, log, log_header FROM tbl_log "
		"WHERE event_id = 'ApplicationSessionEnd' "
		"AND log NOT LIKE '%\"totalFgTime\":0%' "
		"AND log NOT LIKE '%\"fgTime\":0%'";

	if(sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK) {
		while(sqlite3_step(st) == SQLITE_ROW) {
			const char *cdate = (const char *)sqlite3_column_text(st, 0);
			const char *log   = (const char *)sqlite3_column_text(st, 1);
			const char *hdr   = (const char *)sqlite3_column_text(st, 2);
			if(!log) continue;

			if(uid && hdr && hdr[0] &&
			   !strstr(hdr, uid_hex) && !strstr(hdr, uid_hex8)) {
				continue;
			}

			char tid[10];
			if(!extract_tid(log, tid)) continue;
			int64_t sec = extract_fg_sec(log);
			if(sec <= 0 || sec > 86400 * 30) continue;

			int idx = -1;
			for(int i = 0; i < ngames; i++) {
				if(strcmp(games[i].tid, tid) == 0) { idx = i; break; }
			}
			if(idx < 0) {
				if(ngames >= MAX_TRACKED) continue;
				idx = ngames++;
				memcpy(games[idx].tid, tid, 10);
				snprintf(games[idx].name, sizeof games[idx].name, "%s", tid);
			}
			games[idx].sec += sec;
			games[idx].sessions++;
			if(cdate && strlen(cdate) >= 10) {
				if(!games[idx].last[0] || strncmp(cdate, games[idx].last, 10) > 0) {
					memcpy(games[idx].last, cdate, 10);
					games[idx].last[10] = '\0';
				}
			}
		}
		sqlite3_finalize(st);
	}
	sqlite3_close(db);

	resolve_titles(games, ngames);
	if(ngames > 1) qsort(games, (size_t)ngames, sizeof(pt_game_t), cmp_by_sec_desc);

	int emit = ngames < MAX_RETURNED ? ngames : MAX_RETURNED;
	size_t o = (size_t)snprintf(cached, sizeof cached, "{\"ok\":true,\"games\":[");
	for(int i = 0; i < emit && o + 200 < sizeof cached; i++) {
		char esc[160];
		json_escape(esc, sizeof esc, games[i].name);
		o += (size_t)snprintf(cached + o, sizeof cached - o,
			"%s{\"id\":\"%s\",\"name\":\"%s\",\"sec\":%lld,\"sessions\":%d,\"last\":\"%s\"}",
			i ? "," : "", games[i].tid, esc,
			(long long)games[i].sec, games[i].sessions, games[i].last);
	}
	snprintf(cached + o, sizeof cached - o, "]}");
	free(games);

	cached_at = now;
	snprintf(out, cap, "%s", cached);
}
