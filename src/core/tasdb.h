#ifndef DP_TASDB_H
#define DP_TASDB_H
#include <stddef.h>
/* Shared ROM<->TAS sync point (tasdb.c): a movie spec is a file path or a
 * TASVideos id NNNN[M|S]; an id is matched in the local database (synced by
 * `deepeel tasdb sync`), downloaded into movies/<game>/<id><M|S>/ and the
 * movie file path is returned (its game id through `game` when non-NULL).
 * 0 on success, err holds the reason. */
int dp_tasdb_movie(const char *spec, char *out, size_t cap, long *game,
                   char *err, size_t errsz);
#endif
