/* The game running on the console + resident session tracker, for GET /__game
 * (wh.getGame / wh.useGame) and live playtime integration (wh_playtime.c).
 *
 * No firmware offsets: walks the process list (KERN_PROC_PROC), asks
 * sceKernelGetAppInfo for each process and looks for a game title id
 * (PPSA/PPXA = PS5, CUSA/CUSB = PS4) in it. The title name comes from the
 * installed app's param.json (PS5) or param.sfo (PS4). A game counts as
 * running while its process exists, also while it is suspended in the
 * background.
 *
 * Because PS5 unmounts Welcome Hub while a game is played, session duration is
 * tracked here inside the resident payload using CLOCK_MONOTONIC with per-tick
 * clamping (<= 15 s) so Rest Mode never inflates elapsed playtime. */
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include "game.h"
#include "wh_playtime.h"

int sceKernelGetAppInfo(pid_t pid, void* info);

static int64_t mono_sec(void){
  struct timespec ts;
  if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) return (int64_t)ts.tv_sec;
  return (int64_t)time(0);
}

/* "<key>": "<value>" after p: the value, with escapes reduced to plain chars. */
static int json_value(const char* p, const char* key, char* out, size_t cap){
  char pat[64]; snprintf(pat, sizeof pat, "\"%s\"", key);
  const char* k = strstr(p, pat);
  if (!k || !(k = strchr(k + strlen(pat), ':'))) return -1;
  for (k++; *k == ' ' || *k == '\t' || *k == '\r' || *k == '\n'; k++) {}
  if (*k++ != '"') return -1;
  size_t i = 0;
  for (; *k && *k != '"' && i + 1 < cap; k++) {
    if (*k == '\\' && k[1]) { k++; out[i++] = (*k == 'n' || *k == 'r' || *k == 't') ? ' ' : *k; }
    else out[i++] = *k;
  }
  out[i] = 0;
  return i ? 0 : -1;
}
static int name_from_json(const char* path, char* out, size_t cap){
  FILE* f = fopen(path, "rb");
  if (!f) return -1;
  char* b = (char*)malloc(65536);
  if (!b) { fclose(f); return -1; }
  size_t n = fread(b, 1, 65535, f); fclose(f);
  b[n] = 0;
  const char* en = strstr(b, "\"en-US\"");   /* the English name when localized */
  int rc = en ? json_value(en, "titleName", out, cap) : -1;
  if (rc) rc = json_value(b, "titleName", out, cap);
  free(b);
  return rc;
}
static uint32_t rd32(const uint8_t* p){ uint32_t v; memcpy(&v, p, 4); return v; }
static int name_from_sfo(const char* path, char* out, size_t cap){
  FILE* f = fopen(path, "rb");
  if (!f) return -1;
  uint8_t* b = (uint8_t*)malloc(16384);
  if (!b) { fclose(f); return -1; }
  size_t n = fread(b, 1, 16384, f); fclose(f);
  int rc = -1;
  if (n >= 20 && !memcmp(b, "\0PSF", 4)) {
    uint32_t koff = rd32(b + 8), doff = rd32(b + 12), count = rd32(b + 16);
    for (uint32_t i = 0; i < count && 20 + (size_t)(i + 1) * 16 <= n; i++) {
      const uint8_t* e = b + 20 + i * 16;
      uint32_t krel = (uint32_t)e[0] | (uint32_t)e[1] << 8, dlen = rd32(e + 4), drel = rd32(e + 12);
      if ((size_t)koff + krel + 6 > n || (size_t)doff + drel >= n) continue;
      if (memcmp(b + koff + krel, "TITLE", 6)) continue;   /* key and its NUL */
      size_t len = dlen;
      if ((size_t)doff + drel + len > n) len = n - doff - drel;
      if (len >= cap) len = cap - 1;
      memcpy(out, b + doff + drel, len); out[len] = 0;
      while (len && (out[len - 1] == 0 || out[len - 1] == '\n' || out[len - 1] == '\r')) out[--len] = 0;
      if (len) rc = 0;
      break;
    }
  }
  free(b);
  return rc;
}

void wh_game_resolve_meta_name(const char* tid, char* out, size_t cap){
  static const char* const dirs[] = { "/user/appmeta", "/system_data/priv/appmeta" };
  char path[192];
  if (!tid || !tid[0] || !out || !cap) return;
  out[0] = 0;
  for (int i = 0; i < 2; i++) {
    snprintf(path, sizeof path, "%s/%s/param.json", dirs[i], tid);
    if (!name_from_json(path, out, cap)) return;
  }
  for (int i = 0; i < 2; i++) {
    snprintf(path, sizeof path, "%s/%s/param.sfo", dirs[i], tid);
    if (!name_from_sfo(path, out, cap)) return;
  }
  out[0] = 0;
}

