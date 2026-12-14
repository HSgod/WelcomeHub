/*
 * wh_signin.c - Optional safe offline account activation & fake sign-in for PS5
 * (adapted from notmaj0r/ProsperoMgr under GPL-3.0).
 *
 * Safeguards:
 *   - Always writes a one-time backup of the user's registry slot before editing.
 *   - NEVER overwrites an existing non-zero account_id (preserves game saves).
 */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <ps5/kernel.h>
#include "npdat_auth.h"
#include "npdat_config.h"
#include "wh_db.h"
#include "wh_signin.h"

int sceUserServiceInitialize(void *);
int sceUserServiceGetForegroundUser(uint32_t *user_id);
int sceUserServiceGetUserName(int32_t user_id, char *name, size_t max_size);
int sceSystemServiceParamGetInt(int32_t param_id, int32_t *value);

int sceRegMgrGetInt(int entity, int *val);
int sceRegMgrSetInt(int entity, int val);
int sceRegMgrGetStr(int entity, char *val, size_t max_size);
int sceRegMgrSetStr(int entity, const char *val, size_t size);
int sceRegMgrGetBin(int entity, void *val, size_t max_size);
int sceRegMgrSetBin(int entity, const void *val, size_t size);

#define MAX_SLOTS       16
#define ACTIVATE_FLAGS  4098
#define BACKUP_DIR      "/data/wh-widgets/account_backups"

static int entity_num(int slot, int base, int wrap) {
	if(slot < 1 || slot > MAX_SLOTS) return wrap;
	return (slot - 1) * 65536 + base;
}
static int name_entity(int s)  { return entity_num(s, 125829632, 127140352); }
static int id_entity(int s)    { return entity_num(s, 125830400, 127141120); }
static int type_entity(int s)  { return entity_num(s, 125874183, 127184903); }
static int flags_entity(int s) { return entity_num(s, 125831168, 127141888); }
static int signin_entity(int s){ return entity_num(s, 125874185, 127184905); }

typedef struct { uint32_t base; size_t size; size_t cfg_offset; } str_field_t;
typedef struct { uint32_t base; size_t cfg_offset; } int_field_t;

static const str_field_t k_str_fields[] = {
	{125830656, 65, 0x108},
	{125874188, 17, 0x1AD},
	{125874183, 17, 0x177},
	{125874190, 3,  0x1BE},
	{125874191, 6,  0x1C1},
	{125874192, 36, 0x1C7},
	{125874189, 65, 0x1100},
	{125874193, 11, 0x1141},
	{125874195, 65, 0x114C},
};

static const int_field_t k_int_fields[] = {
	{125830144, 0x48},
	{125831424, 0x4C},
	{125831168, 0x50},
	{125832960, 0x5C},
	{125874194, 0x1F4},
	{125874185, 0x1F8},
	{125874186, 0x1FC},
	{125830912, 0xA4},
	{125831936, 0xB4},
	{125832704, 0xD0},
	{125882625, 0xD4},
	{125854723, 0xDC},
	{125833216, 0xF4},
};

typedef struct { const char *country; const char *lang; const char *locale; } region_t;

static region_t region_for_lang(int32_t sys_lang) {
	static const region_t k_regions[] = {
		{"jp","ja","ja-JP"}, {"us","en","en-US"}, {"fr","fr","fr-FR"}, {"es","es","es-ES"},
		{"de","de","de-DE"}, {"it","it","it-IT"}, {"nl","nl","nl-NL"}, {"pt","pt","pt-PT"},
		{"ru","ru","ru-RU"}, {"kr","ko","ko-KR"}, {"tw","zh","zh-TW"}, {"cn","zh","zh-CN"},
		{"fi","fi","fi-FI"}, {"se","sv","sv-SE"}, {"dk","da","da-DK"}, {"no","no","no-NO"},
		{"pl","pl","pl-PL"}, {"br","pt","pt-BR"}, {"gb","en","en-GB"}, {"tr","tr","tr-TR"},
		{"mx","es","es-MX"}, {"sa","ar","ar-SA"}, {"ca","fr","fr-CA"}, {"cz","cs","cs-CZ"},
		{"hu","hu","hu-HU"}, {"gr","el","el-GR"}, {"ro","ro","ro-RO"}, {"th","th","th-TH"},
		{"vn","vi","vi-VN"}, {"id","id","id-ID"},
	};
	size_t n = sizeof(k_regions) / sizeof(k_regions[0]);
	if(sys_lang < 0 || (size_t)sys_lang >= n) return k_regions[1];
	return k_regions[sys_lang];
}

static void format_byte_hex(uint64_t id, char out[20]) {
	const unsigned char *b = (const unsigned char *)&id;
	out[0] = '0'; out[1] = 'x';
	for(int i = 0; i < 8; i++) snprintf(out + 2 + i * 2, 3, "%02x", b[i]);
	out[18] = '\0';
}

