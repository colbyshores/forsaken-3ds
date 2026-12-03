#pragma once

/* file.h -- thin file-system helpers over POSIX
 *
 * file.cpp passes every path through convert_path (util.cpp), which turns
 * backslashes into '/' and lowercases the whole path into one static
 * buffer, so a converted path is valid only until the next call. Engine
 * data paths are written DOS-style and depend on this; files on disk and
 * in romfs must have lowercase names. Then it passes the path through
 * platform_user_file_path (util/platform.h): on the 3DS the player's files
 * (configs/, pilots/, logs/, the default pilot file) are read from the SD
 * card when it has a copy, else from the romfs, and written, deleted and
 * listed on the SD card; on PC the path is used as it is. Read_File with
 * Read_Size 0 reads the whole file; the size and read helpers return 0 on
 * failure.
 * folder_exists takes a printf-style path and creates the folder if it is
 * missing. find_file / find_next_file walk one glob at a time and return
 * bare file names. file_read_cstring reads a NUL-terminated string from
 * an open file the way the loaders store names: up to and including the
 * NUL, keeping at most size-1 characters (always terminated) and stopping
 * at end of file, so a bad file cannot overrun the buffer; it returns
 * false when the string did not fit or the file ended before its NUL.
 * file_read is fread for the loaders that read a block of fields and then
 * test the stream once (feof/ferror stay set after any short read): the
 * per-call count is deliberately not returned. file_read_ok is that test.
 * file_read_token reads the next whitespace-delimited word of a text file
 * (at most 80 characters, so the buffer is FILE_TOKEN_SIZE) the way the
 * enemies.txt and pilot config parsers step through their keywords; at
 * the end of the file it leaves the token empty.
 */

#include "game/main.h"

#include <stdio.h>

struct filetime
{
	int year;
	int month;
	int day;
	int hour;
	int minute;
	int second;
};

void touch_file( char* path );
bool is_folder( const char * path );
int folder_exists( const char * pathspec, ... );
long Get_File_Size( char * Filename );
long Read_File( char * Filename, char * File_Buffer, long Read_Size );
long Write_File( const char * Filename, const char * File_Buffer, long Write_Size );
long Get_File_Size( char * Filename );
bool file_time( const char * path, struct filetime *t );
long Read_File( char * Filename, char * File_Buffer, long Read_Size );
bool File_Exists( const char * Filename );
bool delete_file( char * path );
bool replace_file( const char * from, const char * to );

char* find_file( const char * path );
char* find_next_file( void );
void find_close( void );

FILE * file_open(const char * filename, const char * mode);
bool file_read_cstring( FILE * fp, char * dst, size_t size );

[[gnu::always_inline]] inline void file_read( void * dst, size_t size, size_t count, FILE * fp )
{
	size_t got = fread( dst, size, count, fp );	/* a short read is reported */
	(void) got;									/* by the stream's flags     */
}

constexpr size_t FILE_TOKEN_SIZE = 81;	/* 80 characters and the NUL */

inline bool file_read_token( FILE * fp, char * token )
{
	if( fscanf( fp, " %80s", token ) == 1 )
		return true;
	token[ 0 ] = 0;
	return false;
}

/* True while no read on fp has run past the end of the file or failed. */
inline bool file_read_ok( FILE * fp )
{
	return !feof( fp ) && !ferror( fp );
}
