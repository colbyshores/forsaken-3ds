#pragma once

/* save_check.h -- checked reads for the saved game (loadsave.cpp)
 *
 * A save can be cut short or hold anything. The Load* routines read every
 * value that is later used as an index, a count or a list link through
 * these: it reaches the game only if the whole value was read and is in
 * range, and otherwise the destination keeps what it held and the call
 * returns false, on which the routine refuses the save. That keeps what the
 * level's teardown walks, and what outlives the restart, usable.
 *
 * SaveListWalk bounds the walk of a pool's saved lists: take() accepts each
 * slot of the pool once, so a list that loops or runs into another is
 * refused instead of followed for ever.
 */

#include "game/main.h"
#include "math/new3d.h"

#include <stdio.h>
#include <string.h>

/* One value of the file, stored only if all of it was there. */
inline bool save_read_whole( FILE * fp, void * Dst, size_t Size )
{
	unsigned char	Bytes[ 16 ];

	if( ( Size > sizeof( Bytes ) ) || ( fread( Bytes, 1, Size, fp ) != Size ) )
		return false;
	memcpy( Dst, Bytes, Size );
	return true;
}
inline bool save_read( FILE * fp, signed char & Dst ) { return save_read_whole( fp, &Dst, sizeof( Dst ) ); }
inline bool save_read( FILE * fp, unsigned char & Dst ) { return save_read_whole( fp, &Dst, sizeof( Dst ) ); }
inline bool save_read( FILE * fp, short & Dst ) { return save_read_whole( fp, &Dst, sizeof( Dst ) ); }
inline bool save_read( FILE * fp, unsigned short & Dst ) { return save_read_whole( fp, &Dst, sizeof( Dst ) ); }
inline bool save_read( FILE * fp, int & Dst ) { return save_read_whole( fp, &Dst, sizeof( Dst ) ); }
inline bool save_read( FILE * fp, unsigned int & Dst ) { return save_read_whole( fp, &Dst, sizeof( Dst ) ); }
inline bool save_read( FILE * fp, long & Dst ) { return save_read_whole( fp, &Dst, sizeof( Dst ) ); }	// int32_t on the 3DS
inline bool save_read( FILE * fp, float & Dst ) { return save_read_whole( fp, &Dst, sizeof( Dst ) ); }
inline bool save_read( FILE * fp, VECTOR & Dst ) { return save_read_whole( fp, &Dst, sizeof( Dst ) ); }

/* An integer from Low up to but not including End. */
inline bool save_read_range( FILE * fp, signed char & Dst, int Low, int End )
{
	signed char	Value;

	if( !save_read( fp, Value ) || ( Value < Low ) || ( Value >= End ) )
		return false;
	Dst = Value;
	return true;
}
inline bool save_read_range( FILE * fp, unsigned char & Dst, int Low, int End )
{
	unsigned char	Value;

	if( !save_read( fp, Value ) || ( (int) Value < Low ) || ( (int) Value >= End ) )
		return false;
	Dst = Value;
	return true;
}
inline bool save_read_range( FILE * fp, short & Dst, int Low, int End )
{
	short	Value;

	if( !save_read( fp, Value ) || ( Value < Low ) || ( Value >= End ) )
		return false;
	Dst = Value;
	return true;
}
inline bool save_read_range( FILE * fp, unsigned short & Dst, int Low, int End )
{
	unsigned short	Value;

	if( !save_read( fp, Value ) || ( (int) Value < Low ) || ( (int) Value >= End ) )
		return false;
	Dst = Value;
	return true;
}
inline bool save_read_range( FILE * fp, int & Dst, int Low, int End )
{
	int		Value;

	if( !save_read( fp, Value ) || ( Value < Low ) || ( Value >= End ) )
		return false;
	Dst = Value;
	return true;
}
inline bool save_read_range( FILE * fp, unsigned int & Dst, int Low, int End )
{
	unsigned int	Value;

	if( !save_read( fp, Value ) || ( (long long) Value < Low ) || ( (long long) Value >= End ) )
		return false;
	Dst = Value;
	return true;
}

/* A float from Low to High inclusive. A value that is not a number is
 * outside every range. */
inline bool save_read_float( FILE * fp, float & Dst, float Low, float High )
{
	float	Value;

	if( !save_read( fp, Value ) || !( ( Value >= Low ) && ( Value <= High ) ) )
		return false;
	Dst = Value;
	return true;
}

/* The farthest a position may be from the origin, and the fastest anything
 * may move. The largest level coordinate in the shipped levels is 28071
 * (azt-sp01), so this is far outside play, and it keeps MoveGroup's portal
 * walk out of reach of the values that never end it (not a number, or so
 * large that a step no longer changes it). */
constexpr float SAVE_COORD_LIMIT = 1.0e6F;