static uint64_t generate_account_id(const char *name) {
	uint64_t h = 0xCBF29CE484222325ULL;
	for(const unsigned char *p = (const unsigned char *)name; *p; p++) {
		h = 0x100000001B3ULL * (h ^ *p);
	}
	return h ? h : 0x0102030405060708ULL;
}

static int get_fg_user(uint32_t *uid_out, char name_out[32], int *slot_out) {
	static int inited = 0;
	if(!inited) { (void)sceUserServiceInitialize(NULL); inited = 1; }

	uint32_t uid = 0;
	if(sceUserServiceGetForegroundUser(&uid) != 0 || uid == 0) return -1;

	char uname[32] = {0};
	if(sceUserServiceGetUserName((int32_t)uid, uname, sizeof uname) != 0 || !uname[0]) return -1;

	int slot = 0;
	for(int s = 1; s <= MAX_SLOTS; s++) {
		char sname[32] = {0};
		sceRegMgrGetStr(name_entity(s), sname, sizeof sname);
		if(sname[0] && strcmp(sname, uname) == 0) { slot = s; break; }
	}
	if(slot == 0) return -1;

	*uid_out = uid;
	snprintf(name_out, 32, "%s", uname);
	*slot_out = slot;
	return 0;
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

void wh_signin_status_json(char *out, size_t cap) {
	uint32_t uid = 0;
	char uname[32] = {0}, esc[64] = {0};
	int slot = 0;

	if(get_fg_user(&uid, uname, &slot) != 0) {
		snprintf(out, cap, "{\"ok\":false,\"error\":\"No foreground PS5 profile detected\"}");
		return;
	}

	uint64_t acc_id = 0;
	char type[17] = {0}, id_hex[20] = {0}, bpath[128];
	int flags = 0, signin_flag = 0;
	struct stat st;

	sceRegMgrGetBin(id_entity(slot), &acc_id, sizeof acc_id);
	sceRegMgrGetStr(type_entity(slot), type, sizeof type);
	sceRegMgrGetInt(flags_entity(slot), &flags);
	sceRegMgrGetInt(signin_entity(slot), &signin_flag);

	format_byte_hex(acc_id, id_hex);
	json_escape(esc, sizeof esc, uname);
	snprintf(bpath, sizeof bpath, BACKUP_DIR "/slot_%d.txt", slot);

	int activated = (acc_id != 0 && strcmp(type, "np") == 0);
	int signed_in = (activated && signin_flag != 0);
	int has_backup = (stat(bpath, &st) == 0);

	snprintf(out, cap,
		"{\"ok\":true,\"userName\":\"%s\",\"slot\":%d,\"accountId\":\"%s\","
		"\"activated\":%s,\"signedIn\":%s,\"hasBackup\":%s}",
		esc, slot, id_hex,
		activated ? "true" : "false",
		signed_in ? "true" : "false",
		has_backup ? "true" : "false");
}

static int backup_slot_once(int slot) {
	char path[128];
	struct stat st;
	mkdir("/data/wh-widgets", 0755);
	mkdir(BACKUP_DIR, 0755);
	snprintf(path, sizeof path, BACKUP_DIR "/slot_%d.txt", slot);
	if(stat(path, &st) == 0) return 0; /* already backed up */

	FILE *f = fopen(path, "w");
	if(!f) return -1;

	char name[32] = {0}, type[17] = {0};
	uint64_t raw_id = 0;
	int flags = 0;
	sceRegMgrGetStr(name_entity(slot), name, sizeof name);
	sceRegMgrGetBin(id_entity(slot), &raw_id, sizeof raw_id);
	sceRegMgrGetStr(type_entity(slot), type, sizeof type);
	sceRegMgrGetInt(flags_entity(slot), &flags);
	fprintf(f, "%s\n0x%llx\n%s\n%d\n", name, (unsigned long long)raw_id, type, flags);

	uint32_t off = (uint32_t)(slot - 1) * 65536u;
	for(size_t i = 0; i < sizeof(k_str_fields) / sizeof(k_str_fields[0]); i++) {
		char bval[65] = {0}, sval[65] = {0};
		sceRegMgrGetStr((int)k_str_fields[i].base, bval, sizeof bval);
		sceRegMgrGetStr((int)(k_str_fields[i].base + off), sval, sizeof sval);
		fprintf(f, "%s\n%s\n", bval, sval);
	}
	for(size_t i = 0; i < sizeof(k_int_fields) / sizeof(k_int_fields[0]); i++) {
		int bval = 0, sval = 0;
		sceRegMgrGetInt((int)k_int_fields[i].base, &bval);
		sceRegMgrGetInt((int)(k_int_fields[i].base + off), &sval);
		fprintf(f, "%d\n%d\n", bval, sval);
	}
	fclose(f);
	return 0;
}

static void patch_str(uint8_t *buf, size_t off, const char *s, size_t max_len) {
	memset(buf + off, 0, max_len);
	size_t len = strlen(s);
	if(len >= max_len) len = max_len - 1;
	memcpy(buf + off, s, len);
}

static int write_bin_file(const char *path, const void *data, size_t len) {
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if(fd < 0) return -1;
	const uint8_t *p = (const uint8_t *)data;
	size_t off = 0;
	while(off < len) {
		ssize_t w = write(fd, p + off, len - off);
		if(w < 0) { if(errno == EINTR) continue; close(fd); return -1; }
		off += (size_t)w;
	}
	close(fd);
	return 0;
}

static void write_registry_state(const uint8_t *cfg, uint32_t off) {
	if(cfg[0x108] != 0) {
		sceRegMgrSetStr((int)(125830656u + off), (const char *)(cfg + 0x108), 65);
	}
	for(size_t i = 0; i < sizeof(k_str_fields) / sizeof(k_str_fields[0]); i++) {
		if(k_str_fields[i].base == 125830656u) continue;
		sceRegMgrSetStr((int)(k_str_fields[i].base + off),
		                (const char *)(cfg + k_str_fields[i].cfg_offset),
		                k_str_fields[i].size);
	}
	for(size_t i = 0; i < sizeof(k_int_fields) / sizeof(k_int_fields[0]); i++) {
		int32_t v = 0;
		memcpy(&v, cfg + k_int_fields[i].cfg_offset, 4);
		sceRegMgrSetInt((int)(k_int_fields[i].base + off), v);
	}
}

int wh_signin_apply(char *err, size_t err_sz) {
	uint32_t uid = 0;
	char uname[32] = {0};
	int slot = 0;

	if(err && err_sz) err[0] = '\0';
	if(get_fg_user(&uid, uname, &slot) != 0) {
		snprintf(err, err_sz, "No foreground PS5 profile found.");
		return -1;
	}
	if(backup_slot_once(slot) != 0) {
		snprintf(err, err_sz, "Could not save account backup before applying.");
		return -1;
	}

	/* Preserve existing non-zero account_id so saves are never broken! */
	uint64_t acc_id = 0;
	sceRegMgrGetBin(id_entity(slot), &acc_id, sizeof acc_id);
	if(acc_id == 0) {
		acc_id = generate_account_id(uname);
	}

	if(sceRegMgrSetBin(id_entity(slot), &acc_id, sizeof acc_id) != 0 ||
	   sceRegMgrSetStr(type_entity(slot), "np", 3) != 0 ||
	   sceRegMgrSetInt(flags_entity(slot), ACTIVATE_FLAGS) != 0) {
		snprintf(err, err_sz, "Failed writing account activation to registry.");
		return -1;
	}

	int32_t sys_lang = 1;
	(void)sceSystemServiceParamGetInt(1, &sys_lang);
	region_t reg = region_for_lang(sys_lang);

	uint8_t *cfg = (uint8_t *)malloc(config_dat_len);
	if(!cfg) {
		snprintf(err, err_sz, "Out of memory building config.dat.");
		return -1;
	}
	memcpy(cfg, config_dat, config_dat_len);
	patch_str(cfg, 0x1BE, reg.country, 3);
	patch_str(cfg, 0x1C1, reg.lang, 6);
	patch_str(cfg, 0x1C7, reg.locale, 36);
	patch_str(cfg, 0x04, uname, 17);
	memcpy(cfg + 0x100, &acc_id, 8);
	patch_str(cfg, 0x1AD, uname, 17);

	char np_email[65];
	snprintf(np_email, sizeof np_email, "%s@a8.%s.np.playstation.net", uname, reg.country);
	patch_str(cfg, 0x108, np_email, 65);
	patch_str(cfg, 0x1100, np_email, 65);

	char dir[128], path[160];
	snprintf(dir, sizeof dir, "/system_data/priv/home/%x", uid);
	mkdir(dir, 0755);
	snprintf(dir, sizeof dir, "/system_data/priv/home/%x/np", uid);
	mkdir(dir, 0755);

	snprintf(path, sizeof path, "/system_data/priv/home/%x/np/auth.dat", uid);
	if(write_bin_file(path, auth_dat, auth_dat_len) != 0) {
		free(cfg);
		snprintf(err, err_sz, "Could not write auth.dat.");
		return -1;
	}
	snprintf(path, sizeof path, "/system_data/priv/home/%x/config.dat", uid);
	if(write_bin_file(path, cfg, config_dat_len) != 0) {
		free(cfg);
		snprintf(err, err_sz, "Could not write config.dat.");
		return -1;
	}

	uint32_t slot_off = (uint32_t)(slot - 1) * 65536u;
	write_registry_state(cfg, 0);
	if(slot > 1) write_registry_state(cfg, slot_off);
	free(cfg);

	/* Also make sure Welcome Hub is enabled in app.db now that account is active. */
	int wh_upd = 0;
	char wh_err[128] = {0};
	(void)wh_db_ensure(NULL, NULL, kernel_get_fw_version(), &wh_upd, wh_err, sizeof wh_err);
	return 0;
}
