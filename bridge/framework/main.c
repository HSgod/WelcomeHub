/* Welcome Hub custom-widget payload (wh_bridge.elf).
 *
 * Hooks evaluateJavaScript in SceShellUI with a detour that runs the widget
 * prelude in every runtime, and swaps the hub's own bytecode for a bridge HBC
 * rebuilt in place from the embedded delta for this firmware (tools/make_delta.js,
 * one per firmware via tools/build_deltas.js). It then stays resident as the
 * widget asset server (images, settings, log lines) and reinstalls the hook if
 * ShellUI respawns.
 *
 * Sources:
 *   util.c       log file, notifications, byte/path helpers
 *   bridge.c     per-firmware delta table
 *   hubpatch.c   build a delta for an unknown hub build from its own bytecode
 *   hubauto.c    run hubpatch.c on the console for such a hub, cache the result
 *   remote.c     find/attach/read/write/map in another process
 *   hookpoint.c  find evaluateJavaScript + its JSI vtable slot in libhermes
 *   prelude.c    loader + one section per widget folder (/data/wh-widgets)
 *   install.c    build the code cave, write it, point the vtable slot at it
 *   server.c     HTTP asset/log/settings server + rehook watch
 *   game.c       the running game, for /__game
 *   main.c       this file: startup and the user-facing summary */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <ps5/kernel.h>
#include "bridge.h"
#include "cave.h"
#include "hubauto.h"
#include "install.h"
#include "prelude.h"
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include "remote.h"
#include "server.h"
#include "util.h"
#include "wh_db.h"

static void wh_local_ip(char *buf, size_t cap) {
  struct ifaddrs *ifas = NULL, *e;
  snprintf(buf, cap, "<PS5-IP>");
  if (getifaddrs(&ifas) != 0) return;
  for (e = ifas; e; e = e->ifa_next) {
    if (!e->ifa_addr || e->ifa_addr->sa_family != AF_INET) continue;
    struct sockaddr_in *sa = (struct sockaddr_in *)e->ifa_addr;
    uint32_t ip = ntohl(sa->sin_addr.s_addr);
    if (ip == 0 || (ip >> 24) == 127) continue;
    if (inet_ntop(AF_INET, &sa->sin_addr, buf, (socklen_t)cap)) break;
  }
  freeifaddrs(ifas);
}

static pid_t wh_reload_shellui(pid_t old_pid) {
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

  for (int i = 0; i < 60; i++) {
    usleep(250000);
    pid_t npid = find_pid("SceShellUI");
    if (npid > 0 && npid != old_pid) {
      /* Wait for libhermes to map + ShellUI to settle before PT_ATTACH. */
      uint32_t h = 0;
      for (int w = 0; w < 100; w++) {
        if (!kernel_dynlib_handle(npid, "libhermes-0.11.sprx", &h)) break;
        usleep(100000);
      }
      sleep(3);
      return npid;
    }
  }
  return -1;
}

/* The Welcome Hub builds on this console, for wh.log: consoles on one firmware
 * can run different hubs. ShellUI loads the over-the-air copy when it exists,
 * else the built-in one from the firmware. Each folder's manifest.json names the
 * build (applicationVersion, Sony's commitHash); the bundle's RNPSHEDR header
 * holds the decrypted HBC length at +0x24, the size the deltas are matched on.
 * A size match is only a hint: the detour also checks the HBC source hash. */
#define WH_HUB_OTA     "/mnt/rnps/apps/NPXS40063"
#define WH_HUB_BUILTIN "/system_ex/rnps/apps/NPXS40063"
static void json_str(const char* js, const char* key, char* out, size_t cap){
  out[0] = 0;
  char pat[64]; snprintf(pat, sizeof pat, "\"%s\"", key);
  const char* p = strstr(js, pat);
  if (!p) return;
  p = strchr(p + strlen(pat), ':');
  if (!p) return;
  p = strchr(p, '"');
  if (!p) return;
  size_t n = 0;
  for (p++; *p && *p != '"' && n + 1 < cap; p++) out[n++] = *p;
  out[n] = 0;
}
/* Returns the HBC length from the bundle header (0 when unreadable). */
static uint32_t log_hub(const char* dir, const char* role, const struct wh_bridge* br){
  char path[160], js[2048] = "", ver[48], commit[48], branch[24];
  snprintf(path, sizeof path, "%s/manifest.json", dir);
  int fd = open(path, O_RDONLY);
  if (fd >= 0) { ssize_t r = read(fd, js, sizeof js - 1); if (r > 0) js[r] = 0; close(fd); }
  json_str(js, "applicationVersion", ver, sizeof ver);
  json_str(js, "commitHash", commit, sizeof commit);
  json_str(js, "branchType", branch, sizeof branch);
  uint8_t h[0x28] = {0}; uint32_t hbc = 0;
  snprintf(path, sizeof path, "%s/application.ps.bundle", dir);
  fd = open(path, O_RDONLY);
  if (fd < 0) return 0;
  if (read(fd, h, sizeof h) == (ssize_t)sizeof h && !memcmp(h, "RNPSHEDR", 8)) memcpy(&hbc, h + 0x24, 4);
  close(fd);
  char match[96] = "no delta for this size (patched on the console when the hub opens)";
  if (br) for (size_t i = 0; i < br->n; i++)
    if (hbc && br->hubs[i].hub_size == hbc) {
      snprintf(match, sizeof match, "size matches hub build %zu/%zu%s", i + 1, br->n, br->hubs[i].local ? " (patched on this console)" : "");
      break;
    }
  commit[12] = 0;   /* 12 hex digits are enough to tell builds apart */
  char line[400];
  snprintf(line, sizeof line, "hub %s: %s %s commit %s (%s), HBC %u B: %s", role, ver[0] ? ver : "?",
           branch[0] ? branch : "?", commit[0] ? commit : "?", dir, (unsigned)hbc, match);
  LOG("%s\n", line);
  wh_log_head(line);
  return hbc;
}
static void log_hubs(const struct wh_bridge* br){
  struct stat st;
  int ota = !stat(WH_HUB_OTA "/application.ps.bundle", &st);
  if (ota) log_hub(WH_HUB_OTA, "in use (over-the-air)", br);
  log_hub(WH_HUB_BUILTIN, ota ? "built in (not used)" : "in use (built in)", br);
}

