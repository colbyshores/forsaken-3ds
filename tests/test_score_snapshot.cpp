/* test_score_snapshot.cpp -- the late-join score snapshot (net/score_snapshot.cpp)
 *
 * The host packs its score tables into SCORE_SNAPSHOT_PIECES messages; the
 * joiner assembles them and replaces its tables once every piece of one
 * snapshot id is in. Checked: every value of every killer row comes back
 * exactly (off-diagonal kills, values past a byte, the "no ship" row, a
 * negative bonus); pieces in any order; a repeated piece; a new id starting
 * over; and that the 1998 copy in MSG_INIT really is incomplete (why the
 * snapshot exists).
 */

#include "net/score_snapshot.h"

#include <cstdio>
#include <cstring>

namespace {

int fails = 0;
int checks = 0;

void check( bool ok, const char * what )
{
	checks++;
	if( !ok )
	{
		printf( "FAIL %s\n", what );
		fails++;
	}
}

// tables as a host deep into a match might have them
ScoreTables host_tables( void )
{
	ScoreTables t = {};
	for( int k = 0; k < MAX_PLAYERS + 1; k++ )
	{
		for( int v = 0; v < MAX_PLAYERS + 1; v++ )
			t.kills[k][v] = k * 1000 + v * 7 + ( k == v ? 0 : 300 );	// off-diagonal past a byte
		t.bonus[k] = ( k & 1 ) ? -( k * 11 ) : k * 257;
		t.counter[k] = k * 3;
	}
	t.kills[2][5] = 999999;
	t.kills[ MAX_PLAYERS ][3] = 42;		// died to no ship
	return t;
}

bool same( const ScoreTables & a, const ScoreTables & b )
{
	return memcmp( &a, &b, sizeof( a ) ) == 0;
}

void pack_all( SCORESNAPSHOTMSG (&pieces)[ SCORE_SNAPSHOT_PIECES ], BYTE id, const ScoreTables & t )
{
	for( int p = 0; p < SCORE_SNAPSHOT_PIECES; p++ )
		ScoreSnapshotPack( pieces[p], 0, id, p, t );
}

void test_layout( void )
{
	int rows = 0;
	for( int p = 0; p < SCORE_SNAPSHOT_PIECES; p++ )
		rows += ScoreSnapshotRows( p );
	check( rows == MAX_PLAYERS + 1, "the pieces cover the 17 killer rows exactly" );
	check( ScoreSnapshotRows( SCORE_SNAPSHOT_PIECES - 1 ) > 0, "the last piece has rows" );
	check( sizeof( SCORESNAPSHOTMSG ) <= 1024, "a piece fits the receive buffer" );
}

void test_roundtrip_in_order( void )
{
	ScoreTables t = host_tables();
	SCORESNAPSHOTMSG pieces[ SCORE_SNAPSHOT_PIECES ];
	ScoreSnapshotAssembly a;
	pack_all( pieces, 7, t );
	for( int p = 0; p < SCORE_SNAPSHOT_PIECES; p++ )
	{
		check( pieces[p].MsgCode == MSG_SCORESNAPSHOT && pieces[p].Snapshot == 7 && pieces[p].Piece == p, "piece header" );
		bool done = a.add( pieces[p] );
		check( done == ( p == SCORE_SNAPSHOT_PIECES - 1 ), "complete only with the last piece" );
	}
	check( same( a.tables(), t ), "every value back, in order (off-diagonal, >255, no-ship row, negative bonus)" );
	check( a.tables().kills[0][1] == 307 && a.tables().kills[2][5] == 999999, "kill values past a byte" );
}

void test_out_of_order_and_repeat( void )
{
	ScoreTables t = host_tables();
	SCORESNAPSHOTMSG pieces[ SCORE_SNAPSHOT_PIECES ];
	ScoreSnapshotAssembly a;
	pack_all( pieces, 9, t );
	check( !a.add( pieces[2] ), "2 alone" );
	check( !a.add( pieces[2] ), "2 again" );
	check( !a.add( pieces[0] ), "0" );
	check( a.add( pieces[1] ), "1 completes" );
	check( same( a.tables(), t ), "every value back, out of order" );
}

void test_new_id_starts_over( void )
{
	ScoreTables old_t = host_tables();
	ScoreTables new_t = host_tables();
	new_t.kills[1][4] = 12345;
	SCORESNAPSHOTMSG old_p[ SCORE_SNAPSHOT_PIECES ], new_p[ SCORE_SNAPSHOT_PIECES ];
	ScoreSnapshotAssembly a;
	pack_all( old_p, 1, old_t );
	pack_all( new_p, 2, new_t );
	check( !a.add( old_p[0] ), "old 0" );
	check( !a.add( old_p[1] ), "old 1" );
	// the old snapshot's last piece never comes; the new one starts
	check( !a.add( new_p[0] ), "new 0 restarts" );
	check( !a.add( new_p[1] ), "new 1" );
	check( a.add( new_p[2] ), "new 2 completes the new id" );
	check( same( a.tables(), new_t ), "the new snapshot, not a mix" );
	// and the assembly is ready for the next one
	check( !a.add( old_p[2] ), "a stray old piece does not complete anything" );
}

/* The 1998 copy (GameStats::pack_for_joiner / unpack_from_host): the first
 * 256 bytes of the int[17][17] table through a BYTE[16][16]. */
void test_legacy_copy_is_partial( void )
{
	ScoreTables t = host_tables();
	BYTE wire[ MAX_PLAYERS ][ MAX_PLAYERS ];
	int joiner[ MAX_PLAYERS + 1 ][ MAX_PLAYERS + 1 ] = {};
	memmove( wire, t.kills, sizeof( wire ) );
	memmove( joiner, wire, sizeof( wire ) );
	check( joiner[0][1] == t.kills[0][1] && joiner[2][16] == t.kills[2][16], "rows 0-2 survive the old copy" );
	check( joiner[3][12] == t.kills[3][12] && joiner[3][13] == 0, "row 3 is cut after 13 entries" );
	check( joiner[5][2] == 0 && t.kills[5][2] != 0, "rows 4-16 never arrive" );
}

} // namespace

int main()
{
	test_layout();
	test_roundtrip_in_order();
	test_out_of_order_and_repeat();
	test_new_id_starts_over();
	test_legacy_copy_is_partial();
	printf( "test_score_snapshot: %d/%d checks passed\n", checks - fails, checks );
	return fails ? 1 : 0;
}
