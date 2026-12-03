/* net_wire_manifest.cpp -- print the multiplayer wire layout
 *
 *   net_wire_manifest                 layout as this (host) compiler sees it
 *   net_wire_manifest --values FILE   the same lines with the numbers read from
 *                                     FILE: the raw .netwire section of
 *                                     net_wire_values.cpp compiled for another
 *                                     target (little-endian u32s, in the order
 *                                     of net_wire_layout.def)
 *
 * One line per record ("T size S align A") and per field ("T.f offset O size
 * S"). tests/net_wire_manifest.golden is this output from the desktop
 * build at f267f915; `make test_net_wire` diffs the host build and, with
 * devkitARM, the 3DS build against it.
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "net_wire_values.h"

int main( int argc, char ** argv )
{
	unsigned values[ NET_WIRE_COUNT ];
	const char * source = "host";

	memcpy( values, net_wire_values, sizeof( values ) );
	if( argc == 3 && !strcmp( argv[1], "--values" ) )
	{
		FILE * f = fopen( argv[2], "rb" );
		unsigned char raw[ sizeof( values ) + 1 ];
		size_t got;
		if( !f )
		{
			fprintf( stderr, "cannot open %s\n", argv[2] );
			return 2;
		}
		got = fread( raw, 1, sizeof( raw ), f );
		fclose( f );
		if( got != sizeof( values ) )
		{
			fprintf( stderr, "%s: %zu bytes, expected %zu\n", argv[2], got, sizeof( values ) );
			return 2;
		}
		for( size_t i = 0; i < NET_WIRE_COUNT; i++ )
			values[i] = raw[i*4] | ( raw[i*4+1] << 8 ) | ( raw[i*4+2] << 16 ) | ( (unsigned) raw[i*4+3] << 24 );
		source = argv[2];
	}
	else if( argc != 1 )
	{
		fprintf( stderr, "usage: %s [--values FILE]\n", argv[0] );
		return 2;
	}
	(void) source;

	size_t v = 0;
#define W_SIZE( T )			printf( "%s size %u align %u\n", #T, values[v], values[v+1] ); v += 2;
#define W_FIELD( T, f )		printf( "%s.%s offset %u size %u\n", #T, #f, values[v], values[v+1] ); v += 2;
#include "net_wire_layout.def"
#undef W_SIZE
#undef W_FIELD
	return v == NET_WIRE_COUNT ? 0 : 1;
}
