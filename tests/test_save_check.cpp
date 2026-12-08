/* test_save_check.cpp -- the saved game's checked reads (data/save_check.h):
 * a value cut short or out of range leaves its destination alone, a list walk
 * takes each slot once, and the group chain check accepts a well-formed pool
 * and refuses loops, strays and wrong back links. */
#include "data/file.h"
#include "data/save_check.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int Failures = 0;

#define CHECK( X ) do { if( !( X ) ) { printf( "FAIL line %d: %s\n", __LINE__, #X ); Failures++; } } while( 0 )

/* a stream holding exactly these bytes */
static FILE * stream( const void * Bytes, size_t Size )
{
	FILE * fp = tmpfile();

	if( Size )
		fwrite( Bytes, 1, Size, fp );
	rewind( fp );
	return fp;
}

template<class T> static FILE * stream_of( const T & Value, size_t Size = sizeof( T ) )
{
	return stream( &Value, Size );
}

static void test_values()
{
	u_int16_t	Index = 7;
	u_int16_t	Raw = 0x0102;
	FILE *		fp = stream_of( Raw, 1 );	// half a value

	CHECK( !save_read( fp, Index ) && ( Index == 7 ) );
	CHECK( !file_read_ok( fp ) );
	fclose( fp );

	Raw = 10;
	fp = stream_of( Raw );
	CHECK( !save_read_index( fp, Index, 10 ) && ( Index == 7 ) );
	fclose( fp );
	Raw = 9;
	fp = stream_of( Raw );
	CHECK( save_read_index( fp, Index, 10 ) && ( Index == 9 ) );
	fclose( fp );
	Raw = INDEX_NONE;
	fp = stream_of( Raw );
	CHECK( save_read_index( fp, Index, 10 ) && ( Index == INDEX_NONE ) );
	fclose( fp );

	int		Slot = 2;
	int		e = 4;

	fp = stream_of( e );
	CHECK( !save_read_int_slot( fp, Slot, 4 ) && ( Slot == 2 ) );
	fclose( fp );
	e = -2;
	fp = stream_of( e );
	CHECK( !save_read_int_slot( fp, Slot, 4 ) );
	fclose( fp );
	e = -1;
	fp = stream_of( e );
	CHECK( save_read_int_slot( fp, Slot, 4 ) && ( Slot == -1 ) );
	fclose( fp );
	Raw = INDEX_NONE;
	Slot = 2;
	fp = stream_of( Raw );
	CHECK( save_read_slot( fp, Slot, 4 ) && ( Slot == -1 ) );
	fclose( fp );
	Raw = 4;
	fp = stream_of( Raw );
	CHECK( !save_read_slot( fp, Slot, 4 ) );
	fclose( fp );

	int16_t	Short = 5;
	int16_t	Low = -2;

	fp = stream_of( Low );
	CHECK( !save_read_range( fp, Short, -1, 10 ) && ( Short == 5 ) );
	fclose( fp );
	Low = -1;
	fp = stream_of( Low );
	CHECK( save_read_range( fp, Short, -1, 10 ) && ( Short == -1 ) );
	fclose( fp );

	float	Value = 2.0F;
	float	Bad = NAN;

	fp = stream_of( Bad );
	CHECK( !save_read_float( fp, Value, -10.0F, 10.0F ) && ( Value == 2.0F ) );
	fclose( fp );

	VECTOR	Pos = { 1.0F, 2.0F, 3.0F };
	VECTOR	Far = { 0.0F, 2.0F * SAVE_COORD_LIMIT, 0.0F };

	fp = stream_of( Far );
	CHECK( !save_read_coord( fp, Pos ) && ( Pos.y == 2.0F ) );
	fclose( fp );
	Far.y = NAN;
	fp = stream_of( Far );
	CHECK( !save_read_coord( fp, Pos ) );
	fclose( fp );

	bool			Flag = false;
	unsigned char	Byte = 0xCD;

	fp = stream_of( Byte );
	CHECK( save_read_bool( fp, Flag ) && ( Flag == true ) );
	fclose( fp );
}

static void test_walk()
{
	SaveListWalk	Walk;

	CHECK( Walk.take( 0, 4 ) && Walk.take( 3, 4 ) );
	CHECK( !Walk.take( 0, 4 ) );
	CHECK( !Walk.take( 4, 4 ) && !Walk.take( -1, 4 ) && !Walk.take( INDEX_NONE, 4 ) );
	CHECK( Walk.taken( 3 ) && !Walk.taken( 1 ) && !Walk.taken( INDEX_NONE ) );
}

static void test_claim()
{
	SaveListWalk	InUse;
	SaveListWalk	Claimed;
	u_int16_t		Ref = 1;

	InUse.take( 1, 4 );
	save_claim( Ref, InUse, Claimed, 4 );
	CHECK( Ref == 1 );
	Ref = 1;								// a second holder
	save_claim( Ref, InUse, Claimed, 4 );
	CHECK( Ref == INDEX_NONE );
	Ref = 2;								// not in use
	save_claim( Ref, InUse, Claimed, 4 );
	CHECK( Ref == INDEX_NONE );
	save_claim( Ref, InUse, Claimed, 4 );	// none stays none
	CHECK( Ref == INDEX_NONE );
}

/* four slots and two groups: next and previous slot, -1 none */
static int	Next[ 4 ];
static int	Prev[ 4 ];
static int	Group[ 4 ];
static int	Heads[ 2 ];

/* group 0 holds slots 0 and 1, group 1 holds slot 2; slot 3 is not in use */
static void make_chains()
{
	for( int i = 0; i < 4; i++ )
	{
		Next[ i ] = Prev[ i ] = -1;
		Group[ i ] = 0;
	}
	Next[ 0 ] = 1;
	Prev[ 1 ] = 0;
	Group[ 2 ] = 1;
	Heads[ 0 ] = 0;
	Heads[ 1 ] = 2;
}

static bool chains_ok()
{
	static const SaveChains	Chains =
	{
		4, 2,
		[]( int Slot ) { return Next[ Slot ]; },
		[]( int Slot ) { return Prev[ Slot ]; },
		[]( int Slot ) { return Group[ Slot ]; },
	};
	SaveListWalk	Used;

	Used.take( 0, 4 );
	Used.take( 1, 4 );
	Used.take( 2, 4 );
	return save_chains_ok( Chains, Heads, Used );
}

static void test_chains()
{
	make_chains();
	CHECK( chains_ok() );

	make_chains();
	Next[ 1 ] = 0;			// a loop
	Prev[ 0 ] = 1;
	CHECK( !chains_ok() );

	make_chains();
	Prev[ 1 ] = 2;			// a wrong back link
	CHECK( !chains_ok() );

	make_chains();
	Group[ 1 ] = 1;			// in another group's chain
	CHECK( !chains_ok() );

	make_chains();
	Heads[ 1 ] = 3;			// not in use
	CHECK( !chains_ok() );

	make_chains();
	Heads[ 1 ] = -1;
	Next[ 2 ] = 0;			// links, but in no chain
	CHECK( !chains_ok() );
}

int main( void )
{
	test_values();
	test_walk();
	test_claim();
	test_chains();
	if( Failures )
	{
		printf( "test_save_check: %d failures\n", Failures );
		return 1;
	}
	printf( "test_save_check: all passed\n" );
	return 0;
}
