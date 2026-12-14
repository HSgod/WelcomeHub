/*
 * wh_trophies.c - Read-only offline PS5/PS4 trophy summary from local SQLite
 * trophy databases (/user/home/<uid>/trophy2/db/trophy_local.db and trophy/db/).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "sqlite3.h"
#include "wh_trophies.h"

int sceUserServiceInitialize(void *);
int sceUserServiceGetForegroundUser(uint32_t *user_id);

#define MAX_GAMES 12

typedef struct {
	char title[96];
	int progress;
	int plat, gold, silver, bronze;
	int64_t updated;
} trophy_game_t;

typedef struct {
	int plat, gold, silver, bronze, total_games;
	trophy_game_t games[MAX_GAMES];
	int ngames;
} trophy_acc_t;

static void json_escape(char *out, size_t cap, const char *in) {
	size_t o = 0;
	for(const unsigned char *p = (const unsigned char *)in; *p && o + 2 < cap; p++) {
		if(*p == '"' || *p == '\\') { out[o++] = '\\'; out[o++] = (char)*p; }
		else if(*p < 0x20) out[o++] = ' ';
		else out[o++] = (char)*p;
	}
	out[o] = '\0';
}

static void insert_game(trophy_acc_t *acc, const trophy_game_t *g) {
	int pos = acc->ngames;
	for(int i = 0; i < acc->ngames; i++) {
		if(g->updated > acc->games[i].updated) { pos = i; break; }
	}
	if(pos >= MAX_GAMES) return;
	int limit = acc->ngames < MAX_GAMES ? acc->ngames : MAX_GAMES - 1;
	for(int i = limit; i > pos; i--) acc->games[i] = acc->games[i - 1];
	acc->games[pos] = *g;
	if(acc->ngames < MAX_GAMES) acc->ngames++;
}

static int has_col(sqlite3 *db, const char *table, const char *col) {
	char sql[128];
	sqlite3_stmt *st = NULL;
	int found = 0;
	snprintf(sql, sizeof sql, "PRAGMA table_info(\"%s\")", table);
	if(sqlite3_prepare_v2(db, sql, -1, &st, NULL) != SQLITE_OK) return 0;
	while(sqlite3_step(st) == SQLITE_ROW) {
		const unsigned char *name = sqlite3_column_text(st, 1);
		if(name && sqlite3_stricmp((const char *)name, col) == 0) { found = 1; break; }
	}
	sqlite3_finalize(st);
	return found;
}

static int read_trophy_db(const char *path, trophy_acc_t *acc) {
	if(access(path, R_OK) != 0) return 0;

	sqlite3 *db = NULL;
	if(sqlite3_open_v2(path, &db, SQLITE_OPEN_READONLY | SQLITE_OPEN_FULLMUTEX, NULL) != SQLITE_OK) {
		if(db) sqlite3_close(db);
		return 0;
	}
	sqlite3_busy_timeout(db, 2000);

	const char *title_col = has_col(db, "tbl_trophy_title", "title") ? "title"
	                      : has_col(db, "tbl_trophy_title", "title_name") ? "title_name" : NULL;
	if(!title_col) {
		sqlite3_close(db);
		return 0;
	}

	const char *prog_expr = has_col(db, "tbl_trophy_title", "progress") ? "progress" : "0";
	const char *p_expr = has_col(db, "tbl_trophy_title", "unlocked_platinum_num") ? "unlocked_platinum_num" : "0";
	const char *g_expr = has_col(db, "tbl_trophy_title", "unlocked_gold_num") ? "unlocked_gold_num" : "0";
	const char *s_expr = has_col(db, "tbl_trophy_title", "unlocked_silver_num") ? "unlocked_silver_num" : "0";
	const char *b_expr = has_col(db, "tbl_trophy_title", "unlocked_bronze_num") ? "unlocked_bronze_num" : "0";
	const char *u_expr = has_col(db, "tbl_trophy_title", "time_last_update") ? "time_last_update" : "rowid";

	char sql[384];
	snprintf(sql, sizeof sql,
		"SELECT \"%s\", %s, %s, %s, %s, %s, %s FROM tbl_trophy_title",
		title_col, prog_expr, p_expr, g_expr, s_expr, b_expr, u_expr);

	sqlite3_stmt *st = NULL;
	int read_any = 0;
	if(sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK) {
		while(sqlite3_step(st) == SQLITE_ROW) {
			const unsigned char *t = sqlite3_column_text(st, 0);
			trophy_game_t g;
			memset(&g, 0, sizeof g);
			snprintf(g.title, sizeof g.title, "%s", t ? (const char *)t : "Unknown Game");
			g.progress = sqlite3_column_int(st, 1);
			g.plat     = sqlite3_column_int(st, 2);
			g.gold     = sqlite3_column_int(st, 3);
			g.silver   = sqlite3_column_int(st, 4);
			g.bronze   = sqlite3_column_int(st, 5);
			g.updated  = sqlite3_column_int64(st, 6);

			acc->plat   += g.plat;
			acc->gold   += g.gold;
			acc->silver += g.silver;
			acc->bronze += g.bronze;
			acc->total_games++;
			insert_game(acc, &g);
			read_any = 1;
		}
		sqlite3_finalize(st);
	}
	sqlite3_close(db);
	return read_any;
}

void wh_trophies_json(char *out, size_t cap) {
	static time_t cached_at;
	static char cached[4096];
	time_t now = time(0);

	if(cached[0] && now - cached_at < 10) {
		snprintf(out, cap, "%s", cached);
		return;
	}

	static int inited = 0;
	if(!inited) { (void)sceUserServiceInitialize(NULL); inited = 1; }

	uint32_t uid = 0;
	if(sceUserServiceGetForegroundUser(&uid) != 0 || uid == 0) {
		snprintf(out, cap, "{\"ok\":false,\"error\":\"No foreground user\"}");
		return;
	}

	trophy_acc_t acc;
	memset(&acc, 0, sizeof acc);

	char p1[128], p2[128];
	snprintf(p1, sizeof p1, "/user/home/%x/trophy2/db/trophy_local.db", uid);
	snprintf(p2, sizeof p2, "/user/home/%x/trophy/db/trophy_local.db", uid);
	int ok1 = read_trophy_db(p1, &acc);
	int ok2 = read_trophy_db(p2, &acc);

	if(!ok1 && !ok2) {
		snprintf(p1, sizeof p1, "/user/home/%08x/trophy2/db/trophy_local.db", uid);
		snprintf(p2, sizeof p2, "/user/home/%08x/trophy/db/trophy_local.db", uid);
		read_trophy_db(p1, &acc);
		read_trophy_db(p2, &acc);
	}

	int total = acc.plat + acc.gold + acc.silver + acc.bronze;
	size_t o = (size_t)snprintf(cached, sizeof cached,
		"{\"ok\":true,\"totals\":{\"platinum\":%d,\"gold\":%d,\"silver\":%d,"
		"\"bronze\":%d,\"total\":%d,\"games\":%d},\"games\":[",
		acc.plat, acc.gold, acc.silver, acc.bronze, total, acc.total_games);

	for(int i = 0; i < acc.ngames && o + 180 < sizeof cached; i++) {
		char esc[160];
		json_escape(esc, sizeof esc, acc.games[i].title);
		o += (size_t)snprintf(cached + o, sizeof cached - o,
			"%s{\"title\":\"%s\",\"progress\":%d,\"p\":%d,\"g\":%d,\"s\":%d,\"b\":%d}",
			i ? "," : "", esc, acc.games[i].progress,
			acc.games[i].plat, acc.games[i].gold,
			acc.games[i].silver, acc.games[i].bronze);
	}
	snprintf(cached + o, sizeof cached - o, "]}");
	cached_at = now;
	snprintf(out, cap, "%s", cached);
}
