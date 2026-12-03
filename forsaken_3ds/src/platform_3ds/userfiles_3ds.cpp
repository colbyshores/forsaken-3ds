/* userfiles_3ds.cpp -- the player's files on the SD card
 *
 * The rules (which files are the player's, where they go) are in
 * userfiles_3ds.h; this file applies them to the file layer:
 * platform_user_file_path (util/platform.h) is its hook. Every helper in
 * data/file.cpp passes its path through it, so the pilot files that
 * title.cpp and config.cpp open, list and delete by their game paths are
 * found on, and written to, the SD card.
 */
#include <3ds.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "util/platform.h"
#include "platform_3ds/userfiles_3ds.h"

namespace {

/* Room for USER_FILE_ROOT and a converted game path (convert_path keeps up
 * to 499 characters). */
constexpr size_t USER_PATH_SIZE = 600;

bool card_exists( const char *path )
{
	struct stat st;
	return stat( path, &st ) == 0;
}

void make_card_folder( const char *path )
{
	mkdir( path, 0777 );	/* an existing folder fails with EEXIST: fine */
}

const UserFileOps CARD_OPS = { card_exists, make_card_folder };

/* The path platform_user_file_path hands back (one instance,
 * g_user_paths). Like convert_path's buffer, it is valid until the next
 * call. */
class UserPaths {
	public:
	char *resolve( char *path, bool writing )
	{
		return user_file_resolve( path, writing, card, sizeof( card ), CARD_OPS );
	}

	private:
	char card[ USER_PATH_SIZE ] = {};
};

UserPaths g_user_paths;

} // namespace

char *platform_user_file_path( char *path, bool writing )
{
	return g_user_paths.resolve( path, writing );
}
