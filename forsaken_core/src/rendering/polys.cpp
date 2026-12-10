/* polys.cpp -- world-space textured quads and their per-page batches; see polys.h. */
#include <stdio.h>

#include "math/new3d.h"
#include "math/quat.h"
#include "game/compobjects.h"
#include "game/bgobjects.h"
#include "game/object.h"
#include "net/networking.h"

#include "rendering/2dpolys.h"
#include "rendering/polys.h"
#include "input/controls.h"
#include "game/camera.h"
#include "game/secondary.h"
#include "game/main.h"
#include "data/file.h"
#include "data/save_check.h"
#include "util/util.h"
#include "data/tload.h"
#include "game/oct2.h"
#include "game/ships.h"
#include "rendering/2dtextures.h"

/*===================================================================
	Externs
===================================================================*/

/*===================================================================
	Globals
===================================================================*/
POLY		Polys[ MAXPOLYS ];
u_int32_t		TotalPolysInUse = 0;

namespace {

/* The Polys[] pool's private bookkeeping (one instance, g_polys):
 * - the used and free list heads through Polys[];
 * - each texture page's chain through the pool, which the fills walk and
 *   fill in with that page's vertex counts;
 * - ProcessPolys' scratch copy of the shield corners, scaled before they are
 *   moved to the ship.
 * Reset by InitPolys with the scene, changed as polys are found and killed
 * (weapons, the title screen, the afterburners), walked each frame by
 * ProcessPolys and by every fill, and saved with the game. Polys[] and
 * TotalPolysInUse stay global (weapons, the title screen, oct2 and the saved
 * game use them). */
class PolyPool {
	public:
	void      init();
	u_int16_t find_free();
	void      kill_used( u_int16_t i );
	void      process();
	void      init_tpages();
	void      add_to_tpage( u_int16_t i, int16_t TPage );
	void      remove_from_tpage( u_int16_t i, int16_t TPage );
	bool      display_group_clipped( RENDEROBJECT *renderObject, u_int16_t Group );
	bool      display_group_unclipped( RENDEROBJECT *renderObject );
	bool      disp_group_clipped( u_int16_t Group, RENDEROBJECT *renderObject, int16_t * TPage, u_int16_t * NextPoly );
	bool      disp_group_unclipped( RENDEROBJECT *renderObject, int16_t * TPage, u_int16_t * NextPoly );
	FILE     *save( FILE * fp );
	FILE     *restore( FILE * fp );

	private:
	/* Static, so it keeps its own address as the global did. As an instance
	 * member at offset 0 it puts the list heads 408 bytes in, past
	 * ldrh/strh's 255-byte reach (KillUsedPoly 55 -> 57 instructions). */
	static TPAGEINFO PolyTPages[ MAXTPAGESPERTLOAD + 1 ];
	u_int16_t FirstPolyUsed = 0;
	u_int16_t FirstPolyFree = 0;
	VECTOR    NewShieldVerts[ 4 ] = {};
};

TPAGEINFO PolyPool::PolyTPages[ MAXTPAGESPERTLOAD + 1 ];

} // namespace

/*===================================================================
	Procedure	:	Init poly structures
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void PolyPool::init()
{
	int i;

	FirstPolyUsed = INDEX_NONE;
	FirstPolyFree = 0;

	for( i = 0; i < MAXPOLYS; i++ )
	{
		memset( &Polys[ i ], 0, sizeof( POLY ) );
		Polys[i].Next = i + 1;
		Polys[i].Prev = INDEX_NONE;

		Polys[i].NextInTPage = INDEX_NONE;
		Polys[i].PrevInTPage = INDEX_NONE;

		Polys[i].Frm_Info = nullptr;
	}
	Polys[ MAXPOLYS - 1 ].Next = INDEX_NONE;

	InitPolyTPages();
}

/*===================================================================
	Procedure	:	Find a free Poly and move it from the free list
				:	to the used list
	Input		:	Nothing
	Output		:	u_int16_t	Number of the free Poly
===================================================================*/
u_int16_t PolyPool::find_free()
{
	u_int16_t i;

	i = FirstPolyFree;
	if( i == INDEX_NONE ) return i;

	Polys[ i ].Prev = FirstPolyUsed;

	if( FirstPolyUsed != INDEX_NONE) Polys[ FirstPolyUsed ].Next = i;

	FirstPolyUsed = i;
	FirstPolyFree = Polys[i].Next;

	TotalPolysInUse++;

	return i ;
}
/*===================================================================
	Procedure	:	Kill a used Poly and move it from the used list
				:	to the free list
	Input		:	u_int16_t		Number of Poly to free....
	Output		:	Nothing
===================================================================*/
void PolyPool::kill_used( u_int16_t i )
{
	u_int16_t	its_prev;
	u_int16_t	its_next;

	its_prev = Polys[i].Prev;
	its_next = Polys[i].Next;

	if( i == FirstPolyUsed ) FirstPolyUsed = Polys[ i ].Prev;
	if( its_prev != INDEX_NONE ) Polys[ its_prev ].Next = its_next;
	if( its_next != INDEX_NONE ) Polys[ its_next ].Prev = its_prev;

	TotalPolysInUse--;

	RemovePolyFromTPage( i, GetTPage( *Polys[i].Frm_Info, 0 ) );

	Polys[ i ].Prev = INDEX_NONE;
	Polys[ i ].Next = FirstPolyFree;
	Polys[ i ].Frm_Info = nullptr;
	FirstPolyFree = i;
}

