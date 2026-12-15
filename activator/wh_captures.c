/*
 * wh_captures.c - Recent local PS5 screenshots scanner (GET /__captures and
 * GET /__capture/<idx>) for the Recent Captures widget.
 *
 * PS5 saves screenshots under /user/av_contents/photo/NPXS40087/<TitleID>/<dir>/
 * as .jpg/.png (plus .jxr for HDR). Next to captures, a .dat file holds the game
 * title at offset 0x44 ("Game Name_YYYYMMDDHHMMSS"). Only .jpg/.jpeg/.png are
 * served so RNPS Image always decodes them natively without extra dependencies.
 */
#include <ctype.h>
#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "wh_captures.h"

#ifndef WH_HOST_TEST
#include "game.h"
#include "util.h"
#else
void wh_game_resolve_meta_name(const char *tid, char *out, size_t cap);
void wh_flog(const char *tag, const char *fmt, ...);
#endif

#ifndef WH_CAPTURES_ROOT
#define WH_CAPTURES_ROOT "/user/av_contents/photo"
#endif

#define MAX_CAPTURES     24
#define MAX_IMG_BYTES    (6 * 1024 * 1024)
#define MAX_SCAN_ENTRIES 1000
#define DAT_NAME_OFFSET  0x44

typedef struct {
	char path[384];
	char tid[16];
	char game[96];
	time_t mtime;
	int is_png;
} cap_item_t;

static cap_item_t g_caps[MAX_CAPTURES];
static int g_ncaps = 0;
static time_t g_scanned_at = 0;

