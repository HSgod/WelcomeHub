#ifndef WH_ACTIVATOR_H
#define WH_ACTIVATOR_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

/*
 * Ensure Welcome Hub (NPXS40063) is enabled in /system_data/priv/mms/app.db,
 * normalize tbl_contentinfo, and install SQLite triggers so Sony's OS cannot
 * flip visible back to 0. Sets *was_updated = 1 if visible was 0 before.
 * Returns 0 on success, -1 on error (with err populated).
 */
int wh_activator_ensure(uint32_t fw, int *was_updated, char *err, size_t err_size);

/*
 * Respawn SceShellUI (same mechanism as wh_kill.c) and wait for the new PID.
 * Returns the new SceShellUI PID, or -1 on timeout/failure.
 */
pid_t wh_activator_reload_shellui(pid_t old_pid);

#endif