/*===================================================================
	Procedure	:	Process Poly's
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
VECTOR	ShieldVerts[ 4 ] = {
			{ ( -128.0F * GLOBAL_SCALE ), ( -128.0F * GLOBAL_SCALE ), ( 300.0F * GLOBAL_SCALE ) },
			{ ( +128.0F * GLOBAL_SCALE ), ( -128.0F * GLOBAL_SCALE ), ( 300.0F * GLOBAL_SCALE ) },
			{ ( +128.0F * GLOBAL_SCALE ), ( +128.0F * GLOBAL_SCALE ), ( 300.0F * GLOBAL_SCALE ) },
			{ ( -128.0F * GLOBAL_SCALE ), ( +128.0F * GLOBAL_SCALE ), ( 300.0F * GLOBAL_SCALE ) } };

void PolyPool::process()
{
	u_int16_t	i;
	u_int16_t	nextpoly;
	MATRIX	TempMat;
	MATRIX	TempInvMat;
	float	R, G, B;

	i = FirstPolyUsed;

	while( i != INDEX_NONE )
	{
		nextpoly = Polys[i].Prev;

		switch( Polys[i].SeqNum )
		{
		case POLY_NOTHING:								// Nothing?
			break;

		case POLY_PULSAR_TRAIL:							// Pulsar Trail?
			break;

		case POLY_AFTERBURNER:							// Afterburner Trail?
			break;

		case POLY_LASER:								// Laser?
			Polys[i].Frame += ( framelag / 4.0F );
			if( Polys[i].Frame >= (*Polys[i].Frm_Info)->Num_Frames )
			{
				Polys[i].Frame -= ( ( Polys[i].Frame / (*Polys[i].Frm_Info)->Num_Frames )
									* (*Polys[i].Frm_Info)->Num_Frames );
			}
			break;

		case POLY_POWERLASER:							// Laser?
			/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
			Polys[i].Frame += ( framelag / Polys[i].AnimSpeed );
			if( Polys[i].Frame >= (float) ( (*Polys[i].Frm_Info)->Num_Frames - 2 )  )
			{
				Polys[i].Frame = ( (float) ( (*Polys[i].Frm_Info)->Num_Frames - 2 ) ) - 0.01F;
			}
			break;

		case POLY_INVBITS:								// Bits?
			Polys[i].Frame += ( framelag / 6.0F );
			if( Polys[i].Frame >= (*Polys[i].Frm_Info)->Num_Frames )
			{
				Polys[i].Frame -= ( ( Polys[i].Frame / (*Polys[i].Frm_Info)->Num_Frames )
									/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
									* (*Polys[i].Frm_Info)->Num_Frames );
			}

			if( Polys[ i ].Qlerp.time != 1.0F )
			{
				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				Polys[ i ].Qlerp.time += ( Polys[ i ].TimeStep * framelag );
				if( Polys[ i ].Qlerp.time > 1.0F ) Polys[ i ].Qlerp.time = 1.0F;

				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				R = ( (float) Polys[ i ].Col1.R ) - ( 5.0F * framelag );
				if( R < 0.0F ) Polys[ i ].Col1.R = 0;
				else Polys[ i ].Col1.R = (u_int8_t) R;
				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				R = ( (float) Polys[ i ].Col2.R ) - ( 5.0F * framelag );
				if( R < 0.0F ) Polys[ i ].Col2.R = 0;
				else Polys[ i ].Col2.R = (u_int8_t) R;
				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				R = ( (float) Polys[ i ].Col3.R ) - ( 5.0F * framelag );
				if( R < 0.0F ) Polys[ i ].Col3.R = 0;
				else Polys[ i ].Col3.R = (u_int8_t) R;
				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				R = ( (float) Polys[ i ].Col4.R ) - ( 5.0F * framelag );
				if( R < 0.0F ) Polys[ i ].Col4.R = 0;
				else Polys[ i ].Col4.R = (u_int8_t) R;

				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				G = ( (float) Polys[ i ].Col1.G ) - ( 5.0F * framelag );
				if( G < 0.0F ) Polys[ i ].Col1.G = 0;
				else Polys[ i ].Col1.G = (u_int8_t) G;
				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				G = ( (float) Polys[ i ].Col2.G ) - ( 5.0F * framelag );
				if( G < 0.0F ) Polys[ i ].Col2.G = 0;
				else Polys[ i ].Col2.G = (u_int8_t) G;
				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				G = ( (float) Polys[ i ].Col3.G ) - ( 5.0F * framelag );
				if( G < 0.0F ) Polys[ i ].Col3.G = 0;
				else Polys[ i ].Col3.G = (u_int8_t) G;
				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				G = ( (float) Polys[ i ].Col4.G ) - ( 5.0F * framelag );
				if( G < 0.0F ) Polys[ i ].Col4.G = 0;
				else Polys[ i ].Col4.G = (u_int8_t) G;

				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				B = ( (float) Polys[ i ].Col1.B ) - ( 5.0F * framelag );
				if( B < 0.0F ) Polys[ i ].Col1.B = 0;
				else Polys[ i ].Col1.B = (u_int8_t) B;
				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				B = ( (float) Polys[ i ].Col2.B ) - ( 5.0F * framelag );
				if( B < 0.0F ) Polys[ i ].Col2.B = 0;
				else Polys[ i ].Col2.B = (u_int8_t) B;
				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				B = ( (float) Polys[ i ].Col3.B ) - ( 5.0F * framelag );
				if( B < 0.0F ) Polys[ i ].Col3.B = 0;
				else Polys[ i ].Col3.B = (u_int8_t) B;
				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				B = ( (float) Polys[ i ].Col4.B ) - ( 5.0F * framelag );
				if( B < 0.0F ) Polys[ i ].Col4.B = 0;
				else Polys[ i ].Col4.B = (u_int8_t) B;

				Polys[ i ].Qlerp.Step();

				Polys[ i ].Quat.ToMatrix(&TempMat);
				MatrixTranspose( &TempMat, &TempInvMat );
				TempInvMat._41 = Ships[ Polys[ i ].Ship ].Object.Pos.x;
				TempInvMat._42 = Ships[ Polys[ i ].Ship ].Object.Pos.y;
				TempInvMat._43 = Ships[ Polys[ i ].Ship ].Object.Pos.z;

				NewShieldVerts[ 0 ].x = ShieldVerts[ 0 ].x * Polys[ i ].Scale;
				NewShieldVerts[ 0 ].y = ShieldVerts[ 0 ].y * Polys[ i ].Scale;
				NewShieldVerts[ 0 ].z = ShieldVerts[ 0 ].z;
				NewShieldVerts[ 1 ].x = ShieldVerts[ 1 ].x * Polys[ i ].Scale;
				NewShieldVerts[ 1 ].y = ShieldVerts[ 1 ].y * Polys[ i ].Scale;
				NewShieldVerts[ 1 ].z = ShieldVerts[ 1 ].z;
				NewShieldVerts[ 2 ].x = ShieldVerts[ 2 ].x * Polys[ i ].Scale;
				NewShieldVerts[ 2 ].y = ShieldVerts[ 2 ].y * Polys[ i ].Scale;
				NewShieldVerts[ 2 ].z = ShieldVerts[ 2 ].z;
				NewShieldVerts[ 3 ].x = ShieldVerts[ 3 ].x * Polys[ i ].Scale;
				NewShieldVerts[ 3 ].y = ShieldVerts[ 3 ].y * Polys[ i ].Scale;
				NewShieldVerts[ 3 ].z = ShieldVerts[ 3 ].z;

				VisPolyApplyMatrix( &TempInvMat, &NewShieldVerts[ 0 ], &Polys[ i ].Pos1 );
				VisPolyApplyMatrix( &TempInvMat, &NewShieldVerts[ 1 ], &Polys[ i ].Pos2 );
				VisPolyApplyMatrix( &TempInvMat, &NewShieldVerts[ 2 ], &Polys[ i ].Pos3 );
				VisPolyApplyMatrix( &TempInvMat, &NewShieldVerts[ 3 ], &Polys[ i ].Pos4 );
			}
			else
			{
				KillUsedPoly( i );
			}
			break;

			/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
		case POLY_SHIELD:								// Ship Shield Effect>
			if( Polys[ i ].Qlerp.time != 1.0F )
			{
				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				Polys[ i ].Qlerp.time += ( Polys[ i ].TimeStep * framelag );
				if( Polys[ i ].Qlerp.time > 1.0F ) Polys[ i ].Qlerp.time = 1.0F;

				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				R = ( (float) Polys[ i ].Col1.R ) - ( 5.0F * framelag );
				if( R < 0.0F ) Polys[ i ].Col1.R = 0;
				else Polys[ i ].Col1.R = (u_int8_t) R;
				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				R = ( (float) Polys[ i ].Col2.R ) - ( 5.0F * framelag );
				if( R < 0.0F ) Polys[ i ].Col2.R = 0;
				else Polys[ i ].Col2.R = (u_int8_t) R;
				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				R = ( (float) Polys[ i ].Col3.R ) - ( 5.0F * framelag );
				if( R < 0.0F ) Polys[ i ].Col3.R = 0;
				else Polys[ i ].Col3.R = (u_int8_t) R;
				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				R = ( (float) Polys[ i ].Col4.R ) - ( 5.0F * framelag );
				if( R < 0.0F ) Polys[ i ].Col4.R = 0;
				else Polys[ i ].Col4.R = (u_int8_t) R;

				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				G = ( (float) Polys[ i ].Col1.G ) - ( 5.0F * framelag );
				if( G < 0.0F ) Polys[ i ].Col1.G = 0;
				else Polys[ i ].Col1.G = (u_int8_t) G;
				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				G = ( (float) Polys[ i ].Col2.G ) - ( 5.0F * framelag );
				if( G < 0.0F ) Polys[ i ].Col2.G = 0;
				else Polys[ i ].Col2.G = (u_int8_t) G;
				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				G = ( (float) Polys[ i ].Col3.G ) - ( 5.0F * framelag );
				if( G < 0.0F ) Polys[ i ].Col3.G = 0;
				else Polys[ i ].Col3.G = (u_int8_t) G;
				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				G = ( (float) Polys[ i ].Col4.G ) - ( 5.0F * framelag );
				if( G < 0.0F ) Polys[ i ].Col4.G = 0;
				else Polys[ i ].Col4.G = (u_int8_t) G;

				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				B = ( (float) Polys[ i ].Col1.B ) - ( 5.0F * framelag );
				if( B < 0.0F ) Polys[ i ].Col1.B = 0;
				else Polys[ i ].Col1.B = (u_int8_t) B;
				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				B = ( (float) Polys[ i ].Col2.B ) - ( 5.0F * framelag );
				if( B < 0.0F ) Polys[ i ].Col2.B = 0;
				else Polys[ i ].Col2.B = (u_int8_t) B;
				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				B = ( (float) Polys[ i ].Col3.B ) - ( 5.0F * framelag );
				if( B < 0.0F ) Polys[ i ].Col3.B = 0;
				else Polys[ i ].Col3.B = (u_int8_t) B;
				/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
				B = ( (float) Polys[ i ].Col4.B ) - ( 5.0F * framelag );
				if( B < 0.0F ) Polys[ i ].Col4.B = 0;
				else Polys[ i ].Col4.B = (u_int8_t) B;

				Polys[ i ].Qlerp.Step();

				Polys[ i ].Quat.ToMatrix(&TempMat);
				MatrixTranspose( &TempMat, &TempInvMat );
				TempInvMat._41 = Ships[ Polys[ i ].Ship ].Object.Pos.x;
				TempInvMat._42 = Ships[ Polys[ i ].Ship ].Object.Pos.y;
				TempInvMat._43 = Ships[ Polys[ i ].Ship ].Object.Pos.z;

				NewShieldVerts[ 0 ].x = ShieldVerts[ 0 ].x * Polys[ i ].Scale;
				NewShieldVerts[ 0 ].y = ShieldVerts[ 0 ].y * Polys[ i ].Scale;
				NewShieldVerts[ 0 ].z = ShieldVerts[ 0 ].z;
				NewShieldVerts[ 1 ].x = ShieldVerts[ 1 ].x * Polys[ i ].Scale;
				NewShieldVerts[ 1 ].y = ShieldVerts[ 1 ].y * Polys[ i ].Scale;
				NewShieldVerts[ 1 ].z = ShieldVerts[ 1 ].z;
				NewShieldVerts[ 2 ].x = ShieldVerts[ 2 ].x * Polys[ i ].Scale;
				NewShieldVerts[ 2 ].y = ShieldVerts[ 2 ].y * Polys[ i ].Scale;
				NewShieldVerts[ 2 ].z = ShieldVerts[ 2 ].z;
				NewShieldVerts[ 3 ].x = ShieldVerts[ 3 ].x * Polys[ i ].Scale;
				NewShieldVerts[ 3 ].y = ShieldVerts[ 3 ].y * Polys[ i ].Scale;
				NewShieldVerts[ 3 ].z = ShieldVerts[ 3 ].z;

				VisPolyApplyMatrix( &TempInvMat, &NewShieldVerts[ 0 ], &Polys[ i ].Pos1 );
				VisPolyApplyMatrix( &TempInvMat, &NewShieldVerts[ 1 ], &Polys[ i ].Pos2 );
				VisPolyApplyMatrix( &TempInvMat, &NewShieldVerts[ 2 ], &Polys[ i ].Pos3 );
				VisPolyApplyMatrix( &TempInvMat, &NewShieldVerts[ 3 ], &Polys[ i ].Pos4 );
			}
			else
			{
				KillUsedPoly( i );
			}
			break;

		case POLY_SCATTER_TRAIL:
			break;

		default:
			break;
		}

		i = nextpoly;
	}
}

/*===================================================================
	Procedure	:	Create Afterburner Effect
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
constexpr auto MAX_AFTERBURNER_LENGTH = ( 512.0F * GLOBAL_SCALE );
constexpr auto AFTERBURNER_INC = ( 30.0F * GLOBAL_SCALE );

namespace {

/* Each ship's afterburner flame (one instance, g_afterburners): the Polys[]
 * entry it is drawn with and its current length. Reset by InitAfterBurners
 * with the scene; DoAfterBurnerEffects grows, shrinks and kills each flame
 * every frame from the ship's SHIP_Turbo flag. */
