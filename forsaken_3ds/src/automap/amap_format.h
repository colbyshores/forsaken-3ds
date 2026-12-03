#pragma once

/* amap_format.h -- reads and validates an automap companion (.amap)
 *
 * tools/assets/automap_gen.py writes one .amap beside each staged level
 * .mxv: the level's room shells, doorframes and detail levels, ready to
 * draw (its docstring is the byte-level reference; the constants below
 * must match it). amap::parse checks a whole file in memory before
 * anything uses it: magic, version, the file length and the level file it
 * was built from (length and FNV-1a 32 digest), every table and data
 * range against the file size (in 64-bit arithmetic, so no offset or count
 * can wrap), every batch's index ranges and every vertex index, and the
 * group / part / link cross-references. Only then does it copy the small
 * tables (groups, parts, links, batches) into one malloc'd block; the
 * vertex and index data stay in the caller's buffer, which the 3DS then
 * copies to the memory the GPU draws from (Map::data follows it). Fields
 * are read through FileReader, never by casting the buffer.
 *
 * Nothing here depends on the platform: the host test (tests/
 * test_amap_format.cpp) runs the same code against companions the
 * generator writes.
 */

#include <stddef.h>
#include <sys/types.h>

namespace amap {

constexpr u_int16_t VERSION = 1;
constexpr u_int32_t HEADER_SIZE = 64;
constexpr u_int32_t GROUP_SIZE = 24;
constexpr u_int32_t PART_SIZE = 16;
constexpr u_int32_t LINK_SIZE = 8;
constexpr u_int32_t BATCH_SIZE = 64;
constexpr u_int32_t VERTEX_SIZE = 8;		/* i16 x, y, z, u16 colour */
constexpr u_int32_t MAX_BATCH_VERTS = 65536;	/* 16-bit indices */
constexpr int MAX_GROUPS = 128;				/* MAXGROUPS */
constexpr int MAX_PORTALS = 64;				/* MAXPORTALSPERGROUP */

constexpr int NUM_LODS = 3;
constexpr int LOD_FAR = 0;
constexpr int LOD_MEDIUM = 1;
constexpr int LOD_CLOSE = 2;

constexpr u_int8_t GROUP_HAS_GEOMETRY = 1;
constexpr u_int16_t LINK_DRAWS_RIM = 1;

struct Group {
	int16_t		min[ 3 ];		/* quantised bounds */
	int16_t		max[ 3 ];
	u_int16_t	first_part;
	u_int16_t	num_parts;
	u_int16_t	first_link;
	u_int16_t	num_links;
	u_int8_t	colour;			/* height palette coordinate, 0..255 */
	u_int8_t	flags;			/* GROUP_HAS_GEOMETRY */
};

/* One group's fill triangles inside one batch. */
struct Part {
	u_int16_t	batch;
	u_int16_t	group;
	u_int32_t	fill_first;		/* in indices */
	u_int32_t	fill_count;
};

/* One portal of a group (group-to-portal relation of the level file). */
struct Link {
	u_int16_t	group;
	u_int16_t	portal;
	u_int16_t	dest;
	u_int16_t	flags;			/* LINK_DRAWS_RIM */
};

/* One range of at most MAX_BATCH_VERTS vertices with its index lists.
 * Offsets are bytes from the start of the file; counts are indices. The
 * major and minor edge counts are prefixes: the count at a level of detail
 * includes every coarser level's edges. */
struct Batch {
	u_int32_t	vertex_offset;
	u_int32_t	vertex_count;
	u_int32_t	fill_offset;
	u_int32_t	fill_count;
	u_int32_t	edge_offset;
	u_int32_t	major[ NUM_LODS ];
	u_int32_t	minor_first;
	u_int32_t	minor[ NUM_LODS ];
	u_int32_t	edge_count;
};

enum class Status : u_int8_t {
	Ok,
	TooShort,
	BadMagic,
	BadVersion,
	BadLength,
	WrongSource,
	BadHeader,
	BadTable,
	BadBatch,
	BadIndex,
	BadPart,
	BadLink,
	BadGroup,
	NoMemory,
};

/* A parsed companion. The tables live in one malloc'd block (tables);
 * release() frees it. The data pointer is the caller's buffer. */
struct Map {
	const unsigned char *data = nullptr;
	size_t		length = 0;
	float		origin[ 3 ] = { 0.0F, 0.0F, 0.0F };
	float		scale = 1.0F;	/* world units per quantisation step */
	float		lod_upp_medium = 0.0F;	/* zoom (world units per pixel) at */
	float		lod_upp_far = 0.0F;		/* or above which MEDIUM / FAR is drawn */
	u_int32_t	source_length = 0;
	u_int32_t	source_digest = 0;
	u_int16_t	num_groups = 0;
	u_int16_t	num_batches = 0;
	u_int16_t	num_parts = 0;
	u_int16_t	num_links = 0;
	Group		*groups = nullptr;
	Part		*parts = nullptr;
	Link		*links = nullptr;
	Batch		*batches = nullptr;
	void		*tables = nullptr;
};

/* FNV-1a 32 over size bytes, continuing from h (start with FNV_START). */
constexpr u_int32_t FNV_START = 0x811C9DC5u;
u_int32_t fnv1a( const void *data, size_t size, u_int32_t h );

/* Validate data[0..length) and fill out. check_source: compare the level
 * file identity with source_length / source_digest. On any failure out is
 * left empty (nothing allocated). */
Status parse( const unsigned char *data, size_t length, bool check_source,
			  u_int32_t source_length, u_int32_t source_digest, Map &out );

/* Free the tables (the data buffer is the caller's) and empty the map. */
void release( Map &m );

const char *status_text( Status s );

} // namespace amap
