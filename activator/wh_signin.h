#ifndef WH_SIGNIN_H
#define WH_SIGNIN_H

#include <stddef.h>

/*
 * Write JSON describing the foreground PS5 user's activation & sign-in state:
 *   {"ok":true,"userName":"...","slot":1,"accountId":"0x...","activated":true,"signedIn":false,"hasBackup":false}
 */
void wh_signin_status_json(char *out, size_t cap);

/*
 * Perform safe offline account activation (preserving any existing non-zero
 * account_id so saves are never broken), write PS5 fake sign-in NP files &
 * registry keys, and ensure Welcome Hub is enabled in app.db.
 * Returns 0 on success, -1 on error (with err populated).
 */
int wh_signin_apply(char *err, size_t err_sz);

#endif