int main(void){
  uint32_t fw = kernel_get_fw_version();
  /* The widgets folder holds the log, the Widget Store's installs and the hub
   * settings. A console set up only through the Widget Store has never had it
   * created over FTP, and every write into it would fail. */
  mkdir(WH_WIDGETS_DIR, 0755);
  wh_flog("installer", "---- WHBridge %s start ----", WH_VERSION);
  char head[64];
  snprintf(head, sizeof head, "WHBridge %s, fw=%08x", WH_VERSION, fw);
  wh_log_head(head);
  struct wh_bridge* br = wh_bridge_for_fw(fw);
  if (br) wh_hubauto_load(br);   /* hub builds this console patched before */
  log_hubs(br);
  if (!br) { notify("WHBridge failed: payload damaged (embedded hub patch)"); return 1; }
  if (!br->n)
    /* Nothing shipped or saved for this firmware: install anyway. The hook finds
     * the hub on its own and the console patches it when it first opens. */
    LOG("start fw=%08x: no shipped hub patch for FW %x.%02x (shipped: %s); the hub is patched on the console when it opens\n",
        fw, fw >> 24, (fw >> 16) & 0xff, wh_bridge_fws);
  for (size_t i = 0; i < br->n; i++)
    LOG("start fw=%08x hub build %zu/%zu: delta=%zuB -> bridge %zuB for hub %lluB\n", fw, i + 1, br->n,
        br->hubs[i].dlen, br->hubs[i].blen, (unsigned long long)br->hubs[i].hub_size);
  pid_t pid = find_pid("SceShellUI");
  if (pid < 0) { notify("WHBridge failed: ShellUI not found"); return 1; }
  {
    int wh_updated = 0;
    char wh_err[256] = "";
    if (wh_db_ensure(NULL, NULL, fw, &wh_updated, wh_err, sizeof wh_err) != 0) {
      wh_flog("activator", "warning: %s", wh_err);
    } else if (wh_updated) {
      wh_flog("activator", "Welcome Hub activated (visible 0->1 + SQLite triggers); reloading SceShellUI");
      pid_t new_pid = wh_reload_shellui(pid);
      if (new_pid > 0) pid = new_pid;
      else wh_flog("activator", "SceShellUI reload timed out; sign out and sign in to apply");
    } else {
      wh_flog("activator", "Welcome Hub already visible (SQLite triggers ensured)");
    }
  }
  /* Claim the generation first: a resident older payload stops reinstalling (it
   * checks under the install lock) instead of racing this install. */
  unsigned gen = wh_gen_bump();
  int reload = 0;
  int rc = wh_install_retry(pid, br, &reload, gen);
  if (rc == WH_RC_SUPERSEDED) { wh_flog("installer", "an even newer payload took over; exiting"); return rc; }
  if (rc == WH_RC_PRELUDE) { notify("WHBridge failed: widget code"); return 1; }
  if (rc == WH_RC_NOMEM) { notify("WHBridge failed: out of memory"); return 1; }
  if (rc == WH_RC_ATTACH || rc == WH_RC_ATTACH_WAIT || rc == WH_RC_LOCK) { wh_flog("installer", "install failed rc=%d", rc); notify("WHBridge failed: attach (rc=%d)", rc); return rc; }
  /* Stay resident as the widget asset server (the hub's Image only loads http://). */
  const char* why = "";
  int as = wh_asset_open(&gen, &why);
  if (as >= 0) {
    if (rc == WH_OK) {
      char ip[64];
      wh_local_ip(ip, sizeof ip);
      notify("WelcomeHub Activator\nAll-in-One by HSgod | Built on geodox & ghost1372\nStore: http://%s:8098", ip);
    } else {
      notify("WelcomeHub Activator failed (rc=%d)", rc);
    }
    wh_asset_loop(as, gen, pid, br, rc == WH_OK);   /* does not return */
  }
  notify("WelcomeHub Activator failed (%s)", why);
  return rc;
}
