#ifndef WH_CAPTURES_H
#define WH_CAPTURES_H

#include <stddef.h>

/* Scan /user/av_contents/photo for recent PS5 screenshots (.jpg/.png) and write
 * JSON metadata into `out`. */
void wh_captures_json(char *out, size_t cap);

/* Look up the validated on-disk path and MIME type for capture index `idx`.
 * Returns 1 if valid, else 0. */
int wh_capture_lookup(int idx, char *path_out, size_t path_cap, const char **mime_out);

#endif