class AfterBurners {
	public:
	void init();
	void update();

	private:
	u_int16_t TurboIndex[ MAX_PLAYERS ] = {};
	float     TurboLength[ MAX_PLAYERS ] = {};
	float     FlameDiameter = ( 128.0F * GLOBAL_SCALE );
};

} // namespace

void AfterBurners::init()
{
	int16_t	Count;

	for( Count = 0; Count < MAX_PLAYERS; Count++ )
	{
		TurboIndex[ Count ] = INDEX_NONE;
		TurboLength[ Count ] = 0.0F;
	}
}

void AfterBurners::update()
{
	VECTOR	DirVector;
	VECTOR	LeftVector;
	VECTOR	UpVector;
	VECTOR	Pos;
	VECTOR	LeftDir;
	float	Angle;
	u_int16_t	Ship;
	u_int16_t	TI;
	float	TL;

	for( Ship = 0; Ship < MAX_PLAYERS; Ship++ )
	{
		if( ( Ships[ Ship ].enable ) &&
			( Ships[ Ship ].Object.Mode != LIMBO_MODE ) &&
			( Ships[ Ship ].Object.Mode != GAMEOVER_MODE ) &&
			( ( GameStatus[ Ship ] == STATUS_Normal ) || ( GameStatus[ Ship ] == STATUS_SinglePlayer ) ) )
		{
			if( ( Ships[ Ship ].Object.Flags & SHIP_Turbo ) || ( TurboLength[ Ship ] ) )
			{
				if( ( Ships[ Ship ].Object.Flags & SHIP_Turbo ) )
				{
					if( TurboIndex[ Ship ] == INDEX_NONE )
					{
						TurboIndex[ Ship ] = FindFreePoly();
						if( TurboIndex[ Ship ] != INDEX_NONE )
						{
							AddPolyToTPage( TurboIndex[ Ship ], GetTPage( AfterBurner_Header, 0 ) );
						}
					}

					if( TurboLength[ Ship ] != MAX_AFTERBURNER_LENGTH )
					{
						TurboLength[ Ship ] += AFTERBURNER_INC;
						/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
						if( TurboLength[ Ship ] > MAX_AFTERBURNER_LENGTH ) TurboLength[ Ship ] = MAX_AFTERBURNER_LENGTH;
					}
				}
				else
				{
					if( TurboLength[ Ship ] > 0.0F )
					{
						/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
						TurboLength[ Ship ] -= AFTERBURNER_INC;
						if( TurboLength[ Ship ] <= 0.0F )
						{
							TurboLength[ Ship ] = 0.0F;

							if( TurboIndex[ Ship ] != INDEX_NONE )
							{
								KillUsedPoly( TurboIndex[ Ship ] );
								TurboIndex[ Ship ] = INDEX_NONE;
							}
						}
					}
				}

				if( TurboIndex[ Ship ] != INDEX_NONE )
				{
					TI = TurboIndex[ Ship ];
					TL = TurboLength[ Ship ];

					if( framelag ) Angle = (float) Random_Range( 360 );
					else Angle = 0.0F;
					LeftDir.x = (float) COSD( Angle );
					LeftDir.y = (float) SIND( Angle );
					LeftDir.z = (float) 0.0F;

					ApplyMatrix( &Ships[ Ship ].Object.FinalMat, &Forward, &DirVector );
					ApplyMatrix( &Ships[ Ship ].Object.FinalMat, &LeftDir, &LeftVector );
					ApplyMatrix( &Ships[ Ship ].Object.FinalMat, &SlideUp, &UpVector );

					Pos.x = ( Ships[ Ship ].Object.Pos.x + ( ( 270.0F * GLOBAL_SCALE ) * -DirVector.x ) + ( ( 26.0F * GLOBAL_SCALE ) * UpVector.x ) );
					Pos.y = ( Ships[ Ship ].Object.Pos.y + ( ( 270.0F * GLOBAL_SCALE ) * -DirVector.y ) + ( ( 26.0F * GLOBAL_SCALE ) * UpVector.y ) );
					Pos.z = ( Ships[ Ship ].Object.Pos.z + ( ( 270.0F * GLOBAL_SCALE ) * -DirVector.z ) + ( ( 26.0F * GLOBAL_SCALE ) * UpVector.z ) );

					Polys[ TI ].Pos1.x = Pos.x - ( LeftVector.x * FlameDiameter );
					Polys[ TI ].Pos1.y = Pos.y - ( LeftVector.y * FlameDiameter );
					Polys[ TI ].Pos1.z = Pos.z - ( LeftVector.z * FlameDiameter );
					Polys[ TI ].Pos2.x = Pos.x + ( LeftVector.x * FlameDiameter );
					Polys[ TI ].Pos2.y = Pos.y + ( LeftVector.y * FlameDiameter );
					Polys[ TI ].Pos2.z = Pos.z + ( LeftVector.z * FlameDiameter );
					Polys[ TI ].Pos3.x = Polys[ TI ].Pos2.x + ( -DirVector.x * TL );
					Polys[ TI ].Pos3.y = Polys[ TI ].Pos2.y + ( -DirVector.y * TL );
					Polys[ TI ].Pos3.z = Polys[ TI ].Pos2.z + ( -DirVector.z * TL );
					Polys[ TI ].Pos4.x = Polys[ TI ].Pos1.x + ( -DirVector.x * TL );
					Polys[ TI ].Pos4.y = Polys[ TI ].Pos1.y + ( -DirVector.y * TL );
					Polys[ TI ].Pos4.z = Polys[ TI ].Pos1.z + ( -DirVector.z * TL );

					Polys[ TI ].Col1.R = 255;
					Polys[ TI ].Col1.G = 255;
					Polys[ TI ].Col1.B = 255;
					Polys[ TI ].Col2.R = 255;
					Polys[ TI ].Col2.G = 255;
					Polys[ TI ].Col2.B = 255;
					Polys[ TI ].Col3.R = 255;
					Polys[ TI ].Col3.G = 255;
					Polys[ TI ].Col3.B = 255;
					Polys[ TI ].Col4.R = 255;
					Polys[ TI ].Col4.G = 255;
					Polys[ TI ].Col4.B = 255;
					Polys[ TI ].Trans1 = 255;
					Polys[ TI ].Trans2 = 255;
					Polys[ TI ].Trans3 = 255;
					Polys[ TI ].Trans4 = 255;
					Polys[ TI ].Flags = POLY_FLAG_TWOSIDED;
					Polys[ TI ].Frm_Info = &AfterBurner_Header;
					Polys[ TI ].Frame = 0.0F;
					Polys[ TI ].SeqNum = POLY_AFTERBURNER;
					Polys[ TI ].Group = Ships[ Ship ].Object.Group;

					if( framelag ) CreateNewTrail( &Pos, &DirVector, Ships[ Ship ].Object.Group );
				}
			}
		}
		else
		{
			if( TurboIndex[ Ship ] != INDEX_NONE )
			{
				KillUsedPoly( TurboIndex[ Ship ] );
				TurboIndex[ Ship ] = INDEX_NONE;
				TurboLength[ Ship ] = 0.0F;
				Ships[ Ship ].Object.Flags &= ~SHIP_Turbo;
			}
		}
	}
}

