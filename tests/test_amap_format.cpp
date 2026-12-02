/* test_amap_format.cpp -- the 3DS automap companion reader against the
 * generator.
 *
 * tools/assets/test_automap_gen.py --write-fixtures DIR writes, per
 * fixture, the synthetic level (NAME.mxv), its companion (NAME.amap) and
 * what the reader must find (NAME.txt). This test parses each companion
 * with forsaken_3ds/src/automap/amap_format.cpp and checks:
 *   - the counts, per-batch ranges and the level-file identity agree with
 *     the generator, and FNV-1a here matches the generator's digest;
 *   - sample vertices decode to the same world positions;
 *   - a companion of another level file (length or digest) is rejected;
 *   - every truncated prefix of the file is rejected and leaves nothing
 *     allocated;
 *   - single-field corruptions are each rejected with the right status
 *     (magic, version, length, table offset, batch prefixes, an index past
 *     the batch, a part range, a link destination, a group's part range).
 * Fixtures: "doorway" (3 groups, portals) and "big" (one group of 70000
 * vertices, split over two 16-bit batches).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <string>
#include <vector>

#include "automap/amap_format.h"

static int failures = 0;

#define CHECK( cond ) do { if( !( cond ) ) { printf( "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond ); failures++; } } while( 0 )

static std::vector<unsigned char> read_file( const std::string &path )
{
	std::vector<unsigned char> d;
	FILE *f = fopen( path.c_str(), "rb" );
	if( !f )
		return d;
	unsigned char buf[ 65536 ];
	size_t n;
	while( ( n = fread( buf, 1, sizeof( buf ), f ) ) > 0 )
		d.insert( d.end(), buf, buf + n );
	fclose( f );
	return d;
}

static void put_u16( std::vector<unsigned char> &d, size_t off, unsigned v )
{
	d[ off ] = (unsigned char)( v & 0xFF );
	d[ off + 1 ] = (unsigned char)( ( v >> 8 ) & 0xFF );
}

static void put_u32( std::vector<unsigned char> &d, size_t off, unsigned v )
{
	for( int i = 0; i < 4; i++ )
		d[ off + i ] = (unsigned char)( ( v >> ( 8 * i ) ) & 0xFF );
}

static unsigned get_u32( const std::vector<unsigned char> &d, size_t off )
{
	return d[ off ] | ( d[ off + 1 ] << 8 ) | ( d[ off + 2 ] << 16 ) | ( (unsigned)d[ off + 3 ] << 24 );
}

static amap::Status parse_copy( const std::vector<unsigned char> &d, bool check, unsigned slen, unsigned sdig )
{
	amap::Map m;
	amap::Status st = amap::parse( d.data(), d.size(), check, slen, sdig, m );
	if( st == amap::Status::Ok )
		amap::release( m );
	else
		CHECK( m.tables == nullptr && m.groups == nullptr && m.batches == nullptr );
	return st;
}

static void test_fixture( const std::string &dir, const std::string &name )
{
	std::vector<unsigned char> src = read_file( dir + "/" + name + ".mxv" );
	std::vector<unsigned char> file = read_file( dir + "/" + name + ".amap" );
	FILE *tf = fopen( ( dir + "/" + name + ".txt" ).c_str(), "r" );
	CHECK( !src.empty() && !file.empty() && tf );
	if( src.empty() || file.empty() || !tf )
		return;

	unsigned slen = 0, sdig = 0;
	int ng = 0, nb = 0, np = 0, nl = 0;
	float scale = 0.0F;
	struct BatchExp { unsigned v[ 10 ]; };
	std::vector<BatchExp> batches;
	struct VertExp { int b, i, c; double x, y, z; };
	std::vector<VertExp> verts;
	char key[ 32 ];
	while( fscanf( tf, "%31s", key ) == 1 )
	{
		if( !strcmp( key, "source" ) )
			CHECK( fscanf( tf, "%u %u", &slen, &sdig ) == 2 );
		else if( !strcmp( key, "counts" ) )
			CHECK( fscanf( tf, "%d %d %d %d", &ng, &nb, &np, &nl ) == 4 );
		else if( !strcmp( key, "scale" ) )
			CHECK( fscanf( tf, "%f", &scale ) == 1 );
		else if( !strcmp( key, "batch" ) )
		{
			BatchExp b;
			for( int i = 0; i < 10; i++ )
				CHECK( fscanf( tf, "%u", &b.v[ i ] ) == 1 );
			batches.push_back( b );
		}
		else if( !strcmp( key, "vertex" ) )
		{
			VertExp v;
			CHECK( fscanf( tf, "%d %d %lf %lf %lf %d", &v.b, &v.i, &v.x, &v.y, &v.z, &v.c ) == 6 );
			verts.push_back( v );
		}
	}
	fclose( tf );

	/* the digest the generator wrote is FNV-1a 32 of the level file */
	CHECK( amap::fnv1a( src.data(), src.size(), amap::FNV_START ) == sdig );
	CHECK( slen == src.size() );

	amap::Map m;
	amap::Status st = amap::parse( file.data(), file.size(), true, slen, sdig, m );
	CHECK( st == amap::Status::Ok );
	if( st != amap::Status::Ok )
	{
		printf( "  %s: %s\n", name.c_str(), amap::status_text( st ) );
		return;
	}
	CHECK( m.num_groups == ng && m.num_batches == nb && m.num_parts == np && m.num_links == nl );
	CHECK( m.scale == scale );
	CHECK( (int)batches.size() == m.num_batches );
	for( int b = 0; b < m.num_batches && b < (int)batches.size(); b++ )
	{
		const amap::Batch &bt = m.batches[ b ];
		const unsigned *e = batches[ b ].v;
		CHECK( bt.vertex_count == e[ 0 ] && bt.fill_count == e[ 1 ] && bt.edge_count == e[ 2 ] );
		CHECK( bt.major[ 0 ] == e[ 3 ] && bt.major[ 1 ] == e[ 4 ] && bt.major[ 2 ] == e[ 5 ] );
		CHECK( bt.minor_first == e[ 6 ] && bt.minor[ 0 ] == e[ 7 ] && bt.minor[ 1 ] == e[ 8 ] && bt.minor[ 2 ] == e[ 9 ] );
	}
	for( const VertExp &v : verts )
	{
		const unsigned char *p = m.data + m.batches[ v.b ].vertex_offset + v.i * amap::VERTEX_SIZE;
		int16_t q[ 3 ];
		u_int16_t c;
		memcpy( q, p, 6 );
		memcpy( &c, p + 6, 2 );
		double w[ 3 ];
		for( int k = 0; k < 3; k++ )
			w[ k ] = m.origin[ k ] + q[ k ] * (double)m.scale;
		CHECK( fabs( w[ 0 ] - v.x ) < 1e-3 && fabs( w[ 1 ] - v.y ) < 1e-3 && fabs( w[ 2 ] - v.z ) < 1e-3 );
		CHECK( c == v.c );
	}
	for( int g = 0; g < m.num_groups; g++ )
	{
		for( int p = 0; p < m.groups[ g ].num_parts; p++ )
			CHECK( m.parts[ m.groups[ g ].first_part + p ].group == g );
	}
	amap::release( m );
	CHECK( m.tables == nullptr && m.num_groups == 0 );

	/* identity of the level file */
	CHECK( parse_copy( file, true, slen + 1, sdig ) == amap::Status::WrongSource );
	CHECK( parse_copy( file, true, slen, sdig ^ 1 ) == amap::Status::WrongSource );
	CHECK( parse_copy( file, false, 0, 0 ) == amap::Status::Ok );

	/* every truncation (bounded steps for the big fixture) */
	size_t step = file.size() > 100000 ? 997 : 1;
	for( size_t cut = 0; cut < file.size(); cut += step )
	{
		std::vector<unsigned char> t( file.begin(), file.begin() + cut );
		amap::Status ts = parse_copy( t, true, slen, sdig );
		CHECK( ts != amap::Status::Ok );
	}

	/* single-field corruptions */
	unsigned boff = get_u32( file, 56 );
	unsigned goff = get_u32( file, 44 );
	unsigned poff = get_u32( file, 48 );
	unsigned loff = get_u32( file, 52 );
	{
		std::vector<unsigned char> d = file; d[ 0 ] = 'X';
		CHECK( parse_copy( d, true, slen, sdig ) == amap::Status::BadMagic );
	}
	{
		std::vector<unsigned char> d = file; put_u16( d, 4, 99 );
		CHECK( parse_copy( d, true, slen, sdig ) == amap::Status::BadVersion );
	}
	{
		std::vector<unsigned char> d = file; put_u32( d, 8, (unsigned)d.size() + 4 );
		CHECK( parse_copy( d, true, slen, sdig ) == amap::Status::BadLength );
	}
	{
		std::vector<unsigned char> d = file; put_u32( d, 56, (unsigned)d.size() );
		CHECK( parse_copy( d, true, slen, sdig ) == amap::Status::BadTable );
	}
	{
		/* MEDIUM major prefix below FAR */
		std::vector<unsigned char> d = file;
		put_u32( d, boff + 20, get_u32( d, boff + 24 ) + 2 );
		CHECK( parse_copy( d, true, slen, sdig ) == amap::Status::BadBatch );
	}
	{
		/* the first fill index past the batch's vertices */
		std::vector<unsigned char> d = file;
		unsigned fo = get_u32( d, boff + 8 ), vc = get_u32( d, boff + 4 );
		if( vc < 65536 )
		{
			put_u16( d, fo, vc );
			CHECK( parse_copy( d, true, slen, sdig ) == amap::Status::BadIndex );
		}
	}
	if( np > 0 )
	{
		std::vector<unsigned char> d = file;
		put_u32( d, poff + 8, 0x7FFFFFF0u );	/* fill_count of part 0 */
		CHECK( parse_copy( d, true, slen, sdig ) == amap::Status::BadPart );
	}
	if( nl > 0 )
	{
		std::vector<unsigned char> d = file;
		put_u16( d, loff + 4, (unsigned)ng );	/* dest of link 0 */
		CHECK( parse_copy( d, true, slen, sdig ) == amap::Status::BadLink );
	}
	{
		std::vector<unsigned char> d = file;
		put_u16( d, goff + 14, (unsigned)np + 1 );	/* num_parts of group 0 */
		CHECK( parse_copy( d, true, slen, sdig ) == amap::Status::BadGroup );
	}
	printf( "  %s: %d groups, %d batches, %zu bytes\n", name.c_str(), ng, nb, file.size() );
}

int main( int argc, char **argv )
{
	std::string dir = argc > 1 ? argv[ 1 ] : "amap_fixtures";
	test_fixture( dir, "doorway" );
	test_fixture( dir, "big" );
	if( failures )
	{
		printf( "test_amap_format: %d FAILED\n", failures );
		return 1;
	}
	printf( "test_amap_format: all passed\n" );
	return 0;
}