static int is_tid_str(const char *s) {
	if(!s || strlen(s) != 9) return 0;
	if(memcmp(s, "PPSA", 4) && memcmp(s, "PPXA", 4) &&
	   memcmp(s, "CUSA", 4) && memcmp(s, "CUSB", 4) &&
	   memcmp(s, "NPXS", 4)) return 0;
	for(int i = 4; i < 9; i++) {
		if(!isdigit((unsigned char)s[i])) return 0;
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

/* Read game name from sibling <stem>.dat at offset 0x44 ("Title_YYYYMMDDHHMMSS"). */
static int read_sibling_dat_name(const char *img_path, char *out, size_t cap) {
	const char *dot = strrchr(img_path, '.');
	if(!dot) return 0;
	char dat_path[400];
	size_t base = (size_t)(dot - img_path);
	if(base + 5 >= sizeof dat_path) return 0;
	memcpy(dat_path, img_path, base);
	memcpy(dat_path + base, ".dat", 5);

	FILE *f = fopen(dat_path, "rb");
	if(!f) return 0;
	char raw[192];
	memset(raw, 0, sizeof raw);
	int ok = (fseek(f, DAT_NAME_OFFSET, SEEK_SET) == 0 && fread(raw, 1, sizeof raw - 1, f) > 0);
	fclose(f);
	if(!ok || !raw[0]) return 0;

	/* Trim trailing _YYYYMMDDHHMMSS timestamp when present. */
	char *us = strrchr(raw, '_');
	if(us && strlen(us + 1) == 14 && strspn(us + 1, "0123456789") == 14) {
		*us = '\0';
	}
	if(!raw[0]) return 0;
	snprintf(out, cap, "%s", raw);
	return 1;
}

typedef struct {
	cap_item_t items[MAX_CAPTURES];
	int count;
	int total_seen;
	int visited;
} scan_ctx_t;

static void insert_newest(scan_ctx_t *ctx, const cap_item_t *cand) {
	ctx->total_seen++;
	int pos = ctx->count;
	for(int i = 0; i < ctx->count; i++) {
		if(cand->mtime > ctx->items[i].mtime ||
		   (cand->mtime == ctx->items[i].mtime && strcmp(cand->path, ctx->items[i].path) > 0)) {
			pos = i;
			break;
		}
	}
	if(pos >= MAX_CAPTURES) return;
	int limit = ctx->count < MAX_CAPTURES ? ctx->count : MAX_CAPTURES - 1;
	for(int i = limit; i > pos; i--) ctx->items[i] = ctx->items[i - 1];
	ctx->items[pos] = *cand;
	if(ctx->count < MAX_CAPTURES) ctx->count++;
}

static void walk_dir(const char *dir_path, const char *cur_tid, int depth, scan_ctx_t *ctx) {
	if(depth > 6 || ctx->visited >= MAX_SCAN_ENTRIES) return;
	DIR *d = opendir(dir_path);
	if(!d) return;

	struct dirent *e;
	while((e = readdir(d)) != NULL) {
		if(++ctx->visited > MAX_SCAN_ENTRIES) break;
		const char *nm = e->d_name;
		if(nm[0] == '.') continue;
		char full[384];
		int n = snprintf(full, sizeof full, "%s/%s", dir_path, nm);
		if(n <= 0 || (size_t)n >= sizeof full) continue;

		struct stat st;
		if(lstat(full, &st) != 0) continue;

		if(S_ISDIR(st.st_mode)) {
			const char *next_tid = cur_tid;
			if(is_tid_str(nm) && strcmp(nm, "NPXS40087") != 0) next_tid = nm;
			walk_dir(full, next_tid, depth + 1, ctx);
		} else if(S_ISREG(st.st_mode) && st.st_size > 0 && st.st_size <= MAX_IMG_BYTES) {
			const char *ext = strrchr(nm, '.');
			if(!ext) continue;
			int is_jpg = (!strcasecmp(ext, ".jpg") || !strcasecmp(ext, ".jpeg"));
			int is_png = !strcasecmp(ext, ".png");
			if(!is_jpg && !is_png) continue;

			cap_item_t it;
			memset(&it, 0, sizeof it);
			snprintf(it.path, sizeof it.path, "%s", full);
			if(cur_tid && cur_tid[0]) snprintf(it.tid, sizeof it.tid, "%s", cur_tid);
			it.mtime = st.st_mtime;
			it.is_png = is_png;
			insert_newest(ctx, &it);
		}
	}
	closedir(d);
}

static void refresh_captures(void) {
	time_t now = time(0);
	if(g_scanned_at && now - g_scanned_at < 120) return;

	scan_ctx_t *ctx = (scan_ctx_t *)calloc(1, sizeof(scan_ctx_t));
	if(!ctx) return;
	walk_dir(WH_CAPTURES_ROOT, "", 0, ctx);

	for(int i = 0; i < ctx->count; i++) {
		if(!read_sibling_dat_name(ctx->items[i].path, ctx->items[i].game, sizeof ctx->items[i].game)) {
			if(ctx->items[i].tid[0]) {
				char meta[200];
				wh_game_resolve_meta_name(ctx->items[i].tid, meta, sizeof meta);
				if(meta[0]) snprintf(ctx->items[i].game, sizeof ctx->items[i].game, "%s", meta);
				else snprintf(ctx->items[i].game, sizeof ctx->items[i].game, "%s", ctx->items[i].tid);
			} else {
				snprintf(ctx->items[i].game, sizeof ctx->items[i].game, "PS5 Capture");
			}
		}
	}

	memcpy(g_caps, ctx->items, (size_t)ctx->count * sizeof(cap_item_t));
	g_ncaps = ctx->count;
	g_scanned_at = now;
	wh_flog("captures", "scanned %s: total=%d kept=%d", WH_CAPTURES_ROOT, ctx->total_seen, g_ncaps);
	free(ctx);
}

int wh_capture_lookup(int idx, char *path_out, size_t path_cap, const char **mime_out) {
	refresh_captures();
	if(idx < 0 || idx >= g_ncaps) return 0;
	if(path_out && path_cap) snprintf(path_out, path_cap, "%s", g_caps[idx].path);
	if(mime_out) *mime_out = g_caps[idx].is_png ? "image/png" : "image/jpeg";
	return 1;
}

void wh_captures_json(char *out, size_t cap) {
	if(!out || cap < 64) return;
	refresh_captures();
	size_t o = (size_t)snprintf(out, cap, "{\"ok\":true,\"count\":%d,\"captures\":[", g_ncaps);
	if(o >= cap) { out[cap - 1] = '\0'; return; }
	for(int i = 0; i < g_ncaps && o + 240 < cap; i++) {
		char esc[160], date[16] = "";
		json_escape(esc, sizeof esc, g_caps[i].game);
		struct tm tmv;
		if(localtime_r(&g_caps[i].mtime, &tmv)) {
			snprintf(date, sizeof date, "%04d-%02d-%02d", tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday);
		}
		o += (size_t)snprintf(out + o, cap - o,
			"%s{\"idx\":%d,\"tid\":\"%s\",\"game\":\"%s\",\"date\":\"%s\",\"url\":\"http://127.0.0.1:8098/__capture/%d\"}",
			i ? "," : "", i, g_caps[i].tid, esc, date, i);
	}
	if(o + 3 <= cap) snprintf(out + o, cap - o, "]}");
	else out[cap - 1] = '\0';
}