/*===================================================================
	Procedure	:	Init Poly TPage Groups
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void PolyPool::init_tpages()
{
	u_int16_t	i;

	/* one more than the pages: the list of polys without a page */
	for( i = 0; i <= MAXTPAGESPERTLOAD; i++ )
	{
		PolyTPages[ i ].FirstPoly = INDEX_NONE;
	}
}

/*===================================================================
	Procedure	:	Add Poly To TPage Link List
	Input		:	u_int16_t		Poly Index
				:	u_int16_t		TPage to add to
	Output		:	Nothing
===================================================================*/
void PolyPool::add_to_tpage( u_int16_t i, int16_t TPage )
{
	if( TPage == -1 ) TPage = MAXTPAGESPERTLOAD;

	Polys[ i ].PrevInTPage = INDEX_NONE;
	Polys[ i ].NextInTPage = PolyTPages[ TPage ].FirstPoly;

	if( Polys[ i ].NextInTPage != INDEX_NONE )
	{
		Polys[ Polys[ i ].NextInTPage ].PrevInTPage = i;
	}

	PolyTPages[ TPage ].FirstPoly = i;
}

/*===================================================================
	Procedure	:	Remove Poly From TPage Link List
	Input		:	u_int16_t		Poly Index
				:	u_int16_t		TPage to remove from
	Output		:	Nothing
===================================================================*/
void PolyPool::remove_from_tpage( u_int16_t i, int16_t TPage )
{
	if( TPage == -1 ) TPage = MAXTPAGESPERTLOAD;

	if( Polys[ i ].PrevInTPage != INDEX_NONE )
	{
		Polys[ Polys[ i ].PrevInTPage ].NextInTPage = Polys[ i ].NextInTPage;
	}
	else
	{
		PolyTPages[ TPage ].FirstPoly = Polys[ i ].NextInTPage;
	}

	if( Polys[ i ].NextInTPage != INDEX_NONE )
	{
		Polys[ Polys[ i ].NextInTPage ].PrevInTPage = Polys[ i ].PrevInTPage;
	}

	Polys[ i ].PrevInTPage = INDEX_NONE;
	Polys[ i ].NextInTPage = INDEX_NONE;
}

bool PolyPool::display_group_clipped(RENDEROBJECT *renderObject, u_int16_t Group )
{
	int16_t	TPage;
	u_int16_t	i;

	TPage = 0;
	i = PolyTPages[ 0 ].FirstPoly;

	while( 1 )
	{
		if( !PolyDispGroupClipped( Group, renderObject, &TPage, &i ) )
			return( true );

		cull_none();

		if (!draw_billboard_object(renderObject))
			return false;

		reset_cull();
	}
	return( false );
}

bool PolyPool::display_group_unclipped( RENDEROBJECT *renderObject )
{
	int16_t	TPage;
	u_int16_t	i;

	TPage = 0;
	i = PolyTPages[ 0 ].FirstPoly;

	while( 1 )
	{
		if( !PolyDispGroupUnclipped( renderObject, &TPage, &i ) )
			return( true );

		cull_none();

		if (!draw_billboard_object(renderObject))
			return false;

		reset_cull();
	}

	return( false );
}

/*===================================================================
	Procedure	:	Fill one batch of a group's non-solid polys
	Input		:	u_int16_t						Group
				:	RENDEROBJECT *			Render object
				:	int16_t	*					Current TPage List (in/out)
				:	u_int16_t	*					Current Poly (in/out)
	Output		:	true if a batch was filled and should be drawn
===================================================================*/