inline bool save_coord_ok( const VECTOR & Value )
{
	return ( Value.x >= -SAVE_COORD_LIMIT ) && ( Value.x <= SAVE_COORD_LIMIT ) &&
		   ( Value.y >= -SAVE_COORD_LIMIT ) && ( Value.y <= SAVE_COORD_LIMIT ) &&
		   ( Value.z >= -SAVE_COORD_LIMIT ) && ( Value.z <= SAVE_COORD_LIMIT );
}

/* A position, velocity or direction: three floats within the limit. */
inline bool save_read_coord( FILE * fp, VECTOR & Dst )
{
	VECTOR	Value;

	if( !save_read( fp, Value ) || !save_coord_ok( Value ) )
		return false;
	Dst = Value;
	return true;
}

/* A bool, saved as one byte that a damaged file can fill with anything. */
inline bool save_read_bool( FILE * fp, bool & Dst )
{
	unsigned char	Value;

	static_assert( sizeof( bool ) == 1, "a bool is saved as one byte" );
	if( !save_read( fp, Value ) )
		return false;
	Dst = ( Value != 0 );
	return true;
}

/* True for a slot of a pool of Count, or INDEX_NONE. */
inline bool save_index_ok( u_int16_t Index, int Count )
{
	return ( Index == INDEX_NONE ) || ( (int) Index < Count );
}

/* A slot of a pool of Count, or INDEX_NONE. */
inline bool save_read_index( FILE * fp, u_int16_t & Dst, int Count )
{
	u_int16_t	Index;

	if( !save_read( fp, Index ) || !save_index_ok( Index, Count ) )
		return false;
	Dst = Index;
	return true;
}

/* A pointer into a pool, saved as a u16 slot number or INDEX_NONE: Slot is
 * -1 for none. */
inline bool save_read_slot( FILE * fp, int & Slot, int Count )
{
	u_int16_t	Index;

	if( !save_read( fp, Index ) || !save_index_ok( Index, Count ) )
		return false;
	Slot = ( Index != INDEX_NONE ) ? Index : -1;
	return true;
}

/* The same saved as an int, -1 for none. */
inline bool save_read_int_slot( FILE * fp, int & Slot, int Count )
{
	int		Index;

	if( !save_read( fp, Index ) || ( Index < -1 ) || ( Index >= Count ) )
		return false;
	Slot = Index;
	return true;
}

/* The slots one walk has passed. The largest pools (polys) have this many. */
constexpr int SAVE_MAX_SLOTS = 2000;

class SaveListWalk {
	public:
	/* False if Index is not a slot of a pool of Count or was taken before. */
	bool take( int Index, int Count )
	{
		if( ( Index < 0 ) || ( Index >= Count ) || ( Index >= SAVE_MAX_SLOTS ) || Taken[ Index ] )
			return false;
		Taken[ Index ] = true;
		return true;
	}
	bool taken( int Index ) const { return ( Index >= 0 ) && ( Index < SAVE_MAX_SLOTS ) && Taken[ Index ]; }

	private:
	bool Taken[ SAVE_MAX_SLOTS ] = {};
};

/* A holder's number of a slot that it will kill: kept only if the slot is in
 * use and no holder before it has it, since a pool breaks when a free slot is
 * killed. */
inline void save_claim( u_int16_t & Ref, const SaveListWalk & InUse, SaveListWalk & Claimed, int Count )
{
	if( ( Ref != INDEX_NONE ) && ( !InUse.taken( Ref ) || !Claimed.take( Ref, Count ) ) )
		Ref = INDEX_NONE;
}

/* A pool's group chains, by slot number (-1: none). */
struct SaveChains
{
	int		Count;					// slots in the pool
	int		Groups;
	int		(*Next)( int Slot );
	int		(*Prev)( int Slot );
	int		(*Group)( int Slot );
};

/* The group chains of a pool, once its used list is restored: each starts at
 * its group's head (Heads[group], a slot or -1), holds only used slots of
 * that group, takes each once and links back as it links forward; a used
 * slot in no chain has no links. Unlinking a member of such chains cannot
 * make a loop. */
inline bool save_chains_ok( const SaveChains & Chains, const int * Heads, const SaveListWalk & Used )
{
	SaveListWalk	Chained;

	for( int g = 0; g < Chains.Groups; g++ )
	{
		int		Prev = -1;

		for( int i = Heads[ g ]; i != -1; i = Chains.Next( i ) )
		{
			if( !Used.taken( i ) || !Chained.take( i, Chains.Count ) || ( Chains.Prev( i ) != Prev ) || ( Chains.Group( i ) != g ) )
				return false;
			Prev = i;
		}
	}
	for( int i = 0; i < Chains.Count; i++ )
	{
		if( Used.taken( i ) && !Chained.taken( i ) && ( ( Chains.Next( i ) != -1 ) || ( Chains.Prev( i ) != -1 ) ) )
			return false;
	}
	return true;
}