int wh_game_has_icon(const char* tid){
  static const char* const dirs[] = { "/user/appmeta", "/system_data/priv/appmeta" };
  char path[192];
  struct stat st;
  if (!tid || !tid[0]) return 0;
  for (int i = 0; i < 2; i++) {
    snprintf(path, sizeof path, "%s/%s/icon0.png", dirs[i], tid);
    if (stat(path, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0) return 1;
  }
  return 0;
}

static int is_title_id(const uint8_t* p){
  if (memcmp(p, "PPSA", 4) && memcmp(p, "PPXA", 4) && memcmp(p, "CUSA", 4) && memcmp(p, "CUSB", 4)) return 0;
  for (int i = 4; i < 9; i++) if (!isdigit(p[i])) return 0;
  return p[9] == 0;
}
static int detect(char tid[10]){
  int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0 };
  size_t sz = 0;
  if (sysctl(mib, 4, 0, &sz, 0, 0) < 0 || !sz) return 0;
  sz += sz / 4;                              /* room for processes started meanwhile */
  uint8_t* b = (uint8_t*)malloc(sz);
  if (!b) return 0;
  int found = 0;
  if (!sysctl(mib, 4, b, &sz, 0, 0)) {
    for (size_t off = 0; off + 80 <= sz && !found; ) {
      int32_t ksz, pid;
      memcpy(&ksz, b + off, 4);
      memcpy(&pid, b + off + 72, 4);         /* kinfo_proc: ki_structsize at 0, ki_pid at 72 */
      if (ksz <= 0 || off + (size_t)ksz > sz) break;
      uint8_t info[0x80];
      memset(info, 0, sizeof info);
      /* Scan the raw app info: the title id's offset differs between firmwares. */
      if (pid > 1 && !sceKernelGetAppInfo((pid_t)pid, info))
        for (size_t k = 0; k + 10 <= 0x76; k++)
          if (is_title_id(info + k)) { memcpy(tid, info + k, 10); found = 1; break; }
      off += (size_t)ksz;
    }
  }
  free(b);
  return found;
}

/* Resident session state (lives across Welcome Hub mount/unmount cycles). */
static char g_cur_tid[10] = "";
static char g_cur_name[200] = "";
static int g_cur_has_icon = 0;
static int64_t g_session_sec = 0;
static int64_t g_flushed_sec = 0;
static int64_t g_last_tick_mono = 0;

void wh_game_tick(void){
  int64_t now = mono_sec();
  if (g_last_tick_mono && now - g_last_tick_mono < 2) return;
  int64_t dt = g_last_tick_mono ? (now - g_last_tick_mono) : 0;
  g_last_tick_mono = now;
  /* Clamp delta: if the console slept in Rest Mode, never count sleep time. */
  if (dt < 0 || dt > 15) dt = 0;

  char tid[10] = "";
  int running = detect(tid);

  if (running) {
    if (strcmp(tid, g_cur_tid) == 0) {
      g_session_sec += dt;
      if (g_session_sec - g_flushed_sec >= 60) {
        int64_t delta = g_session_sec - g_flushed_sec;
        wh_playtime_record_local(g_cur_tid, g_cur_name, delta, 0);
        g_flushed_sec = g_session_sec;
      }
    } else {
      if (g_cur_tid[0]) {
        int64_t rem = g_session_sec - g_flushed_sec;
        if (rem > 0) wh_playtime_record_local(g_cur_tid, g_cur_name, rem, 0);
      }
      memcpy(g_cur_tid, tid, 10);
      wh_game_resolve_meta_name(g_cur_tid, g_cur_name, sizeof g_cur_name);
      g_cur_has_icon = wh_game_has_icon(g_cur_tid);
      g_session_sec = dt > 0 ? dt : 1;
      g_flushed_sec = 0;
      wh_playtime_record_local(g_cur_tid, g_cur_name, 0, 1);
      wh_playtime_invalidate();
    }
  } else if (g_cur_tid[0]) {
    int64_t rem = g_session_sec - g_flushed_sec;
    if (rem > 0) wh_playtime_record_local(g_cur_tid, g_cur_name, rem, 0);
    g_cur_tid[0] = 0;
    g_cur_name[0] = 0;
    g_cur_has_icon = 0;
    g_session_sec = 0;
    g_flushed_sec = 0;
    wh_playtime_invalidate();
  }
}

int wh_game_current(char tid_out[10], char name_out[200], int64_t *session_sec_out,
                    int64_t *flushed_sec_out){
  wh_game_tick();
  if (!g_cur_tid[0]) {
    if (tid_out) tid_out[0] = 0;
    if (name_out) name_out[0] = 0;
    if (session_sec_out) *session_sec_out = 0;
    if (flushed_sec_out) *flushed_sec_out = 0;
    return 0;
  }
  if (tid_out) memcpy(tid_out, g_cur_tid, 10);
  if (name_out) snprintf(name_out, 200, "%s", g_cur_name);
  if (session_sec_out) *session_sec_out = g_session_sec;
  if (flushed_sec_out) *flushed_sec_out = g_flushed_sec;
  return 1;
}

void wh_game_json(char* out, size_t cap){
  wh_game_tick();
  if (!g_cur_tid[0]) {
    snprintf(out, cap, "{\"running\":false}");
    return;
  }
  char buf[440];
  size_t o = (size_t)snprintf(buf, sizeof buf, "{\"running\":true,\"titleId\":\"%s\",\"name\":\"", g_cur_tid);
  for (const unsigned char* p = (const unsigned char*)g_cur_name; *p && o + 64 < sizeof buf; p++) {
    if (*p == '"' || *p == '\\') { buf[o++] = '\\'; buf[o++] = (char)*p; }
    else if (*p < 0x20) buf[o++] = ' ';
    else buf[o++] = (char)*p;
  }
  snprintf(buf + o, sizeof buf - o, "\",\"sessionSec\":%lld,\"hasIcon\":%s}",
           (long long)g_session_sec, g_cur_has_icon ? "true" : "false");
  snprintf(out, cap, "%s", buf);
}