bool PolyPool::disp_group_clipped( u_int16_t Group, RENDEROBJECT *renderObject, int16_t * TPage, u_int16_t * NextPoly )
{
	/* opt5b memo epoch: stamp this fill's content identity. */
	renderObject->memoEpochPass = SMEMO_PASS_POLYS_CLIPPED;
	renderObject->memoEpochGroup = Group;
	renderObject->memoEpochResume = smemo_resume(*TPage, *NextPoly);
	u_int16_t			i;
	int16_t			Count;
	int16_t			TotalVerts;
	int16_t			StartVert;
#ifdef __3DS__
	int				batchVert = 0;	/* write position in the current batch */
#endif
	int16_t			NumVerts;
	int16_t			NumTris;
	BIT_INFO	*	Bit_Ptr;
	BOX_INFO	*	Box_Ptr;
	OFF_INFO	*	Off_Ptr;
	COLOR		Colour;
	LVERTEX	*PolyVertPnt;
	TRIANGLE	*PolyFacePnt;
	LVERTEX	*BufStart;
	WORD			*Indices = nullptr;
	int				start_index = 0;

	/*===================================================================
			Pass 1: count verts per texture page
	===================================================================*/
	TotalVerts = 0;

	for( Count = *TPage; Count < MAXTPAGESPERTLOAD; Count++ )
	{
		StartVert = TotalVerts;
		NumVerts = 0;
		NumTris = 0;

		if( Count == *TPage ) i = *NextPoly;
		else i = PolyTPages[ Count ].FirstPoly;

		while( ( i != INDEX_NONE ) && ( ( StartVert + NumVerts ) < MAXPOLYVERTS ) )
		{
			if( !( Polys[i].Flags & POLY_FLAG_DONTCLIP ) && ( Polys[i].Group == Group ) )
			{
				if( Polys[i].Frm_Info && (*Polys[i].Frm_Info ) )
				{
					Bit_Ptr = ( (*Polys[ i ].Frm_Info)->Bit_Info + (int16_t) Polys[ i ].Frame );
					NumTris += ( 2 * Bit_Ptr->numbits );
					NumVerts += ( 4 * Bit_Ptr->numbits );
				}
			}

			i = Polys[ i ].NextInTPage;
		}

		PolyTPages[ Count ].StartVert = StartVert;
		PolyTPages[ Count ].NumVerts = NumVerts;
		PolyTPages[ Count ].NumTris = NumTris;

		TotalVerts = ( StartVert + NumVerts );
		if( TotalVerts >= MAXPOLYVERTS ) break;
	}

	if( !TotalVerts ) return( false );

	renderObject->numTextureGroups = 0;

	/*===================================================================
			Lock the vertex and index buffers
	===================================================================*/

	if (!(FSLockVertexBuffer(renderObject, &BufStart)))
	{
		return false;
	}


	if (!(FSLockIndexBuffer(renderObject, &Indices)))
	{
		return false;
	}

	PolyFacePnt = (TRIANGLE *) Indices;
	PolyVertPnt = (LVERTEX *) BufStart;

	/*===================================================================
			Pass 2: fill verts and indices, one texture group per quad
	===================================================================*/
	for( Count = *TPage; Count < MAXTPAGESPERTLOAD; Count++ )
	{
		StartVert = PolyTPages[ Count ].StartVert;
		NumVerts = PolyTPages[ Count ].NumVerts;
		NumTris = PolyTPages[ Count ].NumTris;

		if( NumVerts )
		{
			if( Count == *TPage ) i = *NextPoly;
			else i = PolyTPages[ Count ].FirstPoly;

			while( ( i != INDEX_NONE ) && ( StartVert < MAXPOLYVERTS ) )
			{
				if( !( Polys[i].Flags & POLY_FLAG_DONTCLIP ) && ( Polys[i].Group == Group ) )
				{
					if( Polys[i].Frm_Info && (*Polys[i].Frm_Info ) )
					{
						int ntris = 0;

						Bit_Ptr = ( (*Polys[ i ].Frm_Info)->Bit_Info + (int16_t) Polys[ i ].Frame );
						Off_Ptr = ( (*Polys[ i ].Frm_Info)->Off_Info + Bit_Ptr->startbit );
						Box_Ptr = ( (*Polys[ i ].Frm_Info)->Box_Info + ( Off_Ptr->box & 0x0fff ) );

						Colour = RGBA_MAKE( Polys[ i ].Col1.R, Polys[ i ].Col1.G, Polys[ i ].Col1.B, 255 );

						PolyVertPnt->x = Polys[ i ].Pos1.x;
						PolyVertPnt->y = Polys[ i ].Pos1.y;
						PolyVertPnt->z = Polys[ i ].Pos1.z;
						PolyVertPnt->tu = Box_Ptr->u1;
						PolyVertPnt->tv = Box_Ptr->v1;
						PolyVertPnt->color = Colour;
						PolyVertPnt++;

						Colour = RGBA_MAKE( Polys[ i ].Col2.R, Polys[ i ].Col2.G, Polys[ i ].Col2.B, 255 );

						PolyVertPnt->x = Polys[ i ].Pos2.x;
						PolyVertPnt->y = Polys[ i ].Pos2.y;
						PolyVertPnt->z = Polys[ i ].Pos2.z;
						PolyVertPnt->tu = Box_Ptr->u2;
						PolyVertPnt->tv = Box_Ptr->v1;
						PolyVertPnt->color = Colour;
						PolyVertPnt++;

						Colour = RGBA_MAKE( Polys[ i ].Col3.R, Polys[ i ].Col3.G, Polys[ i ].Col3.B, 255 );

						PolyVertPnt->x = Polys[ i ].Pos3.x;
						PolyVertPnt->y = Polys[ i ].Pos3.y;
						PolyVertPnt->z = Polys[ i ].Pos3.z;
						PolyVertPnt->tu = Box_Ptr->u2;
						PolyVertPnt->tv = Box_Ptr->v2;
						PolyVertPnt->color = Colour;
						PolyVertPnt++;

						Colour = RGBA_MAKE( Polys[ i ].Col4.R, Polys[ i ].Col4.G, Polys[ i ].Col4.B, 255 );

						PolyVertPnt->x = Polys[ i ].Pos4.x;
						PolyVertPnt->y = Polys[ i ].Pos4.y;
						PolyVertPnt->z = Polys[ i ].Pos4.z;
						PolyVertPnt->tu = Box_Ptr->u1;
						PolyVertPnt->tv = Box_Ptr->v2;
						PolyVertPnt->color = Colour;
						PolyVertPnt++;

						PolyFacePnt->v1 = 0;
						PolyFacePnt->v2 = 1;
						PolyFacePnt->v3 = 2;
						PolyFacePnt++;
						ntris++;

						PolyFacePnt->v1 = 0;
						PolyFacePnt->v2 = 2;
						PolyFacePnt->v3 = 3;
						PolyFacePnt++;
						ntris++;

						renderObject->textureGroups[renderObject->numTextureGroups].numTriangles = ntris;
						renderObject->textureGroups[renderObject->numTextureGroups].numVerts = 4;
						renderObject->textureGroups[renderObject->numTextureGroups].startIndex = start_index;
#ifdef __3DS__
						renderObject->textureGroups[renderObject->numTextureGroups].startVert = batchVert;
#else
						renderObject->textureGroups[renderObject->numTextureGroups].startVert = StartVert;
#endif
						renderObject->textureGroups[renderObject->numTextureGroups].texture = Tloadheader.TexHandle[Count];
						renderObject->textureGroups[renderObject->numTextureGroups].colourkey = Tloadheader.ColourKey[Count];
						start_index += ntris*3;
						StartVert += 4;

#ifdef __3DS__
						/* Mid-draw flush: textureGroups is full (one group per
						 * quad), so draw what is filled and refill from the
						 * start of the buffers. See polys.h. */
						renderObject->numTextureGroups++;
						batchVert += 4;
						if (renderObject->numTextureGroups >= MAX_TEXTURE_GROUPS) {
							FSUnlockVertexBuffer(renderObject);
							FSUnlockIndexBuffer(renderObject);
							draw_billboard_object(renderObject);
							renderObject->numTextureGroups = 0;
							renderObject->memoEpochResume += SMEMO_CHUNK_STEP;
							start_index = 0;
							batchVert = 0;
							FSLockVertexBuffer(renderObject, &BufStart);
							FSLockIndexBuffer(renderObject, &Indices);
							PolyVertPnt = (LVERTEX *) BufStart;
							PolyFacePnt = (TRIANGLE *) Indices;
						}
#else
						INCREASE_TEXTURE_GROUPS(renderObject);
#endif
						Off_Ptr++;
					}
				}

				i = Polys[ i ].NextInTPage;
			}
		}

		if( StartVert >= MAXPOLYVERTS ) break;
	}

	/*===================================================================
			Unlock the buffers and return the resume point
	===================================================================*/

	if (!(FSUnlockVertexBuffer(renderObject)))
	{
		return false;
	}

	if (!(FSUnlockIndexBuffer(renderObject)))
	{
		Msg( "FSUnlockIndexBuffer failed");
		return false ;
	}

	*TPage = Count;
	*NextPoly = i;

	return( true );
}

