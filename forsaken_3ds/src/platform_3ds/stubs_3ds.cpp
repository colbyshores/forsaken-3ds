/* stubs_3ds.cpp -- 3DS stand-ins for symbols the PC layer provides
 *
 * The core is shared with the PC build and still names a few things that the
 * PC platform layer or its libraries define. This file defines them: the
 * net_tracker.h calls (no tracker on 3DS), the bIgnoreWM_SIZE flag
 * (input_sdl.cpp owns it on PC; title.cpp writes it, nothing reads it here),
 * and glob / globfree, which devkitARM declares but does not implement
 * (file.cpp's find_file uses them).
 */

#ifdef __3DS__

#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include "game/main.h"
#include "util/util.h"
#include "net/net_tracker.h"
#include "util/platform.h"

/* ---- net_tracker stubs ---- */

/* No master-server tracker on 3DS (single player only): net_tracker.h's
 * interface, doing nothing. */
void send_tracker_update(char *host, int port)
{
	(void)host; (void)port;
}

void send_tracker_finished(char *host, int port)
{
	(void)host; (void)port;
}

/* ---- window-resize flag (input_sdl.cpp on PC) ---- */

bool bIgnoreWM_SIZE = false;	// input.h declares it bool

/* ---- glob stubs (devkitARM has the header but no implementation) ---- */

#include <glob.h>
#include <dirent.h>
#include <stdlib.h>

namespace {

/* Whether a directory entry matches the glob stub's pattern (see glob). */
bool glob_name_matches(const char *name, const char *match, bool star,
	const char *prefix, const char *suffix)
{
	if (!star)
		return strcasecmp(name, match) == 0;
	int nlen = strlen(name);
	int plen = strlen(prefix);
	int slen = strlen(suffix);
	return nlen >= plen + slen &&
		strncmp(name, prefix, plen) == 0 &&
		(slen == 0 || strcmp(name + nlen - slen, suffix) == 0);
}

} // namespace

int glob(const char *pattern, int flags,
	int (*errfunc)(const char *, int), glob_t *pglob)
{
	/* Minimal glob: only the first '*' in the last path component is a
	 * wildcard; no '?' or bracket classes; flags and errfunc ignored. Without a '*' the
	 * name is compared case-insensitively; the '*' prefix and suffix are
	 * compared case-sensitively. Results are not sorted.
	 * The folder is read once, growing the list as matches turn up:
	 * rewinddir does nothing on the SD card (libctru's sdmc devoptab has
	 * no dirreset_r, so it fails with ENOSYS), so a second pass would find
	 * no names there. */
	DIR *dir;
	struct dirent *entry;
	char dirpath[256], match[256];
	char *slash;
	int count = 0, capacity = 0;
	char **paths = nullptr;

	(void)flags; (void)errfunc;

	pglob->gl_pathc = 0;
	pglob->gl_pathv = nullptr;

	/* Split pattern into directory and filename parts */
	copy_string( dirpath, sizeof(dirpath), pattern );
	slash = strrchr(dirpath, '/');
	if (slash) {
		copy_string( match, sizeof(match), slash + 1 );
		*(slash + 1) = 0;
	} else {
		copy_string( match, sizeof(match), dirpath );
		copy_string(dirpath, sizeof( dirpath ), "./");
	}

	/* Remove wildcard for simple matching */
	char *star = strchr(match, '*');
	char prefix[256] = "";
	char suffix[256] = "";
	if (star) {
		int plen = star - match;
		copy_string(prefix, (size_t)plen + 1, match);	// the plen characters before '*' 
		copy_string( suffix, sizeof(suffix), star + 1 );
	}

	dir = opendir(dirpath);
	if (!dir) return GLOB_NOMATCH;

	while ((entry = readdir(dir)) != nullptr) {
		char *name = entry->d_name;
		if (!glob_name_matches(name, match, star != nullptr, prefix, suffix))
			continue;
		if (count + 1 >= capacity) {	/* room for this one and the closing nullptr */
			int grown = capacity ? capacity * 2 : 8;
			char **more = (char **)realloc(paths, grown * sizeof(char *));
			if (!more) break;
			paths = more;
			capacity = grown;
		}
		int pathlen = strlen(dirpath) + strlen(name) + 1;
		paths[count] = (char *)malloc(pathlen);
		if (!paths[count]) break;
		snprintf(paths[count], pathlen, "%s%s", dirpath, name);
		count++;
	}
	closedir(dir);

	if (count == 0) {
		free(paths);
		return entry ? GLOB_NOSPACE : GLOB_NOMATCH;
	}
	paths[count] = nullptr;
	pglob->gl_pathv = paths;
	pglob->gl_pathc = count;
	return 0;
}

void globfree(glob_t *pglob)
{
	int i;
	if (!pglob || !pglob->gl_pathv) return;
	for (i = 0; i < pglob->gl_pathc; i++)
		free(pglob->gl_pathv[i]);
	free(pglob->gl_pathv);
	pglob->gl_pathv = nullptr;
	pglob->gl_pathc = 0;
}

#endif /* __3DS__ */
