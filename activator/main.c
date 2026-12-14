/*
 * Standalone headless WelcomeHubActivator payload.
 * Activates Welcome Hub (NPXS40063), installs SQLite auto-lock triggers,
 * and exits silently if already active.
 */
#include <stdint.h>
#include <stdio.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <ps5/kernel.h>
#include "wh_db.h"

typedef struct notify_request {
	char useless1[45];
	char message[3075];
} notify_request_t;

int sceKernelSendNotificationRequest(int, notify_request_t *, size_t, int);

static void send_notification(const char *message) {
	notify_request_t req = {0};
	snprintf(req.message, sizeof req.message, "%s", message);
	(void)sceKernelSendNotificationRequest(0, &req, sizeof req, 0);
}

int main(void) {
	char err[256] = {0};
	int was_updated = 0;

	syscall(SYS_thr_set_name, -1, "WelcomeHub.elf");

	if(wh_db_ensure(NULL, NULL, kernel_get_fw_version(),
	                &was_updated, err, sizeof err) != 0) {
		send_notification(err);
		return -1;
	}

	if(was_updated) {
		send_notification("Welcome Hub activated (auto-lock enabled). Sign out and sign in once to apply.");
	}
	return 0;
}