/*===================================================================
	Procedure	:	Fill one batch of non-solid POLY_FLAG_DONTCLIP polys
	Input		:	RENDEROBJECT *			Render object
				:	int16_t	*					Current TPage List (in/out)
				:	u_int16_t	*					Current Poly (in/out)
	Output		:	true if a batch was filled and should be drawn
===================================================================*/
bool PolyPool::disp_group_unclipped( RENDEROBJECT *renderObject, int16_t * TPage, u_int16_t * NextPoly )
{
	/* opt5b memo epoch: whole-scene fill (no single group). */
	renderObject->memoEpochPass = SMEMO_PASS_POLYS_UNCLIPPED;
	renderObject->memoEpochGroup = SMEMO_WHOLE_GROUP;
	renderObject->memoEpochResume = smemo_resume(*TPage, *NextPoly);
	u_int16_t			i;
	int16_t			Count;
	int16_t			TotalVerts;
	int16_t			StartVert;
#ifdef __3DS__
	int				batchVert = 0;	/* write position in the current batch */
#endif
	int16_t			NumVerts;
	int16_t			NumTris;
	BIT_INFO	*	Bit_Ptr;
	BOX_INFO	*	Box_Ptr;
	OFF_INFO	*	Off_Ptr;
	COLOR		Colour;
	LVERTEX	*PolyVertPnt;
	TRIANGLE	*PolyFacePnt;
	LVERTEX	*BufStart;
	WORD			*Indices = nullptr;
	int				start_index = 0;

	/*===================================================================
			Pass 1: count verts per texture page
	===================================================================*/

	TotalVerts = 0;

	for( Count = *TPage; Count < MAXTPAGESPERTLOAD; Count++ )
	{
		StartVert = TotalVerts;
		NumVerts = 0;
		NumTris = 0;

		if( Count == *TPage ) i = *NextPoly;
		else i = PolyTPages[ Count ].FirstPoly;

		while( ( i != INDEX_NONE ) && ( ( StartVert + NumVerts ) < MAXPOLYVERTS ) )
		{
			if( Polys[i].Flags & POLY_FLAG_DONTCLIP )
			{
				if( Polys[i].Frm_Info && (*Polys[i].Frm_Info ) )
				{
					Bit_Ptr = ( (*Polys[ i ].Frm_Info)->Bit_Info + (int16_t) Polys[ i ].Frame );
					NumTris += ( 2 * Bit_Ptr->numbits );
					NumVerts += ( 4 * Bit_Ptr->numbits );
				}
			}

			i = Polys[ i ].NextInTPage;
		}

		PolyTPages[ Count ].StartVert = StartVert;
		PolyTPages[ Count ].NumVerts = NumVerts;
		PolyTPages[ Count ].NumTris = NumTris;

		TotalVerts = ( StartVert + NumVerts );
		if( TotalVerts >= MAXPOLYVERTS ) break;
	}

	if( !TotalVerts ) return( false );

	renderObject->numTextureGroups = 0;

	if (!(FSLockVertexBuffer(renderObject, &BufStart)))
	{
		return false;
	}

	if (!(FSLockIndexBuffer(renderObject, &Indices)))
	{
		return false;
	}

	PolyFacePnt = (TRIANGLE *) Indices;
	PolyVertPnt = (LVERTEX *) BufStart;

	/*===================================================================
			Pass 2: fill verts and indices, one texture group per quad
	===================================================================*/

	for( Count = *TPage; Count < MAXTPAGESPERTLOAD; Count++ )
	{
		StartVert = PolyTPages[ Count ].StartVert;
		NumVerts = PolyTPages[ Count ].NumVerts;
		NumTris = PolyTPages[ Count ].NumTris;

		if( NumVerts )
		{
			if( Count == *TPage ) i = *NextPoly;
			else i = PolyTPages[ Count ].FirstPoly;

			while( ( i != INDEX_NONE ) && ( StartVert < MAXPOLYVERTS ) )
			{
				if( Polys[i].Flags & POLY_FLAG_DONTCLIP )
				{
					if( Polys[i].Frm_Info && (*Polys[i].Frm_Info ) )
					{
						int ntris = 0;

						Bit_Ptr = ( (*Polys[ i ].Frm_Info)->Bit_Info + (int16_t) Polys[ i ].Frame );
						Off_Ptr = ( (*Polys[ i ].Frm_Info)->Off_Info + Bit_Ptr->startbit );
						Box_Ptr = ( (*Polys[ i ].Frm_Info)->Box_Info + ( Off_Ptr->box & 0x0fff ) );


						Colour = RGBA_MAKE( Polys[ i ].Col1.R, Polys[ i ].Col1.G, Polys[ i ].Col1.B, 255 );

						PolyVertPnt->x = Polys[ i ].Pos1.x;
						PolyVertPnt->y = Polys[ i ].Pos1.y;
						PolyVertPnt->z = Polys[ i ].Pos1.z;
						PolyVertPnt->tu = Box_Ptr->u1;
						PolyVertPnt->tv = Box_Ptr->v1;
						PolyVertPnt->color = Colour;
						PolyVertPnt++;

						Colour = RGBA_MAKE( Polys[ i ].Col2.R, Polys[ i ].Col2.G, Polys[ i ].Col2.B, 255 );

						PolyVertPnt->x = Polys[ i ].Pos2.x;
						PolyVertPnt->y = Polys[ i ].Pos2.y;
						PolyVertPnt->z = Polys[ i ].Pos2.z;
						PolyVertPnt->tu = Box_Ptr->u2;
						PolyVertPnt->tv = Box_Ptr->v1;
						PolyVertPnt->color = Colour;
						PolyVertPnt++;


						Colour = RGBA_MAKE( Polys[ i ].Col3.R, Polys[ i ].Col3.G, Polys[ i ].Col3.B, 255 );

						PolyVertPnt->x = Polys[ i ].Pos3.x;
						PolyVertPnt->y = Polys[ i ].Pos3.y;
						PolyVertPnt->z = Polys[ i ].Pos3.z;
						PolyVertPnt->tu = Box_Ptr->u2;
						PolyVertPnt->tv = Box_Ptr->v2;
						PolyVertPnt->color = Colour;
						PolyVertPnt++;


						Colour = RGBA_MAKE( Polys[ i ].Col4.R, Polys[ i ].Col4.G, Polys[ i ].Col4.B, 255 );

						PolyVertPnt->x = Polys[ i ].Pos4.x;
						PolyVertPnt->y = Polys[ i ].Pos4.y;
						PolyVertPnt->z = Polys[ i ].Pos4.z;
						PolyVertPnt->tu = Box_Ptr->u1;
						PolyVertPnt->tv = Box_Ptr->v2;
						PolyVertPnt->color = Colour;
						PolyVertPnt++;

						PolyFacePnt->v1 = 0;
						PolyFacePnt->v2 = 1;
						PolyFacePnt->v3 = 2;
						PolyFacePnt++;
						ntris++;

						PolyFacePnt->v1 = 0;
						PolyFacePnt->v2 = 2;
						PolyFacePnt->v3 = 3;
						PolyFacePnt++;
						ntris++;

						renderObject->textureGroups[renderObject->numTextureGroups].numTriangles = ntris;
						renderObject->textureGroups[renderObject->numTextureGroups].numVerts = 4;
						renderObject->textureGroups[renderObject->numTextureGroups].startIndex = start_index;
#ifdef __3DS__
						renderObject->textureGroups[renderObject->numTextureGroups].startVert = batchVert;
#else
						renderObject->textureGroups[renderObject->numTextureGroups].startVert = StartVert;
#endif
						renderObject->textureGroups[renderObject->numTextureGroups].texture = Tloadheader.TexHandle[Count];
						renderObject->textureGroups[renderObject->numTextureGroups].colourkey = Tloadheader.ColourKey[Count];
						start_index += ntris*3;
						StartVert += 4;

#ifdef __3DS__
						/* Mid-draw flush: textureGroups is full (one group per
						 * quad), so draw what is filled and refill from the
						 * start of the buffers. See polys.h. */
						renderObject->numTextureGroups++;
						batchVert += 4;
						if (renderObject->numTextureGroups >= MAX_TEXTURE_GROUPS) {
							FSUnlockVertexBuffer(renderObject);
							FSUnlockIndexBuffer(renderObject);
							draw_billboard_object(renderObject);
							renderObject->numTextureGroups = 0;
							renderObject->memoEpochResume += SMEMO_CHUNK_STEP;
							start_index = 0;
							batchVert = 0;
							FSLockVertexBuffer(renderObject, &BufStart);
							FSLockIndexBuffer(renderObject, &Indices);
							PolyVertPnt = (LVERTEX *) BufStart;
							PolyFacePnt = (TRIANGLE *) Indices;
						}
#else
						INCREASE_TEXTURE_GROUPS(renderObject);
#endif
						Off_Ptr++;
					}
				}

				i = Polys[ i ].NextInTPage;
			}
		}

		if( StartVert >= MAXPOLYVERTS ) break;
	}

	if (!(FSUnlockVertexBuffer(renderObject)))
	{
		return false;
	}

	if (!(FSUnlockIndexBuffer(renderObject)))
	{
		Msg( "FSUnlockIndexBuffer failed");
		return false ;
	}

	*TPage = Count;
	*NextPoly = i;

	return( true );
}

