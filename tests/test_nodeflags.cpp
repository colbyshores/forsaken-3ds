/* test_nodeflags.cpp -- SaveNodeFlags / LoadNodeFlags (Remaster save section)
 *
 * Links the real node.cpp built with EDITION_REMASTER; only the two save
 * functions run and the link drops the rest of the file (see the
 * Makefile). The node network is set up by hand in NodeNetworkHeader
 * instead of loading a .NOD file.
 *
 * Section layout: node count (i32), then each node's u16 Flags.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "game/main.h"
#include "math/new3d.h"
#include "game/object.h"
#include "world/node.h"

static int failures;
static void check( bool ok, const char * what )
{
	printf( "%s: %s\n", ok ? "PASS" : "FAIL", what );
	if( !ok ) failures++;
}

static NODE nodes[ 5 ];
static const u_int16_t saved_flags[ 5 ] = { 0x0000, 0x0020, 0x0040, 0x0060, 0xFFFF };

static void network( bool state, int32_t count, u_int16_t fill )
{
	memset( nodes, 0, sizeof( nodes ) );
	for( int i = 0; i < 5; i++ ) nodes[ i ].Flags = fill;
	NodeNetworkHeader.State = state;
	NodeNetworkHeader.NumOfNodes = count;
	NodeNetworkHeader.FirstNode = state ? nodes : nullptr;
}

static bool flags_are( const u_int16_t * want, int n )
{
	for( int i = 0; i < n; i++ )
		if( nodes[ i ].Flags != want[ i ] ) return false;
	return true;
}

/* a file holding a count and n flags (n may be short of count) */
static FILE * section( int32_t count, int n )
{
	FILE * fp = tmpfile();
	fwrite( &count, sizeof( count ), 1, fp );
	for( int i = 0; i < n; i++ ) fwrite( &saved_flags[ i ], sizeof( u_int16_t ), 1, fp );
	rewind( fp );
	return fp;
}

int main( void )
{
	FILE * fp;
	const u_int16_t ones[ 5 ] = { 0x1111, 0x1111, 0x1111, 0x1111, 0x1111 };

	/* round trip */
	network( true, 5, 0 );
	for( int i = 0; i < 5; i++ ) nodes[ i ].Flags = saved_flags[ i ];
	fp = tmpfile();
	check( SaveNodeFlags( fp ) == fp, "save returns the file" );
	check( ftell( fp ) == (long) ( sizeof( int32_t ) + 5 * sizeof( u_int16_t ) ), "save writes count + 5 flags" );
	for( int i = 0; i < 5; i++ ) nodes[ i ].Flags = 0x1111;
	rewind( fp );
	check( LoadNodeFlags( fp ) == fp, "load of a matching section returns the file" );
	check( flags_are( saved_flags, 5 ), "load restores every flag" );
	check( !feof( fp ) && !ferror( fp ), "stream intact after a complete section" );
	fclose( fp );

	/* count differs from the level: refused before any flag is written */
	network( true, 5, 0x1111 );
	check( LoadNodeFlags( section( 6, 5 ) ) == nullptr, "count 6 vs 5 nodes: refused" );
	check( flags_are( ones, 5 ), "count 6: flags untouched" );
	check( LoadNodeFlags( section( 4, 4 ) ) == nullptr, "count 4 vs 5 nodes: refused" );
	check( LoadNodeFlags( section( -1, 0 ) ) == nullptr, "count -1: refused" );
	check( LoadNodeFlags( section( 0x7fffffff, 0 ) ) == nullptr, "count 0x7fffffff: refused" );
	check( LoadNodeFlags( section( 0, 0 ) ) == nullptr, "count 0 with a network: refused" );
	check( flags_are( ones, 5 ), "refused sections leave the flags untouched" );

	/* file ends inside the count: refused */
	network( true, 5, 0x1111 );
	fp = tmpfile();
	fwrite( "\x05\x00", 1, 2, fp );
	rewind( fp );
	check( LoadNodeFlags( fp ) == nullptr, "file ends inside the count: refused" );

	/* file ends inside the flags: the stream reports it (InGameLoad's
	 * load_ok then refuses the save) */
	network( true, 5, 0 );
	fp = section( 5, 2 );
	check( ( LoadNodeFlags( fp ) == fp ) && feof( fp ), "file ends inside the flags: end of file reported" );
	fclose( fp );

	/* level without a node network: count 0 both ways */
	network( false, 0, 0 );
	fp = tmpfile();
	SaveNodeFlags( fp );
	check( ftell( fp ) == (long) sizeof( int32_t ), "no network: save writes count 0 only" );
	rewind( fp );
	check( LoadNodeFlags( fp ) == fp, "no network: count 0 loads" );
	fclose( fp );
	/* a stale NumOfNodes with State false counts as 0 both ways */
	network( false, 7, 0 );
	fp = tmpfile();
	SaveNodeFlags( fp );
	check( ftell( fp ) == (long) sizeof( int32_t ), "no network, stale NumOfNodes 7: save writes count 0 only" );
	rewind( fp );
	{
		int32_t written = -1;
		check( ( fread( &written, sizeof( written ), 1, fp ) == 1 ) && ( written == 0 ), "no network, stale NumOfNodes 7: the count written is 0" );
	}
	fclose( fp );
	check( LoadNodeFlags( section( 7, 0 ) ) == nullptr, "no network, stale NumOfNodes 7, count 7: refused" );

	printf( "test_nodeflags: %s\n", failures ? "FAILED" : "all cases pass" );
	return failures ? 1 : 0;
}
