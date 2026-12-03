/* amap_format.cpp -- reads and validates an automap companion (.amap)
 *
 * See amap_format.h. Every check is done before the tables are handed out;
 * a file that fails any of them is rejected whole and nothing stays
 * allocated. Ranges are computed in 64 bits so a hostile offset or count
 * cannot wrap past the end of the buffer.
 */

#include "automap/amap_format.h"

#include <stdlib.h>
#include <string.h>

#include "util/file_reader.h"

namespace amap {

namespace {

/* [off, off + count * size) lies inside a buffer of len bytes. */
bool in_range( u_int64_t off, u_int64_t count, u_int64_t size, u_int64_t len )
{
	return off <= len && count * size <= len - off;
}

bool table_ok( u_int32_t off, u_int32_t count, u_int32_t size, u_int64_t len )
{
	return ( off % 4 ) == 0 && off >= HEADER_SIZE && in_range( off, count, size, len );
}

/* Is the float a finite number below a sane magnitude? (NaN fails both.) */
bool finite_below( float v, float limit )
{
	return v < limit && v > -limit;
}

size_t align4( size_t n )
{
	return ( n + 3 ) & ~(size_t)3;
}

/* Every u16 index in [first, first + count) of the list at offset is below
 * limit. */
bool indices_below( const unsigned char *data, u_int32_t offset, u_int32_t first, u_int32_t count, u_int32_t limit )
{
	FileReader in( data + offset + (size_t)first * 2 );
	for( u_int32_t i = 0; i < count; i++ )
	{
		if( in.u16() >= limit )
			return false;
	}
	return true;
}

Status read_batch( const unsigned char *data, u_int64_t len, u_int32_t off, Batch &b )
{
	FileReader in( data + off );
	b.vertex_offset = in.u32();
	b.vertex_count = in.u32();
	b.fill_offset = in.u32();
	b.fill_count = in.u32();
	b.edge_offset = in.u32();
	for( int l = 0; l < NUM_LODS; l++ )
		b.major[ l ] = in.u32();
	b.minor_first = in.u32();
	for( int l = 0; l < NUM_LODS; l++ )
		b.minor[ l ] = in.u32();
	b.edge_count = in.u32();

	if( b.vertex_count == 0 || b.vertex_count > MAX_BATCH_VERTS )
		return Status::BadBatch;
	if( ( b.vertex_offset % 4 ) != 0 || ( b.fill_offset % 4 ) != 0 || ( b.edge_offset % 4 ) != 0 )
		return Status::BadBatch;
	if( !in_range( b.vertex_offset, b.vertex_count, VERTEX_SIZE, len ) ||
		!in_range( b.fill_offset, b.fill_count, 2, len ) ||
		!in_range( b.edge_offset, b.edge_count, 2, len ) )
		return Status::BadBatch;
	if( ( b.fill_count % 3 ) != 0 || ( b.edge_count % 2 ) != 0 )
		return Status::BadBatch;
	if( !( b.major[ LOD_FAR ] <= b.major[ LOD_MEDIUM ] && b.major[ LOD_MEDIUM ] <= b.major[ LOD_CLOSE ] &&
		   b.major[ LOD_CLOSE ] <= b.minor_first && b.minor_first <= b.edge_count ) )
		return Status::BadBatch;
	if( !( b.minor[ LOD_FAR ] <= b.minor[ LOD_MEDIUM ] && b.minor[ LOD_MEDIUM ] <= b.minor[ LOD_CLOSE ] &&
		   (u_int64_t)b.minor_first + b.minor[ LOD_CLOSE ] <= b.edge_count ) )
		return Status::BadBatch;
	for( int l = 0; l < NUM_LODS; l++ )
	{
		if( ( b.major[ l ] % 2 ) != 0 || ( b.minor[ l ] % 2 ) != 0 )
			return Status::BadBatch;
	}
	if( ( b.minor_first % 2 ) != 0 )
		return Status::BadBatch;
	if( !indices_below( data, b.fill_offset, 0, b.fill_count, b.vertex_count ) ||
		!indices_below( data, b.edge_offset, 0, b.edge_count, b.vertex_count ) )
		return Status::BadIndex;
	return Status::Ok;
}

} // namespace

u_int32_t fnv1a( const void *data, size_t size, u_int32_t h )
{
	const unsigned char *p = static_cast<const unsigned char *>( data );
	for( size_t i = 0; i < size; i++ )
	{
		h ^= p[ i ];
		h *= 0x01000193u;
	}
	return h;
}

void release( Map &m )
{
	free( m.tables );
	m = Map();
}

Status parse( const unsigned char *data, size_t length, bool check_source,
			  u_int32_t source_length, u_int32_t source_digest, Map &out )
{
	out = Map();
	if( !data || length < HEADER_SIZE )
		return Status::TooShort;

	FileReader in( data );
	char magic[ 4 ];
	in.bytes( magic, sizeof( magic ) );
	if( memcmp( magic, "AMAP", 4 ) != 0 )
		return Status::BadMagic;
	if( in.u16() != VERSION )
		return Status::BadVersion;
	if( in.u16() != HEADER_SIZE )
		return Status::BadHeader;
	if( in.u32() != length )
		return Status::BadLength;
	u_int32_t src_len = in.u32();
	u_int32_t src_digest = in.u32();
	if( check_source && ( src_len != source_length || src_digest != source_digest ) )
		return Status::WrongSource;

	Map m;
	m.data = data;
	m.length = length;
	m.source_length = src_len;
	m.source_digest = src_digest;
	for( int k = 0; k < 3; k++ )
		m.origin[ k ] = in.f32();
	m.scale = in.f32();
	m.num_groups = in.u16();
	m.num_batches = in.u16();
	m.num_parts = in.u16();
	m.num_links = in.u16();
	u_int32_t groups_off = in.u32();
	u_int32_t parts_off = in.u32();
	u_int32_t links_off = in.u32();
	u_int32_t batches_off = in.u32();
	m.lod_upp_medium = in.u16() * ( 1.0F / 16.0F );
	m.lod_upp_far = in.u16() * ( 1.0F / 16.0F );

	for( int k = 0; k < 3; k++ )
	{
		if( !finite_below( m.origin[ k ], 1.0e7F ) )
			return Status::BadHeader;
	}
	if( !( m.scale > 0.0F ) || !finite_below( m.scale, 1.0e4F ) )
		return Status::BadHeader;
	if( m.num_groups == 0 || m.num_groups > MAX_GROUPS || m.num_batches == 0 )
		return Status::BadHeader;
	if( !( m.lod_upp_medium <= m.lod_upp_far ) )
		return Status::BadHeader;
	if( !table_ok( groups_off, m.num_groups, GROUP_SIZE, length ) ||
		!table_ok( parts_off, m.num_parts, PART_SIZE, length ) ||
		!table_ok( links_off, m.num_links, LINK_SIZE, length ) ||
		!table_ok( batches_off, m.num_batches, BATCH_SIZE, length ) )
		return Status::BadTable;

	/* One block for the four tables, widest member first. */
	size_t batch_bytes = align4( sizeof( Batch ) * m.num_batches );
	size_t part_bytes = align4( sizeof( Part ) * m.num_parts );
	size_t link_bytes = align4( sizeof( Link ) * m.num_links );
	size_t group_bytes = align4( sizeof( Group ) * m.num_groups );
	unsigned char *block = (unsigned char *)malloc( batch_bytes + part_bytes + link_bytes + group_bytes );
	if( !block )
		return Status::NoMemory;
	m.tables = block;
	m.batches = (Batch *)block;
	m.parts = (Part *)( block + batch_bytes );
	m.links = (Link *)( block + batch_bytes + part_bytes );
	m.groups = (Group *)( block + batch_bytes + part_bytes + link_bytes );

	Status st = Status::Ok;
	for( u_int32_t i = 0; i < m.num_batches && st == Status::Ok; i++ )
		st = read_batch( data, length, batches_off + i * BATCH_SIZE, m.batches[ i ] );

	for( u_int32_t i = 0; i < m.num_parts && st == Status::Ok; i++ )
	{
		FileReader pin( data + parts_off + i * PART_SIZE );
		Part &p = m.parts[ i ];
		p.batch = pin.u16();
		p.group = pin.u16();
		p.fill_first = pin.u32();
		p.fill_count = pin.u32();
		if( p.batch >= m.num_batches || p.group >= m.num_groups ||
			( p.fill_first % 3 ) != 0 || ( p.fill_count % 3 ) != 0 ||
			(u_int64_t)p.fill_first + p.fill_count > m.batches[ p.batch ].fill_count )
			st = Status::BadPart;
	}

	for( u_int32_t i = 0; i < m.num_links && st == Status::Ok; i++ )
	{
		FileReader lin( data + links_off + i * LINK_SIZE );
		Link &l = m.links[ i ];
		l.group = lin.u16();
		l.portal = lin.u16();
		l.dest = lin.u16();
		l.flags = lin.u16();
		if( l.group >= m.num_groups || l.dest >= m.num_groups || l.portal >= MAX_PORTALS )
			st = Status::BadLink;
	}

	for( u_int32_t i = 0; i < m.num_groups && st == Status::Ok; i++ )
	{
		FileReader gin( data + groups_off + i * GROUP_SIZE );
		Group &g = m.groups[ i ];
		for( int k = 0; k < 3; k++ )
			g.min[ k ] = gin.i16();
		for( int k = 0; k < 3; k++ )
			g.max[ k ] = gin.i16();
		g.first_part = gin.u16();
		g.num_parts = gin.u16();
		g.first_link = gin.u16();
		g.num_links = gin.u16();
		g.colour = gin.u8();
		g.flags = gin.u8();
		if( (u_int32_t)g.first_part + g.num_parts > m.num_parts ||
			(u_int32_t)g.first_link + g.num_links > m.num_links )
			st = Status::BadGroup;
		for( int k = 0; k < 3 && st == Status::Ok; k++ )
		{
			if( g.min[ k ] > g.max[ k ] )
				st = Status::BadGroup;
		}
		for( u_int32_t p = 0; p < g.num_parts && st == Status::Ok; p++ )
		{
			if( m.parts[ g.first_part + p ].group != i )
				st = Status::BadGroup;
		}
	}

	if( st != Status::Ok )
	{
		free( block );
		return st;
	}
	out = m;
	return Status::Ok;
}

const char *status_text( Status s )
{
	switch( s )
	{
	case Status::Ok:			return "ok";
	case Status::TooShort:		return "file too short";
	case Status::BadMagic:		return "not an automap file";
	case Status::BadVersion:	return "unsupported version";
	case Status::BadLength:		return "length mismatch";
	case Status::WrongSource:	return "built from another level file";
	case Status::BadHeader:		return "bad header";
	case Status::BadTable:		return "table out of range";
	case Status::BadBatch:		return "bad batch";
	case Status::BadIndex:		return "index out of range";
	case Status::BadPart:		return "bad part";
	case Status::BadLink:		return "bad link";
	case Status::BadGroup:		return "bad group";
	case Status::NoMemory:		return "out of memory";
	}
	return "unknown";
}

} // namespace amap