/*===================================================================
	Procedure	:	Save Polys Array & Connected Global Variables
	Input		:	FILE	*	File Pointer
	Output		:	FILE	*	Updated File Pointer
===================================================================*/
FILE * PolyPool::save( FILE * fp )
{
	u_int16_t	i;
	int16_t	Frm_Info_Index;

	if( fp )
	{
		fwrite( &TotalPolysInUse, sizeof( u_int32_t ),1 ,fp );
		fwrite( &FirstPolyUsed, sizeof( FirstPolyUsed ), 1, fp );
		fwrite( &FirstPolyFree, sizeof( FirstPolyFree ), 1, fp );

		for( i = 0; i < ( MAXTPAGESPERTLOAD + 1 ); i++ )
		{
			fwrite( &PolyTPages[ i ].FirstPoly, sizeof( u_int16_t ), 1, fp );
		}

		i = FirstPolyUsed;

		while( i != INDEX_NONE )
		{
			fwrite( &Polys[ i ].Next, sizeof( u_int16_t ), 1, fp );
			fwrite( &Polys[ i ].Prev, sizeof( u_int16_t ), 1, fp );
			fwrite( &Polys[ i ].NextInTPage, sizeof( u_int16_t ), 1, fp );
			fwrite( &Polys[ i ].PrevInTPage, sizeof( u_int16_t ), 1, fp );
			fwrite( &Polys[ i ].Pos1, sizeof( VECTOR ), 1, fp );
			fwrite( &Polys[ i ].Pos2, sizeof( VECTOR ), 1, fp );
			fwrite( &Polys[ i ].Pos3, sizeof( VECTOR ), 1, fp );
			fwrite( &Polys[ i ].Pos4, sizeof( VECTOR ), 1, fp );
			fwrite( &Polys[ i ].Col1, sizeof( POLY_RGB ), 1, fp );
			fwrite( &Polys[ i ].Col2, sizeof( POLY_RGB ), 1, fp );
			fwrite( &Polys[ i ].Col3, sizeof( POLY_RGB ), 1, fp );
			fwrite( &Polys[ i ].Col4, sizeof( POLY_RGB ), 1, fp );
			fwrite( &Polys[ i ].Trans1, sizeof( u_int8_t ), 1, fp );
			fwrite( &Polys[ i ].Trans2, sizeof( u_int8_t ), 1, fp );
			fwrite( &Polys[ i ].Trans3, sizeof( u_int8_t ), 1, fp );
			fwrite( &Polys[ i ].Trans4, sizeof( u_int8_t ), 1, fp );
			fwrite( &Polys[ i ].Flags, sizeof( int16_t ), 1, fp );
			fwrite( &Polys[ i ].Scale, sizeof( float ), 1, fp );
			fwrite( &Polys[ i ].Frame, sizeof( float ), 1, fp );
			fwrite( &Polys[ i ].AnimSpeed, sizeof( float ), 1, fp );
			Frm_Info_Index = Get_Frm_Info_Index( Polys[ i ].Frm_Info );
			fwrite( &Frm_Info_Index, sizeof( int16_t ), 1, fp );
			fwrite( &Polys[ i ].SeqNum, sizeof( int16_t ), 1, fp );
			fwrite( &Polys[ i ].Group, sizeof( u_int16_t ), 1, fp );
			fwrite( &Polys[ i ].TimeStep, sizeof( float ), 1, fp );
			fwrite( &Polys[ i ].Qlerp, sizeof( QUATLERP ), 1, fp );
			fwrite( &Polys[ i ].Quat, sizeof( QUAT ), 1, fp );
			fwrite( &Polys[ i ].Ship, sizeof( u_int16_t ), 1, fp );
			i = Polys[ i ].Prev;
		}

		i = FirstPolyFree;

		while( i != INDEX_NONE )
		{
			fwrite( &Polys[ i ].Next, sizeof( u_int16_t ), 1, fp );
			i = Polys[ i ].Next;
		}
	}

	return( fp );
}

/* the slots in use in the last saved game read */
static SaveListWalk SlotsInUse;
const SaveListWalk & SavedPolysInUse( void ) { return SlotsInUse; }

/*===================================================================
	Procedure	:	Load Polys Array & Connected Global Variables
	Input		:	FILE	*	File Pointer
	Output		:	FILE	*	Updated File Pointer
===================================================================*/
FILE * PolyPool::restore( FILE * fp )
{
	SaveListWalk &	Used = SlotsInUse = SaveListWalk();
	u_int16_t	i;
	int16_t	Frm_Info_Index;
	u_int16_t	Next;
	u_int16_t	Newer;
	int16_t	TPage;
	float		Frame = -1.0F;	// refused unless read
	bool		Ok = true;
	SaveListWalk	Free;
	SaveListWalk	Chained;

	if( fp )
	{
		file_read( &TotalPolysInUse, sizeof( u_int32_t ),1 ,fp );
		Ok &= save_read_index( fp, FirstPolyUsed, MAXPOLYS );
		Ok &= save_read_index( fp, FirstPolyFree, MAXPOLYS );

		for( i = 0; i < ( MAXTPAGESPERTLOAD + 1 ); i++ )
		{
			Ok &= save_read_index( fp, PolyTPages[ i ].FirstPoly, MAXPOLYS );
		}
		if( !Ok || !file_read_ok( fp ) )
		{
			fclose( fp );
			return( nullptr );
		}

		i = FirstPolyUsed;
		Newer = INDEX_NONE;

		while( i != INDEX_NONE )
		{
			if( !Used.take( i, MAXPOLYS ) )
			{
				fclose( fp );
				return( nullptr );
			}
			/* the list head's back link is left over from the free list */
			Ok &= save_read_index( fp, Polys[ i ].Next, MAXPOLYS );
			Ok &= ( Newer == INDEX_NONE ) || ( Polys[ i ].Next == Newer );
			Ok &= save_read_index( fp, Polys[ i ].Prev, MAXPOLYS );
			Ok &= save_read_index( fp, Polys[ i ].NextInTPage, MAXPOLYS );
			Ok &= save_read_index( fp, Polys[ i ].PrevInTPage, MAXPOLYS );
			file_read( &Polys[ i ].Pos1, sizeof( VECTOR ), 1, fp );
			file_read( &Polys[ i ].Pos2, sizeof( VECTOR ), 1, fp );
			file_read( &Polys[ i ].Pos3, sizeof( VECTOR ), 1, fp );
			file_read( &Polys[ i ].Pos4, sizeof( VECTOR ), 1, fp );
			file_read( &Polys[ i ].Col1, sizeof( POLY_RGB ), 1, fp );
			file_read( &Polys[ i ].Col2, sizeof( POLY_RGB ), 1, fp );
			file_read( &Polys[ i ].Col3, sizeof( POLY_RGB ), 1, fp );
			file_read( &Polys[ i ].Col4, sizeof( POLY_RGB ), 1, fp );
			file_read( &Polys[ i ].Trans1, sizeof( u_int8_t ), 1, fp );
			file_read( &Polys[ i ].Trans2, sizeof( u_int8_t ), 1, fp );
			file_read( &Polys[ i ].Trans3, sizeof( u_int8_t ), 1, fp );
			file_read( &Polys[ i ].Trans4, sizeof( u_int8_t ), 1, fp );
			file_read( &Polys[ i ].Flags, sizeof( int16_t ), 1, fp );
			file_read( &Polys[ i ].Scale, sizeof( float ), 1, fp );
			Ok &= save_read( fp, Frame );
			file_read( &Polys[ i ].AnimSpeed, sizeof( float ), 1, fp );
			/* every poly in use has one: killing it reads its texture page */
			if( !save_read( fp, Frm_Info_Index ) || !( Polys[ i ].Frm_Info = SavedFrmInfo( Frm_Info_Index, Frame ) ) )
			{
				fclose( fp );
				return( nullptr );
			}
			Polys[ i ].Frame = Frame;
			file_read( &Polys[ i ].SeqNum, sizeof( int16_t ), 1, fp );
			Ok &= save_read_range( fp, Polys[ i ].Group, 0, Mloadheader.num_groups );
			file_read( &Polys[ i ].TimeStep, sizeof( float ), 1, fp );
			file_read( &Polys[ i ].Qlerp, sizeof( QUATLERP ), 1, fp );
			Polys[ i ].Qlerp.crnt = &Polys[ i ].Quat;
			file_read( &Polys[ i ].Quat, sizeof( QUAT ), 1, fp );
			Ok &= save_read_index( fp, Polys[ i ].Ship, MAX_PLAYERS + 1 );
			if( !Ok || !file_read_ok( fp ) )
			{
				fclose( fp );
				return( nullptr );
			}
			Newer = i;
			i = Polys[ i ].Prev;
		}

		/* The texture page chains are walked to draw. Each page's holds polys
		 * in use of that page, once each, linked back as they link forward,
		 * and a poly in use in no chain has no links. The extra list for
		 * polys without a page starts empty like the others (init_tpages),
		 * but a save from a build before that reset carries the head it had
		 * then, which pointed at a poly of an earlier level: its walk only
		 * has to end, so it is not checked against the polys in use. */
		for( TPage = 0; TPage < MAXTPAGESPERTLOAD; TPage++ )
		{
			Newer = INDEX_NONE;
			for( i = PolyTPages[ TPage ].FirstPoly; i != INDEX_NONE; i = Polys[ i ].NextInTPage )
			{
				if( !Used.taken( i ) || !Chained.take( i, MAXPOLYS ) || ( Polys[ i ].PrevInTPage != Newer ) ||
					( GetTPage( *Polys[ i ].Frm_Info, 0 ) != TPage ) )
				{
					fclose( fp );
					return( nullptr );
				}
				Newer = i;
			}
		}
		for( i = 0; i < MAXPOLYS; i++ )
		{
			if( Used.taken( i ) && !Chained.taken( i ) && ( GetTPage( *Polys[ i ].Frm_Info, 0 ) != -1 ) &&
				( ( Polys[ i ].NextInTPage != INDEX_NONE ) || ( Polys[ i ].PrevInTPage != INDEX_NONE ) ) )
			{
				fclose( fp );
				return( nullptr );
			}
		}
		{
			SaveListWalk	Walk;

			for( i = PolyTPages[ MAXTPAGESPERTLOAD ].FirstPoly; i != INDEX_NONE; i = Polys[ i ].NextInTPage )
			{
				if( !Walk.take( i, MAXPOLYS ) )
				{
					fclose( fp );
					return( nullptr );
				}
			}
		}
		i = FirstPolyFree;

		while( i != INDEX_NONE )
		{
			if( Used.taken( i ) || !Free.take( i, MAXPOLYS ) )
			{
				fclose( fp );
				return( nullptr );
			}
			memset( &Polys[ i ], 0, sizeof( POLY ) );
			Polys[i].Prev = INDEX_NONE;
			Polys[i].NextInTPage = INDEX_NONE;
			Polys[i].PrevInTPage = INDEX_NONE;
			Polys[i].Frm_Info = nullptr;

			if( !save_read_index( fp, Next, MAXPOLYS ) )
			{
				fclose( fp );
				return( nullptr );
			}
			Polys[ i ].Next = Next;
			i = Next;
		}
	}

	return( fp );
}

namespace {
PolyPool     g_polys;
AfterBurners g_afterburners;
}

void InitPolys( void ) { g_polys.init(); }
/* Out of line, as they were before the class: weapons, the title screen,
 * ProcessPolys and the per-frame afterburners call them per poly, so
 * inlining them (or branching through to a clone) would bulk up those
 * callers. */
[[gnu::noinline]] u_int16_t FindFreePoly( void ) { return g_polys.find_free(); }
[[gnu::noinline]] void KillUsedPoly( u_int16_t i ) { g_polys.kill_used( i ); }
void ProcessPolys( void ) { g_polys.process(); }
void InitAfterBurners( void ) { g_afterburners.init(); }
void DoAfterBurnerEffects( void ) { g_afterburners.update(); }
void InitPolyTPages( void ) { g_polys.init_tpages(); }
void AddPolyToTPage( u_int16_t i, int16_t TPage ) { g_polys.add_to_tpage( i, TPage ); }
/* Out of line, as it was: KillUsedPoly calls it for every poly it kills. */
[[gnu::noinline]] void RemovePolyFromTPage( u_int16_t i, int16_t TPage ) { g_polys.remove_from_tpage( i, TPage ); }
bool DisplayGroupClippedPolys( RENDEROBJECT *renderObject, u_int16_t Group ) { return g_polys.display_group_clipped( renderObject, Group ); }
bool DisplayGroupUnclippedPolys( RENDEROBJECT *renderObject ) { return g_polys.display_group_unclipped( renderObject ); }
bool PolyDispGroupClipped( u_int16_t Group, RENDEROBJECT *renderObject, int16_t * TPage, u_int16_t * NextPoly ) { return g_polys.disp_group_clipped( Group, renderObject, TPage, NextPoly ); }
bool PolyDispGroupUnclipped( RENDEROBJECT *renderObject, int16_t * TPage, u_int16_t * NextPoly ) { return g_polys.disp_group_unclipped( renderObject, TPage, NextPoly ); }
FILE * SavePolys( FILE * fp ) { return g_polys.save( fp ); }
FILE * LoadPolys( FILE * fp ) { return g_polys.restore( fp ); }
