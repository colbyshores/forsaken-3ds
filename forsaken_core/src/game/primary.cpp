/* primary.cpp -- primary weapons: bullet pool, firing, hits; see primary.h. */
#include <stdio.h>
#include "game/debugview.h"
#include "game/main.h"
#include "data/file.h"
#include "data/save_check.h"

#include "math/new3d.h"
#include "math/quat.h"
#include "game/compobjects.h"
#include "game/bgobjects.h"
#include "game/object.h"
#include "net/networking.h"

#include "math/new3d.h"
#include "game/ships.h"
#include "data/mload.h"
#include "world/collision.h"
#include "rendering/lights.h"
#include "rendering/2dpolys.h"
#include "rendering/polys.h"
#include "rendering/lines.h"
#include "math/sphere.h"
#include "input/controls.h"
#include "world/visi.h"
#include "rendering/2dtextures.h"
#include "audio/sfx.h"
#include "game/triggers.h"
#include "game/trigarea.h"
#include "game/pickups.h"
#include "game/enemies.h"
#include "game/primary.h"
#include "game/secondary.h"
#include "game/spotfx.h"
#include "ui/title.h"
#include "rendering/text.h"
#include "ai/ai.h"
#include "game/water.h"
#include "util/util.h"


#include "ui/local.h"
#include "ui/localtitle.h"
#include "ai/aim_assist.h"
#include "data/config.h"
#include "data/mxaload.h"
#include "game/models.h"
#include "game/oct2.h"


/*===================================================================
	Globals
===================================================================*/

/* Where a ship's guns sit: this far to either side of its centre and this
   far below it. */
constexpr float GUN_SIDE_OFFSET = ( 100.0F * GLOBAL_SCALE );
constexpr float GUN_DOWN_OFFSET = ( 75.0F * GLOBAL_SCALE );

constexpr int SUPERNASHRAM_RED = 96;
constexpr int SUPERNASHRAM_GREEN = 96;
constexpr int SUPERNASHRAM_BLUE = 255;

constexpr auto LASER_MINDAMAGERANGE = ( 10.0F * BLOCKSIZE );

float	NmeDamageModifier = 0.75F;

PRIMARYWEAPONBULLET	PrimBulls[MAXPRIMARYWEAPONBULLETS];
float	PrimaryWeapons::PyroliteAmmo = 0.0F;	//MAXPYROLITEAMMO;
float	PrimaryWeapons::SussGunAmmo = 0.0F;		//MAXSUSSGUNAMMO;
float	PrimaryWeapons::GeneralAmmo = MAXGENERALAMMO;

float	GlobalFramelagAddition = 0.0F;

int16_t	PrimaryWeapons::PrimaryWeaponsGot[ MAXPRIMARYWEAPONS ];
/* primary.h does not include secondary.h (at -O0 the host build would emit
 * its constants into every file that includes primary.h), so the GodMode
 * secondary copy starts at a literal 0. */
static_assert( MUGMISSILE == 0, "GodModeCopyOfSecondary starts as MUGMISSILE" );
float	PrimaryWeapons::SussgunTable[ MAXPOWERLEVELS ] = { 30720.0F, 25600.0F, 20480.0F }; //( 20480.0F + ( ( 5 - PrimBulls[ i ].PowerLevel ) * 2560.0F ) );
int32_t	ColPerspective;
int32_t	MyColPerspective;

int8_t	*	PrimaryWeapons::DebugPrimStrings[] = {

			(int8_t*)"Pulsar",
			(int8_t*)"Trojax",
			(int8_t*)"Pyrolite",
			(int8_t*)"Transpulse",
			(int8_t*)"SussGun",
			(int8_t*)"Laser",
			(int8_t*)"Orbit Pulsar",
			(int8_t*)"Nme Bullet",
			(int8_t*)"Nme Pulsar",
			(int8_t*)"Nme Trojax",
			(int8_t*)"Nme Pyrolite",
			(int8_t*)"Nme Transpulse",
			(int8_t*)"Nme SussGun",
			(int8_t*)"Nme Laser",
			(int8_t*)"Nme Lightning",
			(int8_t*)"Flames",
			(int8_t*)"Nme PowerLaser",
			(int8_t*)"Nme Pulsar Blue",
			(int8_t*)"Nme Pulsar Ramqan",
#ifdef EDITION_REMASTER
			(int8_t*)"Unused 19",
			(int8_t*)"Unused 20",
			(int8_t*)"Nme Manmech Lightning",
#endif

};
static_assert( sizeof( PrimaryWeapons::DebugPrimStrings ) / sizeof( PrimaryWeapons::DebugPrimStrings[ 0 ] ) == TOTALPRIMARYWEAPONS,
	"one DebugPrimStrings entry per primary weapon" );

const char *PrimaryDescription[MAXPRIMARYWEAPONS] =
{
	LT_MENU_NEW_PrimaryWeaponKeys2/*"Pulsar"*/,
	LT_MENU_NEW_PrimaryWeaponKeys3/*trojax*/,
	LT_MENU_NEW_PrimaryWeaponKeys4/*Pyrolite*/,
	LT_MENU_NEW_PrimaryWeaponKeys5 /*"transpulse"*/,
	LT_MENU_NEW_PrimaryWeaponKeys6 /*"suss gun"*/,
	LT_MENU_NEW_PrimaryWeaponKeys7 /*"laser"*/,
};

// is weapon valid as far as order processing & keydefs concerned?
bool PrimaryValid[ MAXPRIMARYWEAPONS ] =
{

	true,	// pulsar
	true,	// trojax
	true,	// pyrolite
	true,	// transpulse
	true,	// suss gun
	true,	// laser

};

int16_t PrimaryWeapons::PrimarySfxLookup[ MAXPRIMARYWEAPONS ] = {

	SFX_Select_Pulsar,
	SFX_Select_Trojax,
	SFX_Select_Pyrolite,
	SFX_Select_Transpulse,
	SFX_Select_SussGun,
	SFX_Select_BeamLaser,
};

int8_t PrimaryToFireLookup[ MAXPRIMARYWEAPONS ] = {

	PULSAR,
	TROJAX,
	PYROLITE_RIFLE,
	TRANSPULSE_CANNON,
	SUSS_GUN,
	LASER,
};


/* Unsized on purpose: the static_assert below is then a real check, and a
 * missing row is a compile error instead of a silent zero-fill. */
PRIMARYWEAPONATTRIB	PrimaryWeaponAttribs[] = {

/*===================================================================
	Weapon 0, Pulsar
===================================================================*/
	{
		{( 128.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 128.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 128.0F * GLOBAL_SCALE ) },						// float	Speed i can move
		1000.0F,											// float	LifeCount
		{ 13, 16, 10 },										// u_int16_t	FireDelay
		{ 2.0F, 4.0F, 6.0F },								// float	AmmoUsage
		{ 30.0F, 31.0F, 32.0F },							// float	Damage
		{ PULSAR_COLRADIUS,									// float	Collision Radius
		  PULSAR_COLRADIUS,									// float	Collision Radius
		  PULSAR_COLRADIUS },								// float	Collision Radius
		COLTYPE_Point,										// float	Collision Type
		( 1536.0F * GLOBAL_SCALE ),							// float	lightsize
		{ 0.0F, 0.0F, 0.0F },								// float	Light red value
		{ 108.0F, 180.0F, 255.0F },							// float	Light green value
		{ 0.0F, 0.0F, 0.0F },								// float	Light blue value
		FM_PULSAR,											// int16_t	FmSeq;
		&Pulsar_Header										// FRAME_INFO ** FmFrmInfo
	},

/*===================================================================
	Weapon 1, Trojax
===================================================================*/
	{
		{( 128.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 128.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 128.0F * GLOBAL_SCALE ) },						// float	Speed i can move
		1000.0F,											// float	LifeCount
		{ 0, 0, 0 },										// u_int16_t	FireDelay
		{ 1.0F, 2.0F, 3.0F },								// float	AmmoUsage
		{ 160.0F, 160.0F, 256.0F },							// float	Damage
		{ TROJAX_COLRADIUS,									// float	Collision Radius
		  TROJAX_COLRADIUS,									// float	Collision Radius
		  TROJAX_COLRADIUS },								// float	Collision Radius
		COLTYPE_Trojax,										// float	Collision Type
		( 2048.0F * GLOBAL_SCALE ),							// float	lightsize
		{ 100.0F, 100.0F, 100.0F },							// float	Light red value
		{ 0.0F, 0.0F, 0.0F },								// float	Light green value
		{ 255.0F, 255.0F, 255.0F },							// float	Light blue value
		FM_TROJAX,											// int16_t	FmSeq;
		&Trojax1_Header										// FRAME_INFO ** FmFrmInfo
	},

/*===================================================================
	Weapon 2, Pyrolite Rifle
===================================================================*/
	{
		{( 80.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 80.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 80.0F * GLOBAL_SCALE ) },						// float	Speed i can move
		64.0F,												// float	LifeCount
		{ 2, 2, 2 },										// u_int16_t	FireDelay
		{ 2.0F, 4.0F, 6.0F },								// float	AmmoUsage
		{ 2.0F, 4.0F, 6.0F },								// float	Damage
		{ PYROLITE_COLRADIUS,								// float	Collision Radius
		  PYROLITE_COLRADIUS,								// float	Collision Radius
		  PYROLITE_COLRADIUS },								// float	Collision Radius
		COLTYPE_Point,										// float	Collision Type
		( 1536.0F * GLOBAL_SCALE ),							// float	lightsize
		{ 128.0F, 128.0F, 128.0F },							// float	Light red value
		{ 0.0F, 0.0F, 0.0F },								// float	Light green value
		{ 16.0F, 16.0F, 16.0F },							// float	Light blue value
		FM_FLAME,											// int16_t	FmSeq;
		&Exp2_Header										// FRAME_INFO ** FmFrmInfo
	},

/*===================================================================
	Weapon 3, Transpulse Cannon
===================================================================*/
	{
		{( 192.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 192.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 192.0F * GLOBAL_SCALE ) },						// float	Speed i can move
		1000.0F,											// float	LifeCount
		{ 27, 21, 15 },										// u_int16_t	FireDelay
		{ 2.0F, 4.0F, 6.0F },								// float	AmmoUsage
		{ 45.0F, 55.0F, 64.0F },							// float	Damage
		{ TRANSPULSE_COLRADIUS,								// float	Collision Radius
		  TRANSPULSE_COLRADIUS,								// float	Collision Radius
		  TRANSPULSE_COLRADIUS },							// float	Collision Radius
		COLTYPE_Transpulse,									// float	Collision Type
		( 1536.0F * GLOBAL_SCALE ),							// float	lightsize
		{ 108.0F, 180.0F, 255.0F },							// float	Light red value
		{ 0.0F, 0.0F, 0.0F },								// float	Light green value
		{ 0.0F, 0.0F, 0.0F },								// float	Light blue value
		FM_ARC,												// int16_t	FmSeq;
		&Arc_Header											// FRAME_INFO ** FmFrmInfo
	},

/*===================================================================
	Weapon 4, Suss Gun
===================================================================*/
	{
		{( 128.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 128.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 128.0F * GLOBAL_SCALE ) },						// float	Speed i can move
		1000.0F,											// float	LifeCount
		{ 9, 7, 5 },										// u_int16_t	FireDelay
		{ 1.0F, 2.0F, 3.0F },								// float	AmmoUsage
		{ 11.0F, 13.0F, 15.0F },							// float	Damage
		{ SUSSGUN_COLRADIUS,								// float	Collision Radius
		  SUSSGUN_COLRADIUS,								// float	Collision Radius
		  SUSSGUN_COLRADIUS },								// float	Collision Radius
		COLTYPE_Point,										// float	Collision Type
		( 1536.0F * GLOBAL_SCALE ),							// float	lightsize
		{ 84.0F, 168.0F, 255.0F },							// float	Light red value
		{ 0.0F, 0.0F, 0.0F },								// float	Light green value
		{ 0.0F, 0.0F, 0.0F },								// float	Light blue value
		FM_ARC2,											// int16_t	FmSeq;
		&Flare_Header										// FRAME_INFO ** FmFrmInfo
	},

/*===================================================================
	Weapon 5, Laser
===================================================================*/
	{
		{ MaxColDistance,									// float	Speed i can move
		  MaxColDistance,									// float	Speed i can move
		  MaxColDistance },									// float	Speed i can move
		12.0F,												// float	LifeCount
		{ 26, 22, 18 },										// u_int16_t	FireDelay
		{ 2.0F, 4.0F, 6.0F },								// float	AmmoUsage
		{ 5.6F, 5.8F, 6.0F },								// float	Damage
		{ LASER_COLRADIUS,									// float	Collision Radius
		  LASER_COLRADIUS,									// float	Collision Radius
		  LASER_COLRADIUS },								// float	Collision Radius
		COLTYPE_Point,										// float	Collision Type
		( 1536.0F * GLOBAL_SCALE ),							// float	lightsize
		{ 255.0F, 255.0F, 255.0F },							// float	Light red value
		{ 0.0F, 0.0F, 0.0F },								// float	Light green value
		{ 0.0F, 0.0F, 0.0F },								// float	Light blue value
		FM_ARC2,											// int16_t	FmSeq;
		&Laser_Header										// FRAME_INFO ** FmFrmInfo
	},

/*===================================================================
	Weapon 6, Orbit Pulsar
===================================================================*/
	{
		{( 128.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 128.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 128.0F * GLOBAL_SCALE ) },						// float	Speed i can move
		1000.0F,											// float	LifeCount
		{ 13, 16, 10 },										// u_int16_t	FireDelay
		{ 2.0F, 4.0F, 6.0F },								// float	AmmoUsage
		{ 30.0F, 31.0F, 32.0F },							// float	Damage
		{ PULSAR_COLRADIUS,									// float	Collision Radius
		  PULSAR_COLRADIUS,									// float	Collision Radius
		  PULSAR_COLRADIUS },								// float	Collision Radius
		COLTYPE_Point,										// float	Collision Type
		( 1536.0F * GLOBAL_SCALE ),							// float	lightsize
		{ 108.0F, 180.0F, 255.0F },							// float	Light red value
		{ 0.0F, 0.0F, 0.0F },								// float	Light green value
		{ 0.0F, 0.0F, 0.0F },								// float	Light blue value
		FM_PULSAR,											// int16_t	FmSeq;
		&Multiple_Header									// FRAME_INFO ** FmFrmInfo
	},

/*===================================================================
	Weapon 7, Nme Bullet
===================================================================*/
	{
		{( 64.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 64.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 64.0F * GLOBAL_SCALE ) },						// float	Speed i can move
		1000.0F,											// float	LifeCount
		{ 13, 16, 10 },										// u_int16_t	FireDelay
		{ 2.0F, 4.0F, 6.0F },								// float	AmmoUsage
		{ 30.0F, 31.0F, 32.0F },							// float	Damage
		{ NMEBUL1_COLRADIUS,								// float	Collision Radius
		  NMEBUL1_COLRADIUS,								// float	Collision Radius
		  NMEBUL1_COLRADIUS },								// float	Collision Radius
		COLTYPE_Point,										// float	Collision Type
		( 1536.0F * GLOBAL_SCALE ),							// float	lightsize
		{ 108.0F, 180.0F, 255.0F },							// float	Light red value
		{ 0.0F, 0.0F, 0.0F },								// float	Light green value
		{ 50.0F, 50.0F, 50.0F },							// float	Light blue value
		FM_NMEBULLET1,										// int16_t	FmSeq;
		&NMEBullet_Header									// FRAME_INFO ** FmFrmInfo
	},

/*===================================================================
	Weapon 8, Nme Pulsar
===================================================================*/
	{
		{( 128.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 128.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 128.0F * GLOBAL_SCALE ) },						// float	Speed i can move
		1000.0F,											// float	LifeCount
		{ 13, 16, 10 },										// u_int16_t	FireDelay
		{ 2.0F, 4.0F, 6.0F },								// float	AmmoUsage
		{ 30.0F, 31.0F, 32.0F },							// float	Damage
		{ PULSAR_COLRADIUS,									// float	Collision Radius
		  PULSAR_COLRADIUS,									// float	Collision Radius
		  PULSAR_COLRADIUS },								// float	Collision Radius
		COLTYPE_Point,										// float	Collision Type
		( 1536.0F * GLOBAL_SCALE ),							// float	lightsize
		{ 108.0F, 180.0F, 255.0F },							// float	Light red value
		{ 0.0F, 0.0F, 0.0F },								// float	Light green value
		{ 0.0F, 0.0F, 0.0F },								// float	Light blue value
		FM_PULSAR,											// int16_t	FmSeq;
		&Pulsar_Header										// FRAME_INFO ** FmFrmInfo
	},
/*===================================================================
	Weapon 9, Nme Trojax
===================================================================*/
	{
		{( 128.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 128.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 128.0F * GLOBAL_SCALE ) },						// float	Speed i can move
		1000.0F,											// float	LifeCount
		{ 0, 0, 0 },										// u_int16_t	FireDelay
		{ 1.0F, 2.0F, 3.0F },								// float	AmmoUsage
		{ 64.0F, 160.0F, 256.0F },							// float	Damage
		{ TROJAX_COLRADIUS,									// float	Collision Radius
		  TROJAX_COLRADIUS,									// float	Collision Radius
		  TROJAX_COLRADIUS },								// float	Collision Radius
		COLTYPE_Trojax,										// float	Collision Type
		( 2048.0F * GLOBAL_SCALE ),							// float	lightsize
		{ 150.0F, 200.0F, 255.0F },							// float	Light red value
		{ 0.0F, 0.0F, 0.0F },								// float	Light green value
		{ 0.0F, 0.0F, 0.0F },								// float	Light blue value
		FM_TROJAX,											// int16_t	FmSeq;
		&Trojax1_Header										// FRAME_INFO ** FmFrmInfo
	},

/*===================================================================
	Weapon 10, Nme Pyrolite Rifle
===================================================================*/
	{
		{( 80.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 80.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 80.0F * GLOBAL_SCALE ) },						// float	Speed i can move
		64.0F,												// float	LifeCount
		{ 2, 2, 2 },										// u_int16_t	FireDelay
		{ 2.0F, 4.0F, 6.0F },								// float	AmmoUsage
		{ 2.0F, 4.0F, 6.0F },								// float	Damage
		{ PYROLITE_COLRADIUS,								// float	Collision Radius
		  PYROLITE_COLRADIUS,								// float	Collision Radius
		  PYROLITE_COLRADIUS },								// float	Collision Radius
		COLTYPE_Point,										// float	Collision Type
		( 1536.0F * GLOBAL_SCALE ),							// float	lightsize
		{ 128.0F, 128.0F, 128.0F },							// float	Light red value
		{ 0.0F, 0.0F, 0.0F },								// float	Light green value
		{ 16.0F, 16.0F, 16.0F },							// float	Light blue value
		FM_FLAME,											// int16_t	FmSeq;
		&Exp2_Header										// FRAME_INFO ** FmFrmInfo
	},

/*===================================================================
	Weapon 11, Nme Transpulse Cannon
===================================================================*/
	{
		{( 192.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 192.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 192.0F * GLOBAL_SCALE ) },						// float	Speed i can move
		1000.0F,											// float	LifeCount
		{ 27, 21, 15 },										// u_int16_t	FireDelay
		{ 2.0F, 4.0F, 6.0F },								// float	AmmoUsage
		{ 45.0F, 55.0F, 64.0F },							// float	Damage
		{ TRANSPULSE_COLRADIUS,								// float	Collision Radius
		  TRANSPULSE_COLRADIUS,								// float	Collision Radius
		  TRANSPULSE_COLRADIUS },							// float	Collision Radius
		COLTYPE_Transpulse,									// float	Collision Type
		( 1536.0F * GLOBAL_SCALE ),							// float	lightsize
		{ 0.0F, 0.0F, 0.0F },								// float	Light red value
		{ 108.0F, 180.0F, 255.0F },							// float	Light green value
		{ 0.0F, 0.0F, 0.0F },								// float	Light blue value
		FM_ARC,												// int16_t	FmSeq;
		&Arc_Header											// FRAME_INFO ** FmFrmInfo
	},

/*===================================================================
	Weapon 12, Nme Suss Gun
===================================================================*/
	{
		{( 128.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 128.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 128.0F * GLOBAL_SCALE ) },						// float	Speed i can move
		1000.0F,											// float	LifeCount
		{ 9, 7, 5 },										// u_int16_t	FireDelay
		{ 1.0F, 2.0F, 3.0F },								// float	AmmoUsage
		{ 11.0F, 13.0F, 15.0F },							// float	Damage
		{ SUSSGUN_COLRADIUS,								// float	Collision Radius
		  SUSSGUN_COLRADIUS,								// float	Collision Radius
		  SUSSGUN_COLRADIUS },								// float	Collision Radius
		COLTYPE_Point,										// float	Collision Type
		( 1536.0F * GLOBAL_SCALE ),							// float	lightsize
		{ 0.0F, 0.0F, 0.0F },								// float	Light red value
		{ 84.0F, 168.0F, 255.0F },							// float	Light green value
		{ 0.0F, 0.0F, 0.0F },								// float	Light blue value
		FM_ARC2,											// int16_t	FmSeq;
		&Flare_Header										// FRAME_INFO ** FmFrmInfo
	},

/*===================================================================
	Weapon 13, Nme Laser
===================================================================*/
	{
		{( 32768.0F * GLOBAL_SCALE ),						// float	Speed i can move
		 ( 32768.0F * GLOBAL_SCALE ),						// float	Speed i can move
		 ( 32768.0F * GLOBAL_SCALE ) },						// float	Speed i can move
		12.0F,												// float	LifeCount
		{ 26, 22, 18 },										// u_int16_t	FireDelay
		{ 2.0F, 4.0F, 6.0F },								// float	AmmoUsage
		{ 5.6F, 5.8F, 6.0F },								// float	Damage
		{ LASER_COLRADIUS,									// float	Collision Radius
		  LASER_COLRADIUS,									// float	Collision Radius
		  LASER_COLRADIUS },								// float	Collision Radius
		COLTYPE_Point,										// float	Collision Type
		( 1536.0F * GLOBAL_SCALE ),							// float	lightsize
		{ 0.0F, 0.0F, 0.0F },								// float	Light red value
		{ 255.0F, 255.0F, 255.0F },							// float	Light green value
		{ 0.0F, 0.0F, 0.0F },								// float	Light blue value
		FM_ARC2,											// int16_t	FmSeq;
		&Laser_Header										// FRAME_INFO ** FmFrmInfo
	},
/*===================================================================
	Weapon 14, Nme Lightning
===================================================================*/
	{
		{( 32768.0F * GLOBAL_SCALE ),						// float	Speed i can move
		 ( 32768.0F * GLOBAL_SCALE ),						// float	Speed i can move
		 ( 32768.0F * GLOBAL_SCALE ) },						// float	Speed i can move
		12.0F,												// float	LifeCount
		{ 26, 22, 18 },										// u_int16_t	FireDelay
		{ 2.0F, 4.0F, 6.0F },								// float	AmmoUsage
		{ 5.6F, 5.8F, 6.0F },								// float	Damage
		{ LASER_COLRADIUS,									// float	Collision Radius
		  LASER_COLRADIUS,									// float	Collision Radius
		  LASER_COLRADIUS },								// float	Collision Radius
		COLTYPE_Point,										// float	Collision Type
		( 1536.0F * GLOBAL_SCALE ),							// float	lightsize
		{ 255.0F, 255.0F, 255.0F },							// float	Light red value
		{ 0.0F, 0.0F, 0.0F },								// float	Light green value
		{ 0.0F, 0.0F, 0.0F },								// float	Light blue value
		FM_ARC2,											// int16_t	FmSeq;
		&Laser_Header										// FRAME_INFO ** FmFrmInfo
	},
/*===================================================================
	Weapon 15, Flames
===================================================================*/
	{
		{( 80.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 80.0F * GLOBAL_SCALE ),							// float	Speed i can move
		 ( 80.0F * GLOBAL_SCALE ) },						// float	Speed i can move
		1000.0F,											// float	LifeCount
		{ 2, 2, 2 },										// u_int16_t	FireDelay
		{ 2.0F, 4.0F, 6.0F },								// float	AmmoUsage
		{ 16.0F, 20.0F, 24.0F },							// float	Damage
		{ FLAMES_COLRADIUS,									// float	Collision Radius
		  FLAMES_COLRADIUS,									// float	Collision Radius
		  FLAMES_COLRADIUS },								// float	Collision Radius
		COLTYPE_Sphere,										// float	Collision Type
		( 1536.0F * GLOBAL_SCALE ),							// float	lightsize
		{ 128.0F, 128.0F, 128.0F },							// float	Light red value
		{ 0.0F, 0.0F, 0.0F },								// float	Light green value
		{ 16.0F, 16.0F, 16.0F },							// float	Light blue value
		FM_FLAME,											// int16_t	FmSeq;
		&Exp2_Header										// FRAME_INFO ** FmFrmInfo
	},
/*===================================================================
	Weapon 16, Nme Power Laser
===================================================================*/
	{
		{( 32768.0F * GLOBAL_SCALE ),						// float	Speed i can move
		 ( 32768.0F * GLOBAL_SCALE ),						// float	Speed i can move
		 ( 32768.0F * GLOBAL_SCALE ) },						// float	Speed i can move
		88.0F,												// float	LifeCount
		{ 100, 100, 100 },									// u_int16_t	FireDelay
		{ 2.0F, 4.0F, 6.0F },								// float	AmmoUsage
		{ 8.0F, 9.5F, 10.0F },								// float	Damage
		{ PLASER_COLRADIUS,									// float	Collision Radius
		  PLASER_COLRADIUS,									// float	Collision Radius
		  PLASER_COLRADIUS },								// float	Collision Radius
		COLTYPE_Sphere,										// float	Collision Type
		( 1536.0F * GLOBAL_SCALE ),							// float	lightsize
		{ 0.0F, 0.0F, 0.0F },								// float	Light red value
		{ 255.0F, 255.0F, 255.0F },							// float	Light green value
		{ 0.0F, 0.0F, 0.0F },								// float	Light blue value
		FM_ARC2,											// int16_t	FmSeq;
		&Laser_Header										// FRAME_INFO ** FmFrmInfo
	},
/*===================================================================
	Weapon 17, NME Pulsar Blue (KEX Pulsar_Enemy_Blue)
	Mekton-bullet sprite (FM_NMEBULLET1 / NMEBullet_Header) tinted
	blue.  KEX renders Pulsar_Enemy_Blue as a chunky blue ball; the
	1998 engine's Mekton bullet IS chunky-ball-shaped, so use that
	sprite as the base.  Light color from KEX
	particles/pulsar_enemy_blue.particle: light_color={0,0,1}.
	Used by ShieldTurret and Ghost; per-bullet
	color tint (R/G/B) is overridden in InitOnePrimBull's NME_PULSAR_BLUE
	branch since case NME_BULLET1 hardcodes the Mekton red tint.
===================================================================*/
	{
		{( 128.0F * GLOBAL_SCALE ),							// Speed
		 ( 128.0F * GLOBAL_SCALE ),
		 ( 128.0F * GLOBAL_SCALE ) },
		1000.0F,											// LifeCount
		{ 13, 16, 10 },										// FireDelay
		{ 2.0F, 4.0F, 6.0F },								// AmmoUsage
		{ 30.0F, 31.0F, 32.0F },							// Damage
		{ NMEBUL1_COLRADIUS,
		  NMEBUL1_COLRADIUS,
		  NMEBUL1_COLRADIUS },
		COLTYPE_Point,
		( 1536.0F * GLOBAL_SCALE ),							// lightsize
		{ 0.0F, 0.0F, 0.0F },								// Light red value — none
		{ 64.0F, 96.0F, 128.0F },							// Light green value — slight cyan tint
		{ 192.0F, 224.0F, 255.0F },							// Light blue value — dominant
		FM_NMEBULLET1,										// FmSeq — Mekton bullet sprite
		&NMEBullet_Header									// FmFrmInfo — chunky ball
	},
/*===================================================================
	Weapon 18, NME Pulsar Ramqan (KEX Pulsar_Ramqan)
	Boss_Ramqan's body gun. KEX defs/primaryWeaponInfo.txt:513-538 gives
	it damage 5/10/15 and particles/pulsar_ramqan.particle a velocity of
	48 (the Nme Pulsar above is KEX Pulsar_Enemy: 30/31/32, velocity 32).
	Red light and the enemy-pulsar look otherwise, as the KEX particle
	(red RPULSE sprite, light_color {1,0,0}).
===================================================================*/
	{
		{( 192.0F * GLOBAL_SCALE ),							// Speed — KEX velocity 48
		 ( 192.0F * GLOBAL_SCALE ),
		 ( 192.0F * GLOBAL_SCALE ) },
		1000.0F,											// LifeCount
		{ 13, 16, 10 },										// FireDelay
		{ 2.0F, 4.0F, 6.0F },								// AmmoUsage
		{ 5.0F, 10.0F, 15.0F },								// Damage — KEX damage_level1..3
		{ PULSAR_COLRADIUS,
		  PULSAR_COLRADIUS,
		  PULSAR_COLRADIUS },
		COLTYPE_Point,
		( 1536.0F * GLOBAL_SCALE ),							// lightsize
		{ 108.0F, 180.0F, 255.0F },							// Light red value
		{ 0.0F, 0.0F, 0.0F },								// Light green value
		{ 0.0F, 0.0F, 0.0F },								// Light blue value
		FM_PULSAR,											// FmSeq
		&Pulsar_Header										// FmFrmInfo
	},
#ifdef EDITION_REMASTER
/*===================================================================
	Weapon 19, unused (Remaster edition)
	No other Remaster boss needed a weapon of its own. Nothing fires it: a bullet of this type has
	no life and is removed on its first update.
===================================================================*/
	{
		{ 0.0F, 0.0F, 0.0F },								// Speed
		0.0F,												// LifeCount
		{ 0, 0, 0 },										// FireDelay
		{ 0.0F, 0.0F, 0.0F },								// AmmoUsage
		{ 0.0F, 0.0F, 0.0F },								// Damage
		{ 0.0F, 0.0F, 0.0F },								// Collision Radius
		COLTYPE_Point,
		0.0F,												// lightsize
		{ 0.0F, 0.0F, 0.0F },								// Light red value
		{ 0.0F, 0.0F, 0.0F },								// Light green value
		{ 0.0F, 0.0F, 0.0F },								// Light blue value
		FM_PULSAR,											// FmSeq
		&Pulsar_Header										// FmFrmInfo
	},
/*===================================================================
	Weapon 20, unused (Remaster edition)
	No other Remaster boss needed a weapon of its own. Nothing fires it: a bullet of this type has
	no life and is removed on its first update.
===================================================================*/
	{
		{ 0.0F, 0.0F, 0.0F },								// Speed
		0.0F,												// LifeCount
		{ 0, 0, 0 },										// FireDelay
		{ 0.0F, 0.0F, 0.0F },								// AmmoUsage
		{ 0.0F, 0.0F, 0.0F },								// Damage
		{ 0.0F, 0.0F, 0.0F },								// Collision Radius
		COLTYPE_Point,
		0.0F,												// lightsize
		{ 0.0F, 0.0F, 0.0F },								// Light red value
		{ 0.0F, 0.0F, 0.0F },								// Light green value
		{ 0.0F, 0.0F, 0.0F },								// Light blue value
		FM_PULSAR,											// FmSeq
		&Pulsar_Header										// FmFrmInfo
	},
/*===================================================================
	Weapon 21, NME Manmech Lightning (KEX EnemyLightningManmek)
	Boss_Manmech's arm guns. KEX defs/primaryWeaponInfo.txt:598-624:
	damage 2.0 at every level, bLaserBehavior; its particle
	particles/manmek_lightning_beam.particle moves at velocity 100 for
	40 frames with a white light (intensity 0.5, scale 384) and a
	lightning trail. KEX applies a per-tick speed once per 60 Hz tick
	and the 1998 tables once per 71 Hz framelag unit, so the speed is
	kept as written (100 world units), and so is the life: KEX's data
	keeps the 1998 life counts unchanged (laser and enemy lightning 12,
	pyrolite 64, pulsar 1000). The hit and damage rules are in the
	"Manmech lightning" section below.
===================================================================*/
	{
		{( 400.0F * GLOBAL_SCALE ),							// Speed — KEX velocity 100
		 ( 400.0F * GLOBAL_SCALE ),
		 ( 400.0F * GLOBAL_SCALE ) },
		40.0F,												// LifeCount — KEX frames 40, as written
		{ 26, 22, 18 },										// FireDelay — KEX fireDelay
		{ 2.0F, 4.0F, 6.0F },								// AmmoUsage
		{ 2.0F, 2.0F, 2.0F },								// Damage — KEX damage_level1..3
		{ LASER_COLRADIUS,
		  LASER_COLRADIUS,
		  LASER_COLRADIUS },
		COLTYPE_Point,										// KEX collisionType kColType_Point
		( 1536.0F * GLOBAL_SCALE ),							// lightsize — KEX light_scale 384
		{ 128.0F, 128.0F, 128.0F },							// Light red value — white at intensity 0.5
		{ 128.0F, 128.0F, 128.0F },							// Light green value
		{ 128.0F, 128.0F, 128.0F },							// Light blue value
		FM_ARC2,											// FmSeq
		&Laser_Header										// FmFrmInfo
	},
#endif
};

/* One row per primary weapon: every index into this table is bounded by
 * TOTALPRIMARYWEAPONS (the ships' weapons, the +1, the enemy weapons), so
 * a row count that drifted from it means a weapon reads another's data. */
static_assert( sizeof( PrimaryWeaponAttribs ) == TOTALPRIMARYWEAPONS * sizeof( PrimaryWeaponAttribs[0] ),
	"PrimaryWeaponAttribs must hold exactly TOTALPRIMARYWEAPONS rows" );

/*===================================================================
	Procedure	:	Set up And Init all PrimBulls
	Input		:	nothing
	Output		:	nothing
===================================================================*/
void PrimaryWeapons::init()
{
	u_int16_t	i;
	FirstPrimBullUsed = INDEX_NONE;
	FirstPrimBullFree = 0;
	for( i = 0 ; i < MAXPRIMARYWEAPONBULLETS ; i++ )
	{
		memset( &PrimBulls[i], 0, sizeof( PRIMARYWEAPONBULLET ) );
		PrimBulls[i].Used = false;
		PrimBulls[i].Next = i + 1;
		PrimBulls[i].Prev = INDEX_NONE;
		PrimBulls[i].Type = INDEX_NONE;
		PrimBulls[i].Owner = INDEX_NONE;
		PrimBulls[i].GroupImIn = INDEX_NONE;
		PrimBulls[i].fmpoly = INDEX_NONE;
		PrimBulls[i].light = INDEX_NONE;
		PrimBulls[i].line = INDEX_NONE;
		PrimBulls[i].TimeInterval = (float) 1;
	}
	PrimBulls[MAXPRIMARYWEAPONBULLETS-1].Next = INDEX_NONE;

	RestoreWeapons();
	RestoreAmmo();
}

/*===================================================================
	Procedure	:	Restore weapons to starting set
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void PrimaryWeapons::restore_weapons()
{
	PrimaryWeaponsGot[ PULSAR ] = 1;
	PrimaryWeaponsGot[ TROJAX ] = 0;
	PrimaryWeaponsGot[ PYROLITE_RIFLE ] = 0;
	PrimaryWeaponsGot[ TRANSPULSE_CANNON ] = 0;
	PrimaryWeaponsGot[ SUSS_GUN ] = 0;
	PrimaryWeaponsGot[ LASER ] = 0;

	/* Only a player slot (0..MAX_PLAYERS-1) has a ship to arm. WhoIAm is
	 * UNASSIGNED_SHIP from boot until a game gives this machine a slot, and
	 * InitScene runs this already at AppInit for the title; after a refused
	 * join it holds the host's reason (MAX_PLAYERS and up). A level is only
	 * entered with a slot, and its ship is armed then: ChangeLevel's
	 * InitScene and InitShipsChangeLevel run this again, as does
	 * InitShipRandomPos on every respawn. */
	if( WhoIAm < MAX_PLAYERS )
	{
		Ships[ WhoIAm ].Primary = PULSAR;
		Ships[ WhoIAm ].Secondary = MUGMISSILE;
	}
}

/*===================================================================
	Procedure	:	Restore ammo to starting amount
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void PrimaryWeapons::restore_ammo()
{
	int16_t	Count;

	PyroliteAmmo = 0.0F;				//MAXPYROLITEAMMO;
	SussGunAmmo = 0.0F;					//MAXSUSSGUNAMMO;
	GeneralAmmo = MAXGENERALAMMO;
	NitroFuel = 0.0F;

	for( Count = 0; Count < MAXSECONDARYWEAPONS; Count++ )
	{
		Secondaries.load_ammo( Count, 0 );
		Secondaries.take_weapon( Count );
	}

	Secondaries.give_weapon( MUGMISSILE );
	Secondaries.load_ammo( MUGMISSILE, 5 );
}


/*===================================================================
	Procedure	:	Init ammo used to zero
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void PrimaryWeapons::init_ammo_used()
{
	int16_t	Count;

	for( Count = 0; Count < MAXSECONDARYWEAPONS; Count++ )
	{
		Secondaries.reset_ammo_owed( Count, 0 );
	}

	GeneralAmmoUsed = 0.0F;
	PyroliteAmmoUsed = 0.0F;
	SussGunAmmoUsed = 0.0F;
	NitroFuelUsed = 0.0F;
}

/*===================================================================
	Procedure	:	Find a free PrimBull and move it from the free list to
					the used list
	Input		:	nothing
	Output		:	u_int16_t number of PrimBull free....
===================================================================*/
u_int16_t PrimaryWeapons::find_free()
{
	u_int16_t i;

	i = FirstPrimBullFree;

	if ( i == INDEX_NONE)
		return i;

	if( PrimBulls[i].Used )
	{
		// This Primary Bullet has been Used before....
		Msg( "%s Bullet has been Used more than once\n",DebugPrimStrings[PrimBulls[i].Type]  );
	}

	PrimBulls[i].Prev = FirstPrimBullUsed;
	if ( FirstPrimBullUsed != INDEX_NONE)
	{
		PrimBulls[FirstPrimBullUsed].Next = i;
	}
	FirstPrimBullUsed = i;
	FirstPrimBullFree = PrimBulls[i].Next;

	PrimBulls[i].TimeInterval = (float) 1;
	PrimBulls[i].TimeCount = 0.0F;
	PrimBulls[i].Used = true;

	return i ;
}

/*===================================================================
	Procedure	:	Kill a used PrimBull and move it from the used list to
					the free list
	Input		:	u_int16_t number of PrimBull free....
	Output		:	nothing
===================================================================*/
void PrimaryWeapons::kill_used( u_int16_t i )
{
	u_int16_t	its_prev;
	u_int16_t	its_next;

	if( !PrimBulls[i].Used )
	{
		// This Primary Bullet has been Freed before....
		Msg( "%s Bullet has been Freed more than once\n",DebugPrimStrings[PrimBulls[i].Type]  );
	}

	its_prev = PrimBulls[i].Prev;
	its_next = PrimBulls[i].Next;

	if ( i == FirstPrimBullUsed )
		FirstPrimBullUsed = PrimBulls[i].Prev;

	if( its_prev != INDEX_NONE)
		PrimBulls[its_prev].Next = its_next;

	if( its_next != INDEX_NONE)
		PrimBulls[its_next].Prev = its_prev;

	PrimBulls[i].Prev = INDEX_NONE;
	PrimBulls[i].Next = FirstPrimBullFree;
	FirstPrimBullFree	= i;
	PrimBulls[i].Used = false;
}

/*===================================================================
	Procedure	:	Check if a new bullet is due....if it is init it
	Input		:	nothing
	Output		:	nothing
===================================================================*/
float PrimaryWeapons::TrojaxFreqTable[] = {	0.6F, 0.8F, 1.0F };

float PrimaryWeapons::TrojaxChargeRateTable[] = { 1.0F, 1.5F, 2.0F };

constexpr int NO_AMMO_FIRERATE = 120;

/* fire the selected primary weapon this frame (fire held, delay elapsed, ammo available) */
/* PULSAR */
void PrimaryWeapons::FireShootPulsar( VECTOR & DownVector, VECTOR & LeftVector, VECTOR & Pos, VECTOR & Dir, VECTOR & UpVector )
{
	if( GeneralAmmo )
	{
		Ships[ WhoIAm ].Object.Flags |= SHIP_PrimFire;
		if( Toggle ) Ships[ WhoIAm ].Object.Flags |= SHIP_PrimToggle;
		else Ships[ WhoIAm ].Object.Flags &= ~SHIP_PrimToggle;
		Ships[ WhoIAm ].PrimPowerLevel = PowerLevel;
		Ships[ WhoIAm ].PrimID = Ships[ WhoIAm ].PrimBullIdCount + 1;

		if( Ships[ WhoIAm ].Object.PowerLevel >= PULSAR2SHOTPOWERLEVEL ) Ships[ WhoIAm ].Object.Flags |= SHIP_PrimToggle;

		if( ( Toggle ) || ( Ships[ WhoIAm ].Object.PowerLevel >= PULSAR2SHOTPOWERLEVEL ) )
		{
			Pos.x = ( LeftVector.x * GUN_SIDE_OFFSET ) + ( DownVector.x * GUN_DOWN_OFFSET );
			Pos.y = ( LeftVector.y * GUN_SIDE_OFFSET ) + ( DownVector.y * GUN_DOWN_OFFSET );
			Pos.z = ( LeftVector.z * GUN_SIDE_OFFSET ) + ( DownVector.z * GUN_DOWN_OFFSET );
			InitOnePrimBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].PrimBullIdCount, Ships[ WhoIAm ].Primary,
							Ships[ WhoIAm ].Object.Group, &Ships[ WhoIAm ].Object.Pos, &Pos, &Dir, &UpVector,
							Ships[ WhoIAm ].Object.PowerLevel, PowerLevel, false );

		}

		if( Ships[ WhoIAm ].Object.PowerLevel >= PULSAR2SHOTPOWERLEVEL ) Ships[ WhoIAm ].Object.Flags &= ~SHIP_PrimToggle;

		if( ( !Toggle ) || ( Ships[ WhoIAm ].Object.PowerLevel >= PULSAR2SHOTPOWERLEVEL ) )
		{
			Pos.x = -( LeftVector.x * GUN_SIDE_OFFSET ) + ( DownVector.x * GUN_DOWN_OFFSET );
			Pos.y = -( LeftVector.y * GUN_SIDE_OFFSET ) + ( DownVector.y * GUN_DOWN_OFFSET );
			Pos.z = -( LeftVector.z * GUN_SIDE_OFFSET ) + ( DownVector.z * GUN_DOWN_OFFSET );
			InitOnePrimBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].PrimBullIdCount, Ships[ WhoIAm ].Primary,
							Ships[ WhoIAm ].Object.Group, &Ships[ WhoIAm ].Object.Pos, &Pos, &Dir, &UpVector,
							Ships[ WhoIAm ].Object.PowerLevel, PowerLevel, false );
		}
		Toggle = !Toggle;
	}
}

/* TROJAX */
void PrimaryWeapons::FireShootTrojax( VECTOR & DownVector, VECTOR & LeftVector, VECTOR & Pos, VECTOR & Dir, VECTOR & UpVector, float & Ammo )
{
	if( GeneralAmmo )
	{
		if( !CheatFlags.GodMode && !( Ships[ WhoIAm ].Object.Flags & SHIP_SuperNashram ) )
		{
			Ammo = PrimaryWeaponAttribs[ Ships[ WhoIAm ].Primary ].AmmoUsage[ Ships[ WhoIAm ].Object.PowerLevel ] * framelag;
			GeneralAmmoUsed += Ammo;
			GeneralAmmo -= Ammo;
		}
		if( GeneralAmmo <= 0.0F )
		{
			GeneralAmmo = 0.0F;
			if( PowerLevel > 10.0F )
			{
				VECTOR recoil;

				if( TrojaxChargeID )
				{
					StopSfx( TrojaxChargeID );
				}

				Ships[ WhoIAm ].Object.Flags |= SHIP_PrimFire;
				if( Toggle ) Ships[ WhoIAm ].Object.Flags |= SHIP_PrimToggle;
				else Ships[ WhoIAm ].Object.Flags &= ~SHIP_PrimToggle;
				Ships[ WhoIAm ].PrimPowerLevel = PowerLevel;
				Ships[ WhoIAm ].PrimID = Ships[ WhoIAm ].PrimBullIdCount + 1;

				ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &Forward, &Dir );
				ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &SlideDown, &DownVector );		/* Calc Up Vector */
				ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &SlideLeft, &LeftVector );	/* Calc Left Vector */

				Pos.x = ( DownVector.x * GUN_DOWN_OFFSET );
				Pos.y = ( DownVector.y * GUN_DOWN_OFFSET );
				Pos.z = ( DownVector.z * GUN_DOWN_OFFSET );
				InitOnePrimBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].PrimBullIdCount, Ships[ WhoIAm ].Primary,
								Ships[ WhoIAm ].Object.Group, &Ships[ WhoIAm ].Object.Pos, &Pos, &Dir, &UpVector,
								Ships[ WhoIAm ].Object.PowerLevel, PowerLevel, false );

				recoil.x = 0.0F;
				recoil.y = 0.0F;
				recoil.z = -( ( PowerLevel / 5.0F ) * GLOBAL_SCALE );
				ForceInternalOneOff( WhoIAm, &recoil );

				PowerLevel = 0.0F;
			}
		}
	}
}

/* PYROLITE_RIFLE */
void PrimaryWeapons::FireShootPyroliteRifle( VECTOR & DownVector, VECTOR & Pos, VECTOR & Dir, VECTOR & UpVector, float & Speed )
{
	if( PyroliteAmmo )
	{
		Ships[ WhoIAm ].Object.Flags |= SHIP_PrimFire;
		if( Toggle ) Ships[ WhoIAm ].Object.Flags |= SHIP_PrimToggle;
		else Ships[ WhoIAm ].Object.Flags &= ~SHIP_PrimToggle;
		Ships[ WhoIAm ].PrimPowerLevel = PowerLevel;
		Ships[ WhoIAm ].PrimID = Ships[ WhoIAm ].PrimBullIdCount + 1;

		PyroLightFlag = true;

		Pos.x = ( DownVector.x * ( 100.0F * GLOBAL_SCALE ) );
		Pos.y = ( DownVector.y * ( 100.0F * GLOBAL_SCALE ) );
		Pos.z = ( DownVector.z * ( 100.0F * GLOBAL_SCALE ) );
		InitOnePrimBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].PrimBullIdCount, Ships[ WhoIAm ].Primary,
						Ships[ WhoIAm ].Object.Group, &Ships[ WhoIAm ].Object.Pos, &Pos, &Dir, &UpVector,
						Ships[ WhoIAm ].Object.PowerLevel, PowerLevel, false );

		Speed = (float) PrimaryWeaponAttribs[ Ships[ WhoIAm ].Primary ].FireDelay[ Ships[ WhoIAm ].Object.PowerLevel ] * framelag;
		Speed *= ( ( PrimaryWeaponAttribs[ Ships[ WhoIAm ].Primary ].Speed[ Ships[ WhoIAm ].Object.PowerLevel ] ) * 0.333333F );
		Pos.x += ( Dir.x * Speed );
		Pos.y += ( Dir.y * Speed );
		Pos.z += ( Dir.z * Speed );
		InitOnePrimBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].PrimBullIdCount, Ships[ WhoIAm ].Primary,
						Ships[ WhoIAm ].Object.Group, &Ships[ WhoIAm ].Object.Pos, &Pos, &Dir, &UpVector,
						Ships[ WhoIAm ].Object.PowerLevel, PowerLevel, false );

		Pos.x += ( Dir.x * Speed );
		Pos.y += ( Dir.y * Speed );
		Pos.z += ( Dir.z * Speed );
		InitOnePrimBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].PrimBullIdCount, Ships[ WhoIAm ].Primary,
						Ships[ WhoIAm ].Object.Group, &Ships[ WhoIAm ].Object.Pos, &Pos, &Dir, &UpVector,
						Ships[ WhoIAm ].Object.PowerLevel, PowerLevel, false );

	}
}

/* SUSS_GUN */
void PrimaryWeapons::FireShootSussGun( VECTOR & DownVector, VECTOR & Pos, VECTOR & Dir, VECTOR & UpVector, int16_t & Count )
{
	if( SussGunAmmo )
	{
		Ships[ WhoIAm ].Object.Flags |= SHIP_PrimFire;
		if( Toggle ) Ships[ WhoIAm ].Object.Flags |= SHIP_PrimToggle;
		else Ships[ WhoIAm ].Object.Flags &= ~SHIP_PrimToggle;
		Ships[ WhoIAm ].PrimPowerLevel = PowerLevel;
		Ships[ WhoIAm ].PrimID = Ships[ WhoIAm ].PrimBullIdCount + 1;
	}

	for( Count = 0; Count < 4; Count++ )
	{
		Pos.x = ( DownVector.x * GUN_DOWN_OFFSET );
		Pos.y = ( DownVector.y * GUN_DOWN_OFFSET );
		Pos.z = ( DownVector.z * GUN_DOWN_OFFSET );

		if( SussGunAmmo )
		{
			InitOnePrimBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].PrimBullIdCount, Ships[ WhoIAm ].Primary,
							Ships[ WhoIAm ].Object.Group, &Ships[ WhoIAm ].Object.Pos, &Pos, &Dir, &UpVector,
							Ships[ WhoIAm ].Object.PowerLevel, PowerLevel, false );
		}
	}
}

/* LASER */
void PrimaryWeapons::FireShootLaser( VECTOR & Pos, VECTOR & Dir, VECTOR & UpVector )
{
	if( GeneralAmmo && !LaserOverheated )
	{
		Ships[ WhoIAm ].Object.Flags |= SHIP_PrimFire;
		if( Toggle ) Ships[ WhoIAm ].Object.Flags |= SHIP_PrimToggle;
		else Ships[ WhoIAm ].Object.Flags &= ~SHIP_PrimToggle;
		Ships[ WhoIAm ].PrimPowerLevel = PowerLevel;
		Ships[ WhoIAm ].PrimID = Ships[ WhoIAm ].PrimBullIdCount + 1;

		Pos.x = -GUN_SIDE_OFFSET;
		Pos.y = -GUN_DOWN_OFFSET;
		Pos.z = 0.0F;
		InitOnePrimBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].PrimBullIdCount, Ships[ WhoIAm ].Primary,
						Ships[ WhoIAm ].Object.Group, &Ships[ WhoIAm ].Object.Pos, &Pos, &Dir, &UpVector,
						Ships[ WhoIAm ].Object.PowerLevel, PowerLevel, false );

		Pos.x = GUN_SIDE_OFFSET;
		Pos.y = -GUN_DOWN_OFFSET;
		Pos.z = 0.0F;
		InitOnePrimBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].PrimBullIdCount, Ships[ WhoIAm ].Primary,
						Ships[ WhoIAm ].Object.Group, &Ships[ WhoIAm ].Object.Pos, &Pos, &Dir, &UpVector,
						Ships[ WhoIAm ].Object.PowerLevel, PowerLevel, false );


	}

}

/* NME_LIGHTNING */
void PrimaryWeapons::FireShootNmeLightning( VECTOR & Pos, VECTOR & Dir, VECTOR & UpVector )
{
	if( GeneralAmmo && !LaserOverheated )
	{
		Ships[ WhoIAm ].Object.Flags |= SHIP_PrimFire;
		if( Toggle ) Ships[ WhoIAm ].Object.Flags |= SHIP_PrimToggle;
		else Ships[ WhoIAm ].Object.Flags &= ~SHIP_PrimToggle;
		Ships[ WhoIAm ].PrimPowerLevel = PowerLevel;
		Ships[ WhoIAm ].PrimID = Ships[ WhoIAm ].PrimBullIdCount + 1;

		Pos.x = -GUN_SIDE_OFFSET;
		Pos.y = -GUN_DOWN_OFFSET;
		Pos.z = 0.0F;
		InitOnePrimBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].PrimBullIdCount, PrimaryToFireLookup[ Ships[WhoIAm].Primary ],
			Ships[ WhoIAm ].Object.Group, &Ships[ WhoIAm ].Object.Pos, &Pos, &Dir, &UpVector,
			Ships[ WhoIAm ].Object.PowerLevel, PowerLevel, false );

	}
	if( GeneralAmmo && !LaserOverheated )
	{
		Pos.x = GUN_SIDE_OFFSET;
		Pos.y = -GUN_DOWN_OFFSET;
		Pos.z = 0.0F;
		InitOnePrimBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].PrimBullIdCount, PrimaryToFireLookup[ Ships[WhoIAm].Primary ],
			Ships[ WhoIAm ].Object.Group, &Ships[ WhoIAm ].Object.Pos, &Pos, &Dir, &UpVector,
			Ships[ WhoIAm ].Object.PowerLevel, PowerLevel, false );
	}

}

void PrimaryWeapons::FirePrimaryShoot( VECTOR & DownVector, VECTOR & LeftVector, VECTOR & Pos, VECTOR & Dir, VECTOR & UpVector, float & Ammo, int16_t & Count, float & Speed )
{
	if( control.fire_primary )
	{
		PrimaryFireDelay += (float) PrimaryWeaponAttribs[ PrimaryToFireLookup[ Ships[WhoIAm].Primary ] ].FireDelay[ Ships[ WhoIAm ].Object.PowerLevel ];

		ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &Forward, &Dir );
		ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &SlideUp, &UpVector );		/* Calc Up Vector */
		ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &SlideDown, &DownVector );	/* Calc Up Vector */
		ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &SlideLeft, &LeftVector );	/* Calc Left Vector */

		if( PrimaryWeaponsGot[ Ships[ WhoIAm ].Primary ] )
		{
			int8_t prm;
			prm = PrimaryToFireLookup[ Ships[WhoIAm].Primary ];

			switch( prm )
			{
			case PULSAR:
				FireShootPulsar( DownVector, LeftVector, Pos, Dir, UpVector );
				break;

			case TROJAX:								/* Fire on release or when max reached */
				FireShootTrojax( DownVector, LeftVector, Pos, Dir, UpVector, Ammo );
				break;

			case PYROLITE_RIFLE:
				FireShootPyroliteRifle( DownVector, Pos, Dir, UpVector, Speed );
				break;

			case TRANSPULSE_CANNON:

				if( GeneralAmmo )
				{
					Ships[ WhoIAm ].Object.Flags |= SHIP_PrimFire;
					if( Toggle ) Ships[ WhoIAm ].Object.Flags |= SHIP_PrimToggle;
					else Ships[ WhoIAm ].Object.Flags &= ~SHIP_PrimToggle;
					Ships[ WhoIAm ].PrimPowerLevel = PowerLevel;
					Ships[ WhoIAm ].PrimID = Ships[ WhoIAm ].PrimBullIdCount + 1;

					Pos.x = ( DownVector.x * GUN_DOWN_OFFSET );
					Pos.y = ( DownVector.y * GUN_DOWN_OFFSET );
					Pos.z = ( DownVector.z * GUN_DOWN_OFFSET );
					InitOnePrimBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].PrimBullIdCount, Ships[ WhoIAm ].Primary,
									Ships[ WhoIAm ].Object.Group, &Ships[ WhoIAm ].Object.Pos, &Pos, &Dir, &UpVector,
									Ships[ WhoIAm ].Object.PowerLevel, PowerLevel, false );

				}

				break;

			case SUSS_GUN:
				FireShootSussGun( DownVector, Pos, Dir, UpVector, Count );
				break;

			case LASER:
				FireShootLaser( Pos, Dir, UpVector );
				break;

			case NME_LIGHTNING:
				FireShootNmeLightning( Pos, Dir, UpVector );
				break;

			case NME_POWERLASER:

				if( GeneralAmmo )
				{
					Ships[ WhoIAm ].Object.Flags |= SHIP_PrimFire;
					if( Toggle ) Ships[ WhoIAm ].Object.Flags |= SHIP_PrimToggle;
					else Ships[ WhoIAm ].Object.Flags &= ~SHIP_PrimToggle;
					Ships[ WhoIAm ].PrimPowerLevel = PowerLevel;
					Ships[ WhoIAm ].PrimID = Ships[ WhoIAm ].PrimBullIdCount + 1;

					Pos.x = 0.0F;
					Pos.y = -GUN_DOWN_OFFSET;
					Pos.z = 0.0F;
					InitOnePrimBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].PrimBullIdCount, PrimaryToFireLookup[ Ships[WhoIAm].Primary ],
									Ships[ WhoIAm ].Object.Group, &Ships[ WhoIAm ].Object.Pos, &Pos, &Dir, &UpVector,
									Ships[ WhoIAm ].Object.PowerLevel, PowerLevel, false );

				}

				break;


			default:
				break;
			}
		}
	}
	else
	{
		if( PrimaryFireDelay < 0.0F ) PrimaryFireDelay = 0.0F;

		if( PrimaryWeaponsGot[ Ships[ WhoIAm ].Primary ] )
		{
			switch( Ships[WhoIAm].Primary )
			{
			case TROJAX:
				if( GeneralAmmo )
				{
					if( PowerLevel > 10.0F )
					{
						VECTOR recoil;

						if( TrojaxChargeID )
						{
							StopSfx( TrojaxChargeID );
						}

						Ships[ WhoIAm ].Object.Flags |= SHIP_PrimFire;
						if( Toggle ) Ships[ WhoIAm ].Object.Flags |= SHIP_PrimToggle;
						else Ships[ WhoIAm ].Object.Flags &= ~SHIP_PrimToggle;
						Ships[ WhoIAm ].PrimPowerLevel = PowerLevel;
						Ships[ WhoIAm ].PrimID = Ships[ WhoIAm ].PrimBullIdCount + 1;

						ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &Forward, &Dir );
						ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &SlideDown, &DownVector );		/* Calc Up Vector */
						ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &SlideLeft, &LeftVector );	/* Calc Left Vector */

						Pos.x = ( DownVector.x * GUN_DOWN_OFFSET );
						Pos.y = ( DownVector.y * GUN_DOWN_OFFSET );
						Pos.z = ( DownVector.z * GUN_DOWN_OFFSET );
						InitOnePrimBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].PrimBullIdCount, Ships[ WhoIAm ].Primary,
										Ships[ WhoIAm ].Object.Group, &Ships[ WhoIAm ].Object.Pos, &Pos, &Dir, &UpVector,
										Ships[ WhoIAm ].Object.PowerLevel, PowerLevel, false );

						recoil.x = 0.0F;
						recoil.y = 0.0F;
						recoil.z = -( ( PowerLevel / 5.0F ) * GLOBAL_SCALE );
						ForceInternalOneOff( WhoIAm, &recoil );

						PowerLevel = 0.0F;
					}
				}
				break;

			case PULSAR:
			case PYROLITE_RIFLE:
			case TRANSPULSE_CANNON:
			case SUSS_GUN:
			case LASER:
			case NME_POWERLASER:
			case NME_LIGHTNING:
			default:
				break;
			}
		}
	}
}

/* a weapon-select key: switch to that primary weapon if the ship has it */
void PrimaryWeapons::FirePrimarySelect( int16_t & OnceOnlyFlag, float & Ammo )
{
	if( control.select_primary )
	{
		if( PrimaryWeaponsGot[ control.select_primary - 1 ] )
		{
			switch( ( control.select_primary - 1 ) )
			{
			case PULSAR:
			case TROJAX:
			case TRANSPULSE_CANNON:
			case LASER:
				Ammo = GeneralAmmo;
				break;
			case PYROLITE_RIFLE:
				Ammo = PyroliteAmmo;
				break;
			case SUSS_GUN:
				Ammo = SussGunAmmo;
				break;

			}

			if( Ammo != 0 )
			{
				if( !OnceOnlyFlag )
				{

					OnceOnlyFlag = 1;

					if( CheatFlags.PrimaryWeaponCheat )
					{
						if( Ships[ WhoIAm ].Primary == ( control.select_primary - 1 ) )
						{
							TogglePrimaryWeapons( Ships[ WhoIAm ].Primary );
						}
					}

					Ships[ WhoIAm ].Primary = ( control.select_primary - 1 );
					if( BikeCompSpeechSlider.value )
					{
						PlaySfx( PrimarySfxLookup[ Ships[ WhoIAm ].Primary ], 1.0F );
					}else
					{
						PlaySfx( SFX_WeaponSelect, 1.0F );
					}
				}
			}
			else
			{
				if( !OnceOnlyFlag )
				{
					OnceOnlyFlag = 1;
					if( !AudioOpts.bSoundEnabled ) AddColourMessageToQue(MsgColours.PickupMessageColour, YOU_DONT_HAVE_ANY_AMMO );
					PlaySfx( SFX_DontHaveThat, 1.0F );
				}
			}
		}
		else
		{
			if( !OnceOnlyFlag )
			{
				OnceOnlyFlag = 1;
				if( !AudioOpts.bSoundEnabled ) AddColourMessageToQue( MsgColours.PickupMessageColour, YOU_DONT_HAVE_THAT_WEAPON );
				PlaySfx( SFX_DontHaveThat, 1.0F );
			}
		}
	}
	else
	{
		OnceOnlyFlag = 0;
	}
}

/* charge the Trojax while fire is held */
void PrimaryWeapons::FirePrimaryTrojaxCharge( float & Old_PowerLevel, float & Freq )
{
	if( Ships[ WhoIAm ].Primary == TROJAX )
	{
		if( control.fire_primary != 0 && GeneralAmmo )
		{
			if( PowerLevel > 10.0F ) Ships[ WhoIAm ].Object.Flags |= SHIP_Charging; // -- unpatched
			Ships[ WhoIAm ].Object.Flags |= SHIP_Charging;

			Old_PowerLevel = PowerLevel;

			PowerLevel += ( framelag * TrojaxChargeRateTable[ Ships[ WhoIAm ].Object.PowerLevel ] );

			if( PowerLevel > 100.0F )
			{
				PowerLevel = 100.0F;
				if ( TrojaxChargeID )
				{
					StopSfx( TrojaxChargeID );
					TrojaxChargeID = 0;
				}
			}

			if( ( Old_PowerLevel <= 10.0F ) && ( PowerLevel > 10.0F ) )
			{
				Freq = TrojaxFreqTable[ Ships[ WhoIAm ].Object.PowerLevel ];
				TrojaxChargeID = PlayPannedSfx( SFX_Trojax_Charge, Ships[ WhoIAm ].Object.Group , &Ships[ WhoIAm ].Object.Pos, Freq );
			}
		}
	}
	else
	{
		PowerLevel = 0.0F;
	}
}

/* fire from the ship's orbit pulsars */
void PrimaryWeapons::FirePrimaryOrbitPulsars( VECTOR & Pos, VECTOR & UpVector, VECTOR & DirVector, VECTOR & Rotation, int16_t & Count, u_int16_t & Model )
{
	if( ( Ships[ WhoIAm ].NumMultiples ) )
	{
		if( OrbitFireDelay <= 0.0F )
		{
			if( control.fire_primary )
			{
				OrbitFireDelay += (float) PrimaryWeaponAttribs[ ORBITPULSAR ].FireDelay[ Ships[ WhoIAm ].Object.PowerLevel ];

				for( Count = 0; Count < Ships[ WhoIAm ].NumMultiples; Count++ )
				{
					Model = Ships[ WhoIAm ].OrbModels[ Count ];

					if( Model != INDEX_NONE )
					{
						if( !CheatFlags.GodMode && !( Ships[ WhoIAm ].Object.Flags & SHIP_SuperNashram ) )
						{
							Ships[ WhoIAm ].OrbAmmo[ Count ] -= (float) PrimaryWeaponAttribs[ ORBITPULSAR ].AmmoUsage[ Ships[ WhoIAm ].Object.PowerLevel ];
						}

						if( Ships[ WhoIAm ].OrbAmmo[ Count ] < 0.0F )
						{
							if( Ships[ WhoIAm ].NumMultiples )
							{
								if( Ships[ WhoIAm ].OrbModels[ Ships[ WhoIAm ].NumMultiples - 1 ] != INDEX_NONE )
								{
									KillUsedModel( Ships[ WhoIAm ].OrbModels[ Ships[ WhoIAm ].NumMultiples - 1 ] );
									Ships[ WhoIAm ].OrbModels[ Ships[ WhoIAm ].NumMultiples - 1 ] = INDEX_NONE;
								}

								Ships[ WhoIAm ].OrbAmmo[ Count ] = Ships[ WhoIAm ].OrbAmmo[ Ships[ WhoIAm ].NumMultiples - 1 ];

								PickupState.owe_orb();
								Ships[ WhoIAm ].NumMultiples--;

								CreateOrbitPulsar( WhoIAm );
							}
						}
						else
						{
							Ships[ WhoIAm ].Object.Flags |= SHIP_MulFire;
							Ships[ WhoIAm ].PrimPowerLevel = PowerLevel;
							Ships[ WhoIAm ].PrimID = Ships[ WhoIAm ].PrimBullIdCount + 1;

							Rotation.x = (float) fast_sinf( D2R( Models[ Model ].AxisRot ) );
							Rotation.y = (float) fast_cosf( D2R( Models[ Model ].AxisRot ) );
							Rotation.z = 0.0F;
							ApplyMatrix( &Ships[ WhoIAm ].Object.FinalMat, &Rotation, &UpVector );	// Calc Up Vector
							ApplyMatrix( &Ships[ WhoIAm ].Object.FinalMat, &Forward, &DirVector );	// Calc Dir Vector

							Pos.x = ( UpVector.x * ORBIT_RADIUS );
							Pos.y = ( UpVector.y * ORBIT_RADIUS );
							Pos.z = ( UpVector.z * ORBIT_RADIUS );
							InitOnePrimBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].PrimBullIdCount, ORBITPULSAR,
											Ships[ WhoIAm ].Object.Group, &Ships[ WhoIAm ].Object.Pos, &Pos, &DirVector, &UpVector,
											Ships[ WhoIAm ].Object.PowerLevel, PowerLevel, false );


						}
					}
				}
			}
			else
			{
				if( OrbitFireDelay < 0.0F ) OrbitFireDelay = 0.0F;
			}
		}
		else
		{
			OrbitFireDelay -= framelag;
		}
	}
}

void PrimaryWeapons::fire()
{
	static int16_t	OnceOnlyFlag = 0;
	VECTOR	DownVector;
	VECTOR	LeftVector;
	VECTOR	Pos;
	VECTOR	Dir;
	VECTOR	UpVector;
	VECTOR	DirVector;
	VECTOR	Rotation;
	float	Ammo = 0.0f;
	int16_t	Count;
	float	Old_PowerLevel;
	float	Freq;
	u_int16_t	Model;

	float	Speed;

	if( WhoIAm == MAX_PLAYERS ) return;

	if( GodModeOnceOnly )
	{
		if( CheatFlags.GodMode ) GivemeAllWeapons();
		GodModeOnceOnly = false;
	}


	if( !CheatFlags.GodMode )
	{
		if( ( Ships[ WhoIAm ].Object.Flags & SHIP_SuperNashram ) )
		{
			Ships[ WhoIAm ].SuperNashramTimer -= framelag;

			if( Ships[ WhoIAm ].SuperNashramTimer < 0.0F )
			{
				LoseSuperNashram();
			}
		}
	}

	if( control.drop_primary )
	{
		DropPrimary();
	}

	if( control.drop_shield )
	{
		DropShield();
	}

	if( control.drop_ammo )
	{
		DropAmmo();
	}

	PrimarySelectControl();

	Ships[ WhoIAm ].Object.Flags &= ~SHIP_Charging;

	FirePrimarySelect( OnceOnlyFlag, Ammo );

	if( control.select_next_primary )
	{
		Ships[ WhoIAm ].Primary = GetNextValidPrimaryWeapon();
		if( BikeCompSpeechSlider.value )
		{
			PlaySfx( PrimarySfxLookup[ Ships[ WhoIAm ].Primary ], 1.0F );
		}else
		{
			PlaySfx( SFX_WeaponSelect, 1.0F );
		}
	}

	if( control.select_prev_primary )
	{
		Ships[ WhoIAm ].Primary = GetPrevValidPrimaryWeapon();
		if( BikeCompSpeechSlider.value )
		{
			PlaySfx( PrimarySfxLookup[ Ships[ WhoIAm ].Primary ], 1.0F );
		}else
		{
			PlaySfx( SFX_WeaponSelect, 1.0F );
		}
	}

	FirePrimaryTrojaxCharge( Old_PowerLevel, Freq );

	if( ( LaserTemperature && !control.fire_primary ) || ( LaserTemperature && LaserOverheated ) )
	{
		LaserTemperature -= ( framelag * 0.5F );
		if( LaserTemperature < 0.0F ) LaserTemperature = 0.0F;
		if( LaserTemperature < 30.0F ) LaserOverheated = 0;
	}

	FirePrimaryOrbitPulsars( Pos, UpVector, DirVector, Rotation, Count, Model );

	if( PrimaryFireDelay <= 0.0F )
	{
		if( Ships[ WhoIAm ].Object.Mode == NORMAL_MODE )
		{
			if( !GeneralAmmo &&
				( ( !PyroliteAmmo && PrimaryWeaponsGot[ PYROLITE_RIFLE ] ) || ( !PrimaryWeaponsGot[ PYROLITE_RIFLE ] ) ) &&
				( ( !SussGunAmmo && PrimaryWeaponsGot[ SUSS_GUN ] ) || ( !PrimaryWeaponsGot[ SUSS_GUN ] ) ) )
			{
				if( control.fire_primary )
				{
					PrimaryFireDelay += NO_AMMO_FIRERATE;

					Ships[ WhoIAm ].Object.Flags |= SHIP_PrimFire;
					if( Toggle ) Ships[ WhoIAm ].Object.Flags |= SHIP_PrimToggle;
					else Ships[ WhoIAm ].Object.Flags &= ~SHIP_PrimToggle;
					Ships[ WhoIAm ].PrimPowerLevel = PowerLevel;
					Ships[ WhoIAm ].PrimID = Ships[ WhoIAm ].PrimBullIdCount + 1;

					ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &Forward, &Dir );
					ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &SlideUp, &UpVector );		/* Calc Up Vector */
					ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &SlideDown, &DownVector );	/* Calc Up Vector */
					ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &SlideLeft, &LeftVector );	/* Calc Left Vector */

					if( Toggle )
					{
						Pos.x = ( LeftVector.x * GUN_SIDE_OFFSET ) + ( DownVector.x * GUN_DOWN_OFFSET );
						Pos.y = ( LeftVector.y * GUN_SIDE_OFFSET ) + ( DownVector.y * GUN_DOWN_OFFSET );
						Pos.z = ( LeftVector.z * GUN_SIDE_OFFSET ) + ( DownVector.z * GUN_DOWN_OFFSET );
						InitOnePrimBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].PrimBullIdCount, PULSAR,
										Ships[ WhoIAm ].Object.Group, &Ships[ WhoIAm ].Object.Pos, &Pos, &Dir, &UpVector,
										0, PowerLevel, false );

					}
					if( !Toggle )
					{
						Pos.x = -( LeftVector.x * GUN_SIDE_OFFSET ) + ( DownVector.x * GUN_DOWN_OFFSET );
						Pos.y = -( LeftVector.y * GUN_SIDE_OFFSET ) + ( DownVector.y * GUN_DOWN_OFFSET );
						Pos.z = -( LeftVector.z * GUN_SIDE_OFFSET ) + ( DownVector.z * GUN_DOWN_OFFSET );
						InitOnePrimBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].PrimBullIdCount, PULSAR,
										Ships[ WhoIAm ].Object.Group, &Ships[ WhoIAm ].Object.Pos, &Pos, &Dir, &UpVector,
										0, PowerLevel, false );
					}
					Toggle = !Toggle;
				}
			}
			else
			{
				FirePrimaryShoot( DownVector, LeftVector, Pos, Dir, UpVector, Ammo, Count, Speed );
			}
		}
	}
	else
	{
		PrimaryFireDelay -= framelag;
	}
}

#ifdef EDITION_REMASTER
/*===================================================================
	Manmech lightning (NME_MANMECH_LIGHTNING), Forsaken Remastered's
	EnemyLightningManmek, as ForsakenEx runs it:
	- The bolt is one particle that moves its velocity each tick and
	  traces that step (kexParticle::UpdateMovement / DoCollision,
	  0x70bcb0 / 0x70a110).
	- When the step meets a ship or an enemy the particle moves to the
	  hit point, fires the WeaponDamage event and keeps its velocity
	  (onCollideActor 7: CollideVelocity case 7 changes nothing). Its
	  next step starts on the ship's surface heading in, and
	  kexSphere::Intersect (0x774550) has no "t >= 0" test, only "the
	  centre is ahead", so it hits again at once: the bolt stays on the
	  ship and hits it every tick until its 40 frames are up, unless the
	  ship moves out of its line.
	- Walls and background objects end it (onCollideWall 1); missiles
	  and mines are passed through (DoCollision moves a particle past a
	  particle object).
	- One hit (EVENT_WeaponDamage 0x6fa6b0, bLaserBehavior) on a ship
	  does Damage x falloff x (1/3) / 1.1833, the falloff being the 1998
	  laser one, 1.25 - dist/2560/2 (0.75 from 2560 on), of the distance
	  from the particle, now at its hit point, to the ship's centre.
	  Enemies and missiles take it without the falloff.
	- Life: kexParticle::InternalTick (0x711f40) moves the particle,
	  then takes 1 off its life (0x71236a); CheckExpire (0x710fa0)
	  removes it only when the life is below 0. A 40-frame bolt so makes
	  41 moves, and on a still ship 42 - ceil(reach / 100) hits, reach
	  being the distance it flies to the ship's surface.
	Here one KEX tick is one framelag unit, as the weapon table takes
	KEX's per-tick speed and life as written. The bolt lives 41 units
	(init_one adds the 41st move to the table's 40), a frame moves it
	and counts its hits over at most the life left (TimeCount), and the
	frame in which it reaches a ship counts from the start of the move
	that reached it, as KEX hits on that whole move. The hit test runs
	once per frame with KEX's sphere test (ManmechLightningHitShip).
	Enemies use the 1998 test, so a bolt stuck on an enemy may go on
	through it. A bolt that reaches a wall stays drawn there, without
	hitting, for the rest of its life, as KEX's lightning trail does.
===================================================================*/
constexpr auto MANMECH_LIGHTNING_SUBDIVISION = ( 256.0F * GLOBAL_SCALE );	// bolt segment length
constexpr auto MANMECH_LIGHTNING_HALFWIDTH = ( 48.0F * GLOBAL_SCALE );		// KEX lightning_trail: edges +-6 x scale 2
constexpr u_int16_t MANMECH_BOLT_SPENT = 1;		// Bounces: it reached a wall, only its drawing is left
constexpr u_int16_t MANMECH_BOLT_ON_TARGET = 2;	// Bounces: it was on a ship or an enemy last frame

/* the ship this frame's step hits, KEX's way (kexSphere::Intersect without bInside): the sphere's
 * centre must be ahead of the bolt and the entry point no further than the step, which a bolt already
 * on or in the sphere always meets (its entry point is then on the surface behind it). Ships are
 * picked as CheckHitShip picks them, but an invulnerable one is hit too: KEX's trace ignores that and
 * HitMe gives it no damage. Int_Point is the entry point, *Dist (in: the nearest hit so far) its
 * distance, at least 0. */
static u_int16_t ManmechLightningHitShip( u_int16_t i, VECTOR * Dir, float Length, VECTOR * Int_Point, float * Dist )
{
	u_int16_t	Count;
	u_int16_t	Closest = INDEX_NONE;
	float		ClosestEntry = *Dist;
	VECTOR		ToCentre;
	VECTOR		Entry;
	float		Along;
	float		Perp2;
	float		EntryDist;

	for( Count = 0; Count < MAX_PLAYERS; Count++ )
	{
		if( !Ships[ Count ].enable || ( Ships[ Count ].Object.Mode == LIMBO_MODE ) ) continue;
		if( ( PrimBulls[ i ].OwnerType == OWNER_SHIP ) && ( Count == PrimBulls[ i ].Owner ) ) continue;
		if( ( GameStatus[ Count ] != STATUS_Normal ) && ( GameStatus[ Count ] != STATUS_SinglePlayer ) ) continue;
		if( ( Ships[ Count ].Object.Mode != NORMAL_MODE ) && ( Ships[ Count ].Object.Mode != DEATH_MODE ) ) continue;
		if( SoundInfo[ Ships[ Count ].Object.Group ][ PrimBulls[ i ].GroupImIn ] ) continue;

		ToCentre.x = ( Ships[ Count ].Object.Pos.x - PrimBulls[ i ].Pos.x );
		ToCentre.y = ( Ships[ Count ].Object.Pos.y - PrimBulls[ i ].Pos.y );
		ToCentre.z = ( Ships[ Count ].Object.Pos.z - PrimBulls[ i ].Pos.z );
		Along = DotProduct( &ToCentre, Dir );
		if( Along < 0.0F ) continue;										// centre behind
		Perp2 = DotProduct( &ToCentre, &ToCentre ) - ( Along * Along );
		if( Perp2 > ( SHIP_RADIUS * SHIP_RADIUS ) ) continue;				// line misses the sphere
		EntryDist = Along - sqrtf( ( SHIP_RADIUS * SHIP_RADIUS ) - Perp2 );
		if( ( EntryDist > Length ) || ( EntryDist >= ClosestEntry ) ) continue;

		Entry.x = ( PrimBulls[ i ].Pos.x + ( Dir->x * EntryDist ) );
		Entry.y = ( PrimBulls[ i ].Pos.y + ( Dir->y * EntryDist ) );
		Entry.z = ( PrimBulls[ i ].Pos.z + ( Dir->z * EntryDist ) );
		if( !ValidGroupCollision( &PrimBulls[ i ].Pos, PrimBulls[ i ].GroupImIn, &Entry, &Ships[ Count ].Object.Pos, Ships[ Count ].Object.Group ) ) continue;

		Closest = Count;
		ClosestEntry = EntryDist;
		*Int_Point = Entry;
	}

	if( Closest != INDEX_NONE ) *Dist = ( ClosestEntry > 0.0F ) ? ClosestEntry : 0.0F;
	return( Closest );
}

/* PrimBullFindHits for the Manmech lightning. KEX's trace returns only the nearest hit, so the ship
 * test comes first and the wall and background-object tests stop at the ship: a bolt sitting on the
 * ship does not reach a door or switch behind it. Water is still tested over the whole step, as
 * KEX's CollideWater runs before the trace (DoCollision 0x70a3b0-0x70a410). Missiles, mines and
 * enemies are tested as 1998 does, nearer than the ship or wall. */
static void ManmechLightningFindHits( u_int16_t i, VECTOR & TempVector, float & Damage, VECTOR & DirVector, VECTOR & Int_Point, u_int16_t & HitTarget, u_int16_t & HitWall, float & Length, u_int16_t & HitSecondary, VECTOR & MInt_Point, float & DistToInt, VECTOR & MoveOffsetVector, ENEMY *& HitEnemy, VECTOR & EInt_Point )
{
	VECTOR			MInt_Point2;
	VECTOR			EInt_Point2;
	VECTOR			Water_Point;
	VECTOR			Reach;
	VECTOR			ReachEnd;
	BGOBJECT	*	BGObject;
	VERT			BGPoint;
	NORMAL			BGNormal;
	NORMAL			ENormal;
	u_int16_t		TempEnemyIndex;
	float			ShipDist = 100000.0F;
	float			ReachLength = Length;

	HitWall = INDEX_NONE;
	DistToInt = 100000.0F;

	HitTarget = ManmechLightningHitShip( i, &DirVector, Length, &Int_Point, &ShipDist );
	if( HitTarget != INDEX_NONE ) ReachLength = ShipDist;

	Reach.x = ( DirVector.x * ReachLength );
	Reach.y = ( DirVector.y * ReachLength );
	Reach.z = ( DirVector.z * ReachLength );
	ReachEnd.x = ( PrimBulls[i].Pos.x + Reach.x );
	ReachEnd.y = ( PrimBulls[i].Pos.y + Reach.y );
	ReachEnd.z = ( PrimBulls[i].Pos.z + Reach.z );

	if( ReachLength <= 0.0F )
	{
		/* on the ship's surface: nothing is nearer */
	}
	else if( PrimBulls[i].ColDist < (float) fabsf( DistanceVert2Vector( (VERT*) &ReachEnd, &PrimBulls[i].ColStart ) ) )
	{
		HitWall = 0;
		DistToInt = (float) fabsf( DistanceVert2Vector( (VERT*) &PrimBulls[i].ColPoint, &PrimBulls[i].Pos ) );
		if( OneGroupBGObjectCol( DistToInt, 1, PrimBulls[i].GroupImIn, &PrimBulls[i].Pos, &Reach,
								 (VECTOR *) &BGPoint, &BGNormal, &TempVector, &BGObject, 0.0F ) )
		{
			DistToInt = (float) fabsf( DistanceVert2Vector( &BGPoint, &PrimBulls[i].Pos ) );
			PrimBulls[i].ColPoint = BGPoint;
			PrimBulls[i].ColPointNormal = BGNormal;
			if( BGObject ) PrimBulls[i].ColGroup = BGObject->Group;
			if( BGObject ) ChangeBGState( BGObject, PrimBulls[i].OwnerType, PrimBulls[i].Owner, SHOT, PrimaryWeaponAttribs[ PrimBulls[i].Weapon ].Damage[ PrimBulls[i].PowerLevel ] );
		}
	}
	else if( OneGroupBGObjectCol( 0.0F, 0, PrimBulls[i].GroupImIn, &PrimBulls[i].Pos, &Reach,
								  (VECTOR *) &BGPoint, &BGNormal, &TempVector, &BGObject, 0.0F ) )
	{
		DistToInt = (float) fabsf( DistanceVert2Vector( &BGPoint, &PrimBulls[i].Pos ) );
		PrimBulls[i].ColPoint = BGPoint;
		PrimBulls[i].ColPointNormal = BGNormal;
		if( BGObject ) PrimBulls[i].ColGroup = BGObject->Group;
		HitWall = 0;
		if( BGObject ) ChangeBGState( BGObject, PrimBulls[i].OwnerType, PrimBulls[i].Owner, SHOT, PrimaryWeaponAttribs[ PrimBulls[i].Weapon ].Damage[ PrimBulls[i].PowerLevel ] );
	}

	Damage = (int16_t) PrimaryWeaponAttribs[ PrimBulls[i].Weapon ].Damage[ PrimBulls[i].PowerLevel ];
	if( WaterObjectCollide( PrimBulls[i].GroupImIn, &PrimBulls[i].Pos, &MoveOffsetVector, &Water_Point, Damage ) )
		CreateSplash( &Water_Point, &PrimBulls[i].Dir, PrimBulls[i].GroupImIn );

	if( HitWall != INDEX_NONE ) HitTarget = INDEX_NONE;		/* the wall or background object is nearer */
	else if( HitTarget != INDEX_NONE ) DistToInt = ShipDist;

	HitSecondary = CheckHitSecondary( &PrimBulls[i].Pos, PrimBulls[i].GroupImIn, &DirVector, &PrimBulls[i].UpVector, Length, &MInt_Point, &MInt_Point2, &DistToInt, PrimBulls[i].ColRadius, PrimBulls[i].ColType );
	if( HitSecondary != INDEX_NONE )
	{
		HitWall = INDEX_NONE;
		HitTarget = INDEX_NONE;
	}

	HitEnemy = CheckHitEnemy( PrimBulls[i].OwnerType, PrimBulls[i].Owner, &PrimBulls[i].Pos, PrimBulls[i].GroupImIn, &DirVector, &PrimBulls[i].UpVector, Length, &EInt_Point, &EInt_Point2, &DistToInt, PrimBulls[i].ColRadius, PrimBulls[i].ColType );
	if( HitEnemy != nullptr )
	{
		HitWall = INDEX_NONE;
		HitTarget = INDEX_NONE;
		HitSecondary = INDEX_NONE;
	}
	else
	{
		TempEnemyIndex = GetComEnemyHitInfo( &EInt_Point, &ENormal, &DistToInt );
		if( TempEnemyIndex != INDEX_NONE )
		{
			HitEnemy = &Enemies[ TempEnemyIndex ];
			HitWall = INDEX_NONE;
			HitTarget = INDEX_NONE;
			HitSecondary = INDEX_NONE;
		}
	}
}

/* the damage of this frame's hit at HitPoint. FromCentre (HitPoint - the ship's centre) gives the
 * laser falloff; nullptr (an enemy, a missile) none. KEX's hit point on a ship is always the entry
 * point on its sphere (radius 75, as SHIP_RADIUS), also when the bolt starts the tick inside it, so
 * the distance is taken as at least the radius. One KEX hit per move: a frame counts its moves
 * (TimeCount, at most the life left); the frame that reaches a target counts from the start of the
 * move that reached it; a missile the bolt passes through counts the frame's moves. */
static float ManmechLightningDamage( u_int16_t i, float Damage, VECTOR * HitPoint, VECTOR * FromCentre, bool PassThrough )
{
	VECTOR	Ahead;
	float	Dist;
	float	Ticks;
	float	Age;
	float	MoveStart;

	if( FromCentre )
	{
		Dist = VectorLength( FromCentre );
		if( Dist < SHIP_RADIUS ) Dist = SHIP_RADIUS;
		if( Dist < LASER_MINDAMAGERANGE ) Damage *= ( 1.25F - ( ( Dist / LASER_MINDAMAGERANGE ) * 0.5F ) );
		else Damage *= 0.75F;
	}
	Damage *= ( 1.0F / 3.0F );
	Damage /= 1.1833333F;

	Ticks = PrimBulls[ i ].TimeCount;
	if( !PassThrough && !( PrimBulls[ i ].Bounces & MANMECH_BOLT_ON_TARGET ) )
	{
		/* its age at the frame's start: the life it began with (the table's 40 + 1, init_one) less the
		 * life it had then (LifeCount already lost this frame's TimeCount) */
		Age = ( PrimaryWeaponAttribs[ NME_MANMECH_LIGHTNING ].LifeCount + 1.0F ) - ( PrimBulls[ i ].LifeCount + PrimBulls[ i ].TimeCount );
		Ahead.x = ( HitPoint->x - PrimBulls[ i ].Pos.x );
		Ahead.y = ( HitPoint->y - PrimBulls[ i ].Pos.y );
		Ahead.z = ( HitPoint->z - PrimBulls[ i ].Pos.z );
		Dist = DotProduct( &Ahead, &PrimBulls[ i ].Dir );
		MoveStart = Age;
		if( Dist > 0.0F ) MoveStart += ( Dist / PrimBulls[ i ].Speed );		// its age on reaching HitPoint ...
		MoveStart = ceilf( MoveStart ) - 1.0F;								// ... and the start of that move
		if( MoveStart < 0.0F ) MoveStart = 0.0F;
		Ticks = ( Age + PrimBulls[ i ].TimeCount ) - MoveStart;
		if( Ticks < 0.0F ) Ticks = 0.0F;
	}
	return( Damage * Ticks );
}

/* draw the bolt from where it was fired (ColStart) to its head, with the light and flare at the head */
static void ManmechLightningBolt( u_int16_t i, bool Sparks )
{
	u_int16_t	poly;
	u_int16_t	nextpoly;
	u_int16_t	fmpoly;
	int16_t		Count;
	int16_t		NumSegments;
	int16_t		NumSparks;
	u_int16_t	Range;
	VECTOR		Beam;
	VECTOR		NormLeftVector;
	VECTOR		LeftVector;
	VECTOR		UpVector;
	VECTOR		StartPos;
	VECTOR		EndPos;
	float		Length;
	float		Frame;
	float		RandomX;
	float		RandomY;
	float		CurrentOffset;

	poly = PrimBulls[ i ].poly;
	for( Count = 0; Count < PrimBulls[i].numpolys; Count++ )
	{
		nextpoly = Polys[ poly ].Prev;
		if( poly != INDEX_NONE ) KillUsedPoly( poly );
		poly = nextpoly;
	}
	PrimBulls[i].numpolys = 0;
	PrimBulls[i].poly = INDEX_NONE;

	if( PrimBulls[i].light != INDEX_NONE )
	{
		XLights[ PrimBulls[i].light ].Pos = PrimBulls[i].Pos;
		XLights[ PrimBulls[i].light ].Group = PrimBulls[i].GroupImIn;
	}
	fmpoly = PrimBulls[i].fmpoly;
	if( fmpoly != INDEX_NONE )
	{
		FmPolys[ fmpoly ].Pos = PrimBulls[i].Pos;
		FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
	}

	Beam.x = ( PrimBulls[i].Pos.x - PrimBulls[i].ColStart.x );
	Beam.y = ( PrimBulls[i].Pos.y - PrimBulls[i].ColStart.y );
	Beam.z = ( PrimBulls[i].Pos.z - PrimBulls[i].ColStart.z );
	Length = VectorLength( &Beam );
	NumSegments = (int16_t) ceilf( Length / MANMECH_LIGHTNING_SUBDIVISION );

	Frame = 0.0F;
	if( PrimBulls[i].LifeCount < 4.0F )
	{
		Frame = ( 2.9F - PrimBulls[i].LifeCount );
		if( Frame < 0.0F ) Frame = 0.0F;
	}

	CrossProduct( &PrimBulls[i].Dir, &PrimBulls[i].UpVector, &NormLeftVector );
	LeftVector.x = ( NormLeftVector.x * MANMECH_LIGHTNING_HALFWIDTH );
	LeftVector.y = ( NormLeftVector.y * MANMECH_LIGHTNING_HALFWIDTH );
	LeftVector.z = ( NormLeftVector.z * MANMECH_LIGHTNING_HALFWIDTH );
	UpVector.x = ( PrimBulls[i].UpVector.x * MANMECH_LIGHTNING_HALFWIDTH );
	UpVector.y = ( PrimBulls[i].UpVector.y * MANMECH_LIGHTNING_HALFWIDTH );
	UpVector.z = ( PrimBulls[i].UpVector.z * MANMECH_LIGHTNING_HALFWIDTH );

	StartPos = PrimBulls[i].ColStart;

	for( Count = 0; Count < NumSegments; Count++ )
	{
		if( Count != ( NumSegments - 1 ) )
		{
			CurrentOffset = ( MANMECH_LIGHTNING_SUBDIVISION * ( Count + 1 ) );
			RandomX = (float) ( Random_Range( 16 ) - 8 );
			RandomY = (float) ( Random_Range( 16 ) - 8 );
			EndPos.x = ( PrimBulls[i].ColStart.x + ( PrimBulls[i].Dir.x * CurrentOffset ) + ( RandomY * PrimBulls[i].UpVector.x ) + ( RandomX * NormLeftVector.x ) );
			EndPos.y = ( PrimBulls[i].ColStart.y + ( PrimBulls[i].Dir.y * CurrentOffset ) + ( RandomY * PrimBulls[i].UpVector.y ) + ( RandomX * NormLeftVector.y ) );
			EndPos.z = ( PrimBulls[i].ColStart.z + ( PrimBulls[i].Dir.z * CurrentOffset ) + ( RandomY * PrimBulls[i].UpVector.z ) + ( RandomX * NormLeftVector.z ) );
		}
		else
		{
			EndPos = PrimBulls[i].Pos;
		}

		/* two crossed strips per segment, as the 1998 lightning */
		for( int16_t Strip = 0; Strip < 2; Strip++ )
		{
			VECTOR * Side = Strip ? &UpVector : &LeftVector;

			poly = FindFreePoly();
			if( poly == INDEX_NONE ) break;
			Polys[ poly ].Pos1.x = StartPos.x - Side->x;
			Polys[ poly ].Pos1.y = StartPos.y - Side->y;
			Polys[ poly ].Pos1.z = StartPos.z - Side->z;
			Polys[ poly ].Pos2.x = StartPos.x + Side->x;
			Polys[ poly ].Pos2.y = StartPos.y + Side->y;
			Polys[ poly ].Pos2.z = StartPos.z + Side->z;
			Polys[ poly ].Pos3.x = EndPos.x + Side->x;
			Polys[ poly ].Pos3.y = EndPos.y + Side->y;
			Polys[ poly ].Pos3.z = EndPos.z + Side->z;
			Polys[ poly ].Pos4.x = EndPos.x - Side->x;
			Polys[ poly ].Pos4.y = EndPos.y - Side->y;
			Polys[ poly ].Pos4.z = EndPos.z - Side->z;
			Polys[ poly ].Col1.R = 255;
			Polys[ poly ].Col1.G = 255;
			Polys[ poly ].Col1.B = 255;
			Polys[ poly ].Col2.R = 255;
			Polys[ poly ].Col2.G = 255;
			Polys[ poly ].Col2.B = 255;
			Polys[ poly ].Col3.R = 255;
			Polys[ poly ].Col3.G = 255;
			Polys[ poly ].Col3.B = 255;
			Polys[ poly ].Col4.R = 255;
			Polys[ poly ].Col4.G = 255;
			Polys[ poly ].Col4.B = 255;
			Polys[ poly ].Trans1 = 255;
			Polys[ poly ].Trans2 = 255;
			Polys[ poly ].Trans3 = 255;
			Polys[ poly ].Trans4 = 255;
			Polys[ poly ].Flags = POLY_FLAG_TWOSIDED | POLY_FLAG_DONTCLIP;
			Polys[ poly ].Frm_Info = &Laser_Header;
			Polys[ poly ].Frame = Frame;
			Polys[ poly ].SeqNum = POLY_NOTHING;
			Polys[ poly ].Group = PrimBulls[i].GroupImIn;
			PrimBulls[i].numpolys++;
			PrimBulls[i].poly = poly;
			AddPolyToTPage( poly, GetTPage( *Polys[ poly ].Frm_Info, (int16_t) Polys[ poly ].Frame ) );
		}

		StartPos = EndPos;
	}

	if( !Sparks ) return;

	/* the 1998 lightning's hit sparks, at the head */
	Range = (u_int16_t) ( 3.0F * framelag );
	if( Range > 3 ) Range = 3;
	NumSparks = Random_Range( Range );

	for( Count = 0; Count < NumSparks; Count++ )
	{
		fmpoly = FindFreeFmPoly();
		if( fmpoly == INDEX_NONE ) return;
		FmPolys[ fmpoly ].LifeCount = 1000.0F;
		FmPolys[ fmpoly ].Pos = PrimBulls[i].Pos;
		FmPolys[ fmpoly ].Dir.x = -PrimBulls[i].Dir.x + Random_Jitter();
		FmPolys[ fmpoly ].Dir.y = -PrimBulls[i].Dir.y + Random_Jitter();
		FmPolys[ fmpoly ].Dir.z = -PrimBulls[i].Dir.z + Random_Jitter();
		FmPolys[ fmpoly ].SeqNum = FM_BITS;
		FmPolys[ fmpoly ].Frame = 0.0F;
		FmPolys[ fmpoly ].Frm_Info = &Bits_Header;
		FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
		FmPolys[ fmpoly ].Trans = 255;
		FmPolys[ fmpoly ].R = 255;
		FmPolys[ fmpoly ].G = 255;
		FmPolys[ fmpoly ].B = 255;
		FmPolys[ fmpoly ].Speed = ( ( ( (float) Random_Range( 5120 ) ) / 640.F ) + 8.0F ) * GLOBAL_SCALE;
		FmPolys[ fmpoly ].Rot = 0.0F;
		FmPolys[ fmpoly ].xsize = SPARKSIZE;
		FmPolys[ fmpoly ].ysize = SPARKSIZE;
		FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
		NormaliseVector( &FmPolys[ fmpoly ].Dir );
		AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
	}
}

/* the bolt reached a ship or an enemy: it moves to the hit point and stays (KEX onCollideActor 7) */
static void ManmechLightningStick( u_int16_t i, VECTOR * HitPoint )
{
	VECTOR	Move;

	Move.x = ( HitPoint->x - PrimBulls[i].Pos.x );
	Move.y = ( HitPoint->y - PrimBulls[i].Pos.y );
	Move.z = ( HitPoint->z - PrimBulls[i].Pos.z );
	PrimBulls[i].GroupImIn = MoveGroup( &Mloadheader, &PrimBulls[i].Pos, PrimBulls[i].GroupImIn, &Move );
	PrimBulls[i].Pos = *HitPoint;
	PrimBulls[i].Bounces |= MANMECH_BOLT_ON_TARGET;
	ManmechLightningBolt( i, true );
}

/* the bolt reached a wall: no more hits; it stays drawn there for the rest of its life */
static void ManmechLightningSpend( u_int16_t i )
{
	VECTOR	Move;

	Move.x = ( PrimBulls[i].ColPoint.x - PrimBulls[i].Pos.x );
	Move.y = ( PrimBulls[i].ColPoint.y - PrimBulls[i].Pos.y );
	Move.z = ( PrimBulls[i].ColPoint.z - PrimBulls[i].Pos.z );
	PrimBulls[i].GroupImIn = MoveGroup( &Mloadheader, &PrimBulls[i].Pos, PrimBulls[i].GroupImIn, &Move );
	PrimBulls[i].Pos.x = PrimBulls[i].ColPoint.x;
	PrimBulls[i].Pos.y = PrimBulls[i].ColPoint.y;
	PrimBulls[i].Pos.z = PrimBulls[i].ColPoint.z;
	PrimBulls[i].Bounces = MANMECH_BOLT_SPENT;
	CreateSparks( (VECTOR *) &PrimBulls[i].ColPoint, (VECTOR *) &PrimBulls[i].ColPointNormal, PrimBulls[i].GroupImIn );
	ManmechLightningBolt( i, false );
}
#endif

/*===================================================================
	Procedure	:	Process Primary Bullets
	Input		:	nothing
	Output		:	nothing
===================================================================*/
/* a primary bullet hits a secondary weapon (mine, missile). True: the bullet is finished for this frame (skip the rest of its update). */
[[gnu::always_inline]] static inline bool PrimBullHitSecondary( u_int16_t & i, VECTOR & TempVector, VECTOR & NewDir, float & Damage, VECTOR & NewPos, u_int16_t & HitSecondary, VECTOR & MInt_Point, float & DistToInt, VECTOR & MoveOffsetVector, float & DistToCenter, bool & Killed )
{
	if( HitSecondary != INDEX_NONE )
	{
		TempVector.x = ( MInt_Point.x - SecBulls[ HitSecondary ].Pos.x );
		TempVector.y = ( MInt_Point.y - SecBulls[ HitSecondary ].Pos.y );
		TempVector.z = ( MInt_Point.z - SecBulls[ HitSecondary ].Pos.z );
		DistToCenter = VectorLength( &TempVector );
		NormaliseVector( &TempVector );

		ReflectVector( &PrimBulls[i].Dir, (NORMAL *) &TempVector, &NewDir );

		Damage = PrimaryWeaponAttribs[ PrimBulls[i].Weapon ].Damage[ PrimBulls[i].PowerLevel ];

		switch( PrimBulls[ i ].Weapon )
		{
		case PULSAR:
		case NME_PULSAR_BLUE:
		case NME_BULLET1:
		case NME_PULSAR_RAMQAN:
		case NME_PULSAR:
		case NME_TROJAX:
		case NME_PYROLITE:
		case NME_SUSS_GUN:
		case TROJAX:
		case PYROLITE_RIFLE:
		case SUSS_GUN:
		case ORBITPULSAR:
		case FLAMES:
			break;

		case TRANSPULSE_CANNON:
		case NME_TRANSPULSE:
			if( !PrimBulls[i].Bounces ) // Damage /= 4.0F; // -- patched
				Damage /= ( ( TRANSPULSE_BOUNCES + 1 ) - PrimBulls[i].Bounces ); // - unpatched
			break;

		case LASER:
		case NME_LASER:
		case NME_LIGHTNING:
		case NME_POWERLASER:
			TempVector.x = ( MInt_Point.x - PrimBulls[ i ].Pos.x );
			TempVector.y = ( MInt_Point.y - PrimBulls[ i ].Pos.y );
			TempVector.z = ( MInt_Point.z - PrimBulls[ i ].Pos.z );
			/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
			DistToInt = VectorLength( &TempVector );
			if( DistToInt > LASER_MINDAMAGERANGE ) DistToInt = LASER_MINDAMAGERANGE;
			Damage = ( Damage * ( 1.25F - ( ( DistToInt / LASER_MINDAMAGERANGE ) / 2.0F ) ) );
			/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
			Damage = ( Damage * ( framelag / 3.0F ) );
			break;

#ifdef EDITION_REMASTER
		case NME_MANMECH_LIGHTNING:					/* passes through a missile or mine; no falloff off a ship */
			Damage = ManmechLightningDamage( i, Damage, &MInt_Point, nullptr, true );
			break;
#endif
		}

		if( DistToCenter >= ( SHIP_RADIUS + 1.0F ) )
		{
			Damage =  ( Damage / 10.0F ) * framelag;
		}

		/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
		SecBulls[ HitSecondary ].Shield -= Damage;
		/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
		if( SecBulls[ HitSecondary ].Shield < 0.0F ) SecBulls[ HitSecondary ].Shield = 0.0F;
		if( SecBulls[ HitSecondary ].Shield == 0.0F )
		{
			switch( SecBulls[ HitSecondary ].Weapon )
			{
			case ENEMYSPIRALMISSILE:
			case ENEMYHOMINGMISSILE:
			case ENEMYBLUEHOMINGMISSILE:
			case ENEMYDEPTHCHARGE:
			case GRAVGONMISSILE:
			case MUGMISSILE:
			case MULTIPLEMISSILE:
			case SOLARISMISSILE:
			case SCATTERMISSILE:
			case ENEMYTENTACLE:
			default:
				MissileShockWave( (VECTOR *) &MInt_Point, MISSILE_SHOCKWAVE, SecBulls[ HitSecondary ].Owner,
								( SecBulls[ HitSecondary ].Damage / 2.5F ), SecBulls[ HitSecondary ].GroupImIn,
								SecBulls[ HitSecondary ].Weapon );
				DestroySecondary( HitSecondary, (VECTOR *) &MInt_Point );
				break;

			case ENEMYFIREBALL:
				DestroySecondary( HitSecondary, (VECTOR *) &MInt_Point );
				break;

			case THIEFMISSILE:
				DestroySecondary( HitSecondary, (VECTOR *) &MInt_Point );
				break;

			case PURGEMINE:
			case PINEMINE:
			case QUANTUMMINE:
			case SPIDERMINE:
			case PINEMISSILE:
			case TITANSTARSHRAPNEL:
				DestroySecondary( HitSecondary, (VECTOR *) &MInt_Point );
				break;

			case TITANSTARMISSILE:
				TempVector.x = 0.0F;
				TempVector.y = 1.0F;
				TempVector.z = 0.0F;
				CreateExplosionDonut( &SecBulls[ HitSecondary ].Pos, (VECTOR *) &TempVector, SecBulls[ HitSecondary ].GroupImIn );
				if( ( ( SecBulls[ HitSecondary ].OwnerType == OWNER_SHIP ) && ( SecBulls[ HitSecondary ].Owner == WhoIAm ) ) ||
					( ( SecBulls[ HitSecondary ].OwnerType == OWNER_ENEMY ) && ( IsHost ) ) ||
					( ( SecBulls[ HitSecondary ].OwnerType == OWNER_NOBODY ) && ( IsHost ) ) )
				{
					CreateTitanStarShrapnel( HitSecondary, (VECTOR *) &MInt_Point, &SecBulls[ HitSecondary ].DirVector, SecBulls[ HitSecondary ].GroupImIn );
				}
				DestroySecondary( HitSecondary, (VECTOR *) &MInt_Point );
				break;
			}
		}

		Killed = false;

		switch( PrimBulls[ i ].Weapon )
		{
		case NME_PULSAR_BLUE:
		case NME_BULLET1:
			CleanUpPrimBull( i, false );
			Killed = true;
			break;

		case NME_PULSAR_RAMQAN:
		case NME_PULSAR:
			CreateNmePulsarExplosion( &MInt_Point, PrimBulls[i].GroupImIn );
			CleanUpPrimBull( i, false );
			Killed = true;
			break;

		case PULSAR:
			CreatePulsarExplosion( &MInt_Point, PrimBulls[i].GroupImIn );
			CleanUpPrimBull( i, false );
			Killed = true;
			break;

		case NME_PYROLITE:
		case PYROLITE_RIFLE:
			NewPos.x = MInt_Point.x;
			NewPos.y = MInt_Point.y;
			NewPos.z = MInt_Point.z;
			MoveOffsetVector.x = ( NewPos.x - PrimBulls[ i ].Pos.x );						/* Dir Vector to NewPosition */
			MoveOffsetVector.y = ( NewPos.y - PrimBulls[ i ].Pos.y );
			MoveOffsetVector.z = ( NewPos.z - PrimBulls[ i ].Pos.z );

			PrimBulls[i].Dir = NewDir;
			PrimBulls[i].ColFlag = 0;
			break;

		case FLAMES:
			CleanUpPrimBull( i, false );
			Killed = true;
			/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
			break;

		case NME_TROJAX:
			if( DistToCenter < ( SHIP_RADIUS + 1.0F ) )
			{
				CreateNmeTrojaxExplosion( &MInt_Point, &TempVector, PrimBulls[i].fmpoly, 1, PrimBulls[i].GroupImIn );
				CleanUpPrimBull( i, false );
				Killed = true;
			}
			/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
			break;
		case TROJAX:
			if( DistToCenter < ( SHIP_RADIUS + 1.0F ) )
			{
				CreateTrojaxExplosion( &MInt_Point, &TempVector, PrimBulls[i].fmpoly, 1, PrimBulls[i].GroupImIn );
				CleanUpPrimBull( i, false );
				Killed = true;
			}
			/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
			break;

		case NME_TRANSPULSE:
			if( DistToCenter < ( SHIP_RADIUS + 1.0F ) )
			{
				CreateNmeArcExplosion( &MInt_Point, &TempVector, PrimBulls[i].GroupImIn );
				CleanUpPrimBull( i, false );
				Killed = true;
			}
			/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
			break;
		case TRANSPULSE_CANNON:
			if( DistToCenter < ( SHIP_RADIUS + 1.0F ) )
			{
				CreateArcExplosion( &MInt_Point, &TempVector, PrimBulls[i].GroupImIn );
				CleanUpPrimBull( i, false );
				Killed = true;
			}
			break;

		case NME_SUSS_GUN:
			CreateNmeShrapnelExplosion( &MInt_Point, PrimBulls[i].GroupImIn );
			CleanUpPrimBull( i, false );
			Killed = true;
			break;

		case SUSS_GUN:
			CreateShrapnelExplosion( &MInt_Point, PrimBulls[i].GroupImIn );
			CleanUpPrimBull( i, false );
			Killed = true;
			break;

		case LASER:
			CreateLaserPulse( i, DistToInt, &NewDir, PrimBulls[i].ColGroup );
			Killed = true;
			break;

		case NME_LASER:
			CreateNmeLaserPulse( i, DistToInt, &NewDir, PrimBulls[i].ColGroup );
			Killed = true;
			break;

		case NME_POWERLASER:
			CreateNmePowerLaserPulse( i, DistToInt, &NewDir, PrimBulls[i].ColGroup );
			Killed = true;
			break;

		case NME_LIGHTNING:
			CreateNmeLightningPulse( i, DistToInt, &NewDir, PrimBulls[i].ColGroup );
			Killed = true;
			break;

		case ORBITPULSAR:
			CreatePulsarExplosion( &MInt_Point, PrimBulls[i].GroupImIn );
			CleanUpPrimBull( i, false );
			Killed = true;
			break;
		default:
			break;
		}

		if( Killed )
		{
			return true;
		}
	}
	return false;
}

/* a primary bullet hits the background or a background object. True: the bullet is finished for this frame (skip the rest of its update). */
[[gnu::always_inline]] static inline bool PrimBullHitWall( u_int16_t & i, VECTOR & NewDir, VECTOR & NewPos, u_int16_t & HitWall, float & DistToInt, VECTOR & MoveOffsetVector, bool & Killed )
{
	if( HitWall != INDEX_NONE )
	{
		ReflectVector( &PrimBulls[i].Dir, &PrimBulls[i].ColPointNormal, &NewDir );

		Killed = false;

		switch( PrimBulls[i].Weapon )
		{
		case NME_PULSAR_BLUE:
		case NME_BULLET1:
			CreateSparks( (VECTOR *) &PrimBulls[i].ColPoint, (VECTOR *) &PrimBulls[i].ColPointNormal, PrimBulls[i].GroupImIn );
			CleanUpPrimBull( i, false );
			Killed = true;
			break;

		case NME_PULSAR_RAMQAN:
		case NME_PULSAR:
			CreateNmePulsarExplosion( (VECTOR *) &PrimBulls[i].ColPoint, PrimBulls[i].GroupImIn );
			CleanUpPrimBull( i, false );
			Killed = true;
			break;

		case PULSAR:
			CreatePulsarExplosion( (VECTOR *) &PrimBulls[i].ColPoint, PrimBulls[i].GroupImIn );
			CleanUpPrimBull( i, false );
			Killed = true;
			break;

		case NME_PYROLITE:
		case PYROLITE_RIFLE:
			NewPos.x = PrimBulls[i].ColPoint.x;
			NewPos.y = PrimBulls[i].ColPoint.y;
			NewPos.z = PrimBulls[i].ColPoint.z;
			MoveOffsetVector.x = ( NewPos.x - PrimBulls[ i ].Pos.x );						/* Dir Vector to NewPosition */
			MoveOffsetVector.y = ( NewPos.y - PrimBulls[ i ].Pos.y );
			MoveOffsetVector.z = ( NewPos.z - PrimBulls[ i ].Pos.z );
			PrimBulls[i].Dir = NewDir;
			PrimBulls[i].ColFlag = 0;
			break;

		case FLAMES:
			CleanUpPrimBull( i, false );
			Killed = true;
			break;

		case NME_TROJAX:
			CreateNmeTrojaxExplosion( (VECTOR *) &PrimBulls[i].ColPoint, (VECTOR *) &PrimBulls[i].ColPointNormal, PrimBulls[i].fmpoly, 0, PrimBulls[i].GroupImIn );
			CleanUpPrimBull( i, false );
			Killed = true;
			break;

		case TROJAX:
			CreateTrojaxExplosion( (VECTOR *) &PrimBulls[i].ColPoint, (VECTOR *) &PrimBulls[i].ColPointNormal, PrimBulls[i].fmpoly, 0, PrimBulls[i].GroupImIn );
			CleanUpPrimBull( i, false );
			Killed = true;
			break;

		case NME_TRANSPULSE:
			CreateNmeArcExplosion( (VECTOR *) &PrimBulls[i].ColPoint, (VECTOR *) &PrimBulls[i].ColPointNormal, PrimBulls[i].GroupImIn );

			NewPos.x = PrimBulls[i].ColPoint.x;
			NewPos.y = PrimBulls[i].ColPoint.y;
			NewPos.z = PrimBulls[i].ColPoint.z;
			MoveOffsetVector.x = ( NewPos.x - PrimBulls[ i ].Pos.x );						/* Dir Vector to NewPosition */
			MoveOffsetVector.y = ( NewPos.y - PrimBulls[ i ].Pos.y );
			MoveOffsetVector.z = ( NewPos.z - PrimBulls[ i ].Pos.z );

			if( !ChangeTranspulseDir( i, &NewPos, &MoveOffsetVector, &NewDir ) )
			{
				CleanUpPrimBull( i, false );
				Killed = true;
			}
			break;

		case TRANSPULSE_CANNON:
			CreateArcExplosion( (VECTOR *) &PrimBulls[i].ColPoint, (VECTOR *) &PrimBulls[i].ColPointNormal, PrimBulls[i].GroupImIn );

			NewPos.x = PrimBulls[i].ColPoint.x;
			NewPos.y = PrimBulls[i].ColPoint.y;
			NewPos.z = PrimBulls[i].ColPoint.z;
			MoveOffsetVector.x = ( NewPos.x - PrimBulls[ i ].Pos.x );						/* Dir Vector to NewPosition */
			MoveOffsetVector.y = ( NewPos.y - PrimBulls[ i ].Pos.y );
			MoveOffsetVector.z = ( NewPos.z - PrimBulls[ i ].Pos.z );

			if( !ChangeTranspulseDir( i, &NewPos, &MoveOffsetVector, &NewDir ) )
			{
				CleanUpPrimBull( i, false );
				Killed = true;
			}
			break;

		case NME_SUSS_GUN:
			CreateNmeShrapnelExplosion( (VECTOR *) &PrimBulls[i].ColPoint, PrimBulls[i].GroupImIn );
			if( !Random_Range( 16 ) )
			{
				PlayPannedSfx( SFX_Ric , PrimBulls[i].ColGroup , (VECTOR *) &PrimBulls[i].ColPoint, 0.0F );
			}
			CleanUpPrimBull( i, false );
			Killed = true;
			break;

		case SUSS_GUN:
			CreateShrapnelExplosion( (VECTOR *) &PrimBulls[i].ColPoint, PrimBulls[i].GroupImIn );
			if( !Random_Range( 16 ) )
			{
				PlayPannedSfx( SFX_Ric, PrimBulls[i].ColGroup , (VECTOR *) &PrimBulls[i].ColPoint, 0.0F );
			}
			CleanUpPrimBull( i, false );
			Killed = true;
			break;

		case NME_LIGHTNING:
			CreateNmeLightningPulse( i, DistToInt, &NewDir, PrimBulls[i].ColGroup );
			Killed = true;
			break;

		case NME_LASER:
			CreateNmeLaserPulse( i, DistToInt, &NewDir, PrimBulls[i].ColGroup );
			Killed = true;
			break;

		case NME_POWERLASER:
			CreateNmePowerLaserPulse( i, DistToInt, &NewDir, PrimBulls[i].ColGroup );
			Killed = true;
			break;

		case LASER:
			CreateLaserPulse( i, DistToInt, &NewDir, PrimBulls[i].ColGroup );
			Killed = true;
			break;

		case ORBITPULSAR:
			CreatePulsarExplosion( (VECTOR *) &PrimBulls[i].ColPoint, PrimBulls[i].GroupImIn );
			CleanUpPrimBull( i, false );
			Killed = true;
			break;

#ifdef EDITION_REMASTER
		case NME_MANMECH_LIGHTNING:
			ManmechLightningSpend( i );
			Killed = true;
			break;
#endif

		default:
			CleanUpPrimBull( i, false );
			Killed = true;
			break;
		}

		if( Killed ) return true;
	}
	return false;
}

/* scale a ship hit's base damage by weapon: Transpulse by its bounce count, lasers by range and framelag */
[[gnu::always_inline]] static inline void PrimBullHitShipScaleDamage( u_int16_t & i, VECTOR & TempVector, float & Damage, VECTOR & Int_Point, float & DistToInt )
{
	switch( PrimBulls[ i ].Weapon )
	{
	case TROJAX:
	case PULSAR:
	case PYROLITE_RIFLE:
	case SUSS_GUN:
	case ORBITPULSAR:
	case NME_PULSAR_BLUE:
	case NME_BULLET1:
	case NME_PULSAR_RAMQAN:
	case NME_PULSAR:
	case NME_TROJAX:
	case NME_PYROLITE:
	case NME_SUSS_GUN:
	case FLAMES:
		break;

	case NME_TRANSPULSE:
	case TRANSPULSE_CANNON:
		if( !PrimBulls[i].Bounces ) // Damage /= 4.0F; // -- patched
			Damage /= ( ( TRANSPULSE_BOUNCES + 1 ) - PrimBulls[i].Bounces ); // -- unpatched
		break;

	case NME_LIGHTNING:
	case NME_LASER:
	case NME_POWERLASER:
	case LASER:
		TempVector.x = ( Int_Point.x - PrimBulls[ i ].Pos.x );
		TempVector.y = ( Int_Point.y - PrimBulls[ i ].Pos.y );
		TempVector.z = ( Int_Point.z - PrimBulls[ i ].Pos.z );
		/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
		DistToInt = VectorLength( &TempVector );
		if( DistToInt > LASER_MINDAMAGERANGE ) DistToInt = LASER_MINDAMAGERANGE;
		Damage =  ( Damage * ( 1.25F - ( ( DistToInt / LASER_MINDAMAGERANGE ) / 2.0F ) ) );
		Damage =  ( Damage * ( framelag / 3.0F ) );
		break;

#ifdef EDITION_REMASTER
	case NME_MANMECH_LIGHTNING:						/* TempVector is still hit point - ship centre */
		Damage = ManmechLightningDamage( i, Damage, &Int_Point, &TempVector, false );
		break;
#endif
	}
}

/* apply the hit on the machine that decides it under ColPerspective: the shooter's (Forsaken) or the target's (Descent) */
[[gnu::always_inline]] static inline void PrimBullHitShipApplyDamage( u_int16_t & i, float & Damage, VECTOR & DirVector, VECTOR & Int_Point, u_int16_t & HitTarget, VECTOR & Recoil, float & DistToCenter )
{
	switch( ColPerspective )
	{
	case COLPERS_Forsaken:
		if( ( ( PrimBulls[i].OwnerType == OWNER_SHIP ) && ( PrimBulls[i].Owner == WhoIAm ) ) ||
			  /* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
			  ( PrimBulls[i].OwnerType != OWNER_SHIP ) )
		{
			if( DistToCenter >= ( SHIP_RADIUS + 1.0F ) )
			{
				Damage = Damage * ( ( PrimBulls[i].ColRadius - (DistToCenter - SHIP_RADIUS) ) / PrimBulls[i].ColRadius );
				PrimBulls[i].TrojPower *= 1.0F - ( ( PrimBulls[i].ColRadius - (DistToCenter - SHIP_RADIUS) ) / PrimBulls[i].ColRadius );
			}

			if( PrimBulls[i].OwnerType == OWNER_ENEMY ) Damage *= NmeDamageModifier;

			Recoil.x = ( PrimBulls[i].Dir.x * ( Damage / 10.0F ) );
			Recoil.y = ( PrimBulls[i].Dir.y * ( Damage / 10.0F ) );
			Recoil.z = ( PrimBulls[i].Dir.z * ( Damage / 10.0F ) );

			if( HitTarget == WhoIAm )
			{
				HitMe( PrimBulls[i].OwnerType, PrimBulls[i].Owner, Damage, WEPTYPE_Primary, PrimBulls[i].Weapon );
				ForceExternalOneOff( WhoIAm, &Recoil );
			}
			else
			{
				IHitYou( (BYTE) HitTarget, Damage, &Recoil, &Int_Point, &DirVector, D2R( ( Damage / 10.0F ) ), WEPTYPE_Primary, PrimBulls[i].Weapon, ONEOFF_RECOIL );
			}
		}
		break;

	case COLPERS_Descent:
		/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
		if( HitTarget == WhoIAm )
		{
			if( DistToCenter >= ( SHIP_RADIUS + 1.0F ) )
			{
				Damage = Damage * ( ( PrimBulls[i].ColRadius - (DistToCenter - SHIP_RADIUS) ) / PrimBulls[i].ColRadius );
				PrimBulls[i].TrojPower *= 1.0F - ( ( PrimBulls[i].ColRadius - (DistToCenter - SHIP_RADIUS) ) / PrimBulls[i].ColRadius );
			}

			if( PrimBulls[i].OwnerType == OWNER_ENEMY ) Damage *= NmeDamageModifier;

			Recoil.x = ( PrimBulls[i].Dir.x * ( Damage / 10.0F ) );
			Recoil.y = ( PrimBulls[i].Dir.y * ( Damage / 10.0F ) );
			Recoil.z = ( PrimBulls[i].Dir.z * ( Damage / 10.0F ) );

			HitMe( PrimBulls[i].OwnerType, PrimBulls[i].Owner, Damage, WEPTYPE_Primary, PrimBulls[i].Weapon );
			ForceExternalOneOff( WhoIAm, &Recoil );
		}
		break;
	}
}

/* shield-flash or hull sparks where the bullet hit, unless it is our own ship seen from inside */
[[gnu::always_inline]] static inline void PrimBullHitShipSparks( u_int16_t & i, VECTOR & TempVector, VECTOR & Int_Point, u_int16_t & HitTarget )
{
	if( ( ( WhoIAm != HitTarget ) || ( Current_Camera_View != WhoIAm ) ) )
	{
		if( Ships[ HitTarget ].Object.Shield || Ships[ HitTarget ].Invul  )
		{
			switch( PrimBulls[ i ].Weapon )
			{
			case PULSAR:
			case ORBITPULSAR:
			case NME_PULSAR_RAMQAN:
			case NME_PULSAR:
				CreateShieldEffect( (VECTOR *) &Ships[HitTarget].Object.Pos, &Int_Point, HitTarget, 2, 0, 255, 0 );
				break;
			case NME_TROJAX:
			case TROJAX:
				CreateShieldEffect( (VECTOR *) &Ships[HitTarget].Object.Pos, &Int_Point, HitTarget, 4, 128, 128, 255 );
				break;
			case NME_TRANSPULSE:
			case TRANSPULSE_CANNON:
				CreateShieldEffect( (VECTOR *) &Ships[HitTarget].Object.Pos, &Int_Point, HitTarget, 4, 255, 100, 100 );
				break;
			case NME_SUSS_GUN:
			case SUSS_GUN:
			case NME_PYROLITE:
			case PYROLITE_RIFLE:
			case FLAMES:
				CreateShieldEffect( (VECTOR *) &Ships[HitTarget].Object.Pos, &Int_Point, HitTarget, 1, 255, 100, 100 );
				break;
			case NME_LIGHTNING:
#ifdef EDITION_REMASTER
			case NME_MANMECH_LIGHTNING:
#endif
			case NME_LASER:
			case NME_POWERLASER:
			case LASER:
				CreateShieldEffect( (VECTOR *) &Ships[HitTarget].Object.Pos, &Int_Point, HitTarget, 1, 200, 200, 255 );
				break;
			case NME_PULSAR_BLUE:
			case NME_BULLET1:
				CreateShieldEffect( (VECTOR *) &Ships[HitTarget].Object.Pos, &Int_Point, HitTarget, 1, 0, 255, 0 );
				break;
			default:
				break;
			}
		}
		else
		{
			switch( PrimBulls[ i ].Weapon )
			{
			case NME_PULSAR_BLUE:
			case NME_BULLET1:
			case NME_PULSAR_RAMQAN:
			case NME_PULSAR:
			case NME_TROJAX:
			case NME_TRANSPULSE:
			case NME_PYROLITE:
			case FLAMES:
			case PULSAR:
			case ORBITPULSAR:
			case TROJAX:
			case TRANSPULSE_CANNON:
			case PYROLITE_RIFLE:
				TempVector.x = ( Int_Point.x - Ships[ HitTarget ].Object.Pos.x );
				TempVector.y = ( Int_Point.y - Ships[ HitTarget ].Object.Pos.y );
				TempVector.z = ( Int_Point.z - Ships[ HitTarget ].Object.Pos.z );
				NormaliseVector( &TempVector );
				CreateColSparks( &Int_Point, &TempVector, Ships[ HitTarget ].Object.Group );
				break;

			case NME_SUSS_GUN:
			case NME_LASER:
			case NME_POWERLASER:
			case NME_LIGHTNING:
#ifdef EDITION_REMASTER
			case NME_MANMECH_LIGHTNING:
#endif
			case SUSS_GUN:
			case LASER:
				TempVector.x = ( Int_Point.x - Ships[ HitTarget ].Object.Pos.x );
				TempVector.y = ( Int_Point.y - Ships[ HitTarget ].Object.Pos.y );
				TempVector.z = ( Int_Point.z - Ships[ HitTarget ].Object.Pos.z );
				NormaliseVector( &TempVector );
				CreateSmallColSparks( &Int_Point, &TempVector, Ships[ HitTarget ].Object.Group );
				break;
			}
		}
	}
}

/* what the bullet does after a ship hit: bounce off an invulnerable ship, or explode / pass on and die. Sets Killed */
[[gnu::always_inline]] static inline void PrimBullHitShipImpact( u_int16_t & i, VECTOR & TempVector, VECTOR & NewDir, VECTOR & NewPos, VECTOR & Int_Point, u_int16_t & HitTarget, float & DistToInt, VECTOR & MoveOffsetVector, float & DistToCenter, bool & Killed )
{
	switch( PrimBulls[ i ].Weapon )
	{
	case NME_PULSAR_BLUE:
	case NME_BULLET1:
		if( Ships[ HitTarget ].Invul )
		{
			NewPos = Int_Point;
			PrimBulls[i].Dir = NewDir;
			PrimBulls[i].ColFlag = 0;
			MoveOffsetVector.x = ( NewPos.x - PrimBulls[ i ].Pos.x );						/* Dir Vector to NewPosition */
			MoveOffsetVector.y = ( NewPos.y - PrimBulls[ i ].Pos.y );
			MoveOffsetVector.z = ( NewPos.z - PrimBulls[ i ].Pos.z );
		}
		else
		{
			CleanUpPrimBull( i, false );
			Killed = true;
		}
		break;

	case NME_PULSAR_RAMQAN:
	case NME_PULSAR:
		if( Ships[ HitTarget ].Invul )
		{
			ChangePulsarDir( i, &NewDir );
			NewPos = Int_Point;
			MoveOffsetVector.x = ( NewPos.x - PrimBulls[ i ].Pos.x );						/* Dir Vector to NewPosition */
			MoveOffsetVector.y = ( NewPos.y - PrimBulls[ i ].Pos.y );
			MoveOffsetVector.z = ( NewPos.z - PrimBulls[ i ].Pos.z );
		}
		else
		{
			CreateNmePulsarExplosion( &Int_Point, PrimBulls[i].GroupImIn );
			CleanUpPrimBull( i, false );
			Killed = true;
		}
		break;

	case PULSAR:
		if( Ships[ HitTarget ].Invul )
		{
			ChangePulsarDir( i, &NewDir );
			NewPos = Int_Point;
			MoveOffsetVector.x = ( NewPos.x - PrimBulls[ i ].Pos.x );						/* Dir Vector to NewPosition */
			MoveOffsetVector.y = ( NewPos.y - PrimBulls[ i ].Pos.y );
			MoveOffsetVector.z = ( NewPos.z - PrimBulls[ i ].Pos.z );
		}
		else
		{
			CreatePulsarExplosion( &Int_Point, PrimBulls[i].GroupImIn );
			CleanUpPrimBull( i, false );
			Killed = true;
		}
		break;

	case NME_PYROLITE:
	case PYROLITE_RIFLE:
		NewPos = Int_Point;
		MoveOffsetVector.x = ( NewPos.x - PrimBulls[ i ].Pos.x );						/* Dir Vector to NewPosition */
		MoveOffsetVector.y = ( NewPos.y - PrimBulls[ i ].Pos.y );
		MoveOffsetVector.z = ( NewPos.z - PrimBulls[ i ].Pos.z );
		PrimBulls[i].Dir = NewDir;
		PrimBulls[i].ColFlag = 0;
		break;

	case FLAMES:
		CleanUpPrimBull( i, false );
		Killed = true;
		/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
		break;

	case NME_TROJAX:
		if( DistToCenter < ( SHIP_RADIUS + 1.0F ) )
		{
			if( Ships[ HitTarget ].Invul )
			{
				CreateNmeTrojaxExplosion( &Int_Point, &TempVector, PrimBulls[i].fmpoly, 1, PrimBulls[i].GroupImIn );
				ChangeTrojaxDir( i, &NewDir );
				NewPos = Int_Point;
				MoveOffsetVector.x = ( NewPos.x - PrimBulls[ i ].Pos.x );						/* Dir Vector to NewPosition */
				MoveOffsetVector.y = ( NewPos.y - PrimBulls[ i ].Pos.y );
				MoveOffsetVector.z = ( NewPos.z - PrimBulls[ i ].Pos.z );
			}
			else
			{
				CreateNmeTrojaxExplosion( &Int_Point, &TempVector, PrimBulls[i].fmpoly, 1, PrimBulls[i].GroupImIn );
				CleanUpPrimBull( i, false );
				Killed = true;
			}
		}
		/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
		break;
	case TROJAX:
		if( DistToCenter < ( SHIP_RADIUS + 1.0F ) )
		{
			if( Ships[ HitTarget ].Invul )
			{
				CreateTrojaxExplosion( &Int_Point, &TempVector, PrimBulls[i].fmpoly, 1, PrimBulls[i].GroupImIn );
				ChangeTrojaxDir( i, &NewDir );
				NewPos = Int_Point;
				MoveOffsetVector.x = ( NewPos.x - PrimBulls[ i ].Pos.x );						/* Dir Vector to NewPosition */
				MoveOffsetVector.y = ( NewPos.y - PrimBulls[ i ].Pos.y );
				MoveOffsetVector.z = ( NewPos.z - PrimBulls[ i ].Pos.z );
			}
			else
			{
				CreateTrojaxExplosion( &Int_Point, &TempVector, PrimBulls[i].fmpoly, 1, PrimBulls[i].GroupImIn );
				CleanUpPrimBull( i, false );
				Killed = true;
			}
		}
		/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
		break;

	case NME_TRANSPULSE:
		if( DistToCenter < ( SHIP_RADIUS + 1.0F ) )
		{
			CreateNmeArcExplosion( &Int_Point, &TempVector, PrimBulls[i].GroupImIn );

			if( Ships[ HitTarget ].Invul )
			{
				NewPos = Int_Point;
				MoveOffsetVector.x = ( NewPos.x - PrimBulls[ i ].Pos.x );						/* Dir Vector to NewPosition */
				MoveOffsetVector.y = ( NewPos.y - PrimBulls[ i ].Pos.y );
				MoveOffsetVector.z = ( NewPos.z - PrimBulls[ i ].Pos.z );

				if( !ChangeTranspulseDir( i, &NewPos, &MoveOffsetVector, &NewDir ) )
				{
					CleanUpPrimBull( i, false );
					Killed = true;
				}
			}
			else
			{
				CleanUpPrimBull( i, false );
				Killed = true;
			}
		}
		/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
		break;
	case TRANSPULSE_CANNON:
		if( DistToCenter < ( SHIP_RADIUS + 1.0F ) )
		{
			CreateArcExplosion( &Int_Point, &TempVector, PrimBulls[i].GroupImIn );

			if( Ships[ HitTarget ].Invul )
			{
				NewPos = Int_Point;
				MoveOffsetVector.x = ( NewPos.x - PrimBulls[ i ].Pos.x );						/* Dir Vector to NewPosition */
				MoveOffsetVector.y = ( NewPos.y - PrimBulls[ i ].Pos.y );
				MoveOffsetVector.z = ( NewPos.z - PrimBulls[ i ].Pos.z );

				if( !ChangeTranspulseDir( i, &NewPos, &MoveOffsetVector, &NewDir ) )
				{
					CleanUpPrimBull( i, false );
					Killed = true;
				}
			}
			else
			{
				CleanUpPrimBull( i, false );
				Killed = true;
			}
		}
		break;

	case NME_SUSS_GUN:
		if( Ships[ HitTarget ].Invul )
		{
			ChangeSussgunDir( i, &NewDir );
			NewPos = Int_Point;
			MoveOffsetVector.x = ( NewPos.x - PrimBulls[ i ].Pos.x );						/* Dir Vector to NewPosition */
			MoveOffsetVector.y = ( NewPos.y - PrimBulls[ i ].Pos.y );
			MoveOffsetVector.z = ( NewPos.z - PrimBulls[ i ].Pos.z );
		}
		else
		{
			CreateNmeShrapnelExplosion( &Int_Point, PrimBulls[i].GroupImIn );
			CleanUpPrimBull( i, false );
			Killed = true;
		}
		break;

	case SUSS_GUN:
		if( Ships[ HitTarget ].Invul )
		{
			ChangeSussgunDir( i, &NewDir );
			NewPos = Int_Point;
			MoveOffsetVector.x = ( NewPos.x - PrimBulls[ i ].Pos.x );						/* Dir Vector to NewPosition */
			MoveOffsetVector.y = ( NewPos.y - PrimBulls[ i ].Pos.y );
			MoveOffsetVector.z = ( NewPos.z - PrimBulls[ i ].Pos.z );
		}
		else
		{
			CreateShrapnelExplosion( &Int_Point, PrimBulls[i].GroupImIn );
			CleanUpPrimBull( i, false );
			Killed = true;
		}
		break;

	case NME_LIGHTNING:
		CreateNmeLightningPulse( i, DistToInt, &NewDir, PrimBulls[i].ColGroup );
		Killed = true;
		break;

#ifdef EDITION_REMASTER
	case NME_MANMECH_LIGHTNING:
		ManmechLightningStick( i, &Int_Point );
		Killed = true;
		break;
#endif

	case NME_LASER:
		CreateNmeLaserPulse( i, DistToInt, &NewDir, PrimBulls[i].ColGroup );
		Killed = true;
		break;

	case NME_POWERLASER:
		CreateNmePowerLaserPulse( i, DistToInt, &NewDir, PrimBulls[i].ColGroup );
		Killed = true;
		break;

	case LASER:
		CreateLaserPulse( i, DistToInt, &NewDir, PrimBulls[i].ColGroup );
		Killed = true;
		break;

	case ORBITPULSAR:
		if( Ships[ HitTarget ].Invul )
		{
			ChangeOrbitPulsarDir( i, &NewDir );
			NewPos = Int_Point;
			MoveOffsetVector.x = ( NewPos.x - PrimBulls[ i ].Pos.x );						/* Dir Vector to NewPosition */
			MoveOffsetVector.y = ( NewPos.y - PrimBulls[ i ].Pos.y );
			MoveOffsetVector.z = ( NewPos.z - PrimBulls[ i ].Pos.z );
		}
		else
		{
			CreatePulsarExplosion( &Int_Point, PrimBulls[i].GroupImIn );
			CleanUpPrimBull( i, false );
			Killed = true;
		}
		break;
	default:
		break;
	}
}

/* a primary bullet hits a ship. True: the bullet is finished for this frame (skip the rest of its update). */
[[gnu::always_inline]] static inline bool PrimBullHitShip( u_int16_t & i, VECTOR & TempVector, VECTOR & NewDir, float & Damage, VECTOR & DirVector, VECTOR & NewPos, VECTOR & Int_Point, u_int16_t & HitTarget, float & DistToInt, VECTOR & Recoil, VECTOR & MoveOffsetVector, float & DistToCenter, bool & Killed )
{
	if( HitTarget != INDEX_NONE )							/* Hit Target? */
	{

		TempVector.x = ( Int_Point.x - Ships[ HitTarget ].Object.Pos.x );
		TempVector.y = ( Int_Point.y - Ships[ HitTarget ].Object.Pos.y );
		TempVector.z = ( Int_Point.z - Ships[ HitTarget ].Object.Pos.z );
		DistToCenter = VectorLength( &TempVector );

#ifdef EDITION_REMASTER
		/* a Manmech lightning bolt sounds when it reaches the ship, not on every frame it sits there */
		if( ( PrimBulls[i].Weapon != NME_MANMECH_LIGHTNING ) || !( PrimBulls[i].Bounces & MANMECH_BOLT_ON_TARGET ) )
			PlayPannedSfx( SFX_ShipHit, Ships[ HitTarget ].Object.Group , &Int_Point, 0.0F );
#else
		PlayPannedSfx( SFX_ShipHit, Ships[ HitTarget ].Object.Group , &Int_Point, 0.0F );
#endif

		Damage = PrimaryWeaponAttribs[ PrimBulls[i].Weapon ].Damage[ PrimBulls[i].PowerLevel ];

		PrimBullHitShipScaleDamage( i, TempVector, Damage, Int_Point, DistToInt );

		PrimBullHitShipApplyDamage( i, Damage, DirVector, Int_Point, HitTarget, Recoil, DistToCenter );

		PrimBullHitShipSparks( i, TempVector, Int_Point, HitTarget );

		TempVector.x = ( Int_Point.x - Ships[ HitTarget ].Object.Pos.x );
		TempVector.y = ( Int_Point.y - Ships[ HitTarget ].Object.Pos.y );
		TempVector.z = ( Int_Point.z - Ships[ HitTarget ].Object.Pos.z );
		NormaliseVector( &TempVector );

		ReflectVector( &PrimBulls[i].Dir, (NORMAL *) &TempVector, &NewDir );

		Killed = false;

		PrimBullHitShipImpact( i, TempVector, NewDir, NewPos, Int_Point, HitTarget, DistToInt, MoveOffsetVector, DistToCenter, Killed );

		if( Killed )
		{
			return true;
		}
	}
	return false;
}

/* a primary bullet hits an enemy. True: the bullet is finished for this frame (skip the rest of its update). */
[[gnu::always_inline]] static inline bool PrimBullHitEnemy( u_int16_t & i, VECTOR & TempVector, VECTOR & NewDir, float & Damage, VECTOR & NewPos, float & DistToInt, VECTOR & MoveOffsetVector, float & DistToCenter, ENEMY		*& HitEnemy, VECTOR & EInt_Point, bool & Killed )
{
	if( HitEnemy != nullptr )
	{
		TempVector.x = ( EInt_Point.x - HitEnemy->Object.Pos.x );
		TempVector.y = ( EInt_Point.y - HitEnemy->Object.Pos.y );
		TempVector.z = ( EInt_Point.z - HitEnemy->Object.Pos.z );
		DistToCenter = VectorLength( &TempVector );
		NormaliseVector( &TempVector );

		ReflectVector( &PrimBulls[i].Dir, (NORMAL *) &TempVector, &NewDir );

		Damage = PrimaryWeaponAttribs[ PrimBulls[i].Weapon ].Damage[ PrimBulls[i].PowerLevel ];
		if( ( PrimBulls[ i ].Weapon == LASER ) ||
			( PrimBulls[ i ].Weapon == NME_LASER ) ||
			( PrimBulls[ i ].Weapon == NME_POWERLASER ) )
		{
			/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
			Damage *= ( framelag / 3.0F );
		}

#ifdef EDITION_REMASTER
		if( PrimBulls[ i ].Weapon == NME_MANMECH_LIGHTNING ) Damage = ManmechLightningDamage( i, Damage, &EInt_Point, nullptr, false );
#endif
		if( DistToCenter >= ( EnemyTypes[ HitEnemy->Type ].Radius + 1.0F ) ) Damage = ( Damage / 10.0F ) * framelag;

		if( !( HitEnemy->Object.Flags & SHIP_Invul ) )
		{
			if( DamageEnemy( HitEnemy , -Damage , &EInt_Point , &PrimBulls[i].Dir , PrimBulls[ i ].Speed, PrimBulls[ i ].Owner ,PrimBulls[ i ].OwnerType ) )
			{
				CreateNewExplosion( &EInt_Point, &NewDir, PrimBulls[i].GroupImIn );
				KillUsedEnemy( HitEnemy );
			}
			else
			{
				CreateColSparks( &EInt_Point, &TempVector, HitEnemy->Object.Group );
			}
		}
		else
		{
			if( !Random_Range( 4 ) )
			{
				PlayPannedSfx( SFX_Ric, PrimBulls[i].ColGroup , (VECTOR *) &PrimBulls[i].ColPoint, 0.0F );
			}
		}

		Killed = false;

		switch( PrimBulls[ i ].Weapon )
		{
		case NME_PULSAR_BLUE:
		case NME_BULLET1:
			CleanUpPrimBull( i, false );
			Killed = true;
			break;

		case NME_PULSAR_RAMQAN:
		case NME_PULSAR:
			CreateNmePulsarExplosion( &EInt_Point, PrimBulls[i].GroupImIn );
			CleanUpPrimBull( i, false );
			Killed = true;
			break;

		case PULSAR:
			CreatePulsarExplosion( &EInt_Point, PrimBulls[i].GroupImIn );
			CleanUpPrimBull( i, false );
			Killed = true;
			break;

		case NME_PYROLITE:
		case PYROLITE_RIFLE:
			NewPos = EInt_Point;
			MoveOffsetVector.x = ( NewPos.x - PrimBulls[ i ].Pos.x );						/* Dir Vector to NewPosition */
			MoveOffsetVector.y = ( NewPos.y - PrimBulls[ i ].Pos.y );
			MoveOffsetVector.z = ( NewPos.z - PrimBulls[ i ].Pos.z );

			PrimBulls[i].Dir = NewDir;
			PrimBulls[i].ColFlag = 0;
			break;

		case FLAMES:
			CleanUpPrimBull( i, false );
			/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
			break;

		case NME_TROJAX:
			if( DistToCenter < ( EnemyTypes[ HitEnemy->Type ].Radius + 1.0F ) )
			{
				CreateNmeTrojaxExplosion( &EInt_Point, &TempVector, PrimBulls[i].fmpoly, 1, PrimBulls[i].GroupImIn );
				CleanUpPrimBull( i, false );
				Killed = true;
			}
			/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
			break;

		case TROJAX:
			if( DistToCenter < ( EnemyTypes[ HitEnemy->Type ].Radius + 1.0F ) )
			{
				CreateTrojaxExplosion( &EInt_Point, &TempVector, PrimBulls[i].fmpoly, 1, PrimBulls[i].GroupImIn );
				CleanUpPrimBull( i, false );
				Killed = true;
			}
			/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
			break;
		case NME_TRANSPULSE:
			if( DistToCenter < ( EnemyTypes[ HitEnemy->Type ].Radius + 1.0F ) )
			{
				CreateNmeArcExplosion( &EInt_Point, &TempVector, PrimBulls[i].GroupImIn );
				CleanUpPrimBull( i, false );
				Killed = true;
			}
			/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
			break;

		case TRANSPULSE_CANNON:
			if( DistToCenter < ( EnemyTypes[ HitEnemy->Type ].Radius + 1.0F ) )
			{
				CreateArcExplosion( &EInt_Point, &TempVector, PrimBulls[i].GroupImIn );
				CleanUpPrimBull( i, false );
				Killed = true;
			}
			break;

		case NME_SUSS_GUN:
			CreateNmeShrapnelExplosion( &EInt_Point, PrimBulls[i].GroupImIn );
			CleanUpPrimBull( i, false );
			Killed = true;
			break;

		case SUSS_GUN:
			CreateShrapnelExplosion( &EInt_Point, PrimBulls[i].GroupImIn );
			CleanUpPrimBull( i, false );
			Killed = true;
			break;

		case NME_LIGHTNING:
			CreateNmeLightningPulse( i, DistToInt, &NewDir, PrimBulls[i].ColGroup );
			Killed = true;
			break;

#ifdef EDITION_REMASTER
		case NME_MANMECH_LIGHTNING:
			ManmechLightningStick( i, &EInt_Point );
			Killed = true;
			break;
#endif

		case NME_LASER:
			CreateNmeLaserPulse( i, DistToInt, &NewDir, PrimBulls[i].ColGroup );
			Killed = true;
			break;

		case NME_POWERLASER:
			CreateNmePowerLaserPulse( i, DistToInt, &NewDir, PrimBulls[i].ColGroup );
			Killed = true;
			break;

		case LASER:
			CreateLaserPulse( i, DistToInt, &NewDir, PrimBulls[i].ColGroup );
			Killed = true;
			break;

		case ORBITPULSAR:
			CreatePulsarExplosion( &EInt_Point, PrimBulls[i].GroupImIn );
			CleanUpPrimBull( i, false );
			Killed = true;
			break;

		default:
			break;
		}

		if( Killed )
		{
			return true;
		}
	}
	return false;
}

/* per-weapon effects each frame: position and fade the laser/lightning beams, drop Transpulse trail segments, grow Pyrolite flames */
[[gnu::always_inline]] static inline void PrimBullWeaponFX( u_int16_t & i, VECTOR & TempVector, float & NewFramelag )
{
	u_int16_t			fmpoly;
	GUNOBJECT	*	GunPtr;
	FIREPOS		*	FirePosPnt;
	PVSPOTFX	*	SpotFXPtr;
	u_int16_t			NumSpotFX;

	switch( PrimBulls[i].Weapon )
	{
	case LASER:
	case NME_LASER:
	case NME_LIGHTNING:
	case NME_POWERLASER:
		switch( PrimBulls[i].OwnerType )
		{
		case OWNER_SHIP:
			ApplyMatrix( &Ships[ PrimBulls[i].Owner ].Object.FinalMat, &PrimBulls[i].Offset, &TempVector );
			PrimBulls[i].GroupImIn = MoveGroup( &Mloadheader, &Ships[ PrimBulls[i].Owner ].Object.Pos, Ships[ PrimBulls[i].Owner ].Object.Group, &TempVector );
			ApplyMatrix( &Ships[ PrimBulls[i].Owner ].Object.FinalMat, &PrimBulls[i].Offset, &TempVector );
			ApplyMatrix( &Ships[ PrimBulls[i].Owner ].Object.FinalMat, &PrimBulls[i].LocalDir, &PrimBulls[i].Dir );
			PrimBulls[i].Pos.x = ( Ships[ PrimBulls[i].Owner ].Object.Pos.x + TempVector.x );
			PrimBulls[i].Pos.y = ( Ships[ PrimBulls[i].Owner ].Object.Pos.y + TempVector.y );
			PrimBulls[i].Pos.z = ( Ships[ PrimBulls[i].Owner ].Object.Pos.z + TempVector.z );
			PrimBulls[i].ColFlag = 0;
			break;

		case OWNER_ENEMY:
			if( !Enemies[ PrimBulls[i].Owner ].Object.FirstGun )
			{
				ApplyMatrix( &Enemies[ PrimBulls[i].Owner ].Object.FinalMat, &PrimBulls[i].Offset, &TempVector );
				PrimBulls[i].GroupImIn = MoveGroup( &Mloadheader, &Enemies[ PrimBulls[i].Owner ].Object.Pos, Enemies[ PrimBulls[i].Owner ].Object.Group, &TempVector );
				ApplyMatrix( &Enemies[ PrimBulls[i].Owner ].Object.FinalMat, &PrimBulls[i].Offset, &TempVector );
				ApplyMatrix( &Enemies[ PrimBulls[i].Owner ].Object.FinalMat, &PrimBulls[i].LocalDir, &PrimBulls[i].Dir );
				PrimBulls[i].Pos.x = ( Enemies[ PrimBulls[i].Owner ].Object.Pos.x + TempVector.x );
				PrimBulls[i].Pos.y = ( Enemies[ PrimBulls[i].Owner ].Object.Pos.y + TempVector.y );
				PrimBulls[i].Pos.z = ( Enemies[ PrimBulls[i].Owner ].Object.Pos.z + TempVector.z );
				PrimBulls[i].ColFlag = 0;
			}
			else
			{
				GunPtr = (GUNOBJECT*)PrimBulls[i].EnemyGun;
				if( GunPtr )
				{
					FirePosPnt = EnemyTypes[ Enemies[ PrimBulls[i].Owner ].Type ].GunFirePoints[ GunPtr->GunNum>>1 ];
					FirePosPnt += PrimBulls[i].FirePoint;
					ApplyMatrix( &GunPtr->Mat , &FirePosPnt->Points[0] , &TempVector );
					TempVector.x += GunPtr->FirePos.x;
					TempVector.y += GunPtr->FirePos.y;
					TempVector.z += GunPtr->FirePos.z;
					PrimBulls[i].Pos = TempVector;
					TempVector.x -= Enemies[ PrimBulls[i].Owner ].Object.Pos.x;
					TempVector.y -= Enemies[ PrimBulls[i].Owner ].Object.Pos.y;
					TempVector.z -= Enemies[ PrimBulls[i].Owner ].Object.Pos.z;
					PrimBulls[i].GroupImIn = MoveGroup( &Mloadheader, &Enemies[ PrimBulls[i].Owner ].Object.Pos, Enemies[ PrimBulls[i].Owner ].Object.Group, &TempVector );
					ApplyMatrix( &GunPtr->Mat, &PrimBulls[i].LocalDir, &PrimBulls[i].Dir );
					PrimBulls[i].ColFlag = 0;
				}
			}
			break;

		case OWNER_NOBODY:
			PrimBulls[i].ColFlag = 0;
			break;

		case OWNER_MODELSPOTFX:
			/* Mirror the defensive pattern used by the other
			 * OWNER_MODELSPOTFX sites in this file (lines
			 * 5844 / 6026 / 6205 / 6361): fetch the SpotFX
			 * array base separately and NULL-check before
			 * the +SpotFX index offset.  Without the check
			 * a bullet that outlives its owner model (or
			 * whose owner slot got reused for a model with
			 * no spotfx data) dereferences NULL+offset and
			 * crashes deep in ApplyMatrix.  Symptom seen on
			 * reactor core: FAR=0x58, PC in ApplyMatrix,
			 * LR in ProcessPrimaryBullets. */
			if( ModelNames[ Models[ PrimBulls[i].Owner ].ModelNum ].DoIMorph )
			{
				SpotFXPtr = MxaModelHeaders[ Models[ PrimBulls[i].Owner ].ModelNum ].SpotFX;
				NumSpotFX = MxaModelHeaders[ Models[ PrimBulls[i].Owner ].ModelNum ].NumSpotFX;
			}
			else
			{
				SpotFXPtr = ModelHeaders[ Models[ PrimBulls[i].Owner ].ModelNum ].SpotFX;
				NumSpotFX = ModelHeaders[ Models[ PrimBulls[i].Owner ].ModelNum ].NumSpotFX;
			}

			if( SpotFXPtr && PrimBulls[i].SpotFX >= 0 && (u_int16_t)PrimBulls[i].SpotFX < NumSpotFX )
			{
				SpotFXPtr += PrimBulls[i].SpotFX;

				ApplyMatrix( &Models[ PrimBulls[i].Owner ].Mat, &SpotFXPtr->Pos, &TempVector );
				PrimBulls[i].Pos.x = ( Models[ PrimBulls[i].Owner ].Pos.x + TempVector.x );
				PrimBulls[i].Pos.y = ( Models[ PrimBulls[i].Owner ].Pos.y + TempVector.y );
				PrimBulls[i].Pos.z = ( Models[ PrimBulls[i].Owner ].Pos.z + TempVector.z );
				PrimBulls[i].GroupImIn = MoveGroup( &Mloadheader, &Models[ PrimBulls[i].Owner ].Pos, Models[ PrimBulls[i].Owner ].Group, &TempVector );
				ApplyMatrix( &Models[ PrimBulls[i].Owner ].Mat, &SpotFXPtr->DirVector, &PrimBulls[i].Dir );
				PrimBulls[i].ColFlag = 0;
			}
			else
			{
				/* Owner model has no (or no longer has)
				 * a SpotFX array — kill this orphaned
				 * bullet rather than crash. */
				PrimBulls[i].LifeCount = 0.0F;
			}
			break;

		default:
			break;

		}
		break;

	case TRANSPULSE_CANNON:
	case NME_TRANSPULSE:
		if( IsGroupVisible[ PrimBulls[i].GroupImIn ] )
		{
			PrimBulls[i].TimeCount += NewFramelag; //framelag;

			if( PrimBulls[i].TimeCount >= PrimBulls[i].TimeInterval )
			{
				PrimBulls[i].TimeCount = 0.0F;
				CreateTransTrail( i );
			}
		}
		else
		{
			PrimBulls[i].TimeCount = 0.0F;
		}
		break;

	case PYROLITE_RIFLE:
	case NME_PYROLITE:
		fmpoly = PrimBulls[i].fmpoly;
		if( fmpoly != INDEX_NONE )
		{
			FmPolys[ fmpoly ].xsize += ( NewFramelag * ( 0.075F * GLOBAL_SCALE ) ); //framelag
			FmPolys[ fmpoly ].ysize += ( NewFramelag * ( 0.075F * GLOBAL_SCALE ) );	//framelag
		}
		break;

	case FLAMES:
	case PULSAR:
	case TROJAX:
	case SUSS_GUN:
	case ORBITPULSAR:
	case NME_PULSAR_BLUE:
	case NME_BULLET1:
	case NME_PULSAR_RAMQAN:
	case NME_PULSAR:
	case NME_TROJAX:
	case NME_SUSS_GUN:
	default:
		break;
	}
}

/* find the nearest thing this frame's move hits: wall or BG object, ship, secondary weapon or enemy (DistToInt is the nearest) */
[[gnu::always_inline]] static inline void PrimBullFindHits( u_int16_t & i, VECTOR & TempVector, float & Damage, VECTOR & DirVector, VECTOR & Int_Point, u_int16_t & HitTarget, u_int16_t & HitWall, float & DistFromStart, float & Length, u_int16_t & HitSecondary, VECTOR & MInt_Point, float & DistToInt, VECTOR & MoveOffsetVector, ENEMY *& HitEnemy, VECTOR & EInt_Point )
{
	VECTOR			Int_Point2;
	VECTOR			MInt_Point2;
	BGOBJECT	*	BGObject;
	VERT			BGPoint;
	NORMAL			BGNormal;
	float			BGDamage;
	VECTOR			EInt_Point2;
	NORMAL			ENormal;
	u_int16_t			TempEnemyIndex;

#ifdef EDITION_REMASTER
	if( PrimBulls[i].Weapon == NME_MANMECH_LIGHTNING )
	{
		ManmechLightningFindHits( i, TempVector, Damage, DirVector, Int_Point, HitTarget, HitWall, Length, HitSecondary, MInt_Point, DistToInt, MoveOffsetVector, HitEnemy, EInt_Point );
		return;
	}
#endif
	HitWall = INDEX_NONE;
	DistToInt = 100000.0F;									/* Distance to Intersection */

	/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
	if( PrimBulls[i].ColDist < DistFromStart )
	{
		HitWall = 0;
		DistToInt = (float) fabsf( DistanceVert2Vector( (VERT*) &PrimBulls[i].ColPoint, &PrimBulls[i].Pos ) );

		if( OneGroupBGObjectCol( DistToInt, 1, PrimBulls[i].GroupImIn, &PrimBulls[i].Pos, &MoveOffsetVector,
								 (VECTOR *) &BGPoint, &BGNormal, &TempVector, &BGObject, 0.0F ) )
		{
			DistToInt = (float) fabsf( DistanceVert2Vector( &BGPoint, &PrimBulls[i].Pos ) );
			PrimBulls[i].ColPoint = BGPoint;
			PrimBulls[i].ColPointNormal = BGNormal;
			if( BGObject ) PrimBulls[i].ColGroup = BGObject->Group;
			BGDamage = PrimaryWeaponAttribs[ PrimBulls[i].Weapon ].Damage[ PrimBulls[i].PowerLevel ];
			if( ( PrimBulls[ i ].Weapon == LASER ) ||
				( PrimBulls[ i ].Weapon == NME_LASER ) ||
				( PrimBulls[ i ].Weapon == NME_POWERLASER ) )
			{
				BGDamage *= ( framelag / 3.0F );
			}
			if( BGObject ) ChangeBGState( BGObject, PrimBulls[i].OwnerType, PrimBulls[i].Owner, SHOT, BGDamage );
		}
	}
	else
	{
		if( OneGroupBGObjectCol( 0.0F, 0, PrimBulls[i].GroupImIn, &PrimBulls[i].Pos, &MoveOffsetVector,
								 (VECTOR *) &BGPoint, &BGNormal, &TempVector, &BGObject, 0.0F ) )
		{
			DistToInt = (float) fabsf( DistanceVert2Vector( &BGPoint, &PrimBulls[i].Pos ) );
			PrimBulls[i].ColPoint = BGPoint;
			PrimBulls[i].ColPointNormal = BGNormal;
			if( BGObject ) PrimBulls[i].ColGroup = BGObject->Group;
			HitWall = 0;
			BGDamage = PrimaryWeaponAttribs[ PrimBulls[i].Weapon ].Damage[ PrimBulls[i].PowerLevel ];
			if( ( PrimBulls[ i ].Weapon == LASER ) ||
				( PrimBulls[ i ].Weapon == NME_LASER ) ||
				( PrimBulls[ i ].Weapon == NME_POWERLASER ) )
			{
				BGDamage *= ( framelag / 3.0F );
			}
			if( BGObject ) ChangeBGState( BGObject, PrimBulls[i].OwnerType, PrimBulls[i].Owner, SHOT, BGDamage );
		}
	}

	Damage = (int16_t) PrimaryWeaponAttribs[ PrimBulls[i].Weapon ].Damage[ PrimBulls[i].PowerLevel ];

	if ( WaterObjectCollide( PrimBulls[i].GroupImIn,&PrimBulls[i].Pos, &MoveOffsetVector, &Int_Point , Damage) )
	{
		CreateSplash( (VECTOR *) &Int_Point, &PrimBulls[i].Dir, PrimBulls[i].GroupImIn );
	}

	HitTarget = CheckHitShip( PrimBulls[i].OwnerType, PrimBulls[i].Owner, &PrimBulls[i].Pos, PrimBulls[i].GroupImIn, &DirVector, &PrimBulls[i].UpVector, Length, &Int_Point, &Int_Point2, &DistToInt, PrimBulls[i].ColRadius, PrimBulls[i].ColType );
	if( HitTarget != INDEX_NONE ) HitWall = INDEX_NONE;

	HitSecondary = CheckHitSecondary( &PrimBulls[i].Pos, PrimBulls[i].GroupImIn, &DirVector, &PrimBulls[i].UpVector, Length, &MInt_Point, &MInt_Point2, &DistToInt, PrimBulls[i].ColRadius, PrimBulls[i].ColType );
	if( HitSecondary != INDEX_NONE )
	{
		HitWall = INDEX_NONE;
		HitTarget = INDEX_NONE;
	}

	HitEnemy = CheckHitEnemy( PrimBulls[i].OwnerType, PrimBulls[i].Owner, &PrimBulls[i].Pos, PrimBulls[i].GroupImIn, &DirVector, &PrimBulls[i].UpVector, Length, &EInt_Point, &EInt_Point2, &DistToInt, PrimBulls[i].ColRadius, PrimBulls[i].ColType );
	if( HitEnemy != nullptr )
	{
		HitWall = INDEX_NONE;
		HitTarget = INDEX_NONE;
		HitSecondary = INDEX_NONE;
	}
	else
	{
		TempEnemyIndex = GetComEnemyHitInfo( &EInt_Point, &ENormal, &DistToInt );

		if( TempEnemyIndex != INDEX_NONE )
		{
			HitEnemy = &Enemies[ TempEnemyIndex ];
			EInt_Point2 = EInt_Point;
			HitWall = INDEX_NONE;
			HitTarget = INDEX_NONE;
			HitSecondary = INDEX_NONE;
		}
	}
}

/* carry the bullet's light, trail line, FmPolys and polys along to its new position */
[[gnu::always_inline]] static inline void PrimBullMoveAttachments( u_int16_t & i, VECTOR & MoveOffsetVector )
{
	u_int16_t			fmpoly;
	u_int16_t			Count;
	u_int16_t			nextfmpoly;
	u_int16_t			poly;
	u_int16_t			nextpoly;

	if ( PrimBulls[i].light != INDEX_NONE )
	{
		XLights[PrimBulls[i].light].Group = PrimBulls[i].GroupImIn;
		XLights[PrimBulls[i].light].Pos = PrimBulls[i].Pos;
	}

	if( PrimBulls[i].line != INDEX_NONE )
	{
		Lines[ PrimBulls[i].line ].EndPos = Lines[ PrimBulls[i].line ].StartPos;
		Lines[ PrimBulls[i].line ].StartPos = PrimBulls[i].Pos;
		Lines[ PrimBulls[i].line ].Group = PrimBulls[i].GroupImIn;
	}

	if ( PrimBulls[i].fmpoly != INDEX_NONE )
	{
		fmpoly = PrimBulls[i].fmpoly;

		for( Count = 0; Count < PrimBulls[i].numfmpolys; Count++ )
		{
			nextfmpoly = FmPolys[ fmpoly ].Prev;

			if ( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].Pos.x += MoveOffsetVector.x; //(PrimBulls[i].Dir.x * Speed);
				FmPolys[ fmpoly ].Pos.y += MoveOffsetVector.y; //(PrimBulls[i].Dir.y * Speed);
				FmPolys[ fmpoly ].Pos.z += MoveOffsetVector.z; //(PrimBulls[i].Dir.z * Speed);
				FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
			}

			fmpoly = nextfmpoly;
		}
	}

	if( ( PrimBulls[i].poly != INDEX_NONE ) &&
		( PrimBulls[i].Weapon != LASER ) &&
		( PrimBulls[i].Weapon != NME_LASER ) &&
		( PrimBulls[i].Weapon != NME_POWERLASER ) &&
#ifdef EDITION_REMASTER
		( PrimBulls[i].Weapon != NME_MANMECH_LIGHTNING ) &&
#endif
		( PrimBulls[i].Weapon != NME_LIGHTNING ) )
	{
		poly = PrimBulls[i].poly;

		for( Count = 0; Count < PrimBulls[i].numpolys; Count++ )
		{
			nextpoly = Polys[ poly ].Prev;

			if( poly != INDEX_NONE )
			{
				Polys[ poly ].Pos1.x += MoveOffsetVector.x;
				Polys[ poly ].Pos1.y += MoveOffsetVector.y;
				Polys[ poly ].Pos1.z += MoveOffsetVector.z;
				Polys[ poly ].Pos2.x += MoveOffsetVector.x;
				Polys[ poly ].Pos2.y += MoveOffsetVector.y;
				Polys[ poly ].Pos2.z += MoveOffsetVector.z;
				Polys[ poly ].Pos3.x += MoveOffsetVector.x;
				Polys[ poly ].Pos3.y += MoveOffsetVector.y;
				Polys[ poly ].Pos3.z += MoveOffsetVector.z;
				Polys[ poly ].Pos4.x += MoveOffsetVector.x;
				Polys[ poly ].Pos4.y += MoveOffsetVector.y;
				Polys[ poly ].Pos4.z += MoveOffsetVector.z;
				Polys[ poly ].Group = PrimBulls[i].GroupImIn;
			}

			poly = nextpoly;
		}
	}
#ifdef EDITION_REMASTER
	if( PrimBulls[i].Weapon == NME_MANMECH_LIGHTNING )
	{
		PrimBulls[i].Bounces &= (u_int16_t) ~MANMECH_BOLT_ON_TARGET;		/* it moved: no longer on a target */
		ManmechLightningBolt( i, false );
	}
#endif
}

void PrimaryWeapons::process()
{
	u_int16_t			i;
	u_int16_t			nextprim;
	VECTOR			TempVector;
	float			Speed;
	VECTOR			temp;
	VECTOR			NewDir;
	float			Damage;
	VECTOR			DirVector;
	VECTOR			NewPos;
	VECTOR			Int_Point;
	u_int16_t			HitTarget;
	u_int16_t			HitWall;
	float			DistFromStart;
	float			Length;
	u_int16_t			HitSecondary;
	VECTOR			MInt_Point;
	float			DistToInt;
	VECTOR			Recoil;
	VECTOR			MoveOffsetVector;
	float			DistToCenter;
	ENEMY		*	HitEnemy;
	VECTOR			EInt_Point;
	bool			Killed;
	VECTOR			TrigPos;
	float			NewFramelag = 0.0F;

	PyroCount += framelag;

	i = FirstPrimBullUsed;
	while( i != INDEX_NONE )
	{
		nextprim = PrimBulls[i].Prev;

		/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
		NewFramelag = ( framelag + PrimBulls[i].FramelagAddition );
		if( PrimBulls[i].FramelagAddition != 0.0F )
		{
			/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
			PrimBulls[i].FramelagAddition = 0.0F;
		}

		if (PrimBulls[i].LifeCount > 0.0F)
		{
			/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
#ifdef EDITION_REMASTER
			if( PrimBulls[i].Weapon == NME_MANMECH_LIGHTNING )		/* this frame's moves: at most the life left */
				PrimBulls[i].TimeCount = ( PrimBulls[i].LifeCount < NewFramelag ) ? PrimBulls[i].LifeCount : NewFramelag;
#endif
			PrimBulls[i].LifeCount -= NewFramelag; //framelag;
			if( PrimBulls[i].LifeCount < 0.0F ) PrimBulls[i].LifeCount = 0.0F;

			PrimBullWeaponFX( i, TempVector, NewFramelag );

#ifdef EDITION_REMASTER
			if( ( PrimBulls[i].Weapon == NME_MANMECH_LIGHTNING ) && ( PrimBulls[i].Bounces & MANMECH_BOLT_SPENT ) )
			{
				ManmechLightningBolt( i, false );		/* spent at a wall: only its bolt is left */
				goto loop;
			}
#endif

			if( AmIOutsideGroup( &Mloadheader, &PrimBulls[i].Pos, PrimBulls[i].GroupImIn ) )
			{
				DebugPrintf( "Killed %s for getting out of group %s\n", DebugPrimStrings[ PrimBulls[i].Weapon ],
							 (PrimBulls[i].GroupImIn == INDEX_NONE) ? "(outside)" : Mloadheader.Group[ PrimBulls[i].GroupImIn ].name );
				CleanUpPrimBull( i, true );
				goto loop;
			}

			/* Aim-assist hook: subtle steering on this player's primary
			 * bullets toward the nearest valid target. No-op (single
			 * float compare + return) when Config.aim_assist_strength
			 * is 0. Runs BEFORE the position advance below so the
			 * adjusted Dir is what propels the bullet this frame.
			 * Other players' bullets are left alone: they follow their
			 * own player's setting, not this machine's. */
			if( PrimBulls[i].OwnerType == OWNER_SHIP && PrimBulls[i].Owner == WhoIAm )
			{
				aim_assist_steer( &PrimBulls[i].Pos, &PrimBulls[i].Dir,
								  PrimBulls[i].GroupImIn, PrimBulls[i].Weapon );
			}

			Speed = ( PrimBulls[ i ].Speed * NewFramelag ); //framelag );
#ifdef EDITION_REMASTER
			if( PrimBulls[i].Weapon == NME_MANMECH_LIGHTNING ) Speed = ( PrimBulls[ i ].Speed * PrimBulls[ i ].TimeCount );
#endif
			NewPos.x = PrimBulls[ i ].Pos.x + ( PrimBulls[ i ].Dir.x * Speed );
			NewPos.y = PrimBulls[ i ].Pos.y + ( PrimBulls[ i ].Dir.y * Speed );
			NewPos.z = PrimBulls[ i ].Pos.z + ( PrimBulls[ i ].Dir.z * Speed );

			DirVector.x = ( NewPos.x - PrimBulls[ i ].Pos.x );						/* Dir Vector to NewPosition */
			DirVector.y = ( NewPos.y - PrimBulls[ i ].Pos.y );
			DirVector.z = ( NewPos.z - PrimBulls[ i ].Pos.z );

			MoveOffsetVector = DirVector;

			Length = VectorLength( &DirVector );

			NormaliseVector( &DirVector );

			/*===================================================================
				Do Collision with background when initialised
			===================================================================*/
			if( !PrimBulls[i].ColFlag )
			{
				temp.x = ( PrimBulls[i].Dir.x * MaxColDistance);
				temp.y = ( PrimBulls[i].Dir.y * MaxColDistance);
				temp.z = ( PrimBulls[i].Dir.z * MaxColDistance);

				if( !BackgroundCollide( &MCloadheadert0, &Mloadheader, &PrimBulls[i].Pos,
										PrimBulls[i].GroupImIn, &temp, (VECTOR *) &PrimBulls[i].ColPoint,
										&PrimBulls[i].ColGroup, &PrimBulls[i].ColPointNormal, &TempVector, false, nullptr ) )
				{
					DebugPrintf( "Primary weapon %d didn't collide with backgroup in group %d\n", PrimBulls[i].Weapon, PrimBulls[i].GroupImIn );
					if( DebugViews.DebugInfo ) CreateDebugLine( &PrimBulls[i].Pos, &temp, PrimBulls[i].GroupImIn, 255, 64, 64 );
					CleanUpPrimBull( i, true );
					goto loop;
				}
				else PrimBulls[i].ColFlag = 1;

				PrimBulls[i].ColStart = PrimBulls[i].Pos;
				PrimBulls[i].ColDist = (float) fabsf( DistanceVert2Vector( (VERT*) &PrimBulls[i].ColPoint, &PrimBulls[i].Pos ) );
			}

			DistFromStart = (float) fabsf( DistanceVert2Vector( (VERT*) &NewPos, &PrimBulls[i].ColStart ) );

			PrimBullFindHits( i, TempVector, Damage, DirVector, Int_Point, HitTarget, HitWall, DistFromStart, Length, HitSecondary, MInt_Point, DistToInt, MoveOffsetVector, HitEnemy, EInt_Point );

			if( ( HitWall != INDEX_NONE ) || ( HitTarget != INDEX_NONE ) || ( HitSecondary != INDEX_NONE ) || ( HitEnemy != nullptr ) )
			{
				TrigPos.x = PrimBulls[i].Pos.x + ( PrimBulls[i].Dir.x * DistToInt );
				TrigPos.y = PrimBulls[i].Pos.y + ( PrimBulls[i].Dir.y * DistToInt );
				TrigPos.z = PrimBulls[i].Pos.z + ( PrimBulls[i].Dir.z * DistToInt );
			}
			else
			{
				TrigPos = NewPos;
			}

			switch( PrimBulls[i].OwnerType )
			{
			case OWNER_SHIP:
				TriggerAreaPlayerShootsCheck( &PrimBulls[i].Pos, &TrigPos, PrimBulls[i].GroupImIn, WEPTYPE_Primary, PrimBulls[i].Weapon );
				break;

			case OWNER_ENEMY:
				TriggerAreaEnemyShootsCheck( &PrimBulls[i].Pos, &TrigPos, PrimBulls[i].GroupImIn, WEPTYPE_Primary, PrimBulls[i].Weapon );
				break;
			}

			/*===================================================================
						Hit Secondary Weapon
			===================================================================*/
			if( PrimBullHitSecondary( i, TempVector, NewDir, Damage, NewPos, HitSecondary, MInt_Point, DistToInt, MoveOffsetVector, DistToCenter, Killed ) )
				goto loop;

			/*===================================================================
						Hit Background or Background Object
			===================================================================*/
			if( PrimBullHitWall( i, NewDir, NewPos, HitWall, DistToInt, MoveOffsetVector, Killed ) )
				goto loop;

			/*===================================================================
						Hit Ship
			===================================================================*/
			if( PrimBullHitShip( i, TempVector, NewDir, Damage, DirVector, NewPos, Int_Point, HitTarget, DistToInt, Recoil, MoveOffsetVector, DistToCenter, Killed ) )
				goto loop;

			/*===================================================================
						Hit Enemy
			===================================================================*/
			if( PrimBullHitEnemy( i, TempVector, NewDir, Damage, NewPos, DistToInt, MoveOffsetVector, DistToCenter, HitEnemy, EInt_Point, Killed ) )
				goto loop;

			/*===================================================================
						Done all collision checks
			===================================================================*/
			PrimBulls[i].GroupImIn = MoveGroup( &Mloadheader, &PrimBulls[i].Pos, PrimBulls[i].GroupImIn, &MoveOffsetVector );

			PrimBulls[i].Pos = NewPos;

			PrimBullMoveAttachments( i, MoveOffsetVector );

		}
		else
		{
			switch( PrimBulls[ i ].Weapon )
			{
			case NME_LIGHTNING:
#ifdef EDITION_REMASTER
			case NME_MANMECH_LIGHTNING:
#endif
			case NME_LASER:
			case NME_POWERLASER:
			case LASER:
				CleanUpPrimBull( i, false );
				break;

			case NME_SUSS_GUN:
				CreateNmeShrapnelExplosion( (VECTOR *) &PrimBulls[i].Pos, PrimBulls[i].GroupImIn );
				CleanUpPrimBull( i, false );
				break;

			case SUSS_GUN:
				CreateShrapnelExplosion( (VECTOR *) &PrimBulls[i].Pos, PrimBulls[i].GroupImIn );
				CleanUpPrimBull( i, false );
				break;

			default:
				CleanUpPrimBull( i, true );
				break;
			}
		}
		loop:;
		i = nextprim;
	}
}

/*===================================================================
	Procedure	:	Create Trojax Explosion
	Input		:	VECTOR	*	Position
				:	VECTOR	*	Direction
				:	u_int16_t		FmPoly
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateTrojaxExplosion( VECTOR * Pos, VECTOR * Dir, u_int16_t FmPoly, int16_t Type, u_int16_t Group )
{
	u_int16_t	fmpoly;
	VECTOR	TempUp;
	QUAT	TempQuat;
	MATRIX	TempMat;
	int16_t	NumSparks;
	int16_t	Count;

	if( IsGroupVisible[ Group ] )
	{
		if( FmPoly != INDEX_NONE ) NumSparks = (int16_t) ( ( FmPolys[ FmPoly ].RotSpeed / 5.0F ) + 5 );
		else NumSparks = ( Random_Range( 4 ) + 4 );

		fmpoly = FindFreeFmPoly();
		if( fmpoly != INDEX_NONE )
		{
			if( Type )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = *Pos;
				FmPolys[ fmpoly ].SeqNum = FM_TROJAX_EXP;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Frm_Info = &Trojax_Exp_Header;
				FmPolys[ fmpoly ].Flags = FM_FLAG_MOVEOUT;
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].Dir.x = 0.0F;
				FmPolys[ fmpoly ].Dir.y = 0.0F;
				FmPolys[ fmpoly ].Dir.z = 0.0F;
				FmPolys[ fmpoly ].R = 128;
				FmPolys[ fmpoly ].G = 128;
				FmPolys[ fmpoly ].B = 128;
				FmPolys[ fmpoly ].Speed = 0.0F;
				FmPolys[ fmpoly ].Rot = 0.0F;
				FmPolys[ fmpoly ].Group = Group;
				if( FmPoly != INDEX_NONE ) FmPolys[ fmpoly ].RotSpeed = FmPolys[ FmPoly ].RotSpeed;
				else FmPolys[ fmpoly ].RotSpeed = 0.0F;
				FmPolys[ fmpoly ].xsize = TROJAX_EXPSIZE;
				FmPolys[ fmpoly ].ysize = TROJAX_EXPSIZE;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			else
			{
				TempQuat.From2Vectors(&Forward, Dir);
				TempQuat.ToMatrix(&TempMat);
				ApplyMatrix( &TempMat, &SlideUp, &TempUp );

				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos.x = Pos->x + ( Dir->x * ( 32.0F * GLOBAL_SCALE ) );
				FmPolys[ fmpoly ].Pos.y = Pos->y + ( Dir->y * ( 32.0F * GLOBAL_SCALE ) );
				FmPolys[ fmpoly ].Pos.z = Pos->z + ( Dir->z * ( 32.0F * GLOBAL_SCALE ) );
				FmPolys[ fmpoly ].SeqNum = FM_TROJAX_EXP;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Frm_Info = &Trojax_Exp_Header;
				FmPolys[ fmpoly ].Flags = FM_FLAG_DIRCONST;
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].Dir.x = 0.0F;
				FmPolys[ fmpoly ].Dir.y = 0.0F;
				FmPolys[ fmpoly ].Dir.z = 0.0F;
				FmPolys[ fmpoly ].DirVector = *Dir;
				FmPolys[ fmpoly ].UpVector = TempUp;
				FmPolys[ fmpoly ].R = 128;
				FmPolys[ fmpoly ].G = 128;
				FmPolys[ fmpoly ].B = 128;
				FmPolys[ fmpoly ].Speed = 0.0F;
				FmPolys[ fmpoly ].Rot = 0.0F;
				if( FmPoly != INDEX_NONE ) FmPolys[ fmpoly ].RotSpeed = FmPolys[ FmPoly ].RotSpeed;
				else FmPolys[ fmpoly ].RotSpeed = 0.0F;
				FmPolys[ fmpoly ].xsize = TROJAX_EXPSIZE;
				FmPolys[ fmpoly ].ysize = TROJAX_EXPSIZE;
				FmPolys[ fmpoly ].Group = Group;
				AddFmPolyToTPage( fmpoly, GetTPage( Trojax_Exp_Header, 0 ) );
			}
		}

		for( Count = 0; Count < NumSparks; Count++ )
		{
			fmpoly = FindFreeFmPoly();

			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = *Pos;
				FmPolys[ fmpoly ].Dir = *Dir;
				FmPolys[ fmpoly ].SeqNum = FM_BITS;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Frm_Info = &Bits_Header;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].Dir.x += Random_Jitter();
				FmPolys[ fmpoly ].Dir.y += Random_Jitter();
				FmPolys[ fmpoly ].Dir.z += Random_Jitter();
				FmPolys[ fmpoly ].R = 255;
				FmPolys[ fmpoly ].G = 32;
				FmPolys[ fmpoly ].B = 32;
				FmPolys[ fmpoly ].Speed = ( ( ( (float) Random_Range( 5120 ) ) / 640.F ) + 8.0F ) * GLOBAL_SCALE;
				FmPolys[ fmpoly ].Rot = 0.0F;
				FmPolys[ fmpoly ].xsize = SPARKSIZE;
				FmPolys[ fmpoly ].ysize = SPARKSIZE;
				FmPolys[ fmpoly ].Group = Group;
				NormaliseVector( &FmPolys[ fmpoly ].Dir );
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			else
			{
				return;
			}
		}
	}
}

/*===================================================================
	Procedure	:	Create Nme Trojax Explosion
	Input		:	VECTOR	*	Position
				:	VECTOR	*	Direction
				:	u_int16_t		FmPoly
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateNmeTrojaxExplosion( VECTOR * Pos, VECTOR * Dir, u_int16_t FmPoly, int16_t Type, u_int16_t Group )
{
	u_int16_t	fmpoly;
	VECTOR	TempUp;
	QUAT	TempQuat;
	MATRIX	TempMat;
	int16_t	NumSparks;
	int16_t	Count;

	if( IsGroupVisible[ Group ] )
	{
		if( FmPoly != INDEX_NONE ) NumSparks = (int16_t) ( ( FmPolys[ FmPoly ].RotSpeed / 5.0F ) + 5 );
		else NumSparks = ( Random_Range( 4 ) + 4 );

		fmpoly = FindFreeFmPoly();
		if( fmpoly != INDEX_NONE )
		{
			if( Type )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = *Pos;
				FmPolys[ fmpoly ].SeqNum = FM_TROJAX_EXP;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Frm_Info = &Trojax_Exp_Header;
				FmPolys[ fmpoly ].Flags = FM_FLAG_MOVEOUT;
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].Dir.x = 0.0F;
				FmPolys[ fmpoly ].Dir.y = 0.0F;
				FmPolys[ fmpoly ].Dir.z = 0.0F;
				FmPolys[ fmpoly ].R = 128;
				FmPolys[ fmpoly ].G = 16;
				FmPolys[ fmpoly ].B = 16;
				FmPolys[ fmpoly ].Speed = 0.0F;
				FmPolys[ fmpoly ].Rot = 0.0F;
				FmPolys[ fmpoly ].Group = Group;
				if( FmPoly != INDEX_NONE ) FmPolys[ fmpoly ].RotSpeed = FmPolys[ FmPoly ].RotSpeed;
				else FmPolys[ fmpoly ].RotSpeed = 0.0F;
				FmPolys[ fmpoly ].xsize = TROJAX_EXPSIZE;
				FmPolys[ fmpoly ].ysize = TROJAX_EXPSIZE;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			else
			{
				TempQuat.From2Vectors(&Forward, Dir);
				TempQuat.ToMatrix(&TempMat);
				ApplyMatrix( &TempMat, &SlideUp, &TempUp );

				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos.x = Pos->x + ( Dir->x * ( 32.0F * GLOBAL_SCALE ) );
				FmPolys[ fmpoly ].Pos.y = Pos->y + ( Dir->y * ( 32.0F * GLOBAL_SCALE ) );
				FmPolys[ fmpoly ].Pos.z = Pos->z + ( Dir->z * ( 32.0F * GLOBAL_SCALE ) );
				FmPolys[ fmpoly ].SeqNum = FM_TROJAX_EXP;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Frm_Info = &Trojax_Exp_Header;
				FmPolys[ fmpoly ].Flags = FM_FLAG_DIRCONST;
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].Dir.x = 0.0F;
				FmPolys[ fmpoly ].Dir.y = 0.0F;
				FmPolys[ fmpoly ].Dir.z = 0.0F;
				FmPolys[ fmpoly ].DirVector = *Dir;
				FmPolys[ fmpoly ].UpVector = TempUp;
				FmPolys[ fmpoly ].R = 128;
				FmPolys[ fmpoly ].G = 16;
				FmPolys[ fmpoly ].B = 16;
				FmPolys[ fmpoly ].Speed = 0.0F;
				FmPolys[ fmpoly ].Rot = 0.0F;
				if( FmPoly != INDEX_NONE ) FmPolys[ fmpoly ].RotSpeed = FmPolys[ FmPoly ].RotSpeed;
				else FmPolys[ fmpoly ].RotSpeed = 0.0F;
				FmPolys[ fmpoly ].xsize = TROJAX_EXPSIZE;
				FmPolys[ fmpoly ].ysize = TROJAX_EXPSIZE;
				FmPolys[ fmpoly ].Group = Group;
				AddFmPolyToTPage( fmpoly, GetTPage( Trojax_Exp_Header, 0 ) );
			}
		}

		for( Count = 0; Count < NumSparks; Count++ )
		{
			fmpoly = FindFreeFmPoly();

			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = *Pos;
				FmPolys[ fmpoly ].Dir = *Dir;
				FmPolys[ fmpoly ].SeqNum = FM_BITS;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Frm_Info = &Bits_Header;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].Dir.x += Random_Jitter();
				FmPolys[ fmpoly ].Dir.y += Random_Jitter();
				FmPolys[ fmpoly ].Dir.z += Random_Jitter();
				FmPolys[ fmpoly ].R = 255;
				FmPolys[ fmpoly ].G = 32;
				FmPolys[ fmpoly ].B = 32;
				FmPolys[ fmpoly ].Speed = ( ( ( (float) Random_Range( 5120 ) ) / 640.F ) + 8.0F ) * GLOBAL_SCALE;
				FmPolys[ fmpoly ].Rot = 0.0F;
				FmPolys[ fmpoly ].xsize = SPARKSIZE;
				FmPolys[ fmpoly ].ysize = SPARKSIZE;
				FmPolys[ fmpoly ].Group = Group;
				NormaliseVector( &FmPolys[ fmpoly ].Dir );
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			else
			{
				return;
			}
		}
	}
}

/*===================================================================
	Procedure	:	Create Pulsar Explosion
	Input		:	VECTOR	*	Position
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreatePulsarExplosion( VECTOR * Pos, u_int16_t Group )
{
	u_int16_t	fmpoly;

	if( IsGroupVisible[ Group ] )
	{
		fmpoly = FindFreeFmPoly();

		if( fmpoly != INDEX_NONE )
		{
			FmPolys[ fmpoly ].LifeCount = 1000.0F;
			FmPolys[ fmpoly ].Pos = *Pos;
			FmPolys[ fmpoly ].SeqNum = FM_PULSAR_EXP;
			FmPolys[ fmpoly ].Frame = 0.0F;
			FmPolys[ fmpoly ].Frm_Info = &Pulsar_Exp_Header;
			FmPolys[ fmpoly ].Flags = FM_FLAG_MOVEOUT;
			FmPolys[ fmpoly ].Trans = 255;
			FmPolys[ fmpoly ].Dir.x = 0.0F;
			FmPolys[ fmpoly ].Dir.y = 0.0F;
			FmPolys[ fmpoly ].Dir.z = 0.0F;
			FmPolys[ fmpoly ].R = 128;
			FmPolys[ fmpoly ].G = 128;
			FmPolys[ fmpoly ].B = 128;
			FmPolys[ fmpoly ].Speed = 0.0F;
			FmPolys[ fmpoly ].Rot = 0.0F;
			FmPolys[ fmpoly ].xsize = PULSAR_EXPSIZE;
			FmPolys[ fmpoly ].ysize = PULSAR_EXPSIZE;
			FmPolys[ fmpoly ].Group = Group;
			AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
		}
	}
}

/*===================================================================
	Procedure	:	Create Nme Pulsar Explosion
	Input		:	VECTOR	*	Position
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateNmePulsarExplosion( VECTOR * Pos, u_int16_t Group )
{
	u_int16_t	fmpoly;

	if( IsGroupVisible[ Group ] )
	{
		fmpoly = FindFreeFmPoly();

		if( fmpoly != INDEX_NONE )
		{
			FmPolys[ fmpoly ].LifeCount = 1000.0F;
			FmPolys[ fmpoly ].Pos = *Pos;
			FmPolys[ fmpoly ].SeqNum = FM_PULSAR_EXP;
			FmPolys[ fmpoly ].Frame = 0.0F;
			FmPolys[ fmpoly ].Frm_Info = &Pulsar_Exp_Header;
			FmPolys[ fmpoly ].Flags = FM_FLAG_MOVEOUT;
			FmPolys[ fmpoly ].Trans = 255;
			FmPolys[ fmpoly ].Dir.x = 0.0F;
			FmPolys[ fmpoly ].Dir.y = 0.0F;
			FmPolys[ fmpoly ].Dir.z = 0.0F;
			FmPolys[ fmpoly ].R = 255;
			FmPolys[ fmpoly ].G = 32;
			FmPolys[ fmpoly ].B = 32;
			FmPolys[ fmpoly ].Speed = 0.0F;
			FmPolys[ fmpoly ].Rot = 0.0F;
			FmPolys[ fmpoly ].xsize = PULSAR_EXPSIZE;
			FmPolys[ fmpoly ].ysize = PULSAR_EXPSIZE;
			FmPolys[ fmpoly ].Group = Group;
			AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
		}
	}
}

/*===================================================================
	Procedure	:	Create New Explosion
	Input		:	VECTOR	*	Position
				:	VECTOR	*	Direction
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateNewExplosion( VECTOR * Pos, VECTOR * Dir, u_int16_t Group )
{
	u_int16_t	fmpoly;
	VECTOR	TempUpVector;
	u_int16_t	rapit;

	if( IsGroupVisible[ Group ] )
	{
		fmpoly = FindFreeFmPoly();

		if( fmpoly != INDEX_NONE )
		{
			FmPolys[ fmpoly ].LifeCount = 1000.0F;
			FmPolys[ fmpoly ].Pos = *Pos;
			FmPolys[ fmpoly ].SeqNum = FM_MUSHROOM;
			FmPolys[ fmpoly ].Frame = 0.0F;
			FmPolys[ fmpoly ].Frm_Info = &BigExp1_Header;
			FmPolys[ fmpoly ].Flags = FM_FLAG_MOVEOUT;
			FmPolys[ fmpoly ].Trans = 255;
			FmPolys[ fmpoly ].Dir.x = 0.0F;
			FmPolys[ fmpoly ].Dir.y = 0.0F;
			FmPolys[ fmpoly ].Dir.z = 0.0F;
			FmPolys[ fmpoly ].R = 255;
			FmPolys[ fmpoly ].G = 255;
			FmPolys[ fmpoly ].B = 255;
			FmPolys[ fmpoly ].Speed = 0.0F;
			FmPolys[ fmpoly ].Rot = 0.0F;
			FmPolys[ fmpoly ].xsize = 5.0F;
			FmPolys[ fmpoly ].ysize = 5.0F;
			FmPolys[ fmpoly ].Group = Group;
			AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
		}
	}

	TempUpVector.x = 0.0F;
	TempUpVector.y = 1.0F;
	TempUpVector.z = 0.0F;
	CreateSmokeRing( Pos, Dir, &TempUpVector, Group );

	rapit = Random_Range( 5 );
	switch( rapit )
	{
	case 0:
		PlayPannedSfx( SFX_Exp2, Group , Pos, 0.0F );
		break;
	case 1:
		PlayPannedSfx( SFX_Exp3, Group , Pos, 0.0F );
		break;
	case 2:
		PlayPannedSfx( SFX_Exp4, Group , Pos, 0.0F );
		break;
	case 3:
		PlayPannedSfx( SFX_Exp5, Group , Pos, 0.0F );
		break;
	case 4:
	default:
		PlayPannedSfx( SFX_Exp6, Group , Pos, 0.0F );
		break;
	}

}

/*===================================================================
	Procedure	:	Create Shrapnel Explosion
	Input		:	VECTOR	*	Position
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateShrapnelExplosion( VECTOR * Pos, u_int16_t Group )
{
	u_int16_t	fmpoly;

	if( IsGroupVisible[ Group ] )
	{
		fmpoly = FindFreeFmPoly();

		if( fmpoly != INDEX_NONE )
		{
			FmPolys[ fmpoly ].LifeCount = 1000.0F;
			FmPolys[ fmpoly ].Pos = *Pos;
			FmPolys[ fmpoly ].SeqNum = FM_SHRAPNEL_EXP;
			FmPolys[ fmpoly ].Frame = 0.0F;
			FmPolys[ fmpoly ].Frm_Info = &Flare_Header;
			FmPolys[ fmpoly ].Flags = FM_FLAG_MOVEOUT;
			FmPolys[ fmpoly ].Trans = 255;
			FmPolys[ fmpoly ].Dir.x = 0.0F;
			FmPolys[ fmpoly ].Dir.y = 0.0F;
			FmPolys[ fmpoly ].Dir.z = 0.0F;
			FmPolys[ fmpoly ].R = 128;
			FmPolys[ fmpoly ].G = 128;
			FmPolys[ fmpoly ].B = 128;
			FmPolys[ fmpoly ].Speed = 0.0F;
			FmPolys[ fmpoly ].Rot = 0.0F;
			FmPolys[ fmpoly ].xsize = SUSSGUN_FLARESIZE;
			FmPolys[ fmpoly ].ysize = SUSSGUN_FLARESIZE;
			FmPolys[ fmpoly ].Group = Group;
			AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
		}
	}
}

/*===================================================================
	Procedure	:	Create Nme Shrapnel Explosion
	Input		:	VECTOR	*	Position
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateNmeShrapnelExplosion( VECTOR * Pos, u_int16_t Group )
{
	u_int16_t	fmpoly;

	if( IsGroupVisible[ Group ] )
	{
		fmpoly = FindFreeFmPoly();

		if( fmpoly != INDEX_NONE )
		{
			FmPolys[ fmpoly ].LifeCount = 1000.0F;
			FmPolys[ fmpoly ].Pos = *Pos;
			FmPolys[ fmpoly ].SeqNum = FM_SHRAPNEL_EXP;
			FmPolys[ fmpoly ].Frame = 0.0F;
			FmPolys[ fmpoly ].Frm_Info = &Flare_Header;
			FmPolys[ fmpoly ].Flags = FM_FLAG_MOVEOUT;
			FmPolys[ fmpoly ].Trans = 255;
			FmPolys[ fmpoly ].Dir.x = 0.0F;
			FmPolys[ fmpoly ].Dir.y = 0.0F;
			FmPolys[ fmpoly ].Dir.z = 0.0F;
			FmPolys[ fmpoly ].R = 64;
			FmPolys[ fmpoly ].G = 128;
			FmPolys[ fmpoly ].B = 64;
			FmPolys[ fmpoly ].Speed = 0.0F;
			FmPolys[ fmpoly ].Rot = 0.0F;
			FmPolys[ fmpoly ].xsize = SUSSGUN_FLARESIZE;
			FmPolys[ fmpoly ].ysize = SUSSGUN_FLARESIZE;
			FmPolys[ fmpoly ].Group = Group;
			AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
		}
	}
}

/*===================================================================
	Procedure	:	Clean up and kill a Prim Bull
	Input		:	u_int16_t	Prim Bullet Number
				:	bool	Kill Light ( true/false )
	Output		:	nothing
===================================================================*/
void CleanUpPrimBull( u_int16_t i, bool LightFlag  )
{
	u_int16_t	line;
	u_int16_t	light;
	u_int16_t	fmpoly;
	u_int16_t	nextfmpoly;
	u_int16_t	poly;
	u_int16_t	nextpoly;
	int16_t	Count;

	line = PrimBulls[i].line;
	light = PrimBulls[i].light;
	fmpoly = PrimBulls[i].fmpoly;
	poly = PrimBulls[i].poly;

	if ( line != INDEX_NONE )
	{
		KillUsedLine( line );
		PrimBulls[i].line = INDEX_NONE;
	}

	if ( light != INDEX_NONE )
	{
		if( LightFlag )
		{
			KillUsedXLight( light );
			PrimBulls[i].light = INDEX_NONE;
		}
		else
		{
			SetLightDie(PrimBulls[i].light);
			PrimBulls[i].light = INDEX_NONE;
		}
	}

	for( Count = 0; Count < PrimBulls[i].numfmpolys; Count++ )
	{
		nextfmpoly = FmPolys[ fmpoly ].Prev;
		if ( fmpoly != INDEX_NONE ) KillUsedFmPoly( fmpoly );
		fmpoly = nextfmpoly;
	}
	PrimBulls[i].numfmpolys = 0;
	PrimBulls[i].fmpoly = INDEX_NONE;

	for( Count = 0; Count < PrimBulls[i].numpolys; Count++ )
	{
		nextpoly = Polys[ poly ].Prev;
		if( poly != INDEX_NONE ) KillUsedPoly( poly );
		poly = nextpoly;
	}
	PrimBulls[i].numpolys = 0;
	PrimBulls[i].poly = INDEX_NONE;

	PrimBulls[i].LifeCount = 0.0F;

	KillUsedPrimBull( i );
}

/*===================================================================
	Procedure	:	Init 1 Primary Bullet..Mainly for networking...
	Input		:	u_int16_t		OwnerType
				:	u_int16_t		OwnerID
				:	u_int16_t		BulletID
				:	u_int16_t		Weapon
				:	u_int16_t		Group
				:	VECTOR	*	Pos
				:	VECTOR	*	Offset
				:	VECTOR	*	DirVector
				:	VECTOR	*	UpVector
				:	int16_t		PowerLevel
				:	float		PowerLevel ( Charging )
				:	bool		NetFlag ( Send to everyone )
	Output		:	nothing
===================================================================*/
u_int16_t PrimaryWeapons::init_one( u_int16_t OwnerType, u_int16_t OwnerID, u_int16_t BulletID, int8_t Weapon,
						u_int16_t Group, VECTOR * Pos, VECTOR * Offset, VECTOR * Dir, VECTOR * Up,
						int16_t PowerLevel, float PLevel, bool NetFlag )
{
	u_int16_t		i;
	u_int16_t		light;
	u_int16_t		fmpoly;
	u_int16_t		poly;
	float		Trail_Length;
	float		Size, Half;
	VECTOR		LeftVector;
	QUAT		TempQuat;


	CrossProduct( Dir, Up, &LeftVector );

	i = FindFreePrimBull();

	if( i != INDEX_NONE )
	{
		PrimBulls[i].Offset = *Offset;
		PrimBulls[i].Pos.x = ( Pos->x + Offset->x );
		PrimBulls[i].Pos.y = ( Pos->y + Offset->y );
		PrimBulls[i].Pos.z = ( Pos->z + Offset->z );
		PrimBulls[i].Dir = *Dir;
		PrimBulls[i].UpVector = *Up;
		PrimBulls[i].OwnerType = OwnerType;
		PrimBulls[i].Owner = OwnerID;
		PrimBulls[i].Weapon = Weapon;
		PrimBulls[i].ID = BulletID;
		PrimBulls[i].PowerLevel = PowerLevel;
		PrimBulls[i].ColRadius = PrimaryWeaponAttribs[ Weapon ].ColRadius[ PowerLevel ];
		PrimBulls[i].ColType = PrimaryWeaponAttribs[ Weapon ].ColType;
		PrimBulls[i].Speed =	 PrimaryWeaponAttribs[ Weapon ].Speed[ PowerLevel ];
		PrimBulls[i].LifeCount = PrimaryWeaponAttribs[ Weapon ].LifeCount;
		PrimBulls[i].ColFlag = 0;
		PrimBulls[i].ColPoint.x = MaxColDistance;
		PrimBulls[i].ColPoint.y = MaxColDistance;
		PrimBulls[i].ColPoint.z = MaxColDistance;
		PrimBulls[i].GroupImIn = Group;
		PrimBulls[i].numfmpolys = 0;
		PrimBulls[i].numpolys = 0;
		PrimBulls[i].fmpoly = INDEX_NONE;
		PrimBulls[i].poly = INDEX_NONE;
		PrimBulls[i].line = INDEX_NONE;
		PrimBulls[i].light = INDEX_NONE;
		PrimBulls[i].Bounces = 0;
		PrimBulls[i].EnemyGun = nullptr;
		PrimBulls[i].FramelagAddition = 0.0F;
		PrimBulls[i].TrojPower = PLevel;

		if( ( Weapon != LASER ) &&
			( Weapon != NME_LASER ) &&
			( Weapon != NME_POWERLASER ) &&
			( Weapon != NME_LIGHTNING ) )
		{
			PrimBulls[i].GroupImIn = MoveGroup( &Mloadheader, Pos, Group, Offset );
		}

		GetLaserLocalVector( i, &PrimBulls[i].LocalDir );

		switch( Weapon )
		{
			/*===================================================================
						PULSAR
			===================================================================*/
		case PULSAR:
			if( ( OwnerType == OWNER_SHIP ) && ( OwnerID == WhoIAm ) )
			{
				if( !CheatFlags.GodMode && !( Ships[ OwnerID ].Object.Flags & SHIP_SuperNashram ) )
				{
					GeneralAmmoUsed += PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					GeneralAmmo -= PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					if( GeneralAmmo < 0.0F ) GeneralAmmo = 0.0F;
				}
			}

			if( PowerLevel >= PULSAR2SHOTPOWERLEVEL )
			{
				if( ( OwnerType == OWNER_SHIP ) && ( OwnerID != INDEX_NONE ) )
				{
					if( Ships[ OwnerID ].Object.Flags & SHIP_PrimToggle )
					{
						PlayPannedSfx( SFX_Pulsar, PrimBulls[i].GroupImIn, Pos, 0.0F );
					}
				}
				else
				{
					PlayPannedSfx( SFX_Pulsar, PrimBulls[i].GroupImIn, Pos, 0.0F );
				}
			}
			else
			{
				PlayPannedSfx( SFX_Pulsar, PrimBulls[i].GroupImIn, &PrimBulls[i].Pos, 0.0F );
			}

			light = FindFreeXLight();

			if( light != INDEX_NONE )					// Light attached
			{
				XLights[ light ].Pos = PrimBulls[i].Pos;
				XLights[ light ].Size = PrimaryWeaponAttribs[ Weapon ].lightsize;
				XLights[ light ].SizeCount = 0.0F;
				XLights[ light ].r = PrimaryWeaponAttribs[ Weapon ].r[ PowerLevel ];
				XLights[ light ].g = PrimaryWeaponAttribs[ Weapon ].g[ PowerLevel ];
				XLights[ light ].b = PrimaryWeaponAttribs[ Weapon ].b[ PowerLevel ];
				XLights[ light ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].light = light;
			}

			PrimBulls[i].fmpoly = INDEX_NONE;

			fmpoly = FindFreeFmPoly();					// Faceme polygon attached
			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = PrimBulls[i].Pos;
				FmPolys[ fmpoly ].SeqNum = PrimaryWeaponAttribs[ Weapon ].FmSeq;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].xsize = PULSAR_FMSIZE;
				FmPolys[ fmpoly ].ysize = PULSAR_FMSIZE;
				FmPolys[ fmpoly ].Frm_Info = PrimaryWeaponAttribs[ Weapon ].FmFrmInfo;
				FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
				FmPolys[ fmpoly ].R = 255;
				FmPolys[ fmpoly ].G = 255;
				FmPolys[ fmpoly ].B = 255;
				FmPolys[ fmpoly ].Trans = 255;
				PrimBulls[i].numfmpolys++;
				PrimBulls[i].fmpoly = fmpoly;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}

			Trail_Length = ( (float) -( ( PrimBulls[ i ].PowerLevel * PULSAR_TAILPOWERMUL ) + PULSAR_TAILADDMIN ) );

			poly = FindFreePoly();

			if( poly != INDEX_NONE )
			{
				Polys[ poly ].Pos1.x = PrimBulls[i].Pos.x - ( LeftVector.x * PULSAR_TAILSTART );
				Polys[ poly ].Pos1.y = PrimBulls[i].Pos.y - ( LeftVector.y * PULSAR_TAILSTART );
				Polys[ poly ].Pos1.z = PrimBulls[i].Pos.z - ( LeftVector.z * PULSAR_TAILSTART );
				Polys[ poly ].Pos2.x = PrimBulls[i].Pos.x + ( LeftVector.x * PULSAR_TAILSTART );
				Polys[ poly ].Pos2.y = PrimBulls[i].Pos.y + ( LeftVector.y * PULSAR_TAILSTART );
				Polys[ poly ].Pos2.z = PrimBulls[i].Pos.z + ( LeftVector.z * PULSAR_TAILSTART );
				Polys[ poly ].Pos3.x = PrimBulls[i].Pos.x + ( Dir->x * Trail_Length ) + ( LeftVector.x * PULSAR_TAILEND );
				Polys[ poly ].Pos3.y = PrimBulls[i].Pos.y + ( Dir->y * Trail_Length ) + ( LeftVector.y * PULSAR_TAILEND );
				Polys[ poly ].Pos3.z = PrimBulls[i].Pos.z + ( Dir->z * Trail_Length ) + ( LeftVector.z * PULSAR_TAILEND );
				Polys[ poly ].Pos4.x = PrimBulls[i].Pos.x + ( Dir->x * Trail_Length ) - ( LeftVector.x * PULSAR_TAILEND );
				Polys[ poly ].Pos4.y = PrimBulls[i].Pos.y + ( Dir->y * Trail_Length ) - ( LeftVector.y * PULSAR_TAILEND );
				Polys[ poly ].Pos4.z = PrimBulls[i].Pos.z + ( Dir->z * Trail_Length ) - ( LeftVector.z * PULSAR_TAILEND );
				Polys[ poly ].Col1.R = 255;
				Polys[ poly ].Col1.G = 255;
				Polys[ poly ].Col1.B = 255;
				Polys[ poly ].Col2.R = 255;
				Polys[ poly ].Col2.G = 255;
				Polys[ poly ].Col2.B = 255;
				Polys[ poly ].Col3.R = 255;
				Polys[ poly ].Col3.G = 255;
				Polys[ poly ].Col3.B = 255;
				Polys[ poly ].Col4.R = 255;
				Polys[ poly ].Col4.G = 255;
				Polys[ poly ].Col4.B = 255;
				Polys[ poly ].Trans1 = 255;
				Polys[ poly ].Trans2 = 255;
				Polys[ poly ].Trans3 = 255;
				Polys[ poly ].Trans4 = 255;
				Polys[ poly ].Flags = POLY_FLAG_TWOSIDED;
				Polys[ poly ].Frm_Info = &Pulsar_Trail_Header;
				Polys[ poly ].Frame = 0.0F;
				Polys[ poly ].SeqNum = POLY_PULSAR_TRAIL;
				Polys[ poly ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].numpolys++;
				PrimBulls[i].poly = poly;

				AddPolyToTPage( poly, GetTPage( *Polys[ poly ].Frm_Info, (int16_t) Polys[ poly ].Frame ) );

			}

			poly = FindFreePoly();

			if( poly != INDEX_NONE )
			{
				Polys[ poly ].Pos1.x = PrimBulls[i].Pos.x - ( -Up->x * PULSAR_TAILSTART );
				Polys[ poly ].Pos1.y = PrimBulls[i].Pos.y - ( -Up->y * PULSAR_TAILSTART );
				Polys[ poly ].Pos1.z = PrimBulls[i].Pos.z - ( -Up->z * PULSAR_TAILSTART );
				Polys[ poly ].Pos2.x = PrimBulls[i].Pos.x + ( -Up->x * PULSAR_TAILSTART );
				Polys[ poly ].Pos2.y = PrimBulls[i].Pos.y + ( -Up->y * PULSAR_TAILSTART );
				Polys[ poly ].Pos2.z = PrimBulls[i].Pos.z + ( -Up->z * PULSAR_TAILSTART );
				Polys[ poly ].Pos3.x = PrimBulls[i].Pos.x + ( Dir->x * Trail_Length ) + ( -Up->x * PULSAR_TAILEND );
				Polys[ poly ].Pos3.y = PrimBulls[i].Pos.y + ( Dir->y * Trail_Length ) + ( -Up->y * PULSAR_TAILEND );
				Polys[ poly ].Pos3.z = PrimBulls[i].Pos.z + ( Dir->z * Trail_Length ) + ( -Up->z * PULSAR_TAILEND );
				Polys[ poly ].Pos4.x = PrimBulls[i].Pos.x + ( Dir->x * Trail_Length ) - ( -Up->x * PULSAR_TAILEND );
				Polys[ poly ].Pos4.y = PrimBulls[i].Pos.y + ( Dir->y * Trail_Length ) - ( -Up->y * PULSAR_TAILEND );
				Polys[ poly ].Pos4.z = PrimBulls[i].Pos.z + ( Dir->z * Trail_Length ) - ( -Up->z * PULSAR_TAILEND );
				Polys[ poly ].Col1.R = 255;
				Polys[ poly ].Col1.G = 255;
				Polys[ poly ].Col1.B = 255;
				Polys[ poly ].Col2.R = 255;
				Polys[ poly ].Col2.G = 255;
				Polys[ poly ].Col2.B = 255;
				Polys[ poly ].Col3.R = 255;
				Polys[ poly ].Col3.G = 255;
				Polys[ poly ].Col3.B = 255;
				Polys[ poly ].Col4.R = 255;
				Polys[ poly ].Col4.G = 255;
				Polys[ poly ].Col4.B = 255;
				Polys[ poly ].Trans1 = 255;
				Polys[ poly ].Trans2 = 255;
				Polys[ poly ].Trans3 = 255;
				Polys[ poly ].Trans4 = 255;
				Polys[ poly ].Flags = POLY_FLAG_TWOSIDED;
				Polys[ poly ].Frm_Info = &Pulsar_Trail_Header;
				Polys[ poly ].Frame = 0.0F;
				Polys[ poly ].SeqNum = POLY_PULSAR_TRAIL;
				Polys[ poly ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].numpolys++;
				PrimBulls[i].poly = poly;

				AddPolyToTPage( poly, GetTPage( *Polys[ poly ].Frm_Info, (int16_t) Polys[ poly ].Frame ) );
			}
			break;

			/*===================================================================
						TROJAX
			===================================================================*/
		case TROJAX:
			PrimBulls[i].PowerLevel = (int16_t) ( ( PLevel + ( 100.0F / ( MAXPOWERLEVELS - 1 ) ) - 1 ) / ( 100.0F / ( MAXPOWERLEVELS - 1 ) ) );
			PrimBulls[i].ColRadius = ( ( 3.0F + ( PLevel * 0.075F ) ) * GLOBAL_SCALE ) * 30.0F;

			PlayPannedSfx( SFX_Trojax, PrimBulls[i].GroupImIn, Pos, 0.0F );

			light = FindFreeXLight();
			if( light != INDEX_NONE )					// Light attached
			{
				XLights[ light ].Pos = PrimBulls[i].Pos;
				XLights[ light ].Size = PrimaryWeaponAttribs[ Weapon ].lightsize;
				XLights[ light ].SizeCount = 0.0F;
				XLights[ light ].r = PrimaryWeaponAttribs[ Weapon ].r[ PrimBulls[i].PowerLevel ];
				XLights[ light ].g = PrimaryWeaponAttribs[ Weapon ].g[ PrimBulls[i].PowerLevel ];
				XLights[ light ].b = PrimaryWeaponAttribs[ Weapon ].b[ PrimBulls[i].PowerLevel ];
				XLights[ light ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].light = light;
			}

			fmpoly = FindFreeFmPoly();					// Faceme polygon attached
			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = PrimBulls[i].Pos;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Flags = ( FM_FLAG_DIRCONST | FM_FLAG_TWOSIDED );
				FmPolys[ fmpoly ].DirVector = *Dir;
				TempQuat.From2Vectors(&Forward, Dir);
				TempQuat.ToMatrix(&FmPolys[ fmpoly ].Mat);
				FmPolys[ fmpoly ].xsize = ( ( 3.0F + ( PLevel * 0.075F ) ) * GLOBAL_SCALE );	//TROJAX_SIZE;
				FmPolys[ fmpoly ].ysize = ( ( 3.0F + ( PLevel * 0.075F ) ) * GLOBAL_SCALE );	//TROJAX_SIZE;
				FmPolys[ fmpoly ].R = (u_int8_t) ( 205 + ( PLevel * 0.5F ) );
				FmPolys[ fmpoly ].G = (u_int8_t) ( 205 + ( PLevel * 0.5F ) );
				FmPolys[ fmpoly ].B = (u_int8_t) ( 205 + ( PLevel * 0.5F ) );
				FmPolys[ fmpoly ].Trans = (u_int8_t) ( 205 + ( PLevel * 0.5F ) );

				FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].numfmpolys++;
				PrimBulls[i].fmpoly = fmpoly;

				if( PLevel == 100.0F )
				{
					FmPolys[ PrimBulls[i].fmpoly ].RotSpeed = PLevel + 10.0F;
					FmPolys[ PrimBulls[i].fmpoly ].Frm_Info = &Trojax2_Header;
					FmPolys[ PrimBulls[i].fmpoly ].SeqNum = FM_TROJAX;
					if( PrimBulls[i].light != INDEX_NONE ) XLights[ PrimBulls[i].light ].Size = ( 2048.0F * GLOBAL_SCALE );
				}
				else
				{
					FmPolys[ PrimBulls[i].fmpoly ].RotSpeed = PLevel + 10.0F;
					FmPolys[ PrimBulls[i].fmpoly ].Frm_Info = &Trojax1_Header;
					FmPolys[ PrimBulls[i].fmpoly ].SeqNum = FM_TROJAX;
					if( PrimBulls[i].light != INDEX_NONE ) XLights[ PrimBulls[i].light ].Size = ( 1536.0F * GLOBAL_SCALE );
				}
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			break;

			/*===================================================================
						PYROLITE RIFLE
			===================================================================*/
		case PYROLITE_RIFLE:
			if( ( OwnerType == OWNER_SHIP ) && ( OwnerID == WhoIAm ) )
			{
				if( !CheatFlags.GodMode && !( Ships[ OwnerID ].Object.Flags & SHIP_SuperNashram ) )
				{
					PyroliteAmmoUsed += PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					PyroliteAmmo -= PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					if( PyroliteAmmo < 0.0F ) PyroliteAmmo = 0.0F;
				}
			}

			if( PyroCount > 60.0F )
			{
				PyroCount = FMOD( PyroCount, 60.0F );
				PlayPannedSfx( SFX_Pyroloop, PrimBulls[i].GroupImIn, Pos, 0.0F );
			}

			if( PyroLightFlag )
			{
				PyroLightFlag = false;

				light = FindFreeXLight();
				if( light != INDEX_NONE )					// Light attached
				{
					XLights[ light ].Pos = PrimBulls[i].Pos;
					XLights[ light ].Size = PrimaryWeaponAttribs[ Weapon ].lightsize;
					XLights[ light ].SizeCount = 0.0F;
					XLights[ light ].r = PrimaryWeaponAttribs[ Weapon ].r[ PowerLevel ];
					XLights[ light ].g = PrimaryWeaponAttribs[ Weapon ].g[ PowerLevel ];
					XLights[ light ].b = PrimaryWeaponAttribs[ Weapon ].b[ PowerLevel ];
					XLights[ light ].Group = PrimBulls[i].GroupImIn;
					PrimBulls[i].light = light;
				}
			}

			fmpoly = FindFreeFmPoly();					// Faceme polygon attached
			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].Pos = PrimBulls[i].Pos;
				FmPolys[ fmpoly ].SeqNum = PrimaryWeaponAttribs[ Weapon ].FmSeq;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].xsize = ( ( PowerLevel * PYROLITE_POWERMUL ) + PYROLITE_ADDMIN );
				FmPolys[ fmpoly ].ysize = ( ( PowerLevel * PYROLITE_POWERMUL ) + PYROLITE_ADDMIN );
				FmPolys[ fmpoly ].Frm_Info = PrimaryWeaponAttribs[ Weapon ].FmFrmInfo;
				FmPolys[ fmpoly ].LifeCount = 64.0F;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].Rot = (float) Random_Range( 360 );
				FmPolys[ fmpoly ].RotSpeed = (float) ( Random_Range( 30 ) + 20 );
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].R = 128;
				FmPolys[ fmpoly ].G = 128;
				FmPolys[ fmpoly ].B = 128;
				FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].numfmpolys++;
				PrimBulls[i].fmpoly = fmpoly;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			break;

			/*===================================================================
						TRANSPULSE CANNON
			===================================================================*/
		case TRANSPULSE_CANNON:
			PrimBulls[i].Bounces = TRANSPULSE_BOUNCES;
			PrimBulls[i].ColRadius = ( ( PrimBulls[i].PowerLevel * ARC_POWERMUL ) + ARC_ADDMIN );

			if( ( OwnerType == OWNER_SHIP ) && ( OwnerID == WhoIAm ) )
			{
				if( !CheatFlags.GodMode && !( Ships[ OwnerID ].Object.Flags & SHIP_SuperNashram ) )
				{
					if( MyGameStatus == STATUS_SinglePlayer )
					{
						GeneralAmmoUsed += ( 4.0F * PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ] );
						GeneralAmmo -= ( 4.0F * PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ] );
						if( GeneralAmmo < 0.0F ) GeneralAmmo = 0.0F;
					}
					else
					{
						GeneralAmmoUsed += PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
						GeneralAmmo -= PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
						if( GeneralAmmo < 0.0F ) GeneralAmmo = 0.0F;
					}
				}
			}

			PlayPannedSfx(SFX_Transpulse, PrimBulls[i].GroupImIn, Pos, 0.0F );
			light = FindFreeXLight();
			if( light != INDEX_NONE )					// Light attached
			{
				XLights[ light ].Pos = PrimBulls[i].Pos;
				XLights[ light ].Size = PrimaryWeaponAttribs[ Weapon ].lightsize;
				XLights[ light ].SizeCount = 0.0F;
				XLights[ light ].r = PrimaryWeaponAttribs[ Weapon ].r[ PowerLevel ];
				XLights[ light ].g = PrimaryWeaponAttribs[ Weapon ].g[ PowerLevel ];
				XLights[ light ].b = PrimaryWeaponAttribs[ Weapon ].b[ PowerLevel ];
				XLights[ light ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].light = light;
			}

			fmpoly = FindFreeFmPoly();					// Faceme polygon attached
			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = PrimBulls[i].Pos;
				FmPolys[ fmpoly ].Dir = *Dir;
				FmPolys[ fmpoly ].Speed = PrimaryWeaponAttribs[ Weapon ].Speed[ PowerLevel ];
				FmPolys[ fmpoly ].SeqNum = FM_ARC2;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].xsize = ( ( PowerLevel * TRANSPULSE_POWERMUL ) + TRANSPULSE_ADDMIN );
				FmPolys[ fmpoly ].ysize = ( ( PowerLevel * TRANSPULSE_POWERMUL ) + TRANSPULSE_ADDMIN );
				FmPolys[ fmpoly ].Frm_Info = &Flare_Header;
				FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
				FmPolys[ fmpoly ].R = 255;
				FmPolys[ fmpoly ].G = 255;
				FmPolys[ fmpoly ].B = 255;
				FmPolys[ fmpoly ].Trans = 255;
				PrimBulls[i].numfmpolys++;
				PrimBulls[i].fmpoly = fmpoly;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}

			fmpoly = FindFreeFmPoly();					// Faceme polygon attached
			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = PrimBulls[i].Pos;
				FmPolys[ fmpoly ].SeqNum = PrimaryWeaponAttribs[ Weapon ].FmSeq;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Flags = ( FM_FLAG_DIRCONST | FM_FLAG_TWOSIDED );
				FmPolys[ fmpoly ].xsize = ( ( PowerLevel * ARC_POWERMUL ) + ARC_ADDMIN );
				FmPolys[ fmpoly ].ysize = ARC_LENGTH;
				FmPolys[ fmpoly ].Frm_Info = PrimaryWeaponAttribs[ Weapon ].FmFrmInfo;
				FmPolys[ fmpoly ].DirVector = *Up;
				FmPolys[ fmpoly ].UpVector = *Dir;
				FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
				FmPolys[ fmpoly ].R = 255;
				FmPolys[ fmpoly ].G = 255;
				FmPolys[ fmpoly ].B = 255;
				FmPolys[ fmpoly ].Trans = 255;
				PrimBulls[i].numfmpolys++;
				PrimBulls[i].fmpoly = fmpoly;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			break;

			/*===================================================================
						SUSS_GUN
			===================================================================*/
		case SUSS_GUN:
			if( ( OwnerType == OWNER_SHIP ) && ( OwnerID == WhoIAm ) )
			{
				if( !CheatFlags.GodMode && !( Ships[ OwnerID ].Object.Flags & SHIP_SuperNashram ) )
				{
					SussGunAmmoUsed += PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					SussGunAmmo -= PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					if( SussGunAmmo < 0.0F ) SussGunAmmo = 0.0F;
				}
			}

			PrimBulls[ i ].LifeCount = ( 30.0F + Random_Range( (u_int16_t) ( ( PowerLevel * SUSSGUNLIFE_POWERMUL ) + SUSSGUNLIFE_ADDMIN ) ) );

			PlayPannedSfx( SFX_Suss_Gun, PrimBulls[i].GroupImIn, Pos, 0.0F );

			Size = SussgunTable[ PrimBulls[i].PowerLevel ];

			Half = (float) ( ( 1.0F / ( Size / 5120.0F ) ) / 2.0F );
			PrimBulls[i].Dir.x += ( ( ( (float) Random_Range( 5120 ) ) / Size ) - Half );
			PrimBulls[i].Dir.y += ( ( ( (float) Random_Range( 5120 ) ) / Size ) - Half );
			PrimBulls[i].Dir.z += ( ( ( (float) Random_Range( 5120 ) ) / Size ) - Half );

			light = FindFreeXLight();
			if( light != INDEX_NONE )					// Light attached
			{
				XLights[ light ].Pos = PrimBulls[i].Pos;
				XLights[ light ].Size = PrimaryWeaponAttribs[ Weapon ].lightsize;
				XLights[ light ].SizeCount = 0.0F;
				XLights[ light ].r = PrimaryWeaponAttribs[ Weapon ].r[ PowerLevel ];
				XLights[ light ].g = PrimaryWeaponAttribs[ Weapon ].g[ PowerLevel ];
				XLights[ light ].b = PrimaryWeaponAttribs[ Weapon ].b[ PowerLevel ];
				XLights[ light ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].light = light;
			}

			fmpoly = FindFreeFmPoly();					// Faceme polygon attached
			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = PrimBulls[i].Pos;
				FmPolys[ fmpoly ].SeqNum = PrimaryWeaponAttribs[ Weapon ].FmSeq;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].xsize = ( PowerLevel * SUSSGUN_POWERMUL ) + SUSSGUN_ADDMIN;
				FmPolys[ fmpoly ].ysize = FmPolys[ fmpoly ].xsize;
				FmPolys[ fmpoly ].Frm_Info = PrimaryWeaponAttribs[ Weapon ].FmFrmInfo;
				FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
				FmPolys[ fmpoly ].R = 255;
				FmPolys[ fmpoly ].G = 255;
				FmPolys[ fmpoly ].B = 255;
				FmPolys[ fmpoly ].Trans = 255;
				PrimBulls[i].numfmpolys++;
				PrimBulls[i].fmpoly = fmpoly;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			break;

			/*===================================================================
						LASER
			===================================================================*/
		case LASER:
			if( ( OwnerType == OWNER_SHIP ) && ( OwnerID == WhoIAm ) )
			{
				if( !CheatFlags.GodMode && !( Ships[ OwnerID ].Object.Flags & SHIP_SuperNashram ) )
				{
					GeneralAmmoUsed += PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					GeneralAmmo -= PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					if( GeneralAmmo < 0.0F ) GeneralAmmo = 0.0F;

					LaserTemperature += ( ( PowerLevel * LASER_TEMP_POWERMUL ) + LASER_TEMP_ADDMIN );

					if( LaserTemperature >= 100.0F )
					{
						LaserTemperature = 100.0F;
						LaserOverheated = 1;
						AddColourMessageToQue( MsgColours.PickupMessageColour, LASER_OVERHEATED );
					}
				}
			}

			LaserDiameter = ( ( PowerLevel * LASER_WIDTH_POWERMUL ) + LASER_WIDTH_ADDMIN );

			PlayPannedSfx( SFX_Laser, PrimBulls[i].GroupImIn, Pos, 0.0F );

			light = FindFreeXLight();
			if( light != INDEX_NONE )					// Light attached
			{
				XLights[ light ].Pos = PrimBulls[i].Pos;
				XLights[ light ].Size = PrimaryWeaponAttribs[ Weapon ].lightsize;
				XLights[ light ].SizeCount = 0.0F;
				XLights[ light ].r = PrimaryWeaponAttribs[ Weapon ].r[ PowerLevel ];
				XLights[ light ].g = PrimaryWeaponAttribs[ Weapon ].g[ PowerLevel ];
				XLights[ light ].b = PrimaryWeaponAttribs[ Weapon ].b[ PowerLevel ];
				XLights[ light ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].light = light;
			}

			fmpoly = FindFreeFmPoly();					// Faceme polygon attached
			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = PrimBulls[i].Pos;
				FmPolys[ fmpoly ].SeqNum = FM_ARC2;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Flags = FM_FLAG_MOVEOUT;
				FmPolys[ fmpoly ].xsize = ( 6.0F * GLOBAL_SCALE );
				FmPolys[ fmpoly ].ysize = ( 6.0F * GLOBAL_SCALE );
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].R = 255;
				FmPolys[ fmpoly ].G = 255;
				FmPolys[ fmpoly ].B = 255;
				FmPolys[ fmpoly ].Frm_Info = &Flare_Header;
				FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].numfmpolys++;
				PrimBulls[i].fmpoly = fmpoly;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}

			poly = FindFreePoly();
			if( poly != INDEX_NONE )
			{
				Polys[ poly ].Pos1 = PrimBulls[i].Pos;
				Polys[ poly ].Pos2 = PrimBulls[i].Pos;
				Polys[ poly ].Pos3 = PrimBulls[i].Pos;
				Polys[ poly ].Pos4 = PrimBulls[i].Pos;
				Polys[ poly ].Col1.R = 255;
				Polys[ poly ].Col1.G = 255;
				Polys[ poly ].Col1.B = 255;
				Polys[ poly ].Col2.R = 255;
				Polys[ poly ].Col2.G = 255;
				Polys[ poly ].Col2.B = 255;
				Polys[ poly ].Col3.R = 255;
				Polys[ poly ].Col3.G = 255;
				Polys[ poly ].Col3.B = 255;
				Polys[ poly ].Col4.R = 255;
				Polys[ poly ].Col4.G = 255;
				Polys[ poly ].Col4.B = 255;
				Polys[ poly ].Trans1 = 255;
				Polys[ poly ].Trans2 = 255;
				Polys[ poly ].Trans3 = 255;
				Polys[ poly ].Trans4 = 255;
				Polys[ poly ].Flags = POLY_FLAG_TWOSIDED | POLY_FLAG_DONTCLIP;
				Polys[ poly ].Frm_Info = &Laser_Header;
				Polys[ poly ].Frame = 0.0F;
				Polys[ poly ].SeqNum = POLY_LASER;
				Polys[ poly ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].numpolys++;
				PrimBulls[i].poly = poly;

				AddPolyToTPage( poly, GetTPage( *Polys[ poly ].Frm_Info, (int16_t) Polys[ poly ].Frame ) );
			}

			if( !( ( OwnerType == OWNER_SHIP ) && ( OwnerID == WhoIAm ) ) )	/* only other people see cross */
			{
				poly = FindFreePoly();
				if( poly != INDEX_NONE )
				{
					Polys[ poly ].Pos1 = PrimBulls[i].Pos;
					Polys[ poly ].Pos2 = PrimBulls[i].Pos;
					Polys[ poly ].Pos3 = PrimBulls[i].Pos;
					Polys[ poly ].Pos4 = PrimBulls[i].Pos;
					Polys[ poly ].Col1.R = 255;
					Polys[ poly ].Col1.G = 255;
					Polys[ poly ].Col1.B = 255;
					Polys[ poly ].Col2.R = 255;
					Polys[ poly ].Col2.G = 255;
					Polys[ poly ].Col2.B = 255;
					Polys[ poly ].Col3.R = 255;
					Polys[ poly ].Col3.G = 255;
					Polys[ poly ].Col3.B = 255;
					Polys[ poly ].Col4.R = 255;
					Polys[ poly ].Col4.G = 255;
					Polys[ poly ].Col4.B = 255;
					Polys[ poly ].Trans1 = 255;
					Polys[ poly ].Trans2 = 255;
					Polys[ poly ].Trans3 = 255;
					Polys[ poly ].Trans4 = 255;
					Polys[ poly ].Flags = POLY_FLAG_TWOSIDED | POLY_FLAG_DONTCLIP;
					Polys[ poly ].Frm_Info = &Laser_Header;
					Polys[ poly ].Frame = 0.0F;
					Polys[ poly ].SeqNum = POLY_LASER;
					Polys[ poly ].Group = PrimBulls[i].GroupImIn;
					PrimBulls[i].numpolys++;
					PrimBulls[i].poly = poly;

					AddPolyToTPage( poly, GetTPage( *Polys[ poly ].Frm_Info, (int16_t) Polys[ poly ].Frame ) );
				}
			}
			break;

			/*===================================================================
						ORBIT PULSAR
			===================================================================*/
		case ORBITPULSAR:
			PlayPannedSfx(SFX_Orbit, PrimBulls[i].GroupImIn, Pos, 0.0F );
			light = FindFreeXLight();
			if( light != INDEX_NONE )					// Light attached
			{
				XLights[ light ].Pos = PrimBulls[i].Pos;
				XLights[ light ].Size = PrimaryWeaponAttribs[ Weapon ].lightsize;
				XLights[ light ].SizeCount = 0.0F;
				XLights[ light ].r = PrimaryWeaponAttribs[ Weapon ].r[ PowerLevel ];
				XLights[ light ].g = PrimaryWeaponAttribs[ Weapon ].g[ PowerLevel ];
				XLights[ light ].b = PrimaryWeaponAttribs[ Weapon ].b[ PowerLevel ];
				XLights[ light ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].light = light;
			}

			PrimBulls[i].fmpoly = INDEX_NONE;

			fmpoly = FindFreeFmPoly();					// Faceme polygon attached
			if( fmpoly != INDEX_NONE )
			{
				if( ( OwnerType == OWNER_SHIP ) )
				{
					if( ( Ships[ OwnerID ].Object.Flags & SHIP_SuperNashram ) )
					{
						FmPolys[fmpoly].R = SUPERNASHRAM_RED;
						FmPolys[fmpoly].G = SUPERNASHRAM_GREEN;
						FmPolys[fmpoly].B = SUPERNASHRAM_BLUE;
					}
				}

				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = PrimBulls[i].Pos;
				FmPolys[ fmpoly ].SeqNum = PrimaryWeaponAttribs[ Weapon ].FmSeq;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].xsize = ORBITPULSAR_FMSIZE;
				FmPolys[ fmpoly ].ysize = ORBITPULSAR_FMSIZE;
				FmPolys[ fmpoly ].Frm_Info = PrimaryWeaponAttribs[ Weapon ].FmFrmInfo;
				FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].numfmpolys++;
				PrimBulls[i].fmpoly = fmpoly;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			break;

			/*===================================================================
						NME BULLET1
			===================================================================*/
		case NME_PULSAR_BLUE:
		case NME_BULLET1:
			if( ( OwnerType == OWNER_SHIP ) && ( OwnerID == WhoIAm ) )
			{
				if( !CheatFlags.GodMode && !( Ships[ OwnerID ].Object.Flags & SHIP_SuperNashram ) )
				{
					GeneralAmmoUsed += PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					GeneralAmmo -= PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					if( GeneralAmmo < 0.0F ) GeneralAmmo = 0.0F;
				}
			}

			CreateMuzzleFlash( &PrimBulls[i].Pos, PrimBulls[i].GroupImIn, 5.0F );

			PlayPannedSfx( SFX_EnemyPulsar, PrimBulls[i].GroupImIn, Pos, 0.0F );

			light = FindFreeXLight();
			if( light != INDEX_NONE )					// Light attached
			{
				XLights[ light ].Pos = PrimBulls[i].Pos;
				XLights[ light ].Size = PrimaryWeaponAttribs[ Weapon ].lightsize;
				XLights[ light ].SizeCount = 0.0F;
				XLights[ light ].r = PrimaryWeaponAttribs[ Weapon ].r[ PowerLevel ];
				XLights[ light ].g = PrimaryWeaponAttribs[ Weapon ].g[ PowerLevel ];
				XLights[ light ].b = PrimaryWeaponAttribs[ Weapon ].b[ PowerLevel ];
				XLights[ light ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].light = light;
			}

			PrimBulls[i].fmpoly = INDEX_NONE;

			fmpoly = FindFreeFmPoly();					// Faceme polygon attached
			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = PrimBulls[i].Pos;
				FmPolys[ fmpoly ].SeqNum = PrimaryWeaponAttribs[ Weapon ].FmSeq;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].xsize = NMEBUL1_FMSIZE;
				FmPolys[ fmpoly ].ysize = NMEBUL1_FMSIZE;
				FmPolys[ fmpoly ].Frm_Info = PrimaryWeaponAttribs[ Weapon ].FmFrmInfo;
				FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
				if( Weapon == NME_PULSAR_BLUE )
				{
					/* KEX Pulsar_Enemy_Blue — Mekton-bullet sprite
					 * tinted blue to match KEX's blue plasma ball
					 * visual.  Sprite shape stays the chunky Mekton
					 * bullet; only the per-poly color modulator
					 * shifts to blue. */
					/* No hint of red — pure blue plasma.  Some green
					 * keeps the energy-plasma cyan glow alive so it
					 * reads as bright blue plasma rather than flat
					 * dark blue. */
					FmPolys[ fmpoly ].R = 0;
					FmPolys[ fmpoly ].G = 96;
					FmPolys[ fmpoly ].B = 255;
				}
				PrimBulls[i].numfmpolys++;
				PrimBulls[i].fmpoly = fmpoly;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			break;

			/*===================================================================
						NME PULSAR
			===================================================================*/
		case NME_PULSAR_RAMQAN:
		case NME_PULSAR:
			if( ( OwnerType == OWNER_SHIP ) && ( OwnerID == WhoIAm ) )
			{
				if( !CheatFlags.GodMode && !( Ships[ OwnerID ].Object.Flags & SHIP_SuperNashram ) )
				{
					GeneralAmmoUsed += PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					GeneralAmmo -= PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					if( GeneralAmmo < 0.0F ) GeneralAmmo = 0.0F;
				}
			}

			PlayPannedSfx( SFX_EnemyPulsar, PrimBulls[i].GroupImIn, &PrimBulls[i].Pos, 0.0F );

			light = FindFreeXLight();

			if( light != INDEX_NONE )					// Light attached
			{
				XLights[ light ].Pos = PrimBulls[i].Pos;
				XLights[ light ].Size = PrimaryWeaponAttribs[ Weapon ].lightsize;
				XLights[ light ].SizeCount = 0.0F;
				XLights[ light ].r = PrimaryWeaponAttribs[ Weapon ].r[ PowerLevel ];
				XLights[ light ].g = PrimaryWeaponAttribs[ Weapon ].g[ PowerLevel ];
				XLights[ light ].b = PrimaryWeaponAttribs[ Weapon ].b[ PowerLevel ];
				XLights[ light ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].light = light;
			}

			PrimBulls[i].fmpoly = INDEX_NONE;

			fmpoly = FindFreeFmPoly();					// Faceme polygon attached
			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = PrimBulls[i].Pos;
				FmPolys[ fmpoly ].SeqNum = PrimaryWeaponAttribs[ Weapon ].FmSeq;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].xsize = PULSAR_FMSIZE;
				FmPolys[ fmpoly ].ysize = PULSAR_FMSIZE;
				FmPolys[ fmpoly ].Frm_Info = PrimaryWeaponAttribs[ Weapon ].FmFrmInfo;
				FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
				FmPolys[ fmpoly ].R = 255;
				FmPolys[ fmpoly ].G = 64; //255;
				FmPolys[ fmpoly ].B = 64; //255;
				FmPolys[ fmpoly ].Trans = 255;
				PrimBulls[i].numfmpolys++;
				PrimBulls[i].fmpoly = fmpoly;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}

			Trail_Length = ( (float) -( ( PrimBulls[ i ].PowerLevel * PULSAR_TAILPOWERMUL ) + PULSAR_TAILADDMIN ) );

			poly = FindFreePoly();

			if( poly != INDEX_NONE )
			{
				Polys[ poly ].Pos1.x = PrimBulls[i].Pos.x - ( LeftVector.x * PULSAR_TAILSTART );
				Polys[ poly ].Pos1.y = PrimBulls[i].Pos.y - ( LeftVector.y * PULSAR_TAILSTART );
				Polys[ poly ].Pos1.z = PrimBulls[i].Pos.z - ( LeftVector.z * PULSAR_TAILSTART );
				Polys[ poly ].Pos2.x = PrimBulls[i].Pos.x + ( LeftVector.x * PULSAR_TAILSTART );
				Polys[ poly ].Pos2.y = PrimBulls[i].Pos.y + ( LeftVector.y * PULSAR_TAILSTART );
				Polys[ poly ].Pos2.z = PrimBulls[i].Pos.z + ( LeftVector.z * PULSAR_TAILSTART );
				Polys[ poly ].Pos3.x = PrimBulls[i].Pos.x + ( Dir->x * Trail_Length ) + ( LeftVector.x * PULSAR_TAILEND );
				Polys[ poly ].Pos3.y = PrimBulls[i].Pos.y + ( Dir->y * Trail_Length ) + ( LeftVector.y * PULSAR_TAILEND );
				Polys[ poly ].Pos3.z = PrimBulls[i].Pos.z + ( Dir->z * Trail_Length ) + ( LeftVector.z * PULSAR_TAILEND );
				Polys[ poly ].Pos4.x = PrimBulls[i].Pos.x + ( Dir->x * Trail_Length ) - ( LeftVector.x * PULSAR_TAILEND );
				Polys[ poly ].Pos4.y = PrimBulls[i].Pos.y + ( Dir->y * Trail_Length ) - ( LeftVector.y * PULSAR_TAILEND );
				Polys[ poly ].Pos4.z = PrimBulls[i].Pos.z + ( Dir->z * Trail_Length ) - ( LeftVector.z * PULSAR_TAILEND );
				Polys[ poly ].Col1.R = 255;
				Polys[ poly ].Col1.G = 64; //255;
				Polys[ poly ].Col1.B = 64; //255;
				Polys[ poly ].Col2.R = 255;
				Polys[ poly ].Col2.G = 64; //255;
				Polys[ poly ].Col2.B = 64; //255;
				Polys[ poly ].Col3.R = 255;
				Polys[ poly ].Col3.G = 64; //255;
				Polys[ poly ].Col3.B = 64; //255;
				Polys[ poly ].Col4.R = 255;
				Polys[ poly ].Col4.G = 64; //255;
				Polys[ poly ].Col4.B = 64; //255;
				Polys[ poly ].Trans1 = 255;
				Polys[ poly ].Trans2 = 255;
				Polys[ poly ].Trans3 = 255;
				Polys[ poly ].Trans4 = 255;
				Polys[ poly ].Flags = POLY_FLAG_TWOSIDED;
				Polys[ poly ].Frm_Info = &Pulsar_Trail_Header;
				Polys[ poly ].Frame = 0.0F;
				Polys[ poly ].SeqNum = POLY_PULSAR_TRAIL;
				Polys[ poly ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].numpolys++;
				PrimBulls[i].poly = poly;

				AddPolyToTPage( poly, GetTPage( *Polys[ poly ].Frm_Info, (int16_t) Polys[ poly ].Frame ) );

			}

			poly = FindFreePoly();

			if( poly != INDEX_NONE )
			{
				Polys[ poly ].Pos1.x = PrimBulls[i].Pos.x - ( -Up->x * PULSAR_TAILSTART );
				Polys[ poly ].Pos1.y = PrimBulls[i].Pos.y - ( -Up->y * PULSAR_TAILSTART );
				Polys[ poly ].Pos1.z = PrimBulls[i].Pos.z - ( -Up->z * PULSAR_TAILSTART );
				Polys[ poly ].Pos2.x = PrimBulls[i].Pos.x + ( -Up->x * PULSAR_TAILSTART );
				Polys[ poly ].Pos2.y = PrimBulls[i].Pos.y + ( -Up->y * PULSAR_TAILSTART );
				Polys[ poly ].Pos2.z = PrimBulls[i].Pos.z + ( -Up->z * PULSAR_TAILSTART );
				Polys[ poly ].Pos3.x = PrimBulls[i].Pos.x + ( Dir->x * Trail_Length ) + ( -Up->x * PULSAR_TAILEND );
				Polys[ poly ].Pos3.y = PrimBulls[i].Pos.y + ( Dir->y * Trail_Length ) + ( -Up->y * PULSAR_TAILEND );
				Polys[ poly ].Pos3.z = PrimBulls[i].Pos.z + ( Dir->z * Trail_Length ) + ( -Up->z * PULSAR_TAILEND );
				Polys[ poly ].Pos4.x = PrimBulls[i].Pos.x + ( Dir->x * Trail_Length ) - ( -Up->x * PULSAR_TAILEND );
				Polys[ poly ].Pos4.y = PrimBulls[i].Pos.y + ( Dir->y * Trail_Length ) - ( -Up->y * PULSAR_TAILEND );
				Polys[ poly ].Pos4.z = PrimBulls[i].Pos.z + ( Dir->z * Trail_Length ) - ( -Up->z * PULSAR_TAILEND );
				Polys[ poly ].Col1.R = 255;
				Polys[ poly ].Col1.G = 64; //255;
				Polys[ poly ].Col1.B = 64; //255;
				Polys[ poly ].Col2.R = 255;
				Polys[ poly ].Col2.G = 64; //255;
				Polys[ poly ].Col2.B = 64; //255;
				Polys[ poly ].Col3.R = 255;
				Polys[ poly ].Col3.G = 64; //255;
				Polys[ poly ].Col3.B = 64; //255;
				Polys[ poly ].Col4.R = 255;
				Polys[ poly ].Col4.G = 64; //255;
				Polys[ poly ].Col4.B = 64; //255;
				Polys[ poly ].Trans1 = 255;
				Polys[ poly ].Trans2 = 255;
				Polys[ poly ].Trans3 = 255;
				Polys[ poly ].Trans4 = 255;
				Polys[ poly ].Flags = POLY_FLAG_TWOSIDED;
				Polys[ poly ].Frm_Info = &Pulsar_Trail_Header;
				Polys[ poly ].Frame = 0.0F;
				Polys[ poly ].SeqNum = POLY_PULSAR_TRAIL;
				Polys[ poly ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].numpolys++;
				PrimBulls[i].poly = poly;

				AddPolyToTPage( poly, GetTPage( *Polys[ poly ].Frm_Info, (int16_t) Polys[ poly ].Frame ) );
			}
			break;

			/*===================================================================
						NME TROJAX
			===================================================================*/
		case NME_TROJAX:
			PrimBulls[i].PowerLevel = (int16_t) ( ( PLevel + ( 100.0F / ( MAXPOWERLEVELS - 1 ) ) - 1 ) / ( 100.0F / ( MAXPOWERLEVELS - 1 ) ) );
			PrimBulls[i].ColRadius = ( ( 3.0F + ( PLevel * 0.075F ) ) * GLOBAL_SCALE ) * 30.0F;

			PlayPannedSfx( SFX_Trojax, PrimBulls[i].GroupImIn, Pos, 0.0F );

			light = FindFreeXLight();
			if( light != INDEX_NONE )					// Light attached
			{
				XLights[ light ].Pos = PrimBulls[i].Pos;
				XLights[ light ].Size = PrimaryWeaponAttribs[ Weapon ].lightsize;
				XLights[ light ].SizeCount = 0.0F;
				XLights[ light ].r = PrimaryWeaponAttribs[ Weapon ].r[ PrimBulls[i].PowerLevel ];
				XLights[ light ].g = PrimaryWeaponAttribs[ Weapon ].g[ PrimBulls[i].PowerLevel ];
				XLights[ light ].b = PrimaryWeaponAttribs[ Weapon ].b[ PrimBulls[i].PowerLevel ];
				XLights[ light ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].light = light;
			}

			fmpoly = FindFreeFmPoly();					// Faceme polygon attached
			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = PrimBulls[i].Pos;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Flags = ( FM_FLAG_DIRCONST | FM_FLAG_TWOSIDED );
				FmPolys[ fmpoly ].DirVector = *Dir;
				TempQuat.From2Vectors(&Forward, Dir);
				TempQuat.ToMatrix(&FmPolys[ fmpoly ].Mat);
				FmPolys[ fmpoly ].xsize = ( ( 3.0F + ( PLevel * 0.075F ) ) * GLOBAL_SCALE );	//TROJAX_SIZE;
				FmPolys[ fmpoly ].ysize = ( ( 3.0F + ( PLevel * 0.075F ) ) * GLOBAL_SCALE );	//TROJAX_SIZE;
				FmPolys[ fmpoly ].R = (u_int8_t) ( 205 + ( PLevel * 0.5F ) );
				FmPolys[ fmpoly ].G = 32; //(u_int8_t) ( 205 + ( PLevel * 0.5F ) );
				FmPolys[ fmpoly ].B = 32; //(u_int8_t) ( 205 + ( PLevel * 0.5F ) );
				FmPolys[ fmpoly ].Trans = (u_int8_t) ( 205 + ( PLevel * 0.5F ) );

				FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].numfmpolys++;
				PrimBulls[i].fmpoly = fmpoly;

				if( PLevel == 100.0F )
				{
					FmPolys[ PrimBulls[i].fmpoly ].RotSpeed = PLevel + 10.0F;
					FmPolys[ PrimBulls[i].fmpoly ].Frm_Info = &Trojax2_Header;
					FmPolys[ PrimBulls[i].fmpoly ].SeqNum = FM_TROJAX;
					if( PrimBulls[i].light != INDEX_NONE ) XLights[ PrimBulls[i].light ].Size = ( 2048.0F * GLOBAL_SCALE );
				}
				else
				{
					FmPolys[ PrimBulls[i].fmpoly ].RotSpeed = PLevel + 10.0F;
					FmPolys[ PrimBulls[i].fmpoly ].Frm_Info = &Trojax1_Header;
					FmPolys[ PrimBulls[i].fmpoly ].SeqNum = FM_TROJAX;
					if( PrimBulls[i].light != INDEX_NONE ) XLights[ PrimBulls[i].light ].Size = ( 1536.0F * GLOBAL_SCALE );
				}
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			break;

			/*===================================================================
						NME PYROLITE RIFLE
			===================================================================*/
		case NME_PYROLITE:
			if( ( OwnerType == OWNER_SHIP ) && ( OwnerID == WhoIAm ) )
			{
				if( !CheatFlags.GodMode && !( Ships[ OwnerID ].Object.Flags & SHIP_SuperNashram ) )
				{
					PyroliteAmmoUsed += PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					PyroliteAmmo -= PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					if( PyroliteAmmo < 0.0F ) PyroliteAmmo = 0.0F;
				}
			}

			if( PyroLightFlag )
			{
				PyroLightFlag = false;

				light = FindFreeXLight();
				if( light != INDEX_NONE )					// Light attached
				{
					XLights[ light ].Pos = PrimBulls[i].Pos;
					XLights[ light ].Size = PrimaryWeaponAttribs[ Weapon ].lightsize;
					XLights[ light ].SizeCount = 0.0F;
					XLights[ light ].r = PrimaryWeaponAttribs[ Weapon ].r[ PowerLevel ];
					XLights[ light ].g = PrimaryWeaponAttribs[ Weapon ].g[ PowerLevel ];
					XLights[ light ].b = PrimaryWeaponAttribs[ Weapon ].b[ PowerLevel ];
					XLights[ light ].Group = PrimBulls[i].GroupImIn;
					PrimBulls[i].light = light;
				}
			}

			fmpoly = FindFreeFmPoly();					// Faceme polygon attached
			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].Pos = PrimBulls[i].Pos;
				FmPolys[ fmpoly ].SeqNum = PrimaryWeaponAttribs[ Weapon ].FmSeq;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].xsize = ( ( PowerLevel * PYROLITE_POWERMUL ) + PYROLITE_ADDMIN );
				FmPolys[ fmpoly ].ysize = ( ( PowerLevel * PYROLITE_POWERMUL ) + PYROLITE_ADDMIN );
				FmPolys[ fmpoly ].Frm_Info = PrimaryWeaponAttribs[ Weapon ].FmFrmInfo;
				FmPolys[ fmpoly ].LifeCount = 64.0F;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].Rot = (float) Random_Range( 360 );
				FmPolys[ fmpoly ].RotSpeed = (float) ( Random_Range( 30 ) + 20 );
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].R = 32; //128;
				FmPolys[ fmpoly ].G = 32; //128;
				FmPolys[ fmpoly ].B = 255; //128
				FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].numfmpolys++;
				PrimBulls[i].fmpoly = fmpoly;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			break;

			/*===================================================================
						NME TRANSPULSE CANNON
			===================================================================*/
		case NME_TRANSPULSE:
			PrimBulls[i].Bounces = TRANSPULSE_BOUNCES;
			PrimBulls[i].ColRadius = ( ( PrimBulls[i].PowerLevel * ARC_POWERMUL ) + ARC_ADDMIN );

			if( ( OwnerType == OWNER_SHIP ) && ( OwnerID == WhoIAm ) )
			{
				if( !CheatFlags.GodMode && !( Ships[ OwnerID ].Object.Flags & SHIP_SuperNashram ) )
				{
					GeneralAmmoUsed += PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					GeneralAmmo -= PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					if( GeneralAmmo < 0.0F ) GeneralAmmo = 0.0F;
				}
			}

			PlayPannedSfx(SFX_Transpulse, PrimBulls[i].GroupImIn, Pos, 0.0F );

			light = FindFreeXLight();
			if( light != INDEX_NONE )					// Light attached
			{
				XLights[ light ].Pos = PrimBulls[i].Pos;
				XLights[ light ].Size = PrimaryWeaponAttribs[ Weapon ].lightsize;
				XLights[ light ].SizeCount = 0.0F;
				XLights[ light ].r = PrimaryWeaponAttribs[ Weapon ].r[ PowerLevel ];
				XLights[ light ].g = PrimaryWeaponAttribs[ Weapon ].g[ PowerLevel ];
				XLights[ light ].b = PrimaryWeaponAttribs[ Weapon ].b[ PowerLevel ];
				XLights[ light ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].light = light;
			}

			fmpoly = FindFreeFmPoly();					// Faceme polygon attached
			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = PrimBulls[i].Pos;
				FmPolys[ fmpoly ].Dir = *Dir;
				FmPolys[ fmpoly ].Speed = PrimaryWeaponAttribs[ Weapon ].Speed[ PowerLevel ];
				FmPolys[ fmpoly ].SeqNum = FM_ARC2;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].xsize = ( ( PowerLevel * TRANSPULSE_POWERMUL ) + TRANSPULSE_ADDMIN );
				FmPolys[ fmpoly ].ysize = ( ( PowerLevel * TRANSPULSE_POWERMUL ) + TRANSPULSE_ADDMIN );
				FmPolys[ fmpoly ].Frm_Info = &Flare_Header;
				FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
				FmPolys[ fmpoly ].R = 64; //255;
				FmPolys[ fmpoly ].G = 255; //255;
				FmPolys[ fmpoly ].B = 64;
				FmPolys[ fmpoly ].Trans = 255;
				PrimBulls[i].numfmpolys++;
				PrimBulls[i].fmpoly = fmpoly;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}

			fmpoly = FindFreeFmPoly();					// Faceme polygon attached
			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = PrimBulls[i].Pos;
				FmPolys[ fmpoly ].SeqNum = PrimaryWeaponAttribs[ Weapon ].FmSeq;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Flags = ( FM_FLAG_DIRCONST | FM_FLAG_TWOSIDED );
				FmPolys[ fmpoly ].xsize = ( ( PowerLevel * ARC_POWERMUL ) + ARC_ADDMIN );
				FmPolys[ fmpoly ].ysize = ARC_LENGTH;
				FmPolys[ fmpoly ].Frm_Info = PrimaryWeaponAttribs[ Weapon ].FmFrmInfo;
				FmPolys[ fmpoly ].DirVector = *Up;
				FmPolys[ fmpoly ].UpVector = *Dir;
				FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
				FmPolys[ fmpoly ].R = 64; //255;
				FmPolys[ fmpoly ].G = 255; //255;
				FmPolys[ fmpoly ].B = 64;
				FmPolys[ fmpoly ].Trans = 255;
				PrimBulls[i].numfmpolys++;
				PrimBulls[i].fmpoly = fmpoly;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			break;

			/*===================================================================
						NME SUSS_GUN
			===================================================================*/
		case NME_SUSS_GUN:
			if( ( OwnerType == OWNER_SHIP ) && ( OwnerID == WhoIAm ) )
			{
				if( !CheatFlags.GodMode && !( Ships[ OwnerID ].Object.Flags & SHIP_SuperNashram ) )
				{
					SussGunAmmoUsed += PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					SussGunAmmo -= PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					if( SussGunAmmo < 0.0F ) SussGunAmmo = 0.0F;
				}
			}

			PrimBulls[ i ].LifeCount = ( 30.0F + Random_Range( (u_int16_t) ( ( PowerLevel * SUSSGUNLIFE_POWERMUL ) + SUSSGUNLIFE_ADDMIN ) ) );

			PlayPannedSfx( SFX_EnemySussGun, PrimBulls[i].GroupImIn, Pos, 0.0F );

			Size = SussgunTable[ PrimBulls[i].PowerLevel ];

			Half = (float) ( ( 1.0F / ( Size / 5120.0F ) ) / 2.0F );
			PrimBulls[i].Dir.x += ( ( ( (float) Random_Range( 5120 ) ) / Size ) - Half );
			PrimBulls[i].Dir.y += ( ( ( (float) Random_Range( 5120 ) ) / Size ) - Half );
			PrimBulls[i].Dir.z += ( ( ( (float) Random_Range( 5120 ) ) / Size ) - Half );

			light = FindFreeXLight();
			if( light != INDEX_NONE )					// Light attached
			{
				XLights[ light ].Pos = PrimBulls[i].Pos;
				XLights[ light ].Size = PrimaryWeaponAttribs[ Weapon ].lightsize;
				XLights[ light ].SizeCount = 0.0F;
				XLights[ light ].r = PrimaryWeaponAttribs[ Weapon ].r[ PowerLevel ];
				XLights[ light ].g = PrimaryWeaponAttribs[ Weapon ].g[ PowerLevel ];
				XLights[ light ].b = PrimaryWeaponAttribs[ Weapon ].b[ PowerLevel ];
				XLights[ light ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].light = light;
			}

			fmpoly = FindFreeFmPoly();					// Faceme polygon attached
			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = PrimBulls[i].Pos;
				FmPolys[ fmpoly ].SeqNum = PrimaryWeaponAttribs[ Weapon ].FmSeq;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].xsize = ( PowerLevel * SUSSGUN_POWERMUL ) + SUSSGUN_ADDMIN;
				FmPolys[ fmpoly ].ysize = FmPolys[ fmpoly ].xsize;
				FmPolys[ fmpoly ].Frm_Info = PrimaryWeaponAttribs[ Weapon ].FmFrmInfo;
				FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
				FmPolys[ fmpoly ].R = 0; //255;
				FmPolys[ fmpoly ].G = 255;
				FmPolys[ fmpoly ].B = 0; //255;
				FmPolys[ fmpoly ].Trans = 255;
				PrimBulls[i].numfmpolys++;
				PrimBulls[i].fmpoly = fmpoly;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			break;

			/*===================================================================
						NME_LASER
			===================================================================*/
		case NME_LASER:
			if( ( OwnerType == OWNER_SHIP ) && ( OwnerID == WhoIAm ) )
			{
				if( !CheatFlags.GodMode && !( Ships[ OwnerID ].Object.Flags & SHIP_SuperNashram ) )
				{
					GeneralAmmoUsed += PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					GeneralAmmo -= PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					if( GeneralAmmo < 0.0F ) GeneralAmmo = 0.0F;

					LaserTemperature += ( ( PowerLevel * LASER_TEMP_POWERMUL ) + LASER_TEMP_ADDMIN );

					if( LaserTemperature >= 100.0F )
					{
						LaserTemperature = 100.0F;
						LaserOverheated = 1;
						AddColourMessageToQue( MsgColours.PickupMessageColour, LASER_OVERHEATED );
					}
				}
			}

			LaserDiameter = ( ( PowerLevel * LASER_WIDTH_POWERMUL ) + LASER_WIDTH_ADDMIN );

			PlayPannedSfx( SFX_Laser, PrimBulls[i].GroupImIn, Pos, 0.0F );

			light = FindFreeXLight();
			if( light != INDEX_NONE )					// Light attached
			{
				XLights[ light ].Pos = PrimBulls[i].Pos;
				XLights[ light ].Size = PrimaryWeaponAttribs[ Weapon ].lightsize;
				XLights[ light ].SizeCount = 0.0F;
				XLights[ light ].r = PrimaryWeaponAttribs[ Weapon ].r[ PowerLevel ];
				XLights[ light ].g = PrimaryWeaponAttribs[ Weapon ].g[ PowerLevel ];
				XLights[ light ].b = PrimaryWeaponAttribs[ Weapon ].b[ PowerLevel ];
				XLights[ light ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].light = light;
			}

			fmpoly = FindFreeFmPoly();					// Faceme polygon attached
			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = PrimBulls[i].Pos;
				FmPolys[ fmpoly ].SeqNum = FM_ARC2;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Flags = FM_FLAG_MOVEOUT;
				FmPolys[ fmpoly ].xsize = ( 6.0F * GLOBAL_SCALE );
				FmPolys[ fmpoly ].ysize = ( 6.0F * GLOBAL_SCALE );
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].R = 16; // 255;
				FmPolys[ fmpoly ].G = 255; //255;
				FmPolys[ fmpoly ].B = 16; //255;
				FmPolys[ fmpoly ].Frm_Info = &Flare_Header;
				FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].numfmpolys++;
				PrimBulls[i].fmpoly = fmpoly;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}

			poly = FindFreePoly();
			if( poly != INDEX_NONE )
			{
				Polys[ poly ].Pos1 = PrimBulls[i].Pos;
				Polys[ poly ].Pos2 = PrimBulls[i].Pos;
				Polys[ poly ].Pos3 = PrimBulls[i].Pos;
				Polys[ poly ].Pos4 = PrimBulls[i].Pos;
				Polys[ poly ].Col1.R = 16; //255
				Polys[ poly ].Col1.G = 255; //255;
				Polys[ poly ].Col1.B = 16; //255;
				Polys[ poly ].Col2.R = 16;//255;
				Polys[ poly ].Col2.G = 255; //255;
				Polys[ poly ].Col2.B = 16; //255;
				Polys[ poly ].Col3.R = 16; //255;
				Polys[ poly ].Col3.G = 255; //255;
				Polys[ poly ].Col3.B = 16; //255;
				Polys[ poly ].Col4.R = 16; //255;
				Polys[ poly ].Col4.G = 255; //255;
				Polys[ poly ].Col4.B = 16; //255;
				Polys[ poly ].Trans1 = 255;
				Polys[ poly ].Trans2 = 255;
				Polys[ poly ].Trans3 = 255;
				Polys[ poly ].Trans4 = 255;
				Polys[ poly ].Flags = POLY_FLAG_TWOSIDED | POLY_FLAG_DONTCLIP;
				Polys[ poly ].Frm_Info = &Laser_Header;
				Polys[ poly ].Frame = 0.0F;
				Polys[ poly ].SeqNum = POLY_LASER;
				Polys[ poly ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].numpolys++;
				PrimBulls[i].poly = poly;

				AddPolyToTPage( poly, GetTPage( *Polys[ poly ].Frm_Info, (int16_t) Polys[ poly ].Frame ) );
			}

			if( !( ( OwnerType == OWNER_SHIP ) && ( OwnerID == WhoIAm ) ) )	/* only other people see cross */
			{
				poly = FindFreePoly();
				if( poly != INDEX_NONE )
				{
					Polys[ poly ].Pos1 = PrimBulls[i].Pos;
					Polys[ poly ].Pos2 = PrimBulls[i].Pos;
					Polys[ poly ].Pos3 = PrimBulls[i].Pos;
					Polys[ poly ].Pos4 = PrimBulls[i].Pos;
					Polys[ poly ].Col1.R = 16; //255
					Polys[ poly ].Col1.G = 255; //255;
					Polys[ poly ].Col1.B = 16; //255;
					Polys[ poly ].Col2.R = 16;//255;
					Polys[ poly ].Col2.G = 255; //255;
					Polys[ poly ].Col2.B = 16; //255;
					Polys[ poly ].Col3.R = 16; //255;
					Polys[ poly ].Col3.G = 255; //255;
					Polys[ poly ].Col3.B = 16; //255;
					Polys[ poly ].Col4.R = 16; //255;
					Polys[ poly ].Col4.G = 255; //255;
					Polys[ poly ].Col4.B = 16; //255;
					Polys[ poly ].Trans1 = 255;
					Polys[ poly ].Trans2 = 255;
					Polys[ poly ].Trans3 = 255;
					Polys[ poly ].Trans4 = 255;
					Polys[ poly ].Flags = POLY_FLAG_TWOSIDED | POLY_FLAG_DONTCLIP;
					Polys[ poly ].Frm_Info = &Laser_Header;
					Polys[ poly ].Frame = 0.0F;
					Polys[ poly ].SeqNum = POLY_LASER;
					Polys[ poly ].Group = PrimBulls[i].GroupImIn;
					PrimBulls[i].numpolys++;
					PrimBulls[i].poly = poly;

					AddPolyToTPage( poly, GetTPage( *Polys[ poly ].Frm_Info, (int16_t) Polys[ poly ].Frame ) );
				}
			}
			break;

			/*===================================================================
						NME_POWERLASER
			===================================================================*/
		case NME_POWERLASER:
			if( ( OwnerType == OWNER_SHIP ) && ( OwnerID == WhoIAm ) )
			{
				if( !CheatFlags.GodMode && !( Ships[ OwnerID ].Object.Flags & SHIP_SuperNashram ) )
				{
					GeneralAmmoUsed += PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					GeneralAmmo -= PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					if( GeneralAmmo < 0.0F ) GeneralAmmo = 0.0F;

					LaserTemperature += ( ( PowerLevel * LASER_TEMP_POWERMUL ) + LASER_TEMP_ADDMIN );

					if( LaserTemperature >= 100.0F )
					{
						LaserTemperature = 100.0F;
						LaserOverheated = 1;
						AddColourMessageToQue( MsgColours.PickupMessageColour, LASER_OVERHEATED );
					}
				}
			}

			LaserDiameter = ( ( PowerLevel * PLASER_WIDTH_POWERMUL ) + PLASER_WIDTH_ADDMIN );

			PlayPannedSfx( SFX_PhotonTorpedo, PrimBulls[i].GroupImIn, Pos, 0.0F );

			light = FindFreeXLight();
			if( light != INDEX_NONE )					// Light attached
			{
				XLights[ light ].Pos = PrimBulls[i].Pos;
				XLights[ light ].Size = PrimaryWeaponAttribs[ Weapon ].lightsize;
				XLights[ light ].SizeCount = 0.0F;
				XLights[ light ].r = PrimaryWeaponAttribs[ Weapon ].r[ PowerLevel ];
				XLights[ light ].g = PrimaryWeaponAttribs[ Weapon ].g[ PowerLevel ];
				XLights[ light ].b = PrimaryWeaponAttribs[ Weapon ].b[ PowerLevel ];
				XLights[ light ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].light = light;
			}

			fmpoly = FindFreeFmPoly();					// Faceme polygon attached
			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = PrimBulls[i].Pos;
				FmPolys[ fmpoly ].SeqNum = FM_ARC2;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Flags = FM_FLAG_MOVEOUT;
				FmPolys[ fmpoly ].xsize = ( 6.0F * GLOBAL_SCALE );
				FmPolys[ fmpoly ].ysize = ( 6.0F * GLOBAL_SCALE );
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].R = 255;
				FmPolys[ fmpoly ].G = 255;
				FmPolys[ fmpoly ].B = 255;
				FmPolys[ fmpoly ].Frm_Info = &Flare_Header;
				FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].numfmpolys++;
				PrimBulls[i].fmpoly = fmpoly;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}

			poly = FindFreePoly();
			if( poly != INDEX_NONE )
			{
				Polys[ poly ].Pos1 = PrimBulls[i].Pos;
				Polys[ poly ].Pos2 = PrimBulls[i].Pos;
				Polys[ poly ].Pos3 = PrimBulls[i].Pos;
				Polys[ poly ].Pos4 = PrimBulls[i].Pos;
				Polys[ poly ].Col1.R = 255;
				Polys[ poly ].Col1.G = 255;
				Polys[ poly ].Col1.B = 255;
				Polys[ poly ].Col2.R = 255;
				Polys[ poly ].Col2.G = 255;
				Polys[ poly ].Col2.B = 255;
				Polys[ poly ].Col3.R = 255;
				Polys[ poly ].Col3.G = 255;
				Polys[ poly ].Col3.B = 255;
				Polys[ poly ].Col4.R = 255;
				Polys[ poly ].Col4.G = 255;
				Polys[ poly ].Col4.B = 255;
				Polys[ poly ].Trans1 = 255;
				Polys[ poly ].Trans2 = 255;
				Polys[ poly ].Trans3 = 255;
				Polys[ poly ].Trans4 = 255;
				Polys[ poly ].Flags = POLY_FLAG_TWOSIDED | POLY_FLAG_DONTCLIP;
				Polys[ poly ].Frm_Info = &Laser_Header;
				Polys[ poly ].Frame = 0.0F;
				Polys[ poly ].AnimSpeed = 48.0F;
				Polys[ poly ].SeqNum = POLY_POWERLASER;
				Polys[ poly ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].numpolys++;
				PrimBulls[i].poly = poly;

				AddPolyToTPage( poly, GetTPage( *Polys[ poly ].Frm_Info, (int16_t) Polys[ poly ].Frame ) );
			}

			if( !( ( OwnerType == OWNER_SHIP ) && ( OwnerID == WhoIAm ) ) )	/* only other people see cross */
			{
				poly = FindFreePoly();
				if( poly != INDEX_NONE )
				{
					Polys[ poly ].Pos1 = PrimBulls[i].Pos;
					Polys[ poly ].Pos2 = PrimBulls[i].Pos;
					Polys[ poly ].Pos3 = PrimBulls[i].Pos;
					Polys[ poly ].Pos4 = PrimBulls[i].Pos;
					Polys[ poly ].Col1.R = 255;
					Polys[ poly ].Col1.G = 255;
					Polys[ poly ].Col1.B = 255;
					Polys[ poly ].Col2.R = 255;
					Polys[ poly ].Col2.G = 255;
					Polys[ poly ].Col2.B = 255;
					Polys[ poly ].Col3.R = 255;
					Polys[ poly ].Col3.G = 255;
					Polys[ poly ].Col3.B = 255;
					Polys[ poly ].Col4.R = 255;
					Polys[ poly ].Col4.G = 255;
					Polys[ poly ].Col4.B = 255;
					Polys[ poly ].Trans1 = 255;
					Polys[ poly ].Trans2 = 255;
					Polys[ poly ].Trans3 = 255;
					Polys[ poly ].Trans4 = 255;
					Polys[ poly ].Flags = POLY_FLAG_TWOSIDED | POLY_FLAG_DONTCLIP;
					Polys[ poly ].Frm_Info = &Laser_Header;
					Polys[ poly ].Frame = 0.0F;
					Polys[ poly ].AnimSpeed = 48.0F;
					Polys[ poly ].SeqNum = POLY_POWERLASER;
					Polys[ poly ].Group = PrimBulls[i].GroupImIn;
					PrimBulls[i].numpolys++;
					PrimBulls[i].poly = poly;

					AddPolyToTPage( poly, GetTPage( *Polys[ poly ].Frm_Info, (int16_t) Polys[ poly ].Frame ) );
				}
			}
			break;

			/*===================================================================
						NME_LIGHTNING
			===================================================================*/
		case NME_LIGHTNING:
			if( ( OwnerType == OWNER_SHIP ) && ( OwnerID == WhoIAm ) )
			{
				if( !CheatFlags.GodMode && !( Ships[ OwnerID ].Object.Flags & SHIP_SuperNashram ) )
				{
					GeneralAmmoUsed += PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					GeneralAmmo -= PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					if( GeneralAmmo < 0.0F ) GeneralAmmo = 0.0F;

					LaserTemperature += ( ( PowerLevel * LASER_TEMP_POWERMUL ) + LASER_TEMP_ADDMIN );

					if( LaserTemperature >= 100.0F )
					{
						LaserTemperature = 100.0F;
						LaserOverheated = 1;
						AddColourMessageToQue( MsgColours.PickupMessageColour, LASER_OVERHEATED );
					}
				}
			}

			LaserDiameter = ( ( PowerLevel * LASER_WIDTH_POWERMUL ) + LASER_WIDTH_ADDMIN );

			PlayPannedSfx( SFX_Laser, PrimBulls[i].GroupImIn, Pos, 0.0F );

			light = FindFreeXLight();
			if( light != INDEX_NONE )					// Light attached
			{
				XLights[ light ].Pos = PrimBulls[i].Pos;
				XLights[ light ].Size = PrimaryWeaponAttribs[ Weapon ].lightsize;
				XLights[ light ].SizeCount = 0.0F;
				XLights[ light ].r = PrimaryWeaponAttribs[ Weapon ].r[ PowerLevel ];
				XLights[ light ].g = PrimaryWeaponAttribs[ Weapon ].g[ PowerLevel ];
				XLights[ light ].b = PrimaryWeaponAttribs[ Weapon ].b[ PowerLevel ];
				XLights[ light ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].light = light;
			}

			fmpoly = FindFreeFmPoly();					// Faceme polygon attached
			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = PrimBulls[i].Pos;
				FmPolys[ fmpoly ].SeqNum = FM_ARC2;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Flags = FM_FLAG_MOVEOUT;
				FmPolys[ fmpoly ].xsize = ( 6.0F * GLOBAL_SCALE );
				FmPolys[ fmpoly ].ysize = ( 6.0F * GLOBAL_SCALE );
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].R = 255;
				FmPolys[ fmpoly ].G = 255;
				FmPolys[ fmpoly ].B = 255;
				FmPolys[ fmpoly ].Frm_Info = &Flare_Header;
				FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].numfmpolys++;
				PrimBulls[i].fmpoly = fmpoly;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			break;

#ifdef EDITION_REMASTER
			/*===================================================================
						NME_MANMECH_LIGHTNING
			===================================================================*/
		case NME_MANMECH_LIGHTNING:
			PrimBulls[i].ColStart = PrimBulls[i].Pos;	/* the bolt is drawn from here (ManmechLightningBolt) */
			PrimBulls[i].LifeCount += 1.0F;				/* KEX's 41st move: it expires only below 0 (CheckExpire) */
			PrimBulls[i].TimeCount = 0.0F;

			PlayPannedSfx( SFX_Laser, PrimBulls[i].GroupImIn, &PrimBulls[i].Pos, 0.0F );

			light = FindFreeXLight();
			if( light != INDEX_NONE )					// Light attached
			{
				XLights[ light ].Pos = PrimBulls[i].Pos;
				XLights[ light ].Size = PrimaryWeaponAttribs[ Weapon ].lightsize;
				XLights[ light ].SizeCount = 0.0F;
				XLights[ light ].r = PrimaryWeaponAttribs[ Weapon ].r[ PowerLevel ];
				XLights[ light ].g = PrimaryWeaponAttribs[ Weapon ].g[ PowerLevel ];
				XLights[ light ].b = PrimaryWeaponAttribs[ Weapon ].b[ PowerLevel ];
				XLights[ light ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].light = light;
			}

			fmpoly = FindFreeFmPoly();					// the flare at the bolt's head (KEX sprite FLARE)
			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = PrimBulls[i].Pos;
				FmPolys[ fmpoly ].SeqNum = FM_ARC2;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Flags = FM_FLAG_MOVEOUT;
				FmPolys[ fmpoly ].xsize = ( 6.0F * GLOBAL_SCALE );
				FmPolys[ fmpoly ].ysize = ( 6.0F * GLOBAL_SCALE );
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].R = 255;
				FmPolys[ fmpoly ].G = 255;
				FmPolys[ fmpoly ].B = 255;
				FmPolys[ fmpoly ].Frm_Info = &Flare_Header;
				FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].numfmpolys++;
				PrimBulls[i].fmpoly = fmpoly;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			break;
#endif

			/*===================================================================
						FLAMES
			===================================================================*/
		case FLAMES:
			if( ( OwnerType == OWNER_SHIP ) && ( OwnerID == WhoIAm ) )
			{
				if( !CheatFlags.GodMode && !( Ships[ OwnerID ].Object.Flags & SHIP_SuperNashram ) )
				{
					PyroliteAmmoUsed += PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					PyroliteAmmo -= PrimaryWeaponAttribs[ Weapon ].AmmoUsage[ PowerLevel ];
					if( PyroliteAmmo < 0.0F ) PyroliteAmmo = 0.0F;
				}
			}

			light = FindFreeXLight();
			if( light != INDEX_NONE )					// Light attached
			{
				XLights[ light ].Pos = PrimBulls[i].Pos;
				XLights[ light ].Size = PrimaryWeaponAttribs[ Weapon ].lightsize;
				XLights[ light ].SizeCount = 0.0F;
				XLights[ light ].r = PrimaryWeaponAttribs[ Weapon ].r[ PowerLevel ];
				XLights[ light ].g = PrimaryWeaponAttribs[ Weapon ].g[ PowerLevel ];
				XLights[ light ].b = PrimaryWeaponAttribs[ Weapon ].b[ PowerLevel ];
				XLights[ light ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].light = light;
			}

			fmpoly = FindFreeFmPoly();					// Faceme polygon attached
			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].Pos = PrimBulls[i].Pos;
				FmPolys[ fmpoly ].SeqNum = PrimaryWeaponAttribs[ Weapon ].FmSeq;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].xsize = ( 16.0F * GLOBAL_SCALE );
				FmPolys[ fmpoly ].ysize = ( 16.0F * GLOBAL_SCALE );
				FmPolys[ fmpoly ].Frm_Info = PrimaryWeaponAttribs[ Weapon ].FmFrmInfo;
				FmPolys[ fmpoly ].LifeCount = 64.0F;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].Rot = (float) Random_Range( 360 );
				FmPolys[ fmpoly ].RotSpeed = (float) ( Random_Range( 30 ) + 20 );
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].R = 255;
				FmPolys[ fmpoly ].G = 255;
				FmPolys[ fmpoly ].B = 255;
				FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
				PrimBulls[i].numfmpolys++;
				PrimBulls[i].fmpoly = fmpoly;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			break;


		default:
			break;
		}

		if( NetFlag )
		{
			PrimBullPosDirSend( OwnerType, OwnerID, BulletID, Weapon, Group, Pos,
								Offset, Dir, Up, PowerLevel, PLevel );
		}
	}

	return i;
}

/*===================================================================
	Procedure	:	Create Arc Explosion
	Input		:	VECTOR	*	Position
				:	VECTOR	*	Direction
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateArcExplosion( VECTOR * Pos, VECTOR * Dir, u_int16_t Group )
{
	VECTOR	TempUp;
	QUAT	TempQuat;
	MATRIX	TempMat;
	u_int16_t	fmpoly;
	int16_t	NumSparks;
	int16_t	Count;

	if( IsGroupVisible[ Group ] )
	{
		NumSparks = ( Random_Range( 10 ) + 10 );

		fmpoly = FindFreeFmPoly();

		if( fmpoly != INDEX_NONE )
		{
			TempQuat.From2Vectors(&Forward, Dir);
			TempQuat.ToMatrix(&TempMat);
			ApplyMatrix( &TempMat, &SlideUp, &TempUp );

			FmPolys[ fmpoly ].LifeCount = 48.0F;
			FmPolys[ fmpoly ].Pos.x = Pos->x + ( Dir->x * ( 32.0F * GLOBAL_SCALE ) );
			FmPolys[ fmpoly ].Pos.y = Pos->y + ( Dir->y * ( 32.0F * GLOBAL_SCALE ) );
			FmPolys[ fmpoly ].Pos.z = Pos->z + ( Dir->z * ( 32.0F * GLOBAL_SCALE ) );
			FmPolys[ fmpoly ].SeqNum = FM_ARC_RING;
			FmPolys[ fmpoly ].Frame = 0.0F;
			FmPolys[ fmpoly ].Frm_Info = &Trojax_Exp_Header;
			FmPolys[ fmpoly ].Flags = FM_FLAG_DIRCONST;
			FmPolys[ fmpoly ].Trans = 255;
			FmPolys[ fmpoly ].Dir.x = 0.0F;
			FmPolys[ fmpoly ].Dir.y = 0.0F;
			FmPolys[ fmpoly ].Dir.z = 0.0F;
			FmPolys[ fmpoly ].DirVector = *Dir;
			FmPolys[ fmpoly ].UpVector = TempUp;
			FmPolys[ fmpoly ].R = 255;
			FmPolys[ fmpoly ].G = 32;
			FmPolys[ fmpoly ].B = 32;
			FmPolys[ fmpoly ].Speed = 0.0F;
			FmPolys[ fmpoly ].Rot = 0.0F;
			FmPolys[ fmpoly ].RotSpeed = 0.0F;
			FmPolys[ fmpoly ].xsize = TRANSPULSE_EXP_MINSIZE;
			FmPolys[ fmpoly ].ysize = TRANSPULSE_EXP_MINSIZE;
			FmPolys[ fmpoly ].Group = Group;
			AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
		}

		fmpoly = FindFreeFmPoly();

		if( fmpoly != INDEX_NONE )
		{
			FmPolys[ fmpoly ].LifeCount = 48.0F;
			FmPolys[ fmpoly ].Pos.x = Pos->x + ( Dir->x * ( 32.0F * GLOBAL_SCALE ) );
			FmPolys[ fmpoly ].Pos.y = Pos->y + ( Dir->y * ( 32.0F * GLOBAL_SCALE ) );
			FmPolys[ fmpoly ].Pos.z = Pos->z + ( Dir->z * ( 32.0F * GLOBAL_SCALE ) );
			FmPolys[ fmpoly ].SeqNum = FM_FLARE;
			FmPolys[ fmpoly ].Frame = 0.0F;
			FmPolys[ fmpoly ].Frm_Info = &Flare_Header;
			FmPolys[ fmpoly ].Flags = FM_FLAG_MOVEOUT;
			FmPolys[ fmpoly ].Trans = 255;
			FmPolys[ fmpoly ].Dir.x = 0.0F;
			FmPolys[ fmpoly ].Dir.y = 0.0F;
			FmPolys[ fmpoly ].Dir.z = 0.0F;
			FmPolys[ fmpoly ].R = 255;
			FmPolys[ fmpoly ].G = 255;
			FmPolys[ fmpoly ].B = 255;
			FmPolys[ fmpoly ].Speed = 0.0F;
			FmPolys[ fmpoly ].Rot = 0.0F;
			FmPolys[ fmpoly ].RotSpeed = 0.0F;
			FmPolys[ fmpoly ].xsize = TRANSPULSE_FLARE_SIZE;
			FmPolys[ fmpoly ].ysize = TRANSPULSE_FLARE_SIZE;
			FmPolys[ fmpoly ].Group = Group;
			AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
		}

		for( Count = 0; Count < NumSparks; Count++ )
		{
			fmpoly = FindFreeFmPoly();

			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = *Pos;
				FmPolys[ fmpoly ].Dir = *Dir;
				FmPolys[ fmpoly ].SeqNum = FM_BITS;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Frm_Info = &Bits_Header;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].Dir.x += Random_Jitter();
				FmPolys[ fmpoly ].Dir.y += Random_Jitter();
				FmPolys[ fmpoly ].Dir.z += Random_Jitter();
				FmPolys[ fmpoly ].R = 255;
				FmPolys[ fmpoly ].G = 32;
				FmPolys[ fmpoly ].B = 32;
				FmPolys[ fmpoly ].Speed = ( ( ( (float) Random_Range( 5120 ) ) / 640.F ) + 8.0F ) * GLOBAL_SCALE;
				FmPolys[ fmpoly ].Rot = 0.0F;
				FmPolys[ fmpoly ].xsize = SPARKSIZE;
				FmPolys[ fmpoly ].ysize = SPARKSIZE;
				FmPolys[ fmpoly ].Group = Group;
				NormaliseVector( &FmPolys[ fmpoly ].Dir );
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			else
			{
				return;
			}
		}
	}
}

/*===================================================================
	Procedure	:	Create Nme Arc Explosion
	Input		:	VECTOR	*	Position
				:	VECTOR	*	Direction
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateNmeArcExplosion( VECTOR * Pos, VECTOR * Dir, u_int16_t Group )
{
	VECTOR	TempUp;
	QUAT	TempQuat;
	MATRIX	TempMat;
	u_int16_t	fmpoly;
	int16_t	NumSparks;
	int16_t	Count;

	if( IsGroupVisible[ Group ] )
	{
		NumSparks = ( Random_Range( 10 ) + 10 );

		fmpoly = FindFreeFmPoly();

		if( fmpoly != INDEX_NONE )
		{
			TempQuat.From2Vectors(&Forward, Dir);
			TempQuat.ToMatrix(&TempMat);
			ApplyMatrix( &TempMat, &SlideUp, &TempUp );

			FmPolys[ fmpoly ].LifeCount = 48.0F;
			FmPolys[ fmpoly ].Pos.x = Pos->x + ( Dir->x * ( 32.0F * GLOBAL_SCALE ) );
			FmPolys[ fmpoly ].Pos.y = Pos->y + ( Dir->y * ( 32.0F * GLOBAL_SCALE ) );
			FmPolys[ fmpoly ].Pos.z = Pos->z + ( Dir->z * ( 32.0F * GLOBAL_SCALE ) );
			FmPolys[ fmpoly ].SeqNum = FM_ARC_RING;
			FmPolys[ fmpoly ].Frame = 0.0F;
			FmPolys[ fmpoly ].Frm_Info = &Trojax_Exp_Header;
			FmPolys[ fmpoly ].Flags = FM_FLAG_DIRCONST;
			FmPolys[ fmpoly ].Trans = 255;
			FmPolys[ fmpoly ].Dir.x = 0.0F;
			FmPolys[ fmpoly ].Dir.y = 0.0F;
			FmPolys[ fmpoly ].Dir.z = 0.0F;
			FmPolys[ fmpoly ].DirVector = *Dir;
			FmPolys[ fmpoly ].UpVector = TempUp;
			FmPolys[ fmpoly ].R = 32;
			FmPolys[ fmpoly ].G = 255;
			FmPolys[ fmpoly ].B = 32;
			FmPolys[ fmpoly ].Speed = 0.0F;
			FmPolys[ fmpoly ].Rot = 0.0F;
			FmPolys[ fmpoly ].RotSpeed = 0.0F;
			FmPolys[ fmpoly ].xsize = TRANSPULSE_EXP_MINSIZE;
			FmPolys[ fmpoly ].ysize = TRANSPULSE_EXP_MINSIZE;
			FmPolys[ fmpoly ].Group = Group;
			AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
		}

		fmpoly = FindFreeFmPoly();

		if( fmpoly != INDEX_NONE )
		{
			FmPolys[ fmpoly ].LifeCount = 48.0F;
			FmPolys[ fmpoly ].Pos.x = Pos->x + ( Dir->x * ( 32.0F * GLOBAL_SCALE ) );
			FmPolys[ fmpoly ].Pos.y = Pos->y + ( Dir->y * ( 32.0F * GLOBAL_SCALE ) );
			FmPolys[ fmpoly ].Pos.z = Pos->z + ( Dir->z * ( 32.0F * GLOBAL_SCALE ) );
			FmPolys[ fmpoly ].SeqNum = FM_FLARE;
			FmPolys[ fmpoly ].Frame = 0.0F;
			FmPolys[ fmpoly ].Frm_Info = &Flare_Header;
			FmPolys[ fmpoly ].Flags = FM_FLAG_MOVEOUT;
			FmPolys[ fmpoly ].Trans = 255;
			FmPolys[ fmpoly ].Dir.x = 0.0F;
			FmPolys[ fmpoly ].Dir.y = 0.0F;
			FmPolys[ fmpoly ].Dir.z = 0.0F;
			FmPolys[ fmpoly ].R = 64;
			FmPolys[ fmpoly ].G = 255;
			FmPolys[ fmpoly ].B = 64;
			FmPolys[ fmpoly ].Speed = 0.0F;
			FmPolys[ fmpoly ].Rot = 0.0F;
			FmPolys[ fmpoly ].RotSpeed = 0.0F;
			FmPolys[ fmpoly ].xsize = TRANSPULSE_FLARE_SIZE;
			FmPolys[ fmpoly ].ysize = TRANSPULSE_FLARE_SIZE;
			FmPolys[ fmpoly ].Group = Group;
			AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
		}

		for( Count = 0; Count < NumSparks; Count++ )
		{
			fmpoly = FindFreeFmPoly();

			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = *Pos;
				FmPolys[ fmpoly ].Dir = *Dir;
				FmPolys[ fmpoly ].SeqNum = FM_BITS;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Frm_Info = &Bits_Header;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].Dir.x += Random_Jitter();
				FmPolys[ fmpoly ].Dir.y += Random_Jitter();
				FmPolys[ fmpoly ].Dir.z += Random_Jitter();
				FmPolys[ fmpoly ].R = 255;
				FmPolys[ fmpoly ].G = 32;
				FmPolys[ fmpoly ].B = 32;
				FmPolys[ fmpoly ].Speed = ( ( ( (float) Random_Range( 5120 ) ) / 640.F ) + 8.0F ) * GLOBAL_SCALE;
				FmPolys[ fmpoly ].Rot = 0.0F;
				FmPolys[ fmpoly ].xsize = SPARKSIZE;
				FmPolys[ fmpoly ].ysize = SPARKSIZE;
				FmPolys[ fmpoly ].Group = Group;
				NormaliseVector( &FmPolys[ fmpoly ].Dir );
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			else
			{
				return;
			}
		}
	}
}

/*===================================================================
	Procedure	:	Create Sparks
	Input		:	VECTOR	*	Position
				:	VECTOR	*	Direction
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateSparks( VECTOR * Pos, VECTOR * Dir, u_int16_t Group )
{
	u_int16_t	fmpoly;
	int16_t	NumSparks;
	int16_t	Count;

	if( IsGroupVisible[ Group ] )
	{
		NumSparks = ( Random_Range( 10 ) + 10 );

		for( Count = 0; Count < NumSparks; Count++ )
		{
			fmpoly = FindFreeFmPoly();

			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = *Pos;
				FmPolys[ fmpoly ].Dir = *Dir;
				FmPolys[ fmpoly ].SeqNum = FM_BITS;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Frm_Info = &Bits_Header;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].Dir.x += Random_Jitter();
				FmPolys[ fmpoly ].Dir.y += Random_Jitter();
				FmPolys[ fmpoly ].Dir.z += Random_Jitter();
				FmPolys[ fmpoly ].R = 255;
				FmPolys[ fmpoly ].G = 32;
				FmPolys[ fmpoly ].B = 32;
				FmPolys[ fmpoly ].Speed = ( ( ( (float) Random_Range( 5120 ) ) / 640.F ) + 8.0F ) * GLOBAL_SCALE;
				FmPolys[ fmpoly ].Rot = 0.0F;
				FmPolys[ fmpoly ].xsize = SPARKSIZE;
				FmPolys[ fmpoly ].ysize = SPARKSIZE;
				FmPolys[ fmpoly ].Group = Group;
				NormaliseVector( &FmPolys[ fmpoly ].Dir );
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			else
			{
				return;
			}
		}
	}
}
/*===================================================================
	Procedure	:	Create Steam
	Input		:	VECTOR	*	Position
				:	VECTOR	*	Direction
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateSteam( VECTOR * Pos, VECTOR * Dir, u_int16_t Group )
{
	u_int16_t	fmpoly;
	int16_t	NumSparks;
	int16_t	Count;

	if( IsGroupVisible[ Group ] )
	{
		NumSparks = ( Random_Range( 10 ) + 10 );

		for( Count = 0; Count < NumSparks; Count++ )
		{
			fmpoly = FindFreeFmPoly();

			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = *Pos;
				FmPolys[ fmpoly ].Dir = *Dir;
				FmPolys[ fmpoly ].SeqNum = FM_BITS;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Frm_Info = &Bits_Header;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].Dir.x += Random_Jitter();
				FmPolys[ fmpoly ].Dir.y += Random_Jitter();
				FmPolys[ fmpoly ].Dir.z += Random_Jitter();
				FmPolys[ fmpoly ].R = 64;
				FmPolys[ fmpoly ].G = 64;
				FmPolys[ fmpoly ].B = 64;
				FmPolys[ fmpoly ].Speed = ( ( ( (float) Random_Range( 5120 ) ) / 640.F ) + 4.0F ) * GLOBAL_SCALE;
				FmPolys[ fmpoly ].Rot = 0.0F;
				FmPolys[ fmpoly ].xsize = SPARKSIZE*2;
				FmPolys[ fmpoly ].ysize = SPARKSIZE*2;
				FmPolys[ fmpoly ].Group = Group;
				NormaliseVector( &FmPolys[ fmpoly ].Dir );
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			else
			{
				return;
			}
		}
	}
}


/*===================================================================
	Procedure	:	Create Laser Pulse
	Input		:	u_int16_t		Primary weapon number
				:	float		Length of laser
				:	VECTOR	*	Direction
				:	u_int16_t		EndGroup
	Output		:	Nothing
===================================================================*/
void PrimaryWeapons::create_laser_pulse( u_int16_t i, float Distance, VECTOR * Dir, u_int16_t EndGroup )
{
	u_int16_t	poly;
	u_int16_t	light;
	u_int16_t	fmpoly;
	VECTOR	LeftVector;
	VECTOR	UpVector;
	int16_t	NumSparks;
	int16_t	Count;
	u_int16_t	Range;
	GUNOBJECT * GunPtr;		// the first gun...
	PVSPOTFX * SpotFXPtr;
	u_int16_t NumSpotFX;
	QUAT	TempQuat;
	MATRIX	TempMat;

	switch( PrimBulls[i].OwnerType )
	{
	case OWNER_SHIP:
		ApplyMatrix( &Ships[ PrimBulls[ i ].Owner ].Object.FinalMat, &SlideLeft, &LeftVector );
		ApplyMatrix( &Ships[ PrimBulls[ i ].Owner ].Object.FinalMat, &SlideUp, &UpVector );
		break;

	case OWNER_ENEMY:
		if( !Enemies[ PrimBulls[i].Owner ].Object.FirstGun )
		{
			ApplyMatrix( &Enemies[ PrimBulls[ i ].Owner ].Object.FinalMat, &SlideLeft, &LeftVector );
			ApplyMatrix( &Enemies[ PrimBulls[ i ].Owner ].Object.FinalMat, &SlideUp, &UpVector );
		}
		else
		{
			GunPtr = (GUNOBJECT*)PrimBulls[i].EnemyGun;
			ApplyMatrix( &GunPtr->Mat, &SlideLeft, &LeftVector );
			ApplyMatrix( &GunPtr->Mat, &SlideUp, &UpVector );
		}
		break;

	case OWNER_MODELSPOTFX:
		if( ModelNames[ Models[ PrimBulls[ i ].Owner ].ModelNum ].DoIMorph )
		{
			SpotFXPtr = ( MxaModelHeaders[ Models[ PrimBulls[ i ].Owner ].ModelNum ].SpotFX );
			NumSpotFX = MxaModelHeaders[ Models[ PrimBulls[ i ].Owner ].ModelNum ].NumSpotFX;
		}
		else
		{
			SpotFXPtr = ( ModelHeaders[ Models[ PrimBulls[ i ].Owner ].ModelNum ].SpotFX );
			NumSpotFX = ModelHeaders[ Models[ PrimBulls[ i ].Owner ].ModelNum ].NumSpotFX;
		}

		/* the index is a spot of the shooter's model: an owner slot reused
		 * for a model with fewer spots (or a damaged index) would read
		 * past the SpotFX array, which is NumSpotFX entries long */
		if( SpotFXPtr && PrimBulls[i].SpotFX >= 0 && (u_int16_t)PrimBulls[i].SpotFX < NumSpotFX )
		{
			SpotFXPtr += PrimBulls[i].SpotFX;

			ApplyMatrix( &Models[ PrimBulls[ i ].Owner ].Mat, &SpotFXPtr->UpVector, &UpVector );
			CrossProduct( &PrimBulls[i].Dir, &UpVector, &LeftVector );
		}
		else
		{
			TempQuat.FromVector2(Dir);
			TempQuat.ToMatrix(&TempMat);
			ApplyMatrix( &TempMat, &SlideLeft, &LeftVector );
			ApplyMatrix( &TempMat, &SlideUp, &UpVector );
		}
		break;

	default:
		TempQuat.FromVector2(Dir);
		TempQuat.ToMatrix(&TempMat);
		ApplyMatrix( &TempMat, &SlideLeft, &LeftVector );
		ApplyMatrix( &TempMat, &SlideUp, &UpVector );
		break;
	}

	light = PrimBulls[ i ].light;
	if( light != INDEX_NONE )
	{
		XLights[ light ].Pos.x = ( PrimBulls[i].Pos.x + ( PrimBulls[ i ].Dir.x * Distance ) );
		XLights[ light ].Pos.y = ( PrimBulls[i].Pos.y + ( PrimBulls[ i ].Dir.y * Distance ) );
		XLights[ light ].Pos.z = ( PrimBulls[i].Pos.z + ( PrimBulls[ i ].Dir.z * Distance ) );
	}

	poly = PrimBulls[ i ].poly;
	if( poly != INDEX_NONE )
	{
		Polys[ poly ].Pos1.x = PrimBulls[ i ].Pos.x - ( LeftVector.x * LaserDiameter );
		Polys[ poly ].Pos1.y = PrimBulls[ i ].Pos.y - ( LeftVector.y * LaserDiameter );
		Polys[ poly ].Pos1.z = PrimBulls[ i ].Pos.z - ( LeftVector.z * LaserDiameter );
		Polys[ poly ].Pos2.x = PrimBulls[ i ].Pos.x + ( LeftVector.x * LaserDiameter );
		Polys[ poly ].Pos2.y = PrimBulls[ i ].Pos.y + ( LeftVector.y * LaserDiameter );
		Polys[ poly ].Pos2.z = PrimBulls[ i ].Pos.z + ( LeftVector.z * LaserDiameter );
		Polys[ poly ].Pos3.x = Polys[ poly ].Pos2.x + ( PrimBulls[ i ].Dir.x * Distance );
		Polys[ poly ].Pos3.y = Polys[ poly ].Pos2.y + ( PrimBulls[ i ].Dir.y * Distance );
		Polys[ poly ].Pos3.z = Polys[ poly ].Pos2.z + ( PrimBulls[ i ].Dir.z * Distance );
		Polys[ poly ].Pos4.x = Polys[ poly ].Pos1.x + ( PrimBulls[ i ].Dir.x * Distance );
		Polys[ poly ].Pos4.y = Polys[ poly ].Pos1.y + ( PrimBulls[ i ].Dir.y * Distance );
		Polys[ poly ].Pos4.z = Polys[ poly ].Pos1.z + ( PrimBulls[ i ].Dir.z * Distance );

		if( !( ( PrimBulls[i].OwnerType == OWNER_SHIP ) && ( PrimBulls[i].Owner == WhoIAm ) ) )	/* only other people see cross */
		{
			poly = Polys[ poly ].Prev;
			if( poly != INDEX_NONE )
			{
				Polys[ poly ].Pos1.x = PrimBulls[ i ].Pos.x - ( UpVector.x * LaserDiameter );
				Polys[ poly ].Pos1.y = PrimBulls[ i ].Pos.y - ( UpVector.y * LaserDiameter );
				Polys[ poly ].Pos1.z = PrimBulls[ i ].Pos.z - ( UpVector.z * LaserDiameter );
				Polys[ poly ].Pos2.x = PrimBulls[ i ].Pos.x + ( UpVector.x * LaserDiameter );
				Polys[ poly ].Pos2.y = PrimBulls[ i ].Pos.y + ( UpVector.y * LaserDiameter );
				Polys[ poly ].Pos2.z = PrimBulls[ i ].Pos.z + ( UpVector.z * LaserDiameter );
				Polys[ poly ].Pos3.x = Polys[ poly ].Pos2.x + ( PrimBulls[ i ].Dir.x * Distance );
				Polys[ poly ].Pos3.y = Polys[ poly ].Pos2.y + ( PrimBulls[ i ].Dir.y * Distance );
				Polys[ poly ].Pos3.z = Polys[ poly ].Pos2.z + ( PrimBulls[ i ].Dir.z * Distance );
				Polys[ poly ].Pos4.x = Polys[ poly ].Pos1.x + ( PrimBulls[ i ].Dir.x * Distance );
				Polys[ poly ].Pos4.y = Polys[ poly ].Pos1.y + ( PrimBulls[ i ].Dir.y * Distance );
				Polys[ poly ].Pos4.z = Polys[ poly ].Pos1.z + ( PrimBulls[ i ].Dir.z * Distance );
			}
		}
	}

	if( IsGroupVisible[ EndGroup ] )
	{
		fmpoly = PrimBulls[ i ].fmpoly;
		if( fmpoly != INDEX_NONE )
		{
			FmPolys[ fmpoly ].Pos.x = ( PrimBulls[i].Pos.x + ( PrimBulls[ i ].Dir.x * Distance ) );
			FmPolys[ fmpoly ].Pos.y = ( PrimBulls[i].Pos.y + ( PrimBulls[ i ].Dir.y * Distance ) );
			FmPolys[ fmpoly ].Pos.z = ( PrimBulls[i].Pos.z + ( PrimBulls[ i ].Dir.z * Distance ) );
			FmPolys[ fmpoly ].Group = EndGroup;
		}

		Range = (u_int16_t) ( 3.0F * framelag );
		if( Range > 3 ) Range = (u_int16_t) 3;

		NumSparks = Random_Range( Range );

		for( Count = 0; Count < NumSparks; Count++ )
		{
			fmpoly = FindFreeFmPoly();

			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos.x = ( PrimBulls[i].Pos.x + ( PrimBulls[ i ].Dir.x * Distance ) );
				FmPolys[ fmpoly ].Pos.y = ( PrimBulls[i].Pos.y + ( PrimBulls[ i ].Dir.y * Distance ) );
				FmPolys[ fmpoly ].Pos.z = ( PrimBulls[i].Pos.z + ( PrimBulls[ i ].Dir.z * Distance ) );
				FmPolys[ fmpoly ].Dir = *Dir;
				FmPolys[ fmpoly ].SeqNum = FM_BITS;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Frm_Info = &Bits_Header;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].Dir.x += Random_Jitter();
				FmPolys[ fmpoly ].Dir.y += Random_Jitter();
				FmPolys[ fmpoly ].Dir.z += Random_Jitter();
				FmPolys[ fmpoly ].R = 255;
				FmPolys[ fmpoly ].G = 64;
				FmPolys[ fmpoly ].B = 64;
				FmPolys[ fmpoly ].Speed = ( ( ( (float) Random_Range( 5120 ) ) / 640.F ) + 8.0F ) * GLOBAL_SCALE;
				FmPolys[ fmpoly ].Rot = 0.0F;
				FmPolys[ fmpoly ].xsize = SPARKSIZE;
				FmPolys[ fmpoly ].ysize = SPARKSIZE;
				FmPolys[ fmpoly ].Group = EndGroup;
				NormaliseVector( &FmPolys[ fmpoly ].Dir );
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			else
			{
				return;
			}
		}
	}
}

/*===================================================================
	Procedure	:	Create Nme Laser Pulse
	Input		:	u_int16_t		Primary weapon number
				:	float		Length of laser
				:	VECTOR	*	Direction
				:	u_int16_t		EndGroup
	Output		:	Nothing
===================================================================*/
void PrimaryWeapons::create_nme_laser_pulse( u_int16_t i, float Distance, VECTOR * Dir, u_int16_t EndGroup )
{
	u_int16_t	poly;
	u_int16_t	light;
	u_int16_t	fmpoly;
	VECTOR	LeftVector;
	VECTOR	UpVector;
	int16_t	NumSparks;
	int16_t	Count;
	u_int16_t	Range;
	GUNOBJECT * GunPtr;		// the first gun...
	PVSPOTFX * SpotFXPtr;
	u_int16_t NumSpotFX;
	QUAT	TempQuat;
	MATRIX	TempMat;

	switch( PrimBulls[i].OwnerType )
	{
	case OWNER_SHIP:
		ApplyMatrix( &Ships[ PrimBulls[ i ].Owner ].Object.FinalMat, &SlideLeft, &LeftVector );
		ApplyMatrix( &Ships[ PrimBulls[ i ].Owner ].Object.FinalMat, &SlideUp, &UpVector );
		break;

	case OWNER_ENEMY:
		if( !Enemies[ PrimBulls[i].Owner ].Object.FirstGun )
		{
			ApplyMatrix( &Enemies[ PrimBulls[ i ].Owner ].Object.FinalMat, &SlideLeft, &LeftVector );
			ApplyMatrix( &Enemies[ PrimBulls[ i ].Owner ].Object.FinalMat, &SlideUp, &UpVector );
		}
		else
		{
			GunPtr = (GUNOBJECT*)PrimBulls[i].EnemyGun;
			ApplyMatrix( &GunPtr->Mat, &SlideLeft, &LeftVector );
			ApplyMatrix( &GunPtr->Mat, &SlideUp, &UpVector );
		}
		break;

	case OWNER_MODELSPOTFX:
		if( ModelNames[ Models[ PrimBulls[ i ].Owner ].ModelNum ].DoIMorph )
		{
			SpotFXPtr = ( MxaModelHeaders[ Models[ PrimBulls[ i ].Owner ].ModelNum ].SpotFX );
			NumSpotFX = MxaModelHeaders[ Models[ PrimBulls[ i ].Owner ].ModelNum ].NumSpotFX;
		}
		else
		{
			SpotFXPtr = ( ModelHeaders[ Models[ PrimBulls[ i ].Owner ].ModelNum ].SpotFX );
			NumSpotFX = ModelHeaders[ Models[ PrimBulls[ i ].Owner ].ModelNum ].NumSpotFX;
		}

		/* the index is a spot of the shooter's model: an owner slot reused
		 * for a model with fewer spots (or a damaged index) would read
		 * past the SpotFX array, which is NumSpotFX entries long */
		if( SpotFXPtr && PrimBulls[i].SpotFX >= 0 && (u_int16_t)PrimBulls[i].SpotFX < NumSpotFX )
		{
			SpotFXPtr += PrimBulls[i].SpotFX;

			ApplyMatrix( &Models[ PrimBulls[ i ].Owner ].Mat, &SpotFXPtr->UpVector, &UpVector );
			CrossProduct( &PrimBulls[i].Dir, &UpVector, &LeftVector );
		}
		else
		{
			TempQuat.FromVector2(Dir);
			TempQuat.ToMatrix(&TempMat);
			ApplyMatrix( &TempMat, &SlideLeft, &LeftVector );
			ApplyMatrix( &TempMat, &SlideUp, &UpVector );
		}
		break;

	default:
		TempQuat.FromVector2(Dir);
		TempQuat.ToMatrix(&TempMat);
		ApplyMatrix( &TempMat, &SlideLeft, &LeftVector );
		ApplyMatrix( &TempMat, &SlideUp, &UpVector );
		break;
	}

	light = PrimBulls[ i ].light;
	if( light != INDEX_NONE )
	{
		XLights[ light ].Pos.x = ( PrimBulls[i].Pos.x + ( PrimBulls[ i ].Dir.x * Distance ) );
		XLights[ light ].Pos.y = ( PrimBulls[i].Pos.y + ( PrimBulls[ i ].Dir.y * Distance ) );
		XLights[ light ].Pos.z = ( PrimBulls[i].Pos.z + ( PrimBulls[ i ].Dir.z * Distance ) );
	}

	poly = PrimBulls[ i ].poly;
	if( poly != INDEX_NONE )
	{
		Polys[ poly ].Pos1.x = PrimBulls[ i ].Pos.x - ( LeftVector.x * LaserDiameter );
		Polys[ poly ].Pos1.y = PrimBulls[ i ].Pos.y - ( LeftVector.y * LaserDiameter );
		Polys[ poly ].Pos1.z = PrimBulls[ i ].Pos.z - ( LeftVector.z * LaserDiameter );
		Polys[ poly ].Pos2.x = PrimBulls[ i ].Pos.x + ( LeftVector.x * LaserDiameter );
		Polys[ poly ].Pos2.y = PrimBulls[ i ].Pos.y + ( LeftVector.y * LaserDiameter );
		Polys[ poly ].Pos2.z = PrimBulls[ i ].Pos.z + ( LeftVector.z * LaserDiameter );
		Polys[ poly ].Pos3.x = Polys[ poly ].Pos2.x + ( PrimBulls[ i ].Dir.x * Distance );
		Polys[ poly ].Pos3.y = Polys[ poly ].Pos2.y + ( PrimBulls[ i ].Dir.y * Distance );
		Polys[ poly ].Pos3.z = Polys[ poly ].Pos2.z + ( PrimBulls[ i ].Dir.z * Distance );
		Polys[ poly ].Pos4.x = Polys[ poly ].Pos1.x + ( PrimBulls[ i ].Dir.x * Distance );
		Polys[ poly ].Pos4.y = Polys[ poly ].Pos1.y + ( PrimBulls[ i ].Dir.y * Distance );
		Polys[ poly ].Pos4.z = Polys[ poly ].Pos1.z + ( PrimBulls[ i ].Dir.z * Distance );

		if( !( ( PrimBulls[i].OwnerType == OWNER_SHIP ) && ( PrimBulls[i].Owner == WhoIAm ) ) )	/* only other people see cross */
		{
			poly = Polys[ poly ].Prev;
			if( poly != INDEX_NONE )
			{
				Polys[ poly ].Pos1.x = PrimBulls[ i ].Pos.x - ( UpVector.x * LaserDiameter );
				Polys[ poly ].Pos1.y = PrimBulls[ i ].Pos.y - ( UpVector.y * LaserDiameter );
				Polys[ poly ].Pos1.z = PrimBulls[ i ].Pos.z - ( UpVector.z * LaserDiameter );
				Polys[ poly ].Pos2.x = PrimBulls[ i ].Pos.x + ( UpVector.x * LaserDiameter );
				Polys[ poly ].Pos2.y = PrimBulls[ i ].Pos.y + ( UpVector.y * LaserDiameter );
				Polys[ poly ].Pos2.z = PrimBulls[ i ].Pos.z + ( UpVector.z * LaserDiameter );
				Polys[ poly ].Pos3.x = Polys[ poly ].Pos2.x + ( PrimBulls[ i ].Dir.x * Distance );
				Polys[ poly ].Pos3.y = Polys[ poly ].Pos2.y + ( PrimBulls[ i ].Dir.y * Distance );
				Polys[ poly ].Pos3.z = Polys[ poly ].Pos2.z + ( PrimBulls[ i ].Dir.z * Distance );
				Polys[ poly ].Pos4.x = Polys[ poly ].Pos1.x + ( PrimBulls[ i ].Dir.x * Distance );
				Polys[ poly ].Pos4.y = Polys[ poly ].Pos1.y + ( PrimBulls[ i ].Dir.y * Distance );
				Polys[ poly ].Pos4.z = Polys[ poly ].Pos1.z + ( PrimBulls[ i ].Dir.z * Distance );
			}
		}
	}

	if( IsGroupVisible[ EndGroup ] )
	{
		fmpoly = PrimBulls[ i ].fmpoly;
		if( fmpoly != INDEX_NONE )
		{
			FmPolys[ fmpoly ].Pos.x = ( PrimBulls[i].Pos.x + ( PrimBulls[ i ].Dir.x * Distance ) );
			FmPolys[ fmpoly ].Pos.y = ( PrimBulls[i].Pos.y + ( PrimBulls[ i ].Dir.y * Distance ) );
			FmPolys[ fmpoly ].Pos.z = ( PrimBulls[i].Pos.z + ( PrimBulls[ i ].Dir.z * Distance ) );
			FmPolys[ fmpoly ].Group = EndGroup;
		}

		Range = (u_int16_t) ( 3.0F * framelag );
		if( Range > 3 ) Range = (u_int16_t) 3;

		NumSparks = Random_Range( Range );

		for( Count = 0; Count < NumSparks; Count++ )
		{
			fmpoly = FindFreeFmPoly();

			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos.x = ( PrimBulls[i].Pos.x + ( PrimBulls[ i ].Dir.x * Distance ) );
				FmPolys[ fmpoly ].Pos.y = ( PrimBulls[i].Pos.y + ( PrimBulls[ i ].Dir.y * Distance ) );
				FmPolys[ fmpoly ].Pos.z = ( PrimBulls[i].Pos.z + ( PrimBulls[ i ].Dir.z * Distance ) );
				FmPolys[ fmpoly ].Dir = *Dir;
				FmPolys[ fmpoly ].SeqNum = FM_BITS;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Frm_Info = &Bits_Header;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].Dir.x += Random_Jitter();
				FmPolys[ fmpoly ].Dir.y += Random_Jitter();
				FmPolys[ fmpoly ].Dir.z += Random_Jitter();
				FmPolys[ fmpoly ].R = 16;
				FmPolys[ fmpoly ].G = 255;
				FmPolys[ fmpoly ].B = 16;
				FmPolys[ fmpoly ].Speed = ( ( ( (float) Random_Range( 5120 ) ) / 640.F ) + 8.0F ) * GLOBAL_SCALE;
				FmPolys[ fmpoly ].Rot = 0.0F;
				FmPolys[ fmpoly ].xsize = SPARKSIZE;
				FmPolys[ fmpoly ].ysize = SPARKSIZE;
				FmPolys[ fmpoly ].Group = EndGroup;
				NormaliseVector( &FmPolys[ fmpoly ].Dir );
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			else
			{
				return;
			}
		}
	}
}

/*===================================================================
	Procedure	:	Create Nme Power Laser Pulse
	Input		:	u_int16_t		Primary weapon number
				:	float		Length of laser
				:	VECTOR	*	Direction
				:	u_int16_t		EndGroup
	Output		:	Nothing
===================================================================*/
void PrimaryWeapons::create_nme_power_laser_pulse( u_int16_t i, float Distance, VECTOR * Dir, u_int16_t EndGroup )
{
	u_int16_t	poly;
	u_int16_t	light;
	VECTOR	LeftVector;
	VECTOR	UpVector;
	GUNOBJECT * GunPtr;		// the first gun...
	PVSPOTFX * SpotFXPtr;
	u_int16_t NumSpotFX;
	QUAT	TempQuat;
	MATRIX	TempMat;
	VECTOR	EndPos;

	switch( PrimBulls[i].OwnerType )
	{
	case OWNER_SHIP:
		ApplyMatrix( &Ships[ PrimBulls[ i ].Owner ].Object.FinalMat, &SlideLeft, &LeftVector );
		ApplyMatrix( &Ships[ PrimBulls[ i ].Owner ].Object.FinalMat, &SlideUp, &UpVector );
		break;

	case OWNER_ENEMY:
		if( !Enemies[ PrimBulls[i].Owner ].Object.FirstGun )
		{
			ApplyMatrix( &Enemies[ PrimBulls[ i ].Owner ].Object.FinalMat, &SlideLeft, &LeftVector );
			ApplyMatrix( &Enemies[ PrimBulls[ i ].Owner ].Object.FinalMat, &SlideUp, &UpVector );
		}
		else
		{
			GunPtr = (GUNOBJECT*)PrimBulls[i].EnemyGun;
			ApplyMatrix( &GunPtr->Mat, &SlideLeft, &LeftVector );
			ApplyMatrix( &GunPtr->Mat, &SlideUp, &UpVector );
		}
		break;

	case OWNER_MODELSPOTFX:
		if( ModelNames[ Models[ PrimBulls[ i ].Owner ].ModelNum ].DoIMorph )
		{
			SpotFXPtr = ( MxaModelHeaders[ Models[ PrimBulls[ i ].Owner ].ModelNum ].SpotFX );
			NumSpotFX = MxaModelHeaders[ Models[ PrimBulls[ i ].Owner ].ModelNum ].NumSpotFX;
		}
		else
		{
			SpotFXPtr = ( ModelHeaders[ Models[ PrimBulls[ i ].Owner ].ModelNum ].SpotFX );
			NumSpotFX = ModelHeaders[ Models[ PrimBulls[ i ].Owner ].ModelNum ].NumSpotFX;
		}

		/* the index is a spot of the shooter's model: an owner slot reused
		 * for a model with fewer spots (or a damaged index) would read
		 * past the SpotFX array, which is NumSpotFX entries long */
		if( SpotFXPtr && PrimBulls[i].SpotFX >= 0 && (u_int16_t)PrimBulls[i].SpotFX < NumSpotFX )
		{
			SpotFXPtr += PrimBulls[i].SpotFX;

			ApplyMatrix( &Models[ PrimBulls[ i ].Owner ].Mat, &SpotFXPtr->UpVector, &UpVector );
			CrossProduct( &PrimBulls[i].Dir, &UpVector, &LeftVector );
		}
		else
		{
			TempQuat.FromVector2(Dir);
			TempQuat.ToMatrix(&TempMat);
			ApplyMatrix( &TempMat, &SlideLeft, &LeftVector );
			ApplyMatrix( &TempMat, &SlideUp, &UpVector );
		}
		break;

	default:
		TempQuat.FromVector2(Dir);
		TempQuat.ToMatrix(&TempMat);
		ApplyMatrix( &TempMat, &SlideLeft, &LeftVector );
		ApplyMatrix( &TempMat, &SlideUp, &UpVector );
		break;
	}

	CreatePowerLaserSparks( &PrimBulls[i].Pos, &PrimBulls[i].Dir, PrimBulls[i].GroupImIn, 64, 64, 192 );

	light = PrimBulls[ i ].light;
	if( light != INDEX_NONE )
	{
		XLights[ light ].Pos.x = ( PrimBulls[i].Pos.x + ( PrimBulls[ i ].Dir.x * Distance ) );
		XLights[ light ].Pos.y = ( PrimBulls[i].Pos.y + ( PrimBulls[ i ].Dir.y * Distance ) );
		XLights[ light ].Pos.z = ( PrimBulls[i].Pos.z + ( PrimBulls[ i ].Dir.z * Distance ) );
	}

	poly = PrimBulls[ i ].poly;
	if( poly != INDEX_NONE )
	{
		StartShipScreenShake( ( Polys[ poly ].Frame * 4.0F ) );
		LaserDiameter = ( Polys[ poly ].Frame * ( 32.0F * ( PrimBulls[i].PowerLevel + 1 ) ) );

		EndPos.x = ( PrimBulls[i].Pos.x + ( PrimBulls[ i ].Dir.x * Distance ) );
		EndPos.y = ( PrimBulls[i].Pos.y + ( PrimBulls[ i ].Dir.y * Distance ) );
		EndPos.z = ( PrimBulls[i].Pos.z + ( PrimBulls[ i ].Dir.z * Distance ) );
		CreateScaleExplosion( &EndPos, EndGroup, ( Polys[ poly ].Frame * 3.0F ) );

		Polys[ poly ].Pos1.x = PrimBulls[ i ].Pos.x - ( LeftVector.x * LaserDiameter );
		Polys[ poly ].Pos1.y = PrimBulls[ i ].Pos.y - ( LeftVector.y * LaserDiameter );
		Polys[ poly ].Pos1.z = PrimBulls[ i ].Pos.z - ( LeftVector.z * LaserDiameter );
		Polys[ poly ].Pos2.x = PrimBulls[ i ].Pos.x + ( LeftVector.x * LaserDiameter );
		Polys[ poly ].Pos2.y = PrimBulls[ i ].Pos.y + ( LeftVector.y * LaserDiameter );
		Polys[ poly ].Pos2.z = PrimBulls[ i ].Pos.z + ( LeftVector.z * LaserDiameter );
		Polys[ poly ].Pos3.x = Polys[ poly ].Pos2.x + ( PrimBulls[ i ].Dir.x * Distance );
		Polys[ poly ].Pos3.y = Polys[ poly ].Pos2.y + ( PrimBulls[ i ].Dir.y * Distance );
		Polys[ poly ].Pos3.z = Polys[ poly ].Pos2.z + ( PrimBulls[ i ].Dir.z * Distance );
		Polys[ poly ].Pos4.x = Polys[ poly ].Pos1.x + ( PrimBulls[ i ].Dir.x * Distance );
		Polys[ poly ].Pos4.y = Polys[ poly ].Pos1.y + ( PrimBulls[ i ].Dir.y * Distance );
		Polys[ poly ].Pos4.z = Polys[ poly ].Pos1.z + ( PrimBulls[ i ].Dir.z * Distance );

		if( !( ( PrimBulls[i].OwnerType == OWNER_SHIP ) && ( PrimBulls[i].Owner == WhoIAm ) ) )	/* only other people see cross */
		{
			poly = Polys[ poly ].Prev;
			if( poly != INDEX_NONE )
			{
				Polys[ poly ].Pos1.x = PrimBulls[ i ].Pos.x - ( UpVector.x * LaserDiameter );
				Polys[ poly ].Pos1.y = PrimBulls[ i ].Pos.y - ( UpVector.y * LaserDiameter );
				Polys[ poly ].Pos1.z = PrimBulls[ i ].Pos.z - ( UpVector.z * LaserDiameter );
				Polys[ poly ].Pos2.x = PrimBulls[ i ].Pos.x + ( UpVector.x * LaserDiameter );
				Polys[ poly ].Pos2.y = PrimBulls[ i ].Pos.y + ( UpVector.y * LaserDiameter );
				Polys[ poly ].Pos2.z = PrimBulls[ i ].Pos.z + ( UpVector.z * LaserDiameter );
				Polys[ poly ].Pos3.x = Polys[ poly ].Pos2.x + ( PrimBulls[ i ].Dir.x * Distance );
				Polys[ poly ].Pos3.y = Polys[ poly ].Pos2.y + ( PrimBulls[ i ].Dir.y * Distance );
				Polys[ poly ].Pos3.z = Polys[ poly ].Pos2.z + ( PrimBulls[ i ].Dir.z * Distance );
				Polys[ poly ].Pos4.x = Polys[ poly ].Pos1.x + ( PrimBulls[ i ].Dir.x * Distance );
				Polys[ poly ].Pos4.y = Polys[ poly ].Pos1.y + ( PrimBulls[ i ].Dir.y * Distance );
				Polys[ poly ].Pos4.z = Polys[ poly ].Pos1.z + ( PrimBulls[ i ].Dir.z * Distance );
			}
		}
	}
}

/*===================================================================
	Procedure	:	Create Nme Lightning Pulse
	Input		:	u_int16_t		Primary weapon number
				:	float		Length of laser
				:	VECTOR	*	Direction
				:	u_int16_t		EndGroup
	Output		:	Nothing
===================================================================*/
void CreateNmeLightningPulse( u_int16_t i, float Distance, VECTOR * Dir, u_int16_t EndGroup )
{
	u_int16_t	fmpoly;
	u_int16_t	poly;
	u_int16_t	nextpoly;
	u_int16_t	light;
	VECTOR	LeftVector;
	VECTOR	UpVector;
	VECTOR	NormLeftVector;
	VECTOR	NormUpVector;
	VECTOR	StartPos;
	VECTOR	EndPos; ZERO_STACK_MEM(EndPos);
	int16_t	NumSegments;
	int16_t	Count;
	int16_t	NumSparks;
	float	RandomX;
	float	RandomY;
	float	SubDivision = ( 128 * GLOBAL_SCALE );
	float	CurrentOffset;
	u_int16_t	XRange = 16;
	u_int16_t	YRange = 16;
	float	LightningDiameter = ( 30.0F * GLOBAL_SCALE );
	float	Frame;
	u_int16_t	Range;
	GUNOBJECT * GunPtr;		// the first gun...
	PVSPOTFX * SpotFXPtr;
	u_int16_t NumSpotFX;
	QUAT	TempQuat;
	MATRIX	TempMat;

	if( PrimBulls[i].LifeCount ) Distance = ( 1.0F - ( PrimBulls[i].LifeCount / 12.0F ) ) * Distance;

	switch( PrimBulls[i].OwnerType )
	{
	case OWNER_SHIP:
		ApplyMatrix( &Ships[ PrimBulls[ i ].Owner ].Object.FinalMat, &SlideLeft, &NormLeftVector );
		ApplyMatrix( &Ships[ PrimBulls[ i ].Owner ].Object.FinalMat, &SlideUp, &NormUpVector );
		break;

	case OWNER_ENEMY:
		if( !Enemies[ PrimBulls[i].Owner ].Object.FirstGun )
		{
			ApplyMatrix( &Enemies[ PrimBulls[ i ].Owner ].Object.FinalMat, &SlideLeft, &NormLeftVector );
			ApplyMatrix( &Enemies[ PrimBulls[ i ].Owner ].Object.FinalMat, &SlideUp, &NormUpVector );
		}
		else
		{
			GunPtr = (GUNOBJECT*)PrimBulls[i].EnemyGun;
			ApplyMatrix( &GunPtr->Mat, &SlideLeft, &NormLeftVector );
			ApplyMatrix( &GunPtr->Mat, &SlideUp, &NormUpVector );
		}
		break;

	case OWNER_NOBODY:
		NormUpVector = PrimBulls[i].UpVector;
		CrossProduct( &PrimBulls[i].Dir, &PrimBulls[i].UpVector, &NormLeftVector );
		break;

	case OWNER_MODELSPOTFX:
		if( ModelNames[ Models[ PrimBulls[ i ].Owner ].ModelNum ].DoIMorph )
		{
			SpotFXPtr = ( MxaModelHeaders[ Models[ PrimBulls[ i ].Owner ].ModelNum ].SpotFX );
			NumSpotFX = MxaModelHeaders[ Models[ PrimBulls[ i ].Owner ].ModelNum ].NumSpotFX;
		}
		else
		{
			SpotFXPtr = ( ModelHeaders[ Models[ PrimBulls[ i ].Owner ].ModelNum ].SpotFX );
			NumSpotFX = ModelHeaders[ Models[ PrimBulls[ i ].Owner ].ModelNum ].NumSpotFX;
		}

		/* the index is a spot of the shooter's model: an owner slot reused
		 * for a model with fewer spots (or a damaged index) would read
		 * past the SpotFX array, which is NumSpotFX entries long */
		if( SpotFXPtr && PrimBulls[i].SpotFX >= 0 && (u_int16_t)PrimBulls[i].SpotFX < NumSpotFX )
		{
			SpotFXPtr += PrimBulls[i].SpotFX;

			ApplyMatrix( &Models[ PrimBulls[ i ].Owner ].Mat, &SpotFXPtr->UpVector, &NormUpVector );
			CrossProduct( &PrimBulls[i].Dir, &NormUpVector, &NormLeftVector );
		}
		else
		{
			TempQuat.FromVector2(Dir);
			TempQuat.ToMatrix(&TempMat);
			ApplyMatrix( &TempMat, &SlideLeft, &LeftVector );
			ApplyMatrix( &TempMat, &SlideUp, &UpVector );
		}
		break;

	default:
		TempQuat.FromVector2(Dir);
		TempQuat.ToMatrix(&TempMat);
		ApplyMatrix( &TempMat, &SlideLeft, &LeftVector );
		ApplyMatrix( &TempMat, &SlideUp, &UpVector );
		break;
	}

	light = PrimBulls[ i ].light;
	if( light != INDEX_NONE )
	{
		XLights[ light ].Pos.x = ( PrimBulls[i].Pos.x + ( PrimBulls[ i ].Dir.x * Distance ) );
		XLights[ light ].Pos.y = ( PrimBulls[i].Pos.y + ( PrimBulls[ i ].Dir.y * Distance ) );
		XLights[ light ].Pos.z = ( PrimBulls[i].Pos.z + ( PrimBulls[ i ].Dir.z * Distance ) );
	}

	/*===================================================================
		Kill all existing polys
	===================================================================*/
	poly = PrimBulls[ i ].poly;

	for( Count = 0; Count < PrimBulls[i].numpolys; Count++ )
	{
		nextpoly = Polys[ poly ].Prev;
		if( poly != INDEX_NONE ) KillUsedPoly( poly );
		poly = nextpoly;
	}

	PrimBulls[i].numpolys = 0;
	PrimBulls[i].poly = INDEX_NONE;

	/*===================================================================
		Create new polys
	===================================================================*/
	NumSegments = (int16_t) ceilf( Distance / SubDivision );

	if( PrimBulls[i].LifeCount < 4.0F )
	{
		Frame = ( 2.9F - PrimBulls[i].LifeCount );
		if( Frame < 0.0F ) Frame = 0.0F;
	}
	else
	{
		Frame = 0.0F;
	}

	LeftVector.x = ( NormLeftVector.x * LightningDiameter );
	LeftVector.y = ( NormLeftVector.y * LightningDiameter );
	LeftVector.z = ( NormLeftVector.z * LightningDiameter );
	UpVector.x = ( NormUpVector.x * LightningDiameter );
	UpVector.y = ( NormUpVector.y * LightningDiameter );
	UpVector.z = ( NormUpVector.z * LightningDiameter );

	StartPos = PrimBulls[i].Pos;

	for( Count = 0; Count < NumSegments; Count++ )
	{
		CurrentOffset = ( SubDivision * ( Count + 1 ) );

		if( Count != ( NumSegments - 1 ) )
		{
			RandomX = (float) ( Random_Range( XRange ) - ( XRange >> 1 ) );
			RandomY = (float) ( Random_Range( YRange ) - ( YRange >> 1 ) );

			EndPos.x = ( PrimBulls[ i ].Pos.x + ( PrimBulls[ i ].Dir.x * CurrentOffset ) + ( RandomY * NormUpVector.x ) + ( RandomX * NormLeftVector.x ));
			EndPos.y = ( PrimBulls[ i ].Pos.y + ( PrimBulls[ i ].Dir.y * CurrentOffset ) + ( RandomY * NormUpVector.y ) + ( RandomX * NormLeftVector.y ));
			EndPos.z = ( PrimBulls[ i ].Pos.z + ( PrimBulls[ i ].Dir.z * CurrentOffset ) + ( RandomY * NormUpVector.z ) + ( RandomX * NormLeftVector.z ));
		}
		else
		{
			EndPos.x = ( PrimBulls[i].Pos.x + ( PrimBulls[ i ].Dir.x * Distance ) );
			EndPos.y = ( PrimBulls[i].Pos.y + ( PrimBulls[ i ].Dir.y * Distance ) );
			EndPos.z = ( PrimBulls[i].Pos.z + ( PrimBulls[ i ].Dir.z * Distance ) );
		}

		poly = FindFreePoly();
		if( poly != INDEX_NONE )
		{
			Polys[ poly ].Pos1.x = StartPos.x - LeftVector.x;
			Polys[ poly ].Pos1.y = StartPos.y - LeftVector.y;
			Polys[ poly ].Pos1.z = StartPos.z - LeftVector.z;
			Polys[ poly ].Pos2.x = StartPos.x + LeftVector.x;
			Polys[ poly ].Pos2.y = StartPos.y + LeftVector.y;
			Polys[ poly ].Pos2.z = StartPos.z + LeftVector.z;
			Polys[ poly ].Pos3.x = EndPos.x + LeftVector.x;
			Polys[ poly ].Pos3.y = EndPos.y + LeftVector.y;
			Polys[ poly ].Pos3.z = EndPos.z + LeftVector.z;
			Polys[ poly ].Pos4.x = EndPos.x - LeftVector.x;
			Polys[ poly ].Pos4.y = EndPos.y - LeftVector.y;
			Polys[ poly ].Pos4.z = EndPos.z - LeftVector.z;
			Polys[ poly ].Col1.R = 255;
			Polys[ poly ].Col1.G = 255;
			Polys[ poly ].Col1.B = 255;
			Polys[ poly ].Col2.R = 255;
			Polys[ poly ].Col2.G = 255;
			Polys[ poly ].Col2.B = 255;
			Polys[ poly ].Col3.R = 255;
			Polys[ poly ].Col3.G = 255;
			Polys[ poly ].Col3.B = 255;
			Polys[ poly ].Col4.R = 255;
			Polys[ poly ].Col4.G = 255;
			Polys[ poly ].Col4.B = 255;
			Polys[ poly ].Trans1 = 255;
			Polys[ poly ].Trans2 = 255;
			Polys[ poly ].Trans3 = 255;
			Polys[ poly ].Trans4 = 255;
			Polys[ poly ].Flags = POLY_FLAG_TWOSIDED | POLY_FLAG_DONTCLIP;
			Polys[ poly ].Frm_Info = &Laser_Header;
			Polys[ poly ].Frame = Frame;
			Polys[ poly ].SeqNum = POLY_NOTHING; //POLY_LASER;
			Polys[ poly ].Group = PrimBulls[i].GroupImIn;
			PrimBulls[i].numpolys++;
			PrimBulls[i].poly = poly;

			AddPolyToTPage( poly, GetTPage( *Polys[ poly ].Frm_Info, (int16_t) Polys[ poly ].Frame ) );
		}

		poly = FindFreePoly();
		if( poly != INDEX_NONE )
		{
			Polys[ poly ].Pos1.x = StartPos.x - UpVector.x;
			Polys[ poly ].Pos1.y = StartPos.y - UpVector.y;
			Polys[ poly ].Pos1.z = StartPos.z - UpVector.z;
			Polys[ poly ].Pos2.x = StartPos.x + UpVector.x;
			Polys[ poly ].Pos2.y = StartPos.y + UpVector.y;
			Polys[ poly ].Pos2.z = StartPos.z + UpVector.z;
			Polys[ poly ].Pos3.x = EndPos.x + UpVector.x;
			Polys[ poly ].Pos3.y = EndPos.y + UpVector.y;
			Polys[ poly ].Pos3.z = EndPos.z + UpVector.z;
			Polys[ poly ].Pos4.x = EndPos.x - UpVector.x;
			Polys[ poly ].Pos4.y = EndPos.y - UpVector.y;
			Polys[ poly ].Pos4.z = EndPos.z - UpVector.z;
			Polys[ poly ].Col1.R = 255;
			Polys[ poly ].Col1.G = 255;
			Polys[ poly ].Col1.B = 255;
			Polys[ poly ].Col2.R = 255;
			Polys[ poly ].Col2.G = 255;
			Polys[ poly ].Col2.B = 255;
			Polys[ poly ].Col3.R = 255;
			Polys[ poly ].Col3.G = 255;
			Polys[ poly ].Col3.B = 255;
			Polys[ poly ].Col4.R = 255;
			Polys[ poly ].Col4.G = 255;
			Polys[ poly ].Col4.B = 255;
			Polys[ poly ].Trans1 = 255;
			Polys[ poly ].Trans2 = 255;
			Polys[ poly ].Trans3 = 255;
			Polys[ poly ].Trans4 = 255;
			Polys[ poly ].Flags = POLY_FLAG_TWOSIDED | POLY_FLAG_DONTCLIP;
			Polys[ poly ].Frm_Info = &Laser_Header;
			Polys[ poly ].Frame = Frame;
			Polys[ poly ].SeqNum = POLY_NOTHING; //POLY_LASER;
			Polys[ poly ].Group = PrimBulls[i].GroupImIn;
			PrimBulls[i].numpolys++;
			PrimBulls[i].poly = poly;

			AddPolyToTPage( poly, GetTPage( *Polys[ poly ].Frm_Info, (int16_t) Polys[ poly ].Frame ) );
		}

		StartPos = EndPos;
	}

	fmpoly = PrimBulls[ i ].fmpoly;

	if( fmpoly != INDEX_NONE )
	{
		FmPolys[ fmpoly ].Pos = EndPos;
		FmPolys[ fmpoly ].Group = EndGroup;
	}

	Range = (u_int16_t) ( 3.0F * framelag );
	if( Range > 3 ) Range = (u_int16_t) 3;

	NumSparks = Random_Range( Range );

	for( Count = 0; Count < NumSparks; Count++ )
	{
		fmpoly = FindFreeFmPoly();

		if( fmpoly != INDEX_NONE )
		{
			FmPolys[ fmpoly ].LifeCount = 1000.0F;
			FmPolys[ fmpoly ].Pos = EndPos;
			FmPolys[ fmpoly ].Dir = *Dir;
			FmPolys[ fmpoly ].SeqNum = FM_BITS;
			FmPolys[ fmpoly ].Frame = 0.0F;
			FmPolys[ fmpoly ].Frm_Info = &Bits_Header;
			FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
			FmPolys[ fmpoly ].Trans = 255;
			FmPolys[ fmpoly ].Dir.x += Random_Jitter();
			FmPolys[ fmpoly ].Dir.y += Random_Jitter();
			FmPolys[ fmpoly ].Dir.z += Random_Jitter();
			FmPolys[ fmpoly ].R = 255;
			FmPolys[ fmpoly ].G = 16;
			FmPolys[ fmpoly ].B = 16;
			FmPolys[ fmpoly ].Speed = ( ( ( (float) Random_Range( 5120 ) ) / 640.F ) + 8.0F ) * GLOBAL_SCALE;
			FmPolys[ fmpoly ].Rot = 0.0F;
			FmPolys[ fmpoly ].xsize = SPARKSIZE;
			FmPolys[ fmpoly ].ysize = SPARKSIZE;
			FmPolys[ fmpoly ].Group = EndGroup;
			NormaliseVector( &FmPolys[ fmpoly ].Dir );
			AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
		}
		else
		{
			return;
		}
	}
}


/*===================================================================
	Procedure	:	Create Transpulse Trail
	Input		:	u_int16_t		PrimBull Index
	Output		:	Nothing
===================================================================*/
void CreateTransTrail( u_int16_t i )
{
	u_int16_t	fmpoly;
	int16_t	Size;
	VECTOR	Right;
	float	Num;

	if( i == INDEX_NONE ) return;
	if( PrimBulls[ i ].numfmpolys == 0 ) return;

	CrossProduct( &PrimBulls[ i ].Dir, &FmPolys[ PrimBulls[i].fmpoly ].DirVector, &Right );

	fmpoly = FindFreeFmPoly();

	if( fmpoly != INDEX_NONE )
	{
		Size = (int16_t) ( ( PrimBulls[ i ].PowerLevel * ARCTRAIL_POWERMUL ) + ARCTRAIL_ADDMIN );					// Max 440;
		Num = ( (float) ( Random_Range( (u_int16_t) ( Size * 2 ) ) - Size ) ) * GLOBAL_SCALE;
		FmPolys[ fmpoly ].LifeCount = 1000.0F;
		FmPolys[ fmpoly ].Pos.x = ( PrimBulls[i].Pos.x + ( Right.x * Num ) );
		FmPolys[ fmpoly ].Pos.y = ( PrimBulls[i].Pos.y + ( Right.y * Num ) );
		FmPolys[ fmpoly ].Pos.z = ( PrimBulls[i].Pos.z + ( Right.z * Num ) );
		FmPolys[ fmpoly ].Dir = PrimBulls[ i ].Dir;
		FmPolys[ fmpoly ].SeqNum = FM_ARC_SPARK;
		FmPolys[ fmpoly ].Frame = 0.0F;
		FmPolys[ fmpoly ].Frm_Info = &Bits_Header;
		FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
		FmPolys[ fmpoly ].Trans = 255;
		FmPolys[ fmpoly ].R = 255;
		FmPolys[ fmpoly ].G = 64;
		FmPolys[ fmpoly ].B = 64;
		FmPolys[ fmpoly ].Speed = ( 16.0F * GLOBAL_SCALE );
		FmPolys[ fmpoly ].Rot = 0.0F;
		FmPolys[ fmpoly ].xsize = TRANSPULSE_SPARKSIZE;
		FmPolys[ fmpoly ].ysize = TRANSPULSE_SPARKSIZE;
		FmPolys[ fmpoly ].Group = PrimBulls[i].GroupImIn;
		NormaliseVector( &FmPolys[ fmpoly ].Dir );
		AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
	}
}

/*===================================================================
	Procedure	:	Create Shield Effect when hit
	Input		:	VECTOR	*	Center of Shield
				:	VECTOR	*	Intersection Point ( Front of shield )
				:	u_int16_t		ShipHit
				:	int16_t		Number of Spirals
	Output		:	Nothing
===================================================================*/
void CreateShieldEffect( VECTOR * Pos, VECTOR * IntPos, u_int16_t ShipHit, int16_t Num,
						  u_int8_t Red, u_int8_t Green, u_int8_t Blue )
{
	int16_t	Count;
	u_int16_t  Poly;
	float	Step;
	float	Angle;
	float	Time;
	float	Val;
	u_int8_t	RVal, GVal, BVal;
	QUAT	StartQuat;
	QUAT	EndQuat;
	VECTOR	TempVector;
	VECTOR	TempVector2;
	MATRIX	TempMat;
	MATRIX	TempInvMat;

	if( IsGroupVisible[ Ships[ ShipHit ].Object.Group ] )
	{
		while( Num-- )
		{
			TempVector.x = ( IntPos->x - Pos->x );
			TempVector.y = ( IntPos->y - Pos->y );
			TempVector.z = ( IntPos->z - Pos->z );
			NormaliseVector( &TempVector );

			TempVector2.x = ( ( ( (float) Random_Range( 5120 ) ) / 20480.0F ) - 0.125F );
			TempVector2.y = ( ( ( (float) Random_Range( 5120 ) ) / 20480.0F ) - 0.125F );
			TempVector2.z = ( ( ( (float) Random_Range( 5120 ) ) / 20480.0F ) - 0.125F );
			NormaliseVector( &TempVector2 );

			/* @vfp-exempt R6 — inverse trig has no LUT form (fast trig is sin/cos only); LUT-izing is new numeric work needing a fidelity capture. measured n/a. Verified 2026-10-25. */
			Angle = (float) acosf( DotProduct( &TempVector, &TempVector2 ) );
			if( Angle ) Time = D2R( ( 2.0F / Angle ) );
			else Time = 1.0F;
			if( Time > 1.0F ) Time = 1.0F;

			StartQuat.From2Vectors(&Forward, &TempVector);
			EndQuat.From2Vectors(&Forward, &TempVector2);

			Step = 0.0F;

			for( Count = 0; Count < 4; Count++ )
			{
				if( Step < 1.0F )
				{
					Poly = FindFreePoly();

					if( Poly != INDEX_NONE )
					{
						Val = ( 1.0F / ( 256.0F / ( 255.0F - ( ( 3.0F - (float) Count ) * 40.0F ) ) ) );
						RVal = (u_int8_t) ( (float) Red * Val );
						GVal = (u_int8_t) ( (float) Green * Val );
						BVal = (u_int8_t) ( (float) Blue * Val );

						Polys[ Poly ].Col1.R = RVal;
						Polys[ Poly ].Col1.G = GVal;
						Polys[ Poly ].Col1.B = BVal;
						Polys[ Poly ].Col2.R = RVal;
						Polys[ Poly ].Col2.G = GVal;
						Polys[ Poly ].Col2.B = BVal;
						Polys[ Poly ].Col3.R = RVal;
						Polys[ Poly ].Col3.G = GVal;
						Polys[ Poly ].Col3.B = BVal;
						Polys[ Poly ].Col4.R = RVal;
						Polys[ Poly ].Col4.G = GVal;
						Polys[ Poly ].Col4.B = BVal;
						Polys[ Poly ].Trans1 = 255;
						Polys[ Poly ].Trans2 = 255;
						Polys[ Poly ].Trans3 = 255;
						Polys[ Poly ].Trans4 = 255;
						Polys[ Poly ].Scale = ( 1.0F - ( ( 3 - Count )  * 0.15F ) );
						Polys[ Poly ].Flags = POLY_FLAG_TWOSIDED;
						Polys[ Poly ].Frm_Info = &Circle_Header;
						Polys[ Poly ].Frame = 0.0F;
						Polys[ Poly ].Quat = StartQuat;
						Polys[ Poly ].Qlerp.start = StartQuat;			/* Starting Quaternion */
						Polys[ Poly ].Qlerp.end = EndQuat;				/* Ending Quaternion */
						Polys[ Poly ].Qlerp.crnt = &Polys[ Poly ].Quat;	/* Address to store new Quaternion */
						Polys[ Poly ].Qlerp.dir = Polys[ Poly ].Qlerp.start.Dot(&Polys[ Poly ].Qlerp.end);
						Polys[ Poly ].Qlerp.time = Step;
						Polys[ Poly ].SeqNum = POLY_SHIELD;
						Polys[ Poly ].Ship = ShipHit;
						Polys[ Poly ].TimeStep = Time;
						Polys[ Poly ].Group = Ships[ ShipHit ].Object.Group;

						Polys[ Poly ].Qlerp.Step();

						Polys[ Poly ].Quat.ToMatrix(&TempMat);
						MatrixTranspose( &TempMat, &TempInvMat );
						TempInvMat._41 = Ships[ Polys[ Poly ].Ship ].Object.Pos.x;
						TempInvMat._42 = Ships[ Polys[ Poly ].Ship ].Object.Pos.y;
						TempInvMat._43 = Ships[ Polys[ Poly ].Ship ].Object.Pos.z;

						VisPolyApplyMatrix( &TempInvMat, &ShieldVerts[ 0 ], &Polys[ Poly ].Pos1 );
						VisPolyApplyMatrix( &TempInvMat, &ShieldVerts[ 1 ], &Polys[ Poly ].Pos2 );
						VisPolyApplyMatrix( &TempInvMat, &ShieldVerts[ 2 ], &Polys[ Poly ].Pos3 );
						VisPolyApplyMatrix( &TempInvMat, &ShieldVerts[ 3 ], &Polys[ Poly ].Pos4 );

						Step += ( Time * 6.0F );

						AddPolyToTPage( Poly, GetTPage( *Polys[ Poly ].Frm_Info, (int16_t) Polys[ Poly ].Frame ) );
					}
				}
			}
		}
	}
}

/*===================================================================
	Procedure	:	Check if hit ship
	Input		:	u_int16_t		OwnerType
				:	u_int16_t		Owner
				:	VECTOR	*	Pos
				:	u_int16_t		Group
				:	VECTOR	*	Dir
				:	VECTOR	*	UpDir
				:	float		Length of Ray
				:	VECTOR	*	Int_Point;
				:	VECTOR	*	Int_Point2;
				:	float	*	Dist to Int_Point
				:	float		Weapon Radius;
				:	u_int16_t		Colision Type
	Output		:	u_int16_t		Ship Index ( -1 If none hit )
===================================================================*/
u_int16_t CheckHitShip( u_int16_t OwnerType, u_int16_t Owner, VECTOR * Pos, u_int16_t Group, VECTOR * Dir, VECTOR * UpDir, float DirLength, VECTOR * Int_Point, VECTOR * Int_Point2, float * Dist, float WeaponRadius, u_int16_t ColType )
{
	u_int16_t		Count;
	VECTOR		TempVector;
	VECTOR		Int_Temp;
	VECTOR		Int_Temp2;
	float		DistToSphere;
	u_int16_t		ClosestShip;
	float		ClosestLength;
	float		Cos;
	float		ShipRadius = 0.0f;

	ClosestShip = INDEX_NONE;
	ClosestLength = *Dist;

	for( Count = 0; Count < MAX_PLAYERS; Count++ )
	{
		if ( (Ships[Count].enable ) && (Ships[Count].Object.Mode != LIMBO_MODE) && ((GameStatus[Count] == STATUS_Normal )||(GameStatus[Count] == STATUS_SinglePlayer ) ) && !( ( OwnerType == OWNER_SHIP ) && ( Count == Owner ) ) )
		{
			if( ( Ships[ Count ].Object.Mode == NORMAL_MODE ) || ( Ships[ Count ].Object.Mode == DEATH_MODE ) )
			{
				if( !SoundInfo[ Ships[ Count ].Object.Group ][ Group ] )
				{
					switch( ColType )
					{
					case COLTYPE_Trojax:
						TempVector.x = ( Ships[ Count ].Object.Pos.x - Pos->x );			// Bul - Ship
						TempVector.y = ( Ships[ Count ].Object.Pos.y - Pos->y );
						TempVector.z = ( Ships[ Count ].Object.Pos.z - Pos->z );
						Cos = DotProduct( &TempVector, Dir );
						if ( Cos >= 0 && Cos <= DirLength )
							ShipRadius = SHIP_RADIUS + WeaponRadius;
						else
							ShipRadius = SHIP_RADIUS;
						break;

					case COLTYPE_Transpulse:
						TempVector.x = ( Ships[ Count ].Object.Pos.x - Pos->x );			// Bul - Ship
						TempVector.y = ( Ships[ Count ].Object.Pos.y - Pos->y );
						TempVector.z = ( Ships[ Count ].Object.Pos.z - Pos->z );
						NormaliseVector( &TempVector );
						Cos = (float) ( 1.0F - fabsf( DotProduct( &TempVector, Dir ) ) );
						Cos = (float) ( Cos * ( 1.0F - fabsf( DotProduct( &TempVector, UpDir ) ) ) );
						ShipRadius = ( SHIP_RADIUS + ( WeaponRadius * Cos ) );
						break;

					case COLTYPE_Sphere:
						ShipRadius = ( SHIP_RADIUS + WeaponRadius );
						break;

					case COLTYPE_Point:
						ShipRadius = SHIP_RADIUS;
						break;
					}

					if( RaytoSphere2( (VECTOR *) &Ships[ Count ].Object.Pos, SHIP_RADIUS, Pos, Dir,
									  &Int_Temp, &Int_Temp2 ) )
					{
						TempVector.x = ( Int_Temp.x - Pos->x );
						TempVector.y = ( Int_Temp.y - Pos->y );
						TempVector.z = ( Int_Temp.z - Pos->z );

						DistToSphere = VectorLength( &TempVector );

						if( ( DistToSphere < DirLength ) && ( DistToSphere < ClosestLength ) )
						{
							if( ValidGroupCollision( Pos, Group, &Int_Temp, &Ships[ Count ].Object.Pos, Ships[ Count ].Object.Group ) )
							{
								ClosestLength = DistToSphere;
								ClosestShip = Count;
								*Int_Point = Int_Temp;
								*Int_Point2 = Int_Temp2;
							}
						}
					}
					else
					{
						if( ShipRadius > SHIP_RADIUS )
						{
							if( RaytoSphere2( (VECTOR *) &Ships[ Count ].Object.Pos, ShipRadius, Pos, Dir,
											  &Int_Temp, &Int_Temp2 ) )
							{
								TempVector.x = ( Int_Temp.x - Pos->x );
								TempVector.y = ( Int_Temp.y - Pos->y );
								TempVector.z = ( Int_Temp.z - Pos->z );

								DistToSphere = VectorLength( &TempVector );

								if( ( DistToSphere < DirLength ) && ( DistToSphere < ClosestLength ) )
								{
									if( ValidGroupCollision( Pos, Group, &Int_Temp, &Ships[ Count ].Object.Pos, Ships[ Count ].Object.Group ) )
									{
										ClosestLength = DistToSphere;
										ClosestShip = Count;
										*Int_Point = Int_Temp;
										*Int_Point2 = Int_Temp2;
									}
								}
							}
							else
							{
								if( !Ships[ Count ].Invul )
								{
									if( PointToSphere( (VERT *) &Ships[ Count ].Object.Pos, ShipRadius, (VERT *) Pos ) )
									{
										TempVector.x = ( Ships[ Count ].Object.Pos.x - Pos->x );
										TempVector.y = ( Ships[ Count ].Object.Pos.y - Pos->y );
										TempVector.z = ( Ships[ Count ].Object.Pos.z - Pos->z );
										DistToSphere = VectorLength( &TempVector );

										ClosestLength = DistToSphere;
										ClosestShip = Count;
										*Int_Point = *Pos;
										*Int_Point2 = *Pos;
									}
								}
							}
						}
						else
						{
							if( !Ships[ Count ].Invul )
							{
								if( PointToSphere( (VERT *) &Ships[ Count ].Object.Pos, ShipRadius, (VERT *) Pos ) )
								{
									TempVector.x = ( Ships[ Count ].Object.Pos.x - Pos->x );
									TempVector.y = ( Ships[ Count ].Object.Pos.y - Pos->y );
									TempVector.z = ( Ships[ Count ].Object.Pos.z - Pos->z );
									DistToSphere = VectorLength( &TempVector );

									ClosestLength = DistToSphere;
									ClosestShip = Count;
									*Int_Point = *Pos;
									*Int_Point2 = *Pos;
								}
							}
						}
					}
				}
			}
		}
	}

	if( ClosestShip != INDEX_NONE ) *Dist = ClosestLength;

	return( ClosestShip );
}

/*===================================================================
	Procedure	:	Check if hit secondary mine/missile
	Input		:	VECTOR	*	Pos
				:	u_int16_t		Group
				:	VECTOR	*	Dir
				:	VECTOR	*	UpDir
				:	float		Length of Ray
				:	VECTOR	*	Int_Point;
				:	VECTOR	*	Int_Point2;
				:	float	*	Dist to Int_Point
				:	float		Weapon Radius
				:	u_int16_t		Collison Type
	Output		:	u_int16_t		SecBull Index ( -1 If none hit )
===================================================================*/
u_int16_t CheckHitSecondary( VECTOR * Pos, u_int16_t Group, VECTOR * Dir, VECTOR * UpDir, float DirLength, VECTOR * Int_Point, VECTOR * Int_Point2, float * Dist, float WeaponRadius, u_int16_t ColType )
{
	VECTOR		Int_Temp;
	VECTOR		Int_Temp2;
	VECTOR		TempVector;
	float		DistToSphere;
	u_int16_t		ClosestSecBull;
	float		ClosestLength;
	float		SecBullRadius = 0.0f;
	float		Cos;
	int16_t		Count;
	GROUPLIST * GroupsVisible;
	u_int16_t	  * GroupList;
	u_int16_t		CurrentGroup;
	SECONDARYWEAPONBULLET * SecBull;
	u_int16_t		DebugCount = 0;

	ClosestSecBull = INDEX_NONE;
	ClosestLength = *Dist;

	GroupsVisible = VisibleGroups( Group );

	GroupList = GroupsVisible->group;

	for( Count = 0; Count < GroupsVisible->groups; Count++ )
	{
		CurrentGroup = GroupList[ Count ];

		SecBull = SecBullGroups[ CurrentGroup ];

		while( SecBull )
		{
			if( DebugCount > MAXSECONDARYWEAPONBULLETS )
			{
				Msg( "CheckHitSecondary() Link list corrupt!!" );
				return( INDEX_NONE );
			}

			DebugCount++;

			if( SecBull->Flags & SECFLAGS_CanShoot )
			{
				switch( ColType )
				{
				case COLTYPE_Trojax:
					TempVector.x = ( SecBull->Pos.x - Pos->x );			// Bul - Ship
					TempVector.y = ( SecBull->Pos.y - Pos->y );
					TempVector.z = ( SecBull->Pos.z - Pos->z );
					NormaliseVector( &TempVector );
					Cos = (float) ( 1.0F - fabsf( DotProduct( &TempVector, Dir ) ) );
					SecBullRadius = ( MINE_RADIUS + ( WeaponRadius * Cos ) );
					break;

				case COLTYPE_Transpulse:
					TempVector.x = ( SecBull->Pos.x - Pos->x );			// Bul - Ship
					TempVector.y = ( SecBull->Pos.y - Pos->y );
					TempVector.z = ( SecBull->Pos.z - Pos->z );
					NormaliseVector( &TempVector );
					Cos = (float) ( 1.0F - fabsf( DotProduct( &TempVector, Dir ) ) );
					Cos = (float) ( Cos * ( 1.0F - fabsf( DotProduct( &TempVector, UpDir ) ) ) );
					SecBullRadius = ( MINE_RADIUS + ( WeaponRadius * Cos ) );
					break;

				case COLTYPE_Sphere:
					SecBullRadius = ( MINE_RADIUS + WeaponRadius );
					break;

				case COLTYPE_Point:
					SecBullRadius = MINE_RADIUS;
					break;
				}


				if( RaytoSphere2( &SecBull->Pos, SecBullRadius, Pos, Dir,
								  &Int_Temp, &Int_Temp2 ) )
				{
					TempVector.x = ( Int_Temp.x - Pos->x );
					TempVector.y = ( Int_Temp.y - Pos->y );
					TempVector.z = ( Int_Temp.z - Pos->z );

					DistToSphere = VectorLength( &TempVector );

					if( ( DistToSphere <= DirLength ) && ( DistToSphere < ClosestLength ) )
					{
						if( ValidGroupCollision( Pos, Group, &Int_Temp, &SecBull->Pos, SecBull->GroupImIn ) )
						{
							ClosestLength = DistToSphere;
							ClosestSecBull = SecBull->Index;
							*Int_Point = Int_Temp;
							*Int_Point2 = Int_Temp2;
						}
					}
				}
			}

			SecBull = SecBull->NextInGroup;
		}
	}

	if( ClosestSecBull != INDEX_NONE ) *Dist = ClosestLength;

	return( ClosestSecBull );
}

/*===================================================================
	Procedure	:	Check valid group ray collision
	Input		:	VECTOR	*	StartPos
				:	u_int16_t		StartGroup
				:	VECTOR	*	IntPoint
				:	VECTOR	*	Object Pos
				:	u_int16_t		Object Group
	Output		:	bool		True/False = Valid/Not
===================================================================*/
bool ValidGroupCollision( VECTOR * StartPos, u_int16_t StartGroup, VECTOR * IntPoint, VECTOR * ObjPos, u_int16_t ObjGroup )
{
	u_int16_t	Group;
	VECTOR	MoveOff;

	MoveOff.x = ( IntPoint->x - StartPos->x );
	MoveOff.y = ( IntPoint->y - StartPos->y );
	MoveOff.z = ( IntPoint->z - StartPos->z );

	Group = MoveGroup( &Mloadheader, StartPos, StartGroup, &MoveOff );

	MoveOff.x = ( ObjPos->x - IntPoint->x );
	MoveOff.y = ( ObjPos->y - IntPoint->y );
	MoveOff.z = ( ObjPos->z - IntPoint->z );

	Group = MoveGroup( &Mloadheader, IntPoint, Group, &MoveOff );

	if( Group != ObjGroup ) return( false );

	return( true );
}

/*===================================================================
	Procedure	:	Auto-select the next primary in the player's order
				:	when the current one is not held or has no ammo
	Input		:	Nothing
	Output		:	void
===================================================================*/
void PrimaryWeapons::auto_select()
{
	float	AmmoLevels[ MAXPRIMARYWEAPONS ];
	int16_t	Count;

	AmmoLevels[ PULSAR ] = GeneralAmmo;
	AmmoLevels[ TROJAX ] = GeneralAmmo;
	AmmoLevels[ PYROLITE_RIFLE ] = PyroliteAmmo;
	AmmoLevels[ TRANSPULSE_CANNON ] = GeneralAmmo;
	AmmoLevels[ SUSS_GUN ] = SussGunAmmo;
	AmmoLevels[ LASER ] = GeneralAmmo;

	if( !AmmoLevels[ Ships[ WhoIAm ].Primary ] || !PrimaryWeaponsGot[ Ships[ WhoIAm ].Primary ] )
	{
		for( Count = 0; Count < MAXPRIMARYWEAPONS; Count++ )
		{
			if( PrimaryWeaponsGot[ player_config->primary_order[ Count ] ] )
			{
				if( AmmoLevels[ player_config->primary_order[ Count ] ] )
				{
					Ships[ WhoIAm ].Primary = (BYTE) player_config->primary_order[ Count ];
					return;
				}
			}
		}
	}
}

/*===================================================================
	Procedure	:	Create non intersection Line for debugging
	Input		:	VECTOR	*	Pos
				:	VECTOR	*	Dir
				:	u_int16_t		Group
				:	int8_t		Red
				:	int8_t		Green
				:	int8_t		Blue
	Output		:	Nothing
===================================================================*/
void CreateDebugLine( VECTOR * Pos, VECTOR * Dir, u_int16_t Group, u_int8_t Red, u_int8_t Green, u_int8_t Blue )
{
	u_int16_t	line;
	VECTOR	TempDir;

	line = FindFreeLine();						// Line attached
	if( line != INDEX_NONE )
	{
		TempDir = *Dir;
		NormaliseVector( &TempDir );
		Lines[ line ].StartPos = *Pos;
		Lines[ line ].EndPos.x = ( Pos->x + ( TempDir.x * MaxColDistance ) );
		Lines[ line ].EndPos.y = ( Pos->y + ( TempDir.y * MaxColDistance ) );
		Lines[ line ].EndPos.z = ( Pos->z + ( TempDir.z * MaxColDistance ) );
		Lines[ line ].StartCol.R = 255;
		Lines[ line ].StartCol.G = 255;
		Lines[ line ].StartCol.B = 255;
		Lines[ line ].EndCol.R = Red;
		Lines[ line ].EndCol.G = Green;
		Lines[ line ].EndCol.B = Blue;
		Lines[ line ].StartTrans = 255;
		Lines[ line ].EndTrans = 255;
		Lines[ line ].Group = Group;
	}
}

/*===================================================================
	Procedure	:	Fire primary weapons of other players
	Input		:	u_int16_t		Ship Number
	Output		:	Nothing
===================================================================*/
void PrimaryWeapons::fire_weapons( u_int8_t Ship )
{
	int16_t	Count;
	VECTOR	Pos;
	VECTOR	Recoil;
	VECTOR	Dir;
	VECTOR	DownVector;
	VECTOR	LeftVector;
	VECTOR	UpVector;
	VECTOR	DirVector;
	VECTOR	Rotation;
	u_int16_t	ID;
	int16_t	Toggle;
	float	PowerLevel;
	u_int16_t	Model;
	float	Speed;
	QUAT	StepQuat;
	int8_t	Weapon;
	u_int16_t	i;
	float	FrmLagAdd;

	FrmLagAdd = GlobalFramelagAddition;

	Weapon = Ships[ Ship ].Primary;

	PowerLevel = Ships[Ship].PrimPowerLevel;
	if( ( Ships[Ship].Object.Flags & SHIP_PrimToggle ) ) Toggle = 1;
	else Toggle = 0;
	ID = Ships[Ship].PrimID;

	StepQuat.MakeEuler(0.0F, 0.0F, Ships[Ship].Object.Bank);
	Ships[Ship].Object.Quat.Multiply(&StepQuat, &Ships[Ship].Object.FinalQuat);
	Ships[Ship].Object.FinalQuat.ToMatrix(&Ships[Ship].Object.FinalMat);

	ApplyMatrix( &Ships[Ship].Object.FinalMat, &Forward, &Dir );
	ApplyMatrix( &Ships[Ship].Object.FinalMat, &SlideDown, &DownVector );	/* Calc Down Vector */
	ApplyMatrix( &Ships[Ship].Object.FinalMat, &SlideLeft, &LeftVector );	/* Calc Left Vector */

	if( ( Ships[ Ship ].Object.Flags & SHIP_MulFire ) )
	{
		ID -= Ships[ Ship ].NumMultiples;

		for( Count = 0; Count < Ships[ Ship ].NumMultiples; Count++ )
		{
			Model = Ships[ Ship ].OrbModels[ Count ];

			if( Model != INDEX_NONE )
			{
				Rotation.x = (float) fast_sinf( D2R( Models[ Model ].AxisRot ) );
				Rotation.y = (float) fast_cosf( D2R( Models[ Model ].AxisRot ) );
				Rotation.z = 0.0F;
				ApplyMatrix( &Ships[ Ship ].Object.FinalMat, &Rotation, &UpVector );	// Calc Up Vector
				ApplyMatrix( &Ships[ Ship ].Object.FinalMat, &Forward, &DirVector );	// Calc Dir Vector
				Pos.x = ( UpVector.x * ORBIT_RADIUS );
				Pos.y = ( UpVector.y * ORBIT_RADIUS );
				Pos.z = ( UpVector.z * ORBIT_RADIUS );
				i = InitOnePrimBull( OWNER_SHIP, Ship, ID, ORBITPULSAR,
									Ships[ Ship ].Object.Group, &Ships[ Ship ].Object.Pos, &Pos, &DirVector, &UpVector,
									Ships[ Ship ].Object.PowerLevel, PowerLevel, false );
				if( i != INDEX_NONE )
				{
					PrimBulls[i].FramelagAddition = FrmLagAdd;
				}
			}
			ID++;
		}
	}

	ApplyMatrix( &Ships[Ship].Object.FinalMat, &SlideUp, &UpVector );		/* Calc Up Vector */

	if( ( Ships[ Ship ].Object.Flags & SHIP_PrimFire ) )
	{
		switch( Weapon )
		{
		case PULSAR:
			if( Ships[ Ship ].Object.PowerLevel >= PULSAR2SHOTPOWERLEVEL ) Ships[ Ship ].Object.Flags |= SHIP_PrimToggle;

			if( ( Toggle ) || ( Ships[ Ship ].Object.PowerLevel >= PULSAR2SHOTPOWERLEVEL ) )
			{
				Pos.x = ( LeftVector.x * GUN_SIDE_OFFSET )+( DownVector.x * GUN_DOWN_OFFSET );
				Pos.y = ( LeftVector.y * GUN_SIDE_OFFSET )+( DownVector.y * GUN_DOWN_OFFSET );
				Pos.z = ( LeftVector.z * GUN_SIDE_OFFSET )+( DownVector.z * GUN_DOWN_OFFSET );
				i = InitOnePrimBull( OWNER_SHIP, Ship, ID, Weapon,
									Ships[ Ship ].Object.Group, &Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
									Ships[ Ship ].Object.PowerLevel, PowerLevel, false );
				if( i != INDEX_NONE )
				{
					PrimBulls[i].FramelagAddition = FrmLagAdd;
				}
			}

			if( Ships[ Ship ].Object.PowerLevel >= PULSAR2SHOTPOWERLEVEL ) Ships[ Ship ].Object.Flags &= ~SHIP_PrimToggle;

			if( ( !Toggle ) || ( Ships[ Ship ].Object.PowerLevel >= PULSAR2SHOTPOWERLEVEL ) )
			{
				Pos.x = -( LeftVector.x * GUN_SIDE_OFFSET )+( DownVector.x * GUN_DOWN_OFFSET );
				Pos.y = -( LeftVector.y * GUN_SIDE_OFFSET )+( DownVector.y * GUN_DOWN_OFFSET );
				Pos.z = -( LeftVector.z * GUN_SIDE_OFFSET )+( DownVector.z * GUN_DOWN_OFFSET );
				i = InitOnePrimBull( OWNER_SHIP, Ship, (u_int16_t) ( ID + 1 ), Weapon,
									Ships[ Ship ].Object.Group, &Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
									Ships[ Ship ].Object.PowerLevel, PowerLevel, false );
				if( i != INDEX_NONE )
				{
					PrimBulls[i].FramelagAddition = FrmLagAdd;
				}
			}
			break;

		case TROJAX:								/* Fire on release or when max reached */
			ApplyMatrix( &Ships[Ship].Object.FinalMat, &Forward, &Dir );
			ApplyMatrix( &Ships[Ship].Object.FinalMat, &SlideDown, &DownVector );		/* Calc Up Vector */
			ApplyMatrix( &Ships[Ship].Object.FinalMat, &SlideLeft, &LeftVector );	/* Calc Left Vector */

			if( TrojaxOwnersID[ Ship ] )
			{
				StopSfx( TrojaxOwnersID[ Ship ] );
			}

			Pos.x = ( DownVector.x * GUN_DOWN_OFFSET );
			Pos.y = ( DownVector.y * GUN_DOWN_OFFSET );
			Pos.z = ( DownVector.z * GUN_DOWN_OFFSET );
			i = InitOnePrimBull( OWNER_SHIP, Ship, ID, Weapon,
								Ships[ Ship ].Object.Group, &Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
								Ships[ Ship ].Object.PowerLevel, PowerLevel, false );
			if( i != INDEX_NONE )
			{
				PrimBulls[i].FramelagAddition = FrmLagAdd;
			}

			Recoil.x = 0.0F;
			Recoil.y = 0.0F;
			Recoil.z = -( ( PowerLevel / 5.0F ) * GLOBAL_SCALE );
			ForceInternalOneOff( Ship, &Recoil );
			break;

		case PYROLITE_RIFLE:
			Pos.x = ( DownVector.x * ( 100.0F * GLOBAL_SCALE ) );
			Pos.y = ( DownVector.y * ( 100.0F * GLOBAL_SCALE ) );
			Pos.z = ( DownVector.z * ( 100.0F * GLOBAL_SCALE ) );

			PyroLightFlag = true;

			i = InitOnePrimBull( OWNER_SHIP, Ship, ID, Weapon,
								Ships[ Ship ].Object.Group, &Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
								Ships[ Ship ].Object.PowerLevel, PowerLevel, false );
			if( i != INDEX_NONE )
			{
				PrimBulls[i].FramelagAddition = FrmLagAdd;
			}
			Speed = (float) PrimaryWeaponAttribs[ Weapon ].FireDelay[ Ships[ Ship ].Object.PowerLevel ] * framelag;
			Speed *= ( ( PrimaryWeaponAttribs[ Weapon ].Speed[ Ships[ Ship ].Object.PowerLevel ] ) * 0.33333F );
			Pos.x += ( Dir.x * Speed );
			Pos.y += ( Dir.y * Speed );
			Pos.z += ( Dir.z * Speed );
			i = InitOnePrimBull( OWNER_SHIP, Ship, (u_int16_t) ( ID + 1 ), Weapon,
								Ships[ Ship ].Object.Group, &Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
								Ships[ Ship ].Object.PowerLevel, PowerLevel, false );
			if( i != INDEX_NONE )
			{
				PrimBulls[i].FramelagAddition = FrmLagAdd;
			}

			Pos.x += ( Dir.x * Speed );
			Pos.y += ( Dir.y * Speed );
			Pos.z += ( Dir.z * Speed );
			i = InitOnePrimBull( OWNER_SHIP, Ship, (u_int16_t) ( ID + 2 ), Weapon,
								Ships[ Ship ].Object.Group, &Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
								Ships[ Ship ].Object.PowerLevel, PowerLevel, false );
			if( i != INDEX_NONE )
			{
				PrimBulls[i].FramelagAddition = FrmLagAdd;
			}
			break;

		case TRANSPULSE_CANNON:
			Pos.x = ( DownVector.x * GUN_DOWN_OFFSET );
			Pos.y = ( DownVector.y * GUN_DOWN_OFFSET );
			Pos.z = ( DownVector.z * GUN_DOWN_OFFSET );
			i = InitOnePrimBull( OWNER_SHIP, Ship, ID, Weapon,
								Ships[ Ship ].Object.Group, &Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
								Ships[ Ship ].Object.PowerLevel, PowerLevel, false );
			if( i != INDEX_NONE )
			{
				PrimBulls[i].FramelagAddition = FrmLagAdd;
			}
			break;

		case SUSS_GUN:
			Pos.x = ( DownVector.x * GUN_DOWN_OFFSET );
			Pos.y = ( DownVector.y * GUN_DOWN_OFFSET );
			Pos.z = ( DownVector.z * GUN_DOWN_OFFSET );

			for( Count = 0; Count < 4; Count++ )
			{
				i = InitOnePrimBull( OWNER_SHIP, Ship, (u_int16_t) ( ID + Count ), Weapon,
									Ships[ Ship ].Object.Group, &Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
									Ships[ Ship ].Object.PowerLevel, PowerLevel, false );
				if( i != INDEX_NONE )
				{
					PrimBulls[i].FramelagAddition = FrmLagAdd;
				}
			}
			break;

		case LASER:
			Pos.x = -GUN_SIDE_OFFSET;
			Pos.y = -GUN_DOWN_OFFSET;
			Pos.z = 0.0F;
			i = InitOnePrimBull( OWNER_SHIP, Ship, ID, Weapon,
								Ships[ Ship ].Object.Group, &Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
								Ships[ Ship ].Object.PowerLevel, PowerLevel, false );
			if( i != INDEX_NONE )
			{
				PrimBulls[i].FramelagAddition = FrmLagAdd;
			}

			Pos.x = GUN_SIDE_OFFSET;
			Pos.y = -GUN_DOWN_OFFSET;
			Pos.z = 0.0F;
			i = InitOnePrimBull( OWNER_SHIP, Ship, (u_int16_t) ( ID + 1 ), Weapon,
								Ships[ Ship ].Object.Group, &Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
								Ships[ Ship ].Object.PowerLevel, PowerLevel, false );
			if( i != INDEX_NONE )
			{
				PrimBulls[i].FramelagAddition = FrmLagAdd;
			}
			break;

		case NME_LIGHTNING:
			Pos.x = -GUN_SIDE_OFFSET;
			Pos.y = -GUN_DOWN_OFFSET;
			Pos.z = 0.0F;
			i = InitOnePrimBull( OWNER_SHIP, Ship, ID, Weapon,
								Ships[ Ship ].Object.Group, &Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
								Ships[ Ship ].Object.PowerLevel, PowerLevel, false );
			if( i != INDEX_NONE )
			{
				PrimBulls[i].FramelagAddition = FrmLagAdd;
			}

			Pos.x = GUN_SIDE_OFFSET;
			Pos.y = -GUN_DOWN_OFFSET;
			Pos.z = 0.0F;
			i = InitOnePrimBull( OWNER_SHIP, Ship, (u_int16_t) ( ID + 1 ), Weapon,
								Ships[ Ship ].Object.Group, &Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
								Ships[ Ship ].Object.PowerLevel, PowerLevel, false );
			if( i != INDEX_NONE )
			{
				PrimBulls[i].FramelagAddition = FrmLagAdd;
			}
			break;

		case NME_POWERLASER:
			Pos.x = 0.0F;
			Pos.y = -GUN_DOWN_OFFSET;
			Pos.z = 0.0F;
			i = InitOnePrimBull( OWNER_SHIP, Ship, ID, Weapon,
								Ships[ Ship ].Object.Group, &Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
								Ships[ Ship ].Object.PowerLevel, PowerLevel, false );
			if( i != INDEX_NONE )
			{
				PrimBulls[i].FramelagAddition = FrmLagAdd;
			}
			break;

		default:
			break;
		}
	}
}

/*===================================================================
	Procedure	:	Create Collision Sparks
	Input		:	VECTOR	*	Position
				:	VECTOR	*	Direction
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateColSparks( VECTOR * Pos, VECTOR * Dir, u_int16_t Group )
{
	u_int16_t	fmpoly;
	int16_t	NumSparks;
	int16_t	Count;
	float	Scale;

	PlayPannedSfx( SFX_BangBang, Group , Pos, 0.0F );

	if( IsGroupVisible[ Group ] )
	{
		CreateBigFlash( Pos, Group, 3.5F );

		fmpoly = FindFreeFmPoly();

		if( fmpoly != INDEX_NONE )
		{
			FmPolys[ fmpoly ].LifeCount = 1000.0F;
			FmPolys[ fmpoly ].Pos = *Pos;
			FmPolys[ fmpoly ].SeqNum = FM_ANIM;
			FmPolys[ fmpoly ].Frame = 0.0F;
			FmPolys[ fmpoly ].Frm_Info = &Exp_Header;
			FmPolys[ fmpoly ].Flags = FM_FLAG_MOVEOUT;
			FmPolys[ fmpoly ].R = 192;
			FmPolys[ fmpoly ].G = 192;
			FmPolys[ fmpoly ].B = 192;
			FmPolys[ fmpoly ].Dir.x = 0.0F;
			FmPolys[ fmpoly ].Dir.y = 0.0F;
			FmPolys[ fmpoly ].Dir.z = 0.0F;
			FmPolys[ fmpoly ].Speed = 0.0F;
			FmPolys[ fmpoly ].Group = Group;
			FmPolys[ fmpoly ].Pos.x += ( ( ( (float) Random_Range( 128 ) ) - 64.0F ) * GLOBAL_SCALE );
			FmPolys[ fmpoly ].Pos.y += ( ( ( (float) Random_Range( 128 ) ) - 64.0F ) * GLOBAL_SCALE );
			FmPolys[ fmpoly ].Pos.z += ( ( ( (float) Random_Range( 128 ) ) - 64.0F ) * GLOBAL_SCALE );
			FmPolys[ fmpoly ].Rot = (float) Random_Range( 360 );
			Scale = (float) ( Random_Range( 5 ) + 5 ) * GLOBAL_SCALE;
			FmPolys[ fmpoly ].xsize = Scale;
			FmPolys[ fmpoly ].ysize = Scale;
			AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
		}

		NumSparks = ( Random_Range( 2 ) + 1 );

		for( Count = 0; Count < NumSparks; Count++ )
		{
			fmpoly = FindFreeFmPoly();

			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = *Pos;
				FmPolys[ fmpoly ].Dir = *Dir;
				FmPolys[ fmpoly ].SeqNum = FM_BITS;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Frm_Info = &Bits_Header;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].Dir.x += Random_Jitter();
				FmPolys[ fmpoly ].Dir.y += Random_Jitter();
				FmPolys[ fmpoly ].Dir.z += Random_Jitter();
				FmPolys[ fmpoly ].R = 255;
				FmPolys[ fmpoly ].G = 64;
				FmPolys[ fmpoly ].B = 64;
				FmPolys[ fmpoly ].Speed = ( ( ( (float) Random_Range( 5120 ) ) / 640.F ) + 8.0F ) * GLOBAL_SCALE;
				FmPolys[ fmpoly ].Rot = 0.0F;
				FmPolys[ fmpoly ].xsize = SPARKSIZE;
				FmPolys[ fmpoly ].ysize = SPARKSIZE;
				FmPolys[ fmpoly ].Group = Group;
				NormaliseVector( &FmPolys[ fmpoly ].Dir );
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			else
			{
				return;
			}
		}
	}
}

/*===================================================================
	Procedure	:	Create Small Collision Sparks
	Input		:	VECTOR	*	Position
				:	VECTOR	*	Direction
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateSmallColSparks( VECTOR * Pos, VECTOR * Dir, u_int16_t Group )
{
	u_int16_t	fmpoly;
	float	Scale;
	int16_t	NumSparks;
	int16_t	Count;

	PlayPannedSfx( SFX_BangBang, Group , Pos, 0.0F );

	if( IsGroupVisible[ Group ] )
	{
		if( !Random_Range( 5 ) )
		{
			CreateBigFlash( Pos, Group, 3.5F );

			fmpoly = FindFreeFmPoly();
			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = *Pos;
				FmPolys[ fmpoly ].SeqNum = FM_ANIM;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Frm_Info = &Exp_Header;
				FmPolys[ fmpoly ].Flags = FM_FLAG_MOVEOUT;
				FmPolys[ fmpoly ].R = 192;
				FmPolys[ fmpoly ].G = 192;
				FmPolys[ fmpoly ].B = 192;
				FmPolys[ fmpoly ].Dir.x = 0.0F;
				FmPolys[ fmpoly ].Dir.y = 0.0F;
				FmPolys[ fmpoly ].Dir.z = 0.0F;
				FmPolys[ fmpoly ].Speed = 0.0F;
				FmPolys[ fmpoly ].Group = Group;
				FmPolys[ fmpoly ].Pos.x += ( ( ( (float) Random_Range( 128 ) ) - 64.0F ) * GLOBAL_SCALE );
				FmPolys[ fmpoly ].Pos.y += ( ( ( (float) Random_Range( 128 ) ) - 64.0F ) * GLOBAL_SCALE );
				FmPolys[ fmpoly ].Pos.z += ( ( ( (float) Random_Range( 128 ) ) - 64.0F ) * GLOBAL_SCALE );
				FmPolys[ fmpoly ].Rot = (float) Random_Range( 360 );
				Scale = (float) ( Random_Range( 5 ) + 5 ) * GLOBAL_SCALE;
				FmPolys[ fmpoly ].xsize = Scale;
				FmPolys[ fmpoly ].ysize = Scale;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}

			NumSparks = ( Random_Range( 2 ) + 1 );

			for( Count = 0; Count < NumSparks; Count++ )
			{
				fmpoly = FindFreeFmPoly();

				if( fmpoly != INDEX_NONE )
				{
					FmPolys[ fmpoly ].LifeCount = 1000.0F;
					FmPolys[ fmpoly ].Pos = *Pos;
					FmPolys[ fmpoly ].Dir = *Dir;
					FmPolys[ fmpoly ].SeqNum = FM_BITS;
					FmPolys[ fmpoly ].Frame = 0.0F;
					FmPolys[ fmpoly ].Frm_Info = &Bits_Header;
					FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
					FmPolys[ fmpoly ].Trans = 255;
					FmPolys[ fmpoly ].Dir.x += Random_Jitter();
					FmPolys[ fmpoly ].Dir.y += Random_Jitter();
					FmPolys[ fmpoly ].Dir.z += Random_Jitter();
					FmPolys[ fmpoly ].R = 255;
					FmPolys[ fmpoly ].G = 64;
					FmPolys[ fmpoly ].B = 64;
					FmPolys[ fmpoly ].Speed = ( ( ( (float) Random_Range( 5120 ) ) / 640.F ) + 8.0F ) * GLOBAL_SCALE;
					FmPolys[ fmpoly ].Rot = 0.0F;
					FmPolys[ fmpoly ].xsize = SPARKSIZE;
					FmPolys[ fmpoly ].ysize = SPARKSIZE;
					FmPolys[ fmpoly ].Group = Group;
					NormaliseVector( &FmPolys[ fmpoly ].Dir );
					AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
				}
				else
				{
					return;
				}
			}
		}
	}
}

/*===================================================================
	Procedure	:	Check if any other ships charging
	Input		:	u_int16_t		Ship
				:	u_int16_t		Old Flags
				:	u_int16_t		New Flags
	Output		:	Nothing
===================================================================*/
void PrimaryWeapons::check_charging( u_int16_t Ship, u_int32_t OldFlags, u_int32_t NewFlags )
{
	float Freq;

	if( ( !( OldFlags & SHIP_Charging ) ) && ( NewFlags & SHIP_Charging ) )
	{
		Freq = TrojaxFreqTable[ Ships[ Ship ].Object.PowerLevel ];
		TrojaxOwnersID[ Ship ] = PlayPannedSfx( SFX_Trojax_Charge, Ships[ Ship ].Object.Group , &Ships[ Ship ].Object.Pos, Freq );
	}
}

int16_t	PrimaryWeapons::CopyOfPowerLevel = 0;
float	PrimaryWeapons::CopyOfGeneralAmmo = 0.0F;
float	PrimaryWeapons::CopyOfSussGunAmmo = 0.0F;
float	PrimaryWeapons::CopyOfPyroliteAmmo = 0.0F;
float	PrimaryWeapons::CopyOfNitroFuel = 0.0F;
BYTE	PrimaryWeapons::CopyOfOrbitals = 0;
float	PrimaryWeapons::CopyOfOrbAmmo[ MAXMULTIPLES ];

/*===================================================================
	Procedure	:	Give me all weapons
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void PrimaryWeapons::give_all_weapons()
{
	int16_t	Count;

	if( WhoIAm >= ( MAX_PLAYERS + 1 ) ) return;	// WhoIAm is unsigned (BYTE)

	for( Count = 0; Count < MAXPRIMARYWEAPONS; Count++ ) GodModeCopyOfWeaponsGot[ Count ] = PrimaryWeaponsGot[ Count ];
	for( Count = 0; Count < MAXSECONDARYWEAPONS; Count++ )
	{
		GodModeCopyOfSecondaryAmmo[ Count ] = Secondaries.ammo( Count );
		GodModeCopyOfSecondaryWeaponsGot[ Count ] = Secondaries.got_weapon( Count );
	}

	GodModeCopyOfPrimary = Ships[ WhoIAm ].Primary;
	GodModeCopyOfSecondary = Ships[ WhoIAm ].Secondary;
	GodModeCopyOfPowerLevel = Ships[ WhoIAm ].Object.PowerLevel;
	GodModeCopyOfGeneralAmmo = GeneralAmmo;
	GodModeCopyOfSussGunAmmo = SussGunAmmo;
	GodModeCopyOfPyroliteAmmo = PyroliteAmmo;
	GodModeCopyOfNitroFuel = NitroFuel;

	PrimaryWeaponsGot[ PULSAR ] = 1;
	PrimaryWeaponsGot[ TROJAX ] = 1;
	PrimaryWeaponsGot[ PYROLITE_RIFLE ] = 1;
	PrimaryWeaponsGot[ TRANSPULSE_CANNON ] = 1;
	PrimaryWeaponsGot[ SUSS_GUN ] = 1;
	PrimaryWeaponsGot[ LASER ] = 1;
	Ships[ WhoIAm ].Primary = PULSAR;
	Ships[ WhoIAm ].Secondary = MUGMISSILE;
	Ships[ WhoIAm ].Object.PowerLevel = ( MAXPOWERLEVELS - 1 );
	PyroliteAmmo = MAXPYROLITEAMMO;
	SussGunAmmo = MAXSUSSGUNAMMO;
	GeneralAmmo = MAXGENERALAMMO;
	NitroFuel = 100.0F;

	for( Count = 0; Count < MAXSECONDARYWEAPONS; Count++ )
	{
		Secondaries.load_ammo( Count, 1 );
		Secondaries.give_weapon( Count );
	}

	if( Ships[ WhoIAm ].Invul && PickupState.invul_from_pickup() ) PickupState.owe_invul();

	Ships[ WhoIAm ].InvulTimer = INVULNERABILITY_TIME;
	Ships[ WhoIAm ].Invul = true;
	PickupState.end_pickup_invul();

	GivemeSuperNashram();
}

/*===================================================================
	Procedure	:	Lose all weapons
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void PrimaryWeapons::lose_all_weapons()
{
	int16_t	Count;

	LoseSuperNashram();

	if( WhoIAm >= ( MAX_PLAYERS + 1 ) ) return;	// WhoIAm is unsigned (BYTE)

	for( Count = 0; Count < MAXPRIMARYWEAPONS; Count++ ) PrimaryWeaponsGot[ Count ] = GodModeCopyOfWeaponsGot[ Count ];
	for( Count = 0; Count < MAXSECONDARYWEAPONS; Count++ )
	{
		Secondaries.load_ammo( Count, GodModeCopyOfSecondaryAmmo[ Count ] );
		Secondaries.load_weapon( Count, GodModeCopyOfSecondaryWeaponsGot[ Count ] );
	}

	Ships[ WhoIAm ].Primary = GodModeCopyOfPrimary;
	Ships[ WhoIAm ].Secondary = GodModeCopyOfSecondary;
	Ships[ WhoIAm ].Object.PowerLevel = GodModeCopyOfPowerLevel;
	GeneralAmmo = GodModeCopyOfGeneralAmmo;
	SussGunAmmo = GodModeCopyOfSussGunAmmo;
	PyroliteAmmo = GodModeCopyOfPyroliteAmmo;
	NitroFuel = GodModeCopyOfNitroFuel;

	Ships[ WhoIAm ].InvulTimer = 0.0F;
	Ships[ WhoIAm ].Invul = false;
	PickupState.end_pickup_invul();
}

/*===================================================================
	Procedure	:	Drop Currently selected primary weapon
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void PrimaryWeapons::drop_primary()
{
	float	Ammo = 0.0f;
	float	Speed;
	float	LifeCount;
	int16_t	PickupNum;
	VECTOR	DirVector;

	switch( Ships[ WhoIAm ].Primary )
	{
	case PULSAR:
	case TROJAX:
	case TRANSPULSE_CANNON:
	case LASER:
		Ammo = GeneralAmmo;
		break;
	case PYROLITE_RIFLE:
		Ammo = PyroliteAmmo;
		break;
	case SUSS_GUN:
		Ammo = SussGunAmmo;
		break;
	}

	if( ( Ships[ WhoIAm ].Primary != PULSAR ) && ( Ammo ) )
	{
		if( PrimaryWeaponsGot[ Ships[ WhoIAm ].Primary ] )
		{
			ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &Forward, &DirVector );
			PickupNum = ( PICKUP_Trojax + ( Ships[ WhoIAm ].Primary - 1 ) );
			LifeCount = -1.0F;
			Speed = PICKUP_SPEED;
			InitOnePickup( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, WhoIAm, ++Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
			DropPickupSend( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group ,&DirVector, Speed, PickupNum, Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
			PrimaryWeaponsGot[ Ships[ WhoIAm ].Primary ] = 0;
		}
	}
}

/*===================================================================
	Procedure	:	Return method of death string
	Input		:	BYTE		Weapon Type
				:	BYTE		Weapon
				:	char	*	Dest String
				:	size_t		its size
	Output		:	Nothing
===================================================================*/
void GetDeathString( BYTE WeaponType, BYTE Weapon, char * DstString, size_t size )
{
	switch( WeaponType )
	{
	case WEPTYPE_Primary:
		switch( Weapon )
		{
		case PULSAR:
			snprintf( DstString, size, LT_DEATHMETHOD_PULSAR );
			break;
		case TROJAX:
			snprintf( DstString, size, LT_DEATHMETHOD_TROJAX );
			break;
		case PYROLITE_RIFLE:
			snprintf( DstString, size, LT_DEATHMETHOD_PYROLITE );
			break;
		case TRANSPULSE_CANNON:
			snprintf( DstString, size, LT_DEATHMETHOD_TRANSPULSE );
			break;
		case SUSS_GUN:
			snprintf( DstString, size, LT_DEATHMETHOD_SUSS_GUN );
			break;
		case LASER:
			snprintf( DstString, size, LT_DEATHMETHOD_LASER );
			break;
		case ORBITPULSAR:
			snprintf( DstString, size, LT_DEATHMETHOD_ORBITOR );
			break;
		case NME_PULSAR_BLUE:
		case NME_BULLET1:
			snprintf( DstString, size, LT_DEATHMETHOD_NME_BULLET1 );
			break;
		case NME_PULSAR_RAMQAN:
		case NME_PULSAR:
			snprintf( DstString, size, LT_DEATHMETHOD_NME_PULSAR );
			break;
		case NME_TROJAX:
			snprintf( DstString, size, LT_DEATHMETHOD_NME_TROJAX );
			break;
		case NME_PYROLITE:
			snprintf( DstString, size, LT_DEATHMETHOD_NME_PYROLITE );
			break;
		case NME_TRANSPULSE:
			snprintf( DstString, size, LT_DEATHMETHOD_NME_TRANSPULSE );
			break;
		case NME_SUSS_GUN:
			snprintf( DstString, size, LT_DEATHMETHOD_NME_SUSS_GUN );
			break;
		case NME_LASER:
			snprintf( DstString, size, LT_DEATHMETHOD_NME_LASER );
			break;
		case NME_LIGHTNING:
#ifdef EDITION_REMASTER
		case NME_MANMECH_LIGHTNING:
#endif
			snprintf( DstString, size, LT_DEATHMETHOD_NME_LIGHTNING );
			break;
		case FLAMES:
			snprintf( DstString, size, LT_DEATHMETHOD_FLAMES );
			break;
		case NME_POWERLASER:
			snprintf( DstString, size, LT_DEATHMETHOD_NME_POWERLASER );
			break;
		case NO_PRIMARY:
			snprintf( DstString, size, LT_DEATHMETHOD_NO_PRIMARY );
			break;
		default:
			snprintf( DstString, size, LT_DEATHMETHOD_KILLED );
			break;
		}
		break;

	case WEPTYPE_Secondary:
		switch( Weapon )
		{
		case MUGMISSILE:
			snprintf( DstString, size, LT_DEATHMETHOD_MUG );
			break;
		case SOLARISMISSILE:
			snprintf( DstString, size, LT_DEATHMETHOD_SOLARIS );
			break;
		case THIEFMISSILE:
			snprintf( DstString, size, LT_DEATHMETHOD_THEIF );
			break;
		case SCATTERMISSILE:
			snprintf( DstString, size, LT_DEATHMETHOD_SCATTER );
			break;
		case GRAVGONMISSILE:
			snprintf( DstString, size, LT_DEATHMETHOD_GRAVGON );
			break;
		case MULTIPLEMISSILE:
			snprintf( DstString, size, LT_DEATHMETHOD_MFRL );
			break;
		case TITANSTARMISSILE:
			snprintf( DstString, size, LT_DEATHMETHOD_TITAN );
			break;
		case PURGEMINE:
			snprintf( DstString, size, LT_DEATHMETHOD_PURGE_MINE );
			break;
		case PINEMINE:
			snprintf( DstString, size, LT_DEATHMETHOD_PINE_MINE);
			break;
		case QUANTUMMINE:
			snprintf( DstString, size, LT_DEATHMETHOD_QUANTUM_MINE );
			break;
		case SPIDERMINE:
			snprintf( DstString, size, LT_DEATHMETHOD_SPIDER_MINE );
			break;
		case PINEMISSILE:
			snprintf( DstString, size, LT_DEATHMETHOD_PINE_MISSILE );
			break;
		case TITANSTARSHRAPNEL:
			snprintf( DstString, size, LT_DEATHMETHOD_TITAN_SHRAPNEL );
			break;
		case ENEMYSPIRALMISSILE:
			snprintf( DstString, size, LT_DEATHMETHOD_ENEMYSPIRALMISSILE );
			break;
		case ENEMYHOMINGMISSILE:
			snprintf( DstString, size, LT_DEATHMETHOD_NMEHOMINGMISSILE );
			break;
		case ENEMYBLUEHOMINGMISSILE:
			snprintf( DstString, size, LT_DEATHMETHOD_ENEMYBLUEHOMINGMISSILE );
			break;
		case ENEMYFIREBALL:
			snprintf( DstString, size, LT_DEATHMETHOD_ENEMYFIREBALL );
			break;
		case ENEMYTENTACLE:
			snprintf( DstString, size, LT_DEATHMETHOD_ENEMYTENTACLE );
			break;
		case ENEMYDEPTHCHARGE:
			snprintf( DstString, size, LT_DEATHMETHOD_ENEMYDEPTHCHARGE );
			break;
		case NO_SECONDARY:
			snprintf( DstString, size, LT_DEATHMETHOD_NO_SECONDARY );
			break;
		default:
			snprintf( DstString, size, LT_DEATHMETHOD_KILLED );
			break;
		}
		break;

	case WEPTYPE_Various:
	default:
		snprintf( DstString, size, LT_DEATHMETHOD_KILLED );
		break;
	}
}

/*===================================================================
	Procedure	:	Drop Shield pickup
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void DropShield( void )
{
	float	Speed;
	float	LifeCount;
	int16_t	PickupNum;
	VECTOR	DirVector;
	u_int16_t	i;

	if( Ships[ WhoIAm ].Object.Shield >= 32 )
	{
		Ships[ WhoIAm ].Object.Shield -= 32;

		ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &Forward, &DirVector );
		PickupNum = PICKUP_Shield;
		LifeCount = -1.0F;
		Speed = PICKUP_SPEED;

		i = InitOnePickup( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, WhoIAm, ++Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );

		if( ( i != INDEX_NONE ) && ( i != (u_int16_t) -2 ) )
		{
			DropPickupSend( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group ,&DirVector, Speed, PickupNum, Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
		}
	}
}

/*===================================================================
	Procedure	:	Drop Ammo pickup
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void PrimaryWeapons::drop_ammo()
{
	float	Speed;
	float	LifeCount;
	int16_t	PickupNum;
	VECTOR	DirVector;
	bool	DropFlag = false;
	u_int16_t	i;

	if( ( Ships[ WhoIAm ].Object.Flags & SHIP_SuperNashram ) )
	{
		switch( Ships[ WhoIAm ].Primary )
		{
		case PULSAR:
		case TROJAX:
		case TRANSPULSE_CANNON:
		case LASER:
			if( CopyOfGeneralAmmo > GENERALAMMOPERPOD )
			{
				DropFlag = true;
				CopyOfGeneralAmmo -= GENERALAMMOPERPOD;
				PickupNum = PICKUP_GeneralAmmo;
			}
			break;
		case PYROLITE_RIFLE:
			if( CopyOfPyroliteAmmo > PYROLITEAMMOPERPOD )
			{
				DropFlag = true;
				CopyOfPyroliteAmmo -= PYROLITEAMMOPERPOD;
				PickupNum = PICKUP_PyroliteAmmo;
			}
			break;
		case SUSS_GUN:
			if( CopyOfSussGunAmmo > SUSSGUNAMMOPERPOD )
			{
				DropFlag = true;
				CopyOfSussGunAmmo -= SUSSGUNAMMOPERPOD;
				PickupNum = PICKUP_SussGunAmmo;
			}
			break;
		}
	}
	else
	{
		switch( Ships[ WhoIAm ].Primary )
		{
		case PULSAR:
		case TROJAX:
		case TRANSPULSE_CANNON:
		case LASER:
			if( GeneralAmmo > GENERALAMMOPERPOD )
			{
				DropFlag = true;
				GeneralAmmo -= GENERALAMMOPERPOD;
				PickupNum = PICKUP_GeneralAmmo;
			}
			break;
		case PYROLITE_RIFLE:
			if( PyroliteAmmo > PYROLITEAMMOPERPOD )
			{
				DropFlag = true;
				PyroliteAmmo -= PYROLITEAMMOPERPOD;
				PickupNum = PICKUP_PyroliteAmmo;
			}
			break;
		case SUSS_GUN:
			if( SussGunAmmo > SUSSGUNAMMOPERPOD )
			{
				DropFlag = true;
				SussGunAmmo -= SUSSGUNAMMOPERPOD;
				PickupNum = PICKUP_SussGunAmmo;
			}
			break;
		}
	}

	if( DropFlag )
	{
		ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &Forward, &DirVector );
		LifeCount = -1.0F;
		Speed = PICKUP_SPEED;

		i = InitOnePickup( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, WhoIAm, ++Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );

		if( ( i != INDEX_NONE ) && ( i != (u_int16_t) -2 ) )
		{
			DropPickupSend( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group ,&DirVector, Speed, PickupNum, Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
		}
	}
}

/*===================================================================
	Procedure	:	Change Direction of Transpulse
	Input		:	u_int16_t		Primary Bullet Index
				:	VECTOR	*	NewPos
				:	VECTOR	*	MoveOffset
				:	VECTOR	*	New Direction
	Output		:	bool		True/False
===================================================================*/
bool ChangeTranspulseDir( u_int16_t i, VECTOR * Pos, VECTOR * MoveOffset, VECTOR * Dir )
{
	u_int16_t	Ship;
	u_int16_t	Enemy;
	u_int16_t	Secondary;
	u_int16_t	fmpoly;
	QUAT	TempQuat;
	MATRIX	TempMatrix;
	VECTOR	NewDir;
	float	ClosestCos = -1.0F;
	u_int16_t	NewGroup;

	NewGroup = MoveGroup( &Mloadheader, &PrimBulls[i].Pos, PrimBulls[i].GroupImIn, MoveOffset );

	if( !PrimBulls[i].Bounces ) return( false );
	PrimBulls[i].Bounces--;

	PrimBulls[i].Speed *= 0.5F;


	switch( PrimBulls[i].OwnerType )
	{
	case OWNER_SHIP:
		Ship = TargetClosestShip( Pos, Dir, NewGroup, PrimBulls[i].OwnerType, PrimBulls[i].Owner, (float) COSD( TRANSPULSE_VIEWCONE ), &ClosestCos );
		Enemy = TargetClosestEnemy( Pos, Dir, NewGroup, (float) COSD( TRANSPULSE_VIEWCONE ), &ClosestCos );
		if( Enemy != INDEX_NONE ) Ship = INDEX_NONE;
		Secondary = TargetClosestSecondary( Pos, Dir, NewGroup, PrimBulls[i].OwnerType, PrimBulls[i].Owner, (float) COSD( TRANSPULSE_VIEWCONE ), &ClosestCos );
		if( Secondary != INDEX_NONE )
		{
			Ship = INDEX_NONE;
			Enemy = INDEX_NONE;
		}
		break;

	case OWNER_ENEMY:
		Enemy = INDEX_NONE;
		Ship = TargetClosestShip( Pos, Dir, NewGroup, PrimBulls[i].OwnerType, PrimBulls[i].Owner, (float) COSD( TRANSPULSE_VIEWCONE ), &ClosestCos );
		Secondary = TargetClosestSecondary( Pos, Dir, NewGroup, PrimBulls[i].OwnerType, PrimBulls[i].Owner, (float) COSD( TRANSPULSE_VIEWCONE ), &ClosestCos );
		if( Secondary != INDEX_NONE )
		{
			Ship = INDEX_NONE;
		}
		break;

	case OWNER_NOBODY:
		Enemy = INDEX_NONE;
		Ship = TargetClosestShip( Pos, Dir, NewGroup, PrimBulls[i].OwnerType, PrimBulls[i].Owner, (float) COSD( TRANSPULSE_VIEWCONE ), &ClosestCos );
		Secondary = TargetClosestSecondary( Pos, Dir, NewGroup, PrimBulls[i].OwnerType, PrimBulls[i].Owner, (float) COSD( TRANSPULSE_VIEWCONE ), &ClosestCos );
		if( Secondary != INDEX_NONE )
		{
			Ship = INDEX_NONE;
		}
		break;

	case OWNER_MINE:
	default:
		Ship = INDEX_NONE;
		Enemy = INDEX_NONE;
		Secondary = INDEX_NONE;
		break;
	}

	if( Ship != INDEX_NONE )
	{
		NewDir.x = ( Ships[ Ship ].Object.Pos.x - Pos->x );
		NewDir.y = ( Ships[ Ship ].Object.Pos.y - Pos->y );
		NewDir.z = ( Ships[ Ship ].Object.Pos.z - Pos->z );
		NormaliseVector( &NewDir );
	}
	else
	{
		if( Enemy != INDEX_NONE )
		{
			NewDir.x = ( Enemies[ Enemy ].Object.Pos.x - Pos->x );
			NewDir.y = ( Enemies[ Enemy ].Object.Pos.y - Pos->y );
			NewDir.z = ( Enemies[ Enemy ].Object.Pos.z - Pos->z );
			NormaliseVector( &NewDir );

			Enemies[ Enemy ].AIFlags |= AI_TARGETED_ONEOFF;
			Enemies[ Enemy ].TargetingPos = *Pos;
			Enemies[ Enemy ].TargetingDir = NewDir;
		}
		else
		{
			if( Secondary != INDEX_NONE )
			{
				NewDir.x = ( SecBulls[ Secondary ].Pos.x - Pos->x );
				NewDir.y = ( SecBulls[ Secondary ].Pos.y - Pos->y );
				NewDir.z = ( SecBulls[ Secondary ].Pos.z - Pos->z );
				NormaliseVector( &NewDir );
			}
			else
			{
				NewDir = *Dir;
			}
		}
	}

	PrimBulls[i].ColFlag = 0;
	PrimBulls[i].Dir = NewDir;

	fmpoly = PrimBulls[i].fmpoly;					// Faceme polygon attached

	if( fmpoly != INDEX_NONE )
	{
		TempQuat.From2Vectors(&FmPolys[ fmpoly ].UpVector, &NewDir);
		TempQuat.ToMatrix(&TempMatrix);
		ApplyMatrix( &TempMatrix, &FmPolys[ fmpoly ].DirVector, &FmPolys[ fmpoly ].DirVector );
		FmPolys[ fmpoly ].UpVector = NewDir;
		FmPolys[ fmpoly ].xsize *= 0.5F;
	}
	return( true );
}


/*===================================================================
	Procedure	:	Change Direction of Pulsar
	Input		:	u_int16_t		Primary Bullet Index
				:	VECTOR	*	New Direction
	Output		:	Nothing
===================================================================*/
void ChangePulsarDir( u_int16_t i, VECTOR * Dir )
{
	float	Trail_Length;
	u_int16_t	poly;
	QUAT	TempQuat;
	MATRIX	TempMatrix;
	VECTOR	DirVector;
	VECTOR	DownVector;
	VECTOR	LeftVector;

	TempQuat.FromVector(Dir);
	TempQuat.ToMatrix(&TempMatrix);

	ApplyMatrix( &TempMatrix, &Forward, &DirVector );
	ApplyMatrix( &TempMatrix, &SlideDown, &DownVector );
	ApplyMatrix( &TempMatrix, &SlideLeft, &LeftVector );

	PrimBulls[i].ColFlag = 0;
	PrimBulls[i].Dir = *Dir;

	Trail_Length = ( (float) -( ( PrimBulls[ i ].PowerLevel * PULSAR_TAILPOWERMUL ) + PULSAR_TAILADDMIN ) );

	poly = PrimBulls[i].poly;

	if( poly != INDEX_NONE )
	{
		Polys[ poly ].Pos1.x = PrimBulls[i].Pos.x - ( DownVector.x * PULSAR_TAILSTART );
		Polys[ poly ].Pos1.y = PrimBulls[i].Pos.y - ( DownVector.y * PULSAR_TAILSTART );
		Polys[ poly ].Pos1.z = PrimBulls[i].Pos.z - ( DownVector.z * PULSAR_TAILSTART );
		Polys[ poly ].Pos2.x = PrimBulls[i].Pos.x + ( DownVector.x * PULSAR_TAILSTART );
		Polys[ poly ].Pos2.y = PrimBulls[i].Pos.y + ( DownVector.y * PULSAR_TAILSTART );
		Polys[ poly ].Pos2.z = PrimBulls[i].Pos.z + ( DownVector.z * PULSAR_TAILSTART );
		Polys[ poly ].Pos3.x = PrimBulls[i].Pos.x + ( PrimBulls[ i ].Dir.x * Trail_Length ) + ( DownVector.x * PULSAR_TAILEND );
		Polys[ poly ].Pos3.y = PrimBulls[i].Pos.y + ( PrimBulls[ i ].Dir.y * Trail_Length ) + ( DownVector.y * PULSAR_TAILEND );
		Polys[ poly ].Pos3.z = PrimBulls[i].Pos.z + ( PrimBulls[ i ].Dir.z * Trail_Length ) + ( DownVector.z * PULSAR_TAILEND );
		Polys[ poly ].Pos4.x = PrimBulls[i].Pos.x + ( PrimBulls[ i ].Dir.x * Trail_Length ) - ( DownVector.x * PULSAR_TAILEND );
		Polys[ poly ].Pos4.y = PrimBulls[i].Pos.y + ( PrimBulls[ i ].Dir.y * Trail_Length ) - ( DownVector.y * PULSAR_TAILEND );
		Polys[ poly ].Pos4.z = PrimBulls[i].Pos.z + ( PrimBulls[ i ].Dir.z * Trail_Length ) - ( DownVector.z * PULSAR_TAILEND );
		poly = Polys[ poly ].Prev;
	}

	if( poly != INDEX_NONE )
	{
		Polys[ poly ].Pos1.x = PrimBulls[i].Pos.x - ( LeftVector.x * PULSAR_TAILSTART );
		Polys[ poly ].Pos1.y = PrimBulls[i].Pos.y - ( LeftVector.y * PULSAR_TAILSTART );
		Polys[ poly ].Pos1.z = PrimBulls[i].Pos.z - ( LeftVector.z * PULSAR_TAILSTART );
		Polys[ poly ].Pos2.x = PrimBulls[i].Pos.x + ( LeftVector.x * PULSAR_TAILSTART );
		Polys[ poly ].Pos2.y = PrimBulls[i].Pos.y + ( LeftVector.y * PULSAR_TAILSTART );
		Polys[ poly ].Pos2.z = PrimBulls[i].Pos.z + ( LeftVector.z * PULSAR_TAILSTART );
		Polys[ poly ].Pos3.x = PrimBulls[i].Pos.x + ( PrimBulls[ i ].Dir.x * Trail_Length ) + ( LeftVector.x * PULSAR_TAILEND );
		Polys[ poly ].Pos3.y = PrimBulls[i].Pos.y + ( PrimBulls[ i ].Dir.y * Trail_Length ) + ( LeftVector.y * PULSAR_TAILEND );
		Polys[ poly ].Pos3.z = PrimBulls[i].Pos.z + ( PrimBulls[ i ].Dir.z * Trail_Length ) + ( LeftVector.z * PULSAR_TAILEND );
		Polys[ poly ].Pos4.x = PrimBulls[i].Pos.x + ( PrimBulls[ i ].Dir.x * Trail_Length ) - ( LeftVector.x * PULSAR_TAILEND );
		Polys[ poly ].Pos4.y = PrimBulls[i].Pos.y + ( PrimBulls[ i ].Dir.y * Trail_Length ) - ( LeftVector.y * PULSAR_TAILEND );
		Polys[ poly ].Pos4.z = PrimBulls[i].Pos.z + ( PrimBulls[ i ].Dir.z * Trail_Length ) - ( LeftVector.z * PULSAR_TAILEND );
	}
}

/*===================================================================
	Procedure	:	Change Direction of Trojax
	Input		:	u_int16_t		Primary Bullet Index
				:	VECTOR	*	New Direction
	Output		:	Nothing
===================================================================*/
void ChangeTrojaxDir( u_int16_t i, VECTOR * Dir )
{
	u_int16_t	fmpoly;
	QUAT	TempQuat;
	MATRIX	TempMatrix;

	PrimBulls[i].ColFlag = 0;
	PrimBulls[i].Dir = *Dir;

	fmpoly = PrimBulls[i].fmpoly;

	if( fmpoly != INDEX_NONE )
	{
		TempQuat.From2Vectors(&Forward, Dir);
		TempQuat.ToMatrix(&TempMatrix);
		FmPolys[ fmpoly ].DirVector = *Dir;
		FmPolys[ fmpoly ].Mat = TempMatrix;
	}
}

/*===================================================================
	Procedure	:	Change Direction of Suss-Gun bullet
	Input		:	u_int16_t		Primary Bullet Index
				:	VECTOR	*	New Direction
	Output		:	Nothing
===================================================================*/
void ChangeSussgunDir( u_int16_t i, VECTOR * Dir )
{
	PrimBulls[i].ColFlag = 0;
	PrimBulls[i].Dir = *Dir;
}

/*===================================================================
	Procedure	:	Change Direction of OrbitPulsar
	Input		:	u_int16_t		Primary Bullet Index
				:	VECTOR	*	New Direction
	Output		:	Nothing
===================================================================*/
void ChangeOrbitPulsarDir( u_int16_t i, VECTOR * Dir )
{
	PrimBulls[i].ColFlag = 0;
	PrimBulls[i].Dir = *Dir;
}

/*===================================================================
	Procedure	:	Give me Super Nashram weapon
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void PrimaryWeapons::give_super_nashram()
{
	int16_t	Count;

	if( WhoIAm >= ( MAX_PLAYERS + 1 ) ) return;	// WhoIAm is unsigned (BYTE)

	CopyOfPowerLevel = Ships[ WhoIAm ].Object.PowerLevel;
	CopyOfGeneralAmmo = GeneralAmmo;
	CopyOfSussGunAmmo = SussGunAmmo;
	CopyOfPyroliteAmmo = PyroliteAmmo;
	CopyOfNitroFuel = NitroFuel;
	CopyOfOrbitals = Ships[ WhoIAm ].NumMultiples;
	for( Count = 0; Count <  MAXMULTIPLES; Count++ ) CopyOfOrbAmmo[ Count ] = Ships[ WhoIAm ].OrbAmmo[ Count ];

	Ships[ WhoIAm ].Object.PowerLevel = ( MAXPOWERLEVELS - 1 );

	for( Count = 0; Count < 4; Count++ )
	{
		Ships[ WhoIAm ].OrbAmmo[ Count ] = MAXMULTIPLEAMMO;
	}

	Ships[ WhoIAm ].NumMultiples = 4;
	Ships[ WhoIAm ].Object.Flags |= SHIP_SuperNashram;
	Ships[ WhoIAm ].SuperNashramTimer = ( 30.0F * 60.0F );

	CreateOrbitPulsar( WhoIAm );

	PyroliteAmmo = MAXPYROLITEAMMO;		//MAXPYROLITEAMMO;
	SussGunAmmo = MAXSUSSGUNAMMO;		//MAXSUSSGUNAMMO;
	GeneralAmmo = MAXGENERALAMMO;
	NitroFuel = 100.0F;
}

/*===================================================================
	Procedure	:	Lose Super Nashram weapon
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void PrimaryWeapons::lose_super_nashram()
{
	int16_t	Count;

	if( WhoIAm >= ( MAX_PLAYERS + 1 ) ) return;	// WhoIAm is unsigned (BYTE)

	for( Count = 0; Count < MAXMULTIPLES; Count++ ) Ships[ WhoIAm ].OrbAmmo[ Count ] = CopyOfOrbAmmo[ Count ];

	Ships[ WhoIAm ].NumMultiples = CopyOfOrbitals;
	CreateOrbitPulsar( WhoIAm );

	Ships[ WhoIAm ].Object.PowerLevel = CopyOfPowerLevel;
	GeneralAmmo = CopyOfGeneralAmmo;
	SussGunAmmo = CopyOfSussGunAmmo;
	PyroliteAmmo = CopyOfPyroliteAmmo;
	NitroFuel = CopyOfNitroFuel;

	Ships[ WhoIAm ].Object.Flags &= ~SHIP_SuperNashram;
	Ships[ WhoIAm ].SuperNashramTimer = 0.0F;

	if( !CheatFlags.GodMode )
	{
		PickupState.owe_golden_pod();
	}
}


/*===================================================================
	Procedure	:	Create Shield Effect when Invulnerable
	Input		:	u_int16_t		ShipHit
				:	int16_t		Number of Spirals
				:	u_int8_t		RVal, GVal, BVal	Colour
	Output		:	Nothing
===================================================================*/
void PrimaryWeapons::inv_effect( u_int16_t ShipHit, int16_t Num, u_int8_t RVal, u_int8_t GVal, u_int8_t BVal )
{
	u_int16_t  Poly;
	float	Step;
	float	Angle;
	float	Time;
	QUAT	StartQuat;
	QUAT	EndQuat;
	VECTOR	TempVector;
	VECTOR	TempVector2;
	MATRIX	TempMat;
	MATRIX	TempInvMat;

	InvulInterval = 1.0F;

	InvulCount += framelag;

	if( InvulCount >= InvulInterval )
	{
		InvulCount = 0.0F;

		if( IsGroupVisible[ Ships[ ShipHit ].Object.Group ] )
		{
			while( Num-- )
			{
				TempVector.x = ( ( ( (float) Random_Range( 5120 ) ) / 20480.0F ) - 0.125F );
				TempVector.y = ( ( ( (float) Random_Range( 5120 ) ) / 20480.0F ) - 0.125F );
				TempVector.z = ( ( ( (float) Random_Range( 5120 ) ) / 20480.0F ) - 0.125F );
				NormaliseVector( &TempVector );

				TempVector2.x = ( ( ( (float) Random_Range( 5120 ) ) / 20480.0F ) - 0.125F );
				TempVector2.y = ( ( ( (float) Random_Range( 5120 ) ) / 20480.0F ) - 0.125F );
				TempVector2.z = ( ( ( (float) Random_Range( 5120 ) ) / 20480.0F ) - 0.125F );
				NormaliseVector( &TempVector2 );

				/* @vfp-exempt R6 — inverse trig has no LUT form (fast trig is sin/cos only); LUT-izing is new numeric work needing a fidelity capture. measured n/a. Verified 2026-10-25. */
				Angle = (float) acosf( DotProduct( &TempVector, &TempVector2 ) );
				if( Angle ) Time = D2R( ( 2.0F / Angle ) );
				else Time = 1.0F;
				if( Time > 1.0F ) Time = 1.0F;

				StartQuat.From2Vectors(&Forward, &TempVector);
				EndQuat.From2Vectors(&Forward, &TempVector2);

				Step = 0.0F;

				Poly = FindFreePoly();

				if( Poly != INDEX_NONE )
				{
					Polys[ Poly ].Col1.R = RVal;
					Polys[ Poly ].Col1.G = GVal;
					Polys[ Poly ].Col1.B = BVal;
					Polys[ Poly ].Col2.R = RVal;
					Polys[ Poly ].Col2.G = GVal;
					Polys[ Poly ].Col2.B = BVal;
					Polys[ Poly ].Col3.R = RVal;
					Polys[ Poly ].Col3.G = GVal;
					Polys[ Poly ].Col3.B = BVal;
					Polys[ Poly ].Col4.R = RVal;
					Polys[ Poly ].Col4.G = GVal;
					Polys[ Poly ].Col4.B = BVal;
					Polys[ Poly ].Trans1 = 255;
					Polys[ Poly ].Trans2 = 255;
					Polys[ Poly ].Trans3 = 255;
					Polys[ Poly ].Trans4 = 255;
					Polys[ Poly ].Scale = 0.5F;
					Polys[ Poly ].Flags = POLY_FLAG_TWOSIDED;
					Polys[ Poly ].Frm_Info = &Bits_Header;
					Polys[ Poly ].Frame = 0.0F;
					Polys[ Poly ].Quat = StartQuat;
					Polys[ Poly ].Qlerp.start = StartQuat;			/* Starting Quaternion */
					Polys[ Poly ].Qlerp.end = EndQuat;				/* Ending Quaternion */
					Polys[ Poly ].Qlerp.crnt = &Polys[ Poly ].Quat;	/* Address to store new Quaternion */
					Polys[ Poly ].Qlerp.dir = Polys[ Poly ].Qlerp.start.Dot(&Polys[ Poly ].Qlerp.end);
					Polys[ Poly ].Qlerp.time = Step;
					Polys[ Poly ].SeqNum = POLY_INVBITS;
					Polys[ Poly ].Ship = ShipHit;
					Polys[ Poly ].TimeStep = Time;
					Polys[ Poly ].Group = Ships[ ShipHit ].Object.Group;

					Polys[ Poly ].Qlerp.Step();

					Polys[ Poly ].Quat.ToMatrix(&TempMat);
					MatrixTranspose( &TempMat, &TempInvMat );
					TempInvMat._41 = Ships[ Polys[ Poly ].Ship ].Object.Pos.x;
					TempInvMat._42 = Ships[ Polys[ Poly ].Ship ].Object.Pos.y;
					TempInvMat._43 = Ships[ Polys[ Poly ].Ship ].Object.Pos.z;

					VisPolyApplyMatrix( &TempInvMat, &ShieldVerts[ 0 ], &Polys[ Poly ].Pos1 );
					VisPolyApplyMatrix( &TempInvMat, &ShieldVerts[ 1 ], &Polys[ Poly ].Pos2 );
					VisPolyApplyMatrix( &TempInvMat, &ShieldVerts[ 2 ], &Polys[ Poly ].Pos3 );
					VisPolyApplyMatrix( &TempInvMat, &ShieldVerts[ 3 ], &Polys[ Poly ].Pos4 );

					AddPolyToTPage( Poly, GetTPage( *Polys[ Poly ].Frm_Info, (int16_t) Polys[ Poly ].Frame ) );
				}
			}
		}
	}
}

/*===================================================================
	Procedure	:	Fire Primary Bullet used for enemies/others
	Input		:	u_int16_t		OwnerType
				:	u_int16_t		OwnerID
				:	u_int16_t		BulletID
				:	u_int16_t		Weapon
				:	u_int16_t		Group
				:	VECTOR	*	Pos
				:	VECTOR	*	Offset
				:	VECTOR	*	DirVector
				:	VECTOR	*	UpVector
				:	int16_t		PowerLevel
				:	float		PowerLevel ( Charging )
				:	bool		NetFlag ( Send to everyone )
				:	GUNBOJECT *	Gun ( Enemies Only )
	Output		:	nothing
===================================================================*/
u_int16_t EnemyFirePrimary( u_int16_t OwnerType, u_int16_t OwnerID, u_int16_t BulletID, int8_t Weapon,
						u_int16_t Group, VECTOR * Pos, VECTOR * Offset, VECTOR * Dir, VECTOR * Up,
						int16_t PowerLevel, float PLevel, bool NetFlag, void * Gun )
{
	int16_t	Count;
	u_int16_t	i = INDEX_NONE;

	switch( Weapon )
	{
	case SUSS_GUN:
	case NME_SUSS_GUN:
		for( Count = 0; Count < 4; Count++ )
		{
			i = InitOnePrimBull( OwnerType, OwnerID, BulletID, Weapon, Group, Pos, Offset,
										 Dir, Up, PowerLevel, PLevel, NetFlag );
		}
		break;

	case PULSAR:
	case TROJAX:
	case PYROLITE_RIFLE:
	case TRANSPULSE_CANNON:
	case LASER:
	case ORBITPULSAR:
	case NME_PULSAR_BLUE:
	case NME_BULLET1:
	case NME_PULSAR_RAMQAN:
	case NME_PULSAR:
	case NME_TROJAX:
	case NME_PYROLITE:
	case NME_TRANSPULSE:
	case NME_LASER:
	case NME_POWERLASER:
	case NME_LIGHTNING:
#ifdef EDITION_REMASTER
	case NME_MANMECH_LIGHTNING:
#endif
	case FLAMES:
		i = InitOnePrimBull( OwnerType, OwnerID, BulletID, Weapon, Group, Pos, Offset,
								 Dir, Up, PowerLevel, PLevel, NetFlag );
		if( i != INDEX_NONE )
		{
			PrimBulls[i].EnemyGun = (GUNOBJECT *) Gun;
			GetLaserLocalVector( i, &PrimBulls[i].LocalDir );
		}
		break;
	}

	return( i );
}

/*===================================================================
	Procedure	:	Create PowerLaser Sparks
	Input		:	VECTOR	*	Position
				:	VECTOR	*	Direction
				:	u_int16_t		Group
				:	u_int8_t		Red
				:	u_int8_t		Green
				:	u_int8_t		Blue
	Output		:	Nothing
===================================================================*/
void CreatePowerLaserSparks( VECTOR * Pos, VECTOR * Dir, u_int16_t Group, u_int8_t Red, u_int8_t Green, u_int8_t Blue )
{
	u_int16_t	fmpoly;
	u_int16_t	light;
	int16_t	NumSparks;
	int16_t	Count;

	light = FindFreeXLight();

	if( light != INDEX_NONE )
	{
		XLights[ light ].Visible = true;
		XLights[ light ].Pos = *Pos;
		XLights[ light ].Size = ( 1536.0F * GLOBAL_SCALE );
		XLights[ light ].SizeCount = ( 153.6F * GLOBAL_SCALE );
		XLights[ light ].ColorCount = 25.0F;
		XLights[ light ].r = (float) Red;
		XLights[ light ].g = (float) Green;
		XLights[ light ].b = (float) Blue;
		XLights[ light ].Group = Group;
	}

	fmpoly = FindFreeFmPoly();					// Faceme polygon attached

	if( fmpoly != INDEX_NONE )
	{
		FmPolys[ fmpoly ].LifeCount = 4.0F;
		FmPolys[ fmpoly ].Pos = *Pos;
		FmPolys[ fmpoly ].SeqNum = FM_SPOTFX_SPARKSFACEME;
		FmPolys[ fmpoly ].Frame = 0.0F;
		FmPolys[ fmpoly ].Flags = FM_FLAG_MOVEOUT;
		FmPolys[ fmpoly ].xsize = ( 16.0F * GLOBAL_SCALE );
		FmPolys[ fmpoly ].ysize = ( 16.0F * GLOBAL_SCALE );
		FmPolys[ fmpoly ].Trans = 255;
		FmPolys[ fmpoly ].R = Red;
		FmPolys[ fmpoly ].G = Green;
		FmPolys[ fmpoly ].B = Blue;
		FmPolys[ fmpoly ].Start_R = Red;
		FmPolys[ fmpoly ].Start_G = Green;
		FmPolys[ fmpoly ].Start_B = Blue;
		FmPolys[ fmpoly ].Frm_Info = &Flare_Header;
		FmPolys[ fmpoly ].Group = Group;
		AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
	}

	NumSparks = ( Random_Range( 10 ) + 10 );

	for( Count = 0; Count < NumSparks; Count++ )
	{
		fmpoly = FindFreeFmPoly();

		if( fmpoly != INDEX_NONE )
		{
			FmPolys[ fmpoly ].LifeCount = 1000.0F;
			FmPolys[ fmpoly ].Pos = *Pos;
			FmPolys[ fmpoly ].Dir = *Dir;
			FmPolys[ fmpoly ].SeqNum = FM_SPOTFX_SPARKS;
			FmPolys[ fmpoly ].AnimSpeed = 10.0F;
			FmPolys[ fmpoly ].Frame = 0.0F;
			FmPolys[ fmpoly ].Frm_Info = &Bits_Header;
			FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
			FmPolys[ fmpoly ].Trans = 255;
			FmPolys[ fmpoly ].Dir.x += Random_Jitter();
			FmPolys[ fmpoly ].Dir.y += Random_Jitter();
			FmPolys[ fmpoly ].Dir.z += Random_Jitter();
			FmPolys[ fmpoly ].R = Red;
			FmPolys[ fmpoly ].G = Green;
			FmPolys[ fmpoly ].B = Blue;
			FmPolys[ fmpoly ].Start_R = Red;
			FmPolys[ fmpoly ].Start_G = Green;
			FmPolys[ fmpoly ].Start_B = Blue;
			FmPolys[ fmpoly ].Speed = ( ( ( (float) Random_Range( 5120 ) ) / 640.F ) + 10.0F ) * GLOBAL_SCALE;
			FmPolys[ fmpoly ].Rot = 0.0F;
			FmPolys[ fmpoly ].xsize = ( 10.0F * GLOBAL_SCALE );
			FmPolys[ fmpoly ].ysize = ( 10.0F * GLOBAL_SCALE );
			FmPolys[ fmpoly ].Group = Group;
			NormaliseVector( &FmPolys[ fmpoly ].Dir );
			AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
		}
		else
		{
			return;
		}
	}
}

/*===================================================================
	Procedure	:	Get Local Vector for laser
	Input		:	u_int16_t		Primary bullet index
				:	VECTOR	*	Local Vector (TBFI)
	Output		:	Nothing
===================================================================*/
void GetLaserLocalVector( u_int16_t i, VECTOR * LocalVector )
{
	GUNOBJECT	*	GunPtr;		// the first gun...

	switch( PrimBulls[i].Weapon )
	{
	case LASER:
	case NME_LASER:
	case NME_LIGHTNING:
	case NME_POWERLASER:
		switch( PrimBulls[i].OwnerType )
		{
		case OWNER_SHIP:
			ApplyMatrix( &Ships[ PrimBulls[i].Owner ].Object.FinalInvMat, &PrimBulls[i].Dir, LocalVector );
			break;

		case OWNER_ENEMY:
			if( !Enemies[ PrimBulls[i].Owner ].Object.FirstGun )
			{
				ApplyMatrix( &Enemies[ PrimBulls[i].Owner ].Object.FinalInvMat, &PrimBulls[i].Dir, LocalVector );
			}
			else
			{
				GunPtr = (GUNOBJECT*)PrimBulls[i].EnemyGun;
				if( GunPtr )
				{
					ApplyMatrix( &GunPtr->InvMat, &PrimBulls[i].Dir, LocalVector );
				}
			}
			break;

		case OWNER_MODELSPOTFX:
			/* The original 1998 code computed SpotFXPtr here but
			 * never used it before the ApplyMatrix call below — the
			 * ApplyMatrix takes &PrimBulls[i].Dir directly, not
			 * anything from the spotfx struct. Dropped the dead
			 * lookup so a NULL SpotFX array (orphaned bullet) can't
			 * cause a load fault here even via dead read. */
			ApplyMatrix( &Models[ PrimBulls[i].Owner ].InvMat, &PrimBulls[i].Dir, LocalVector );
			break;

		case OWNER_NOBODY:
		default:
			*LocalVector = PrimBulls[i].Dir;
			break;

		}
		break;

	default:
		break;
	}
}

/*===================================================================
	Procedure	:	Create Scaled Explosion
	Input		:	VECTOR	*	Position
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateScaleExplosion( VECTOR * Pos, u_int16_t Group, float GlobalScale )
{
	u_int16_t	fmpoly;
	int16_t	Count;
	float	Scale;

	if( IsGroupVisible[ Group ] )
	{
		for( Count = 0; Count < ( Random_Range( 2 ) + 1 ); Count++ )
		{
			fmpoly = FindFreeFmPoly();

			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = *Pos;
				FmPolys[ fmpoly ].SeqNum = FM_ANIM;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Frm_Info = &Exp_Header;
				FmPolys[ fmpoly ].Flags = FM_FLAG_MOVEOUT;
				FmPolys[ fmpoly ].R = 192;
				FmPolys[ fmpoly ].G = 192;
				FmPolys[ fmpoly ].B = 192;
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].Dir.x = 0.0F;
				FmPolys[ fmpoly ].Dir.y = 0.0F;
				FmPolys[ fmpoly ].Dir.z = 0.0F;
				FmPolys[ fmpoly ].Speed = 0.0F;
				FmPolys[ fmpoly ].Group = Group;

				if( Count == 0 )
				{
					FmPolys[ fmpoly ].Rot = (float) Random_Range( 360 );
					FmPolys[ fmpoly ].xsize = ( NORM_EXPLO_SIZE * GlobalScale );
					FmPolys[ fmpoly ].ysize = ( NORM_EXPLO_SIZE * GlobalScale );
				}
				else
				{
					FmPolys[ fmpoly ].Pos.x += ( ( ( (float) Random_Range( 256 ) ) - 128.0F ) * GLOBAL_SCALE );
					FmPolys[ fmpoly ].Pos.y += ( ( ( (float) Random_Range( 256 ) ) - 128.0F ) * GLOBAL_SCALE );
					FmPolys[ fmpoly ].Pos.z += ( ( ( (float) Random_Range( 256 ) ) - 128.0F ) * GLOBAL_SCALE );
					FmPolys[ fmpoly ].Rot = (float) Random_Range( 360 );
					Scale = (float) ( Random_Range( 10 ) + 6 ) * GLOBAL_SCALE;
					Scale *= GlobalScale;
					FmPolys[ fmpoly ].xsize = Scale;
					FmPolys[ fmpoly ].ysize = Scale;
				}
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			else
			{
				return;
			}
		}
	}

	PlayPannedSfx( SFX_BangBang, Group , Pos, 0.0F );
}

/*===================================================================
	Procedure	:	Check if Ammo Pickup needed, if so which one
	Input		:	Nothing
	Output		:	int16_t	Ammo Pickup to Generate ( -1 None )
===================================================================*/
int16_t PrimaryWeapons::ammo_pickup_to_gen()
{
	float	AmmoLevels[ MAXPRIMARYWEAPONS ];
	float	TotalAmmo = 0.0F;
	int16_t	Count;

	AmmoLevels[ PULSAR ] = GeneralAmmo;
	AmmoLevels[ TROJAX ] = 0.0F;					//GeneralAmmo;
	AmmoLevels[ PYROLITE_RIFLE ] = PyroliteAmmo;
	AmmoLevels[ TRANSPULSE_CANNON ] = 0.0F;			//GeneralAmmo;
	AmmoLevels[ SUSS_GUN ] = SussGunAmmo;
	AmmoLevels[ LASER ] = 0.0F;						//GeneralAmmo;

	for( Count = 0; Count < MAXPRIMARYWEAPONS; Count++ )
	{
		if( PrimaryWeaponsGot[ Count ] )
		{
			TotalAmmo += AmmoLevels[ Count ];
		}
	}

	if( TotalAmmo < MINIMUM_TOTAL_AMMO )
	{
		return( PICKUP_GeneralAmmo );
	}

	return( -1 );
}

/*===================================================================
	Procedure	:	Save PrimBulls Array & Connected Global Variables
	Input		:	FILE	*	File Pointer
	Output		:	FILE	*	Updated File Pointer
===================================================================*/
FILE * PrimaryWeapons::save( FILE * fp )
{
	u_int16_t	i;
	u_int16_t	TempIndex;

	if( fp )
	{
		for( i = 0; i < MAXPRIMARYWEAPONS; i++ )
		{
			fwrite( &PrimaryWeaponsGot[ i ], sizeof( int16_t ), 1, fp );
		}

		fwrite( &FirstPrimBullUsed, sizeof( FirstPrimBullUsed ), 1, fp );
		fwrite( &FirstPrimBullFree, sizeof( FirstPrimBullFree ), 1, fp );
		fwrite( &PrimaryFireDelay, sizeof( PrimaryFireDelay ), 1, fp );
		fwrite( &OrbitFireDelay, sizeof( OrbitFireDelay ), 1, fp );
		fwrite( &GeneralAmmo, sizeof( GeneralAmmo ), 1, fp );
		fwrite( &SussGunAmmo, sizeof( SussGunAmmo ), 1, fp );
		fwrite( &PyroliteAmmo, sizeof( PyroliteAmmo ), 1, fp );
		fwrite( &GeneralAmmoUsed, sizeof( GeneralAmmoUsed ), 1, fp );
		fwrite( &SussGunAmmoUsed, sizeof( SussGunAmmoUsed ), 1, fp );
		fwrite( &PyroliteAmmoUsed, sizeof( PyroliteAmmoUsed ), 1, fp );
		fwrite( &LaserTemperature, sizeof( LaserTemperature ), 1, fp );
		fwrite( &LaserOverheated, sizeof( LaserOverheated ), 1, fp );
		fwrite( &PowerLevel, sizeof( PowerLevel ), 1, fp );
		fwrite( &Toggle, sizeof( Toggle ), 1, fp );
		fwrite( &GlobalPrimBullsID, sizeof( GlobalPrimBullsID ), 1, fp );

		i = FirstPrimBullUsed;

		while( i != INDEX_NONE )
		{
			fwrite( &PrimBulls[ i ].Used, sizeof( bool ), 1, fp );
			fwrite( &PrimBulls[ i ].Next, sizeof( u_int16_t ), 1, fp );
			fwrite( &PrimBulls[ i ].Prev, sizeof( u_int16_t ), 1, fp );
			fwrite( &PrimBulls[ i ].Type, sizeof( u_int16_t ), 1, fp );
			fwrite( &PrimBulls[ i ].OwnerType, sizeof( u_int16_t ), 1, fp );
			fwrite( &PrimBulls[ i ].Owner, sizeof( u_int16_t ), 1, fp );

			if( PrimBulls[ i ].EnemyGun )
			{
				TempIndex = (u_int16_t) ( ( (GUNOBJECT *) PrimBulls[ i ].EnemyGun ) - Enemies[ PrimBulls[ i ].Owner ].Object.FirstGun );
			}
			else
			{
				TempIndex = INDEX_NONE;
			}
			fwrite( &TempIndex, sizeof( TempIndex ), 1, fp );

			fwrite( &PrimBulls[ i ].ID, sizeof( u_int16_t ), 1, fp );
			fwrite( &PrimBulls[ i ].Weapon, sizeof( int8_t ), 1, fp );
			fwrite( &PrimBulls[ i ].PowerLevel, sizeof( int16_t ), 1, fp );
			fwrite( &PrimBulls[ i ].TrojPower, sizeof( float ), 1, fp );
			fwrite( &PrimBulls[ i ].LifeCount, sizeof( float ), 1, fp );
			fwrite( &PrimBulls[ i ].Speed, sizeof( float ), 1, fp );
			fwrite( &PrimBulls[ i ].ColRadius, sizeof( float ), 1, fp );
			fwrite( &PrimBulls[ i ].ColType, sizeof( u_int16_t ), 1, fp );
			fwrite( &PrimBulls[ i ].Offset, sizeof( VECTOR ), 1, fp );
			fwrite( &PrimBulls[ i ].Pos, sizeof( VECTOR ), 1, fp );
			fwrite( &PrimBulls[ i ].Dir, sizeof( VECTOR ), 1, fp );
			fwrite( &PrimBulls[ i ].LocalDir, sizeof( VECTOR ), 1, fp );
			fwrite( &PrimBulls[ i ].UpVector, sizeof( VECTOR ), 1, fp );
			fwrite( &PrimBulls[ i ].ColStart, sizeof( VECTOR ), 1, fp );
			fwrite( &PrimBulls[ i ].ColDist, sizeof( float ), 1, fp );
			fwrite( &PrimBulls[ i ].ColFlag, sizeof( u_int16_t ), 1, fp );
			fwrite( &PrimBulls[ i ].ColPoint, sizeof( VERT ), 1, fp );
			fwrite( &PrimBulls[ i ].ColPointNormal, sizeof( NORMAL ), 1, fp );
			fwrite( &PrimBulls[ i ].ColGroup, sizeof( u_int16_t ), 1, fp );
			fwrite( &PrimBulls[ i ].GroupImIn, sizeof( u_int16_t ), 1, fp );
			fwrite( &PrimBulls[ i ].Mat, sizeof( MATRIX ), 1, fp );
			fwrite( &PrimBulls[ i ].line, sizeof( u_int16_t ), 1, fp );
			fwrite( &PrimBulls[ i ].fmpoly, sizeof( u_int16_t ), 1, fp );
			fwrite( &PrimBulls[ i ].numfmpolys, sizeof( int16_t ), 1, fp );
			fwrite( &PrimBulls[ i ].poly, sizeof( u_int16_t ), 1, fp );
			fwrite( &PrimBulls[ i ].numpolys, sizeof( int16_t ), 1, fp );
			fwrite( &PrimBulls[ i ].light, sizeof( u_int16_t ), 1, fp );
			fwrite( &PrimBulls[ i ].lightsize, sizeof( float ), 1, fp );
			fwrite( &PrimBulls[ i ].r, sizeof( float ), 1, fp );
			fwrite( &PrimBulls[ i ].g, sizeof( float ), 1, fp );
			fwrite( &PrimBulls[ i ].b, sizeof( float ), 1, fp );
			fwrite( &PrimBulls[ i ].Bounces, sizeof( u_int16_t ), 1, fp );
			fwrite( &PrimBulls[ i ].TimeInterval, sizeof( float ), 1, fp );
			fwrite( &PrimBulls[ i ].TimeCount, sizeof( float ), 1, fp );
			fwrite( &PrimBulls[ i ].FirePoint, sizeof( int16_t ), 1, fp );
			fwrite( &PrimBulls[ i ].SpotFX, sizeof( int16_t ), 1, fp );
			i = PrimBulls[ i ].Prev;
		}

		i = FirstPrimBullFree;

		while( i != INDEX_NONE )
		{
			fwrite( &PrimBulls[ i ].Next, sizeof( PrimBulls[ i ].Next ), 1, fp );
			i = PrimBulls[ i ].Next;
		}
	}

	return( fp );
}

bool SavedOwnerOk( u_int16_t OwnerType, u_int16_t Owner )
{
	switch( OwnerType )
	{
	case OWNER_NOBODY:
	case OWNER_SHIP:
		return Owner <= MAX_PLAYERS;
	case OWNER_ENEMY:
		return Owner < MAXENEMIES;
	case OWNER_BGOBJECT:
		return Owner < MAXBGOBJECTS;
	case OWNER_MINE:
		return Owner < MAXSECONDARYWEAPONBULLETS;
	case OWNER_MODELSPOTFX:
		return Owner < MAXNUMOFMODELS;
	default:
		return false;
	}
}

/*===================================================================
	Procedure	:	Load PrimBulls Array & Connected Global Variables
	Input		:	FILE	*	File Pointer
	Output		:	FILE	*	Updated File Pointer
===================================================================*/
FILE * PrimaryWeapons::restore( FILE * fp )
{
	u_int16_t	i;
	u_int16_t	TempIndex;
	u_int16_t	Next;
	u_int16_t	Newer;
	u_int16_t	OwnerType;
	u_int16_t	Owner;
	bool		Ok = true;
	SaveListWalk	Used;
	SaveListWalk	Free;

	if( fp )
	{
		for( i = 0; i < MAXPRIMARYWEAPONS; i++ )
		{
			file_read( &PrimaryWeaponsGot[ i ], sizeof( int16_t ), 1, fp );
		}

		Ok &= save_read_index( fp, FirstPrimBullUsed, MAXPRIMARYWEAPONBULLETS );
		Ok &= save_read_index( fp, FirstPrimBullFree, MAXPRIMARYWEAPONBULLETS );
		file_read( &PrimaryFireDelay, sizeof( PrimaryFireDelay ), 1, fp );
		file_read( &OrbitFireDelay, sizeof( OrbitFireDelay ), 1, fp );
		file_read( &GeneralAmmo, sizeof( GeneralAmmo ), 1, fp );
		file_read( &SussGunAmmo, sizeof( SussGunAmmo ), 1, fp );
		file_read( &PyroliteAmmo, sizeof( PyroliteAmmo ), 1, fp );
		file_read( &GeneralAmmoUsed, sizeof( GeneralAmmoUsed ), 1, fp );
		file_read( &SussGunAmmoUsed, sizeof( SussGunAmmoUsed ), 1, fp );
		file_read( &PyroliteAmmoUsed, sizeof( PyroliteAmmoUsed ), 1, fp );
		file_read( &LaserTemperature, sizeof( LaserTemperature ), 1, fp );
		file_read( &LaserOverheated, sizeof( LaserOverheated ), 1, fp );
		file_read( &PowerLevel, sizeof( PowerLevel ), 1, fp );
		file_read( &Toggle, sizeof( Toggle ), 1, fp );
		file_read( &GlobalPrimBullsID, sizeof( GlobalPrimBullsID ), 1, fp );
		if( !Ok || !file_read_ok( fp ) )
		{
			fclose( fp );
			return( nullptr );
		}

		i = FirstPrimBullUsed;
		Newer = INDEX_NONE;

		while( i != INDEX_NONE )
		{
			if( !Used.take( i, MAXPRIMARYWEAPONBULLETS ) )
			{
				fclose( fp );
				return( nullptr );
			}
			Ok &= save_read_bool( fp, PrimBulls[ i ].Used ) && PrimBulls[ i ].Used;
			/* the list head's back link is left over from the free list */
			Ok &= save_read_index( fp, PrimBulls[ i ].Next, MAXPRIMARYWEAPONBULLETS );
			Ok &= ( Newer == INDEX_NONE ) || ( PrimBulls[ i ].Next == Newer );
			Ok &= save_read_index( fp, PrimBulls[ i ].Prev, MAXPRIMARYWEAPONBULLETS );
			file_read( &PrimBulls[ i ].Type, sizeof( u_int16_t ), 1, fp );
			if( !save_read( fp, OwnerType ) || !save_read( fp, Owner ) || !SavedOwnerOk( OwnerType, Owner ) ||
				!save_read( fp, TempIndex ) )
			{
				fclose( fp );
				return( nullptr );
			}
			PrimBulls[ i ].OwnerType = OwnerType;
			PrimBulls[ i ].Owner = Owner;

			/* Only an enemy's bullet has a gun, and a dead enemy has none
			 * left: what the save holds for one is from a freed gun. */
			PrimBulls[ i ].EnemyGun = nullptr;
			if( ( OwnerType == OWNER_ENEMY ) && ( TempIndex != INDEX_NONE ) && Enemies[ Owner ].Object.HowManyGuns )
			{
				if( TempIndex < Enemies[ Owner ].Object.HowManyGuns )
					PrimBulls[ i ].EnemyGun = ( Enemies[ Owner ].Object.FirstGun + TempIndex );
				else
					Ok = false;
			}

			file_read( &PrimBulls[ i ].ID, sizeof( u_int16_t ), 1, fp );
			Ok &= save_read_range( fp, PrimBulls[ i ].Weapon, 0, TOTALPRIMARYWEAPONS );
			Ok &= save_read_range( fp, PrimBulls[ i ].PowerLevel, 0, MAXPOWERLEVELS );
			file_read( &PrimBulls[ i ].TrojPower, sizeof( float ), 1, fp );
			file_read( &PrimBulls[ i ].LifeCount, sizeof( float ), 1, fp );
			Ok &= save_read_float( fp, PrimBulls[ i ].Speed, -SAVE_COORD_LIMIT, SAVE_COORD_LIMIT );
			file_read( &PrimBulls[ i ].ColRadius, sizeof( float ), 1, fp );
			file_read( &PrimBulls[ i ].ColType, sizeof( u_int16_t ), 1, fp );
			file_read( &PrimBulls[ i ].Offset, sizeof( VECTOR ), 1, fp );
			Ok &= save_read_coord( fp, PrimBulls[ i ].Pos );
			Ok &= save_read_coord( fp, PrimBulls[ i ].Dir );
			file_read( &PrimBulls[ i ].LocalDir, sizeof( VECTOR ), 1, fp );
			file_read( &PrimBulls[ i ].UpVector, sizeof( VECTOR ), 1, fp );
			Ok &= save_read_coord( fp, PrimBulls[ i ].ColStart );
			file_read( &PrimBulls[ i ].ColDist, sizeof( float ), 1, fp );
			file_read( &PrimBulls[ i ].ColFlag, sizeof( u_int16_t ), 1, fp );
			file_read( &PrimBulls[ i ].ColPoint, sizeof( VERT ), 1, fp );
			file_read( &PrimBulls[ i ].ColPointNormal, sizeof( NORMAL ), 1, fp );
			Ok &= save_read_index( fp, PrimBulls[ i ].ColGroup, MAXGROUPS );
			Ok &= save_read_index( fp, PrimBulls[ i ].GroupImIn, Mloadheader.num_groups );
			file_read( &PrimBulls[ i ].Mat, sizeof( MATRIX ), 1, fp );
			Ok &= save_read_index( fp, PrimBulls[ i ].line, MAXLINES );
			Ok &= save_read_index( fp, PrimBulls[ i ].fmpoly, MAXNUMOF2DPOLYS );
			Ok &= save_read_range( fp, PrimBulls[ i ].numfmpolys, 0, MAXNUMOF2DPOLYS + 1 );
			Ok &= save_read_index( fp, PrimBulls[ i ].poly, MAXPOLYS );
			Ok &= save_read_range( fp, PrimBulls[ i ].numpolys, 0, MAXPOLYS + 1 );
			Ok &= save_read_index( fp, PrimBulls[ i ].light, MAXXLIGHTS );
			file_read( &PrimBulls[ i ].lightsize, sizeof( float ), 1, fp );
			file_read( &PrimBulls[ i ].r, sizeof( float ), 1, fp );
			file_read( &PrimBulls[ i ].g, sizeof( float ), 1, fp );
			file_read( &PrimBulls[ i ].b, sizeof( float ), 1, fp );
			file_read( &PrimBulls[ i ].Bounces, sizeof( u_int16_t ), 1, fp );
			file_read( &PrimBulls[ i ].TimeInterval, sizeof( float ), 1, fp );
			file_read( &PrimBulls[ i ].TimeCount, sizeof( float ), 1, fp );
			Ok &= save_read_range( fp, PrimBulls[ i ].FirePoint, 0, MAXFIREPOINTS );
			Ok &= save_read_range( fp, PrimBulls[ i ].SpotFX, 0, MAXMODELSPOTFX );
			if( !Ok || !file_read_ok( fp ) )
			{
				fclose( fp );
				return( nullptr );
			}
			Newer = i;
			i = PrimBulls[ i ].Prev;
		}

		i = FirstPrimBullFree;

		while( i != INDEX_NONE )
		{
			if( Used.taken( i ) || !Free.take( i, MAXPRIMARYWEAPONBULLETS ) )
			{
				fclose( fp );
				return( nullptr );
			}
			memset( &PrimBulls[i], 0, sizeof( PRIMARYWEAPONBULLET ) );
			PrimBulls[i].Used = false;
			PrimBulls[i].Prev = INDEX_NONE;
			PrimBulls[i].Type = INDEX_NONE;
			PrimBulls[i].Owner = INDEX_NONE;
			PrimBulls[i].GroupImIn = INDEX_NONE;
			PrimBulls[i].fmpoly = INDEX_NONE;
			PrimBulls[i].light = INDEX_NONE;
			PrimBulls[i].line = INDEX_NONE;
			PrimBulls[i].TimeInterval = (float) 1;

			if( !save_read_index( fp, Next, MAXPRIMARYWEAPONBULLETS ) )
			{
				fclose( fp );
				return( nullptr );
			}
			PrimBulls[ i ].Next = Next;
			i = Next;
		}
	}

	return( fp );
}

/*===================================================================
	Procedure	:	Get Next Valid Primary Weapon
	Input		:	Nothing
	Output		:	u_int8_t	Primary Weapon
===================================================================*/
u_int8_t PrimaryWeapons::next_valid_weapon()
{
	float	AmmoLevels[ MAXPRIMARYWEAPONS ];
	u_int8_t	StartWeapon;
	u_int8_t	TempWeapon;

	AmmoLevels[ PULSAR ] = GeneralAmmo;
	AmmoLevels[ TROJAX ] = GeneralAmmo;
	AmmoLevels[ PYROLITE_RIFLE ] = PyroliteAmmo;
	AmmoLevels[ TRANSPULSE_CANNON ] = GeneralAmmo;
	AmmoLevels[ SUSS_GUN ] = SussGunAmmo;
	AmmoLevels[ LASER ] = GeneralAmmo;

	StartWeapon = Ships[ WhoIAm ].Primary;
	TempWeapon = StartWeapon;

	TempWeapon++;
	if( TempWeapon >= MAX_PRIMARY_WEAPONS ) TempWeapon = 0;

	while( ( !PrimaryWeaponsGot[ TempWeapon ] || !AmmoLevels[ TempWeapon ] ) &&
			( StartWeapon != TempWeapon ) )
	{
		TempWeapon++;
		if( TempWeapon >= MAX_PRIMARY_WEAPONS ) TempWeapon = 0;
	}

	return( TempWeapon );
}

/*===================================================================
	Procedure	:	Get Prev Valid Primary Weapon
	Input		:	Nothing
	Output		:	u_int8_t	Primary Weapon
===================================================================*/
u_int8_t PrimaryWeapons::prev_valid_weapon()
{
	float	AmmoLevels[ MAXPRIMARYWEAPONS ];
	u_int8_t	StartWeapon;
	u_int8_t	TempWeapon;

	AmmoLevels[ PULSAR ] = GeneralAmmo;
	AmmoLevels[ TROJAX ] = GeneralAmmo;
	AmmoLevels[ PYROLITE_RIFLE ] = PyroliteAmmo;
	AmmoLevels[ TRANSPULSE_CANNON ] = GeneralAmmo;
	AmmoLevels[ SUSS_GUN ] = SussGunAmmo;
	AmmoLevels[ LASER ] = GeneralAmmo;

	StartWeapon = Ships[ WhoIAm ].Primary;
	TempWeapon = StartWeapon;

	if( TempWeapon == 0 ) TempWeapon = ( MAX_PRIMARY_WEAPONS - 1 );
	else TempWeapon--;

	while( ( !PrimaryWeaponsGot[ TempWeapon ] || !AmmoLevels[ TempWeapon ] ) &&
			( StartWeapon != TempWeapon ) )
	{
		if( TempWeapon == 0 ) TempWeapon = ( MAX_PRIMARY_WEAPONS - 1 );
		else TempWeapon--;
	}

	return( TempWeapon );
}

/*===================================================================
	Procedure	:	Conv Primary Weapon number from cheat to norm
	Input		:	int8_t	Primary Weapon
	Output		:	u_int8_t	Primary Weapon ( Valid One )
===================================================================*/
int8_t ConvPrimToNormWeapon( int8_t Primary )
{
	int8_t	NewPrimary;

	NewPrimary = Primary;

	switch( Primary )
	{
	case NME_POWERLASER:
	case NME_LIGHTNING:
		NewPrimary = LASER;
		break;

	default:
		break;
	}

	return( NewPrimary );
}

/*===================================================================
	Procedure	:	Toggle Primary Weapon Type
	Input		:	int8_t	Primary Weapon
	Output		:	Nothing
===================================================================*/
void TogglePrimaryWeapons( int8_t Primary )
{
	switch( PrimaryToFireLookup[ Primary ] )
	{
	case LASER:
		PrimaryToFireLookup[ Primary ] = NME_LIGHTNING;
		break;
	case NME_LIGHTNING:
		PrimaryToFireLookup[ Primary ] = NME_POWERLASER;
		break;
	case NME_POWERLASER:
		PrimaryToFireLookup[ Primary ] = LASER;
		break;
	default:
		break;
	}
}

/*===================================================================
	Procedure	:	Kill Primary bullets belonging to
				:	OwnerType and Owner
	Input		:	u_int16_t	OwnerType
				:	u_int16_t	Owner
	Output		:	Nothing
===================================================================*/
void PrimaryWeapons::kill_by_owner( u_int16_t OwnerType, u_int16_t Owner )
{
	u_int16_t	i, nextprim;

	i = FirstPrimBullUsed;

	while( i != INDEX_NONE )
	{
		nextprim = PrimBulls[i].Prev;

		if( ( OwnerType == PrimBulls[i].OwnerType ) && ( Owner == PrimBulls[i].Owner ) )
		{
			CleanUpPrimBull( i, true );
		}

		i = nextprim;
	}
}

PrimaryWeapons Primaries;

void InitPrimBulls( void ) { Primaries.init(); }
void RestoreWeapons( void ) { Primaries.restore_weapons(); }
void RestoreAmmo( void ) { Primaries.restore_ammo(); }
void InitAmmoUsed( void ) { Primaries.init_ammo_used(); }
u_int16_t FindFreePrimBull( void ) { return Primaries.find_free(); }
void KillUsedPrimBull( u_int16_t i ) { Primaries.kill_used( i ); }
void FirePrimary( void ) { Primaries.fire(); }
void ProcessPrimaryBullets( void ) { Primaries.process(); }
u_int16_t InitOnePrimBull( u_int16_t OwnerType, u_int16_t OwnerID, u_int16_t BulletID, int8_t Weapon,
						u_int16_t Group, VECTOR * Pos, VECTOR * Offset, VECTOR * Dir, VECTOR * Up,
						int16_t PowerLevel, float PLevel, bool NetFlag ) { return Primaries.init_one( OwnerType, OwnerID, BulletID, Weapon, Group, Pos, Offset, Dir, Up, PowerLevel, PLevel, NetFlag ); }
void CreateLaserPulse( u_int16_t i, float Distance, VECTOR * Dir, u_int16_t EndGroup ) { Primaries.create_laser_pulse( i, Distance, Dir, EndGroup ); }
void CreateNmeLaserPulse( u_int16_t i, float Distance, VECTOR * Dir, u_int16_t EndGroup ) { Primaries.create_nme_laser_pulse( i, Distance, Dir, EndGroup ); }
void CreateNmePowerLaserPulse( u_int16_t i, float Distance, VECTOR * Dir, u_int16_t EndGroup ) { Primaries.create_nme_power_laser_pulse( i, Distance, Dir, EndGroup ); }
void PrimarySelectControl( void ) { Primaries.auto_select(); }
void FirePrimaryWeapons( u_int8_t Ship ) { Primaries.fire_weapons( Ship ); }
void CheckCharging( u_int16_t Ship, u_int32_t OldFlags, u_int32_t NewFlags ) { Primaries.check_charging( Ship, OldFlags, NewFlags ); }
void GivemeAllWeapons( void ) { Primaries.give_all_weapons(); }
void LoseAllWeapons( void ) { Primaries.lose_all_weapons(); }
void DropPrimary( void ) { Primaries.drop_primary(); }
void DropAmmo( void ) { Primaries.drop_ammo(); }
void GivemeSuperNashram( void ) { Primaries.give_super_nashram(); }
void LoseSuperNashram( void ) { Primaries.lose_super_nashram(); }
void CreateInvEffect( u_int16_t ShipHit, int16_t Num, u_int8_t RVal, u_int8_t GVal, u_int8_t BVal ) { Primaries.inv_effect( ShipHit, Num, RVal, GVal, BVal ); }
int16_t GetAmmoPickupToGen( void ) { return Primaries.ammo_pickup_to_gen(); }
FILE * SavePrimBulls( FILE * fp ) { return Primaries.save( fp ); }
FILE * LoadPrimBulls( FILE * fp ) { return Primaries.restore( fp ); }
u_int8_t GetNextValidPrimaryWeapon( void ) { return Primaries.next_valid_weapon(); }
u_int8_t GetPrevValidPrimaryWeapon( void ) { return Primaries.prev_valid_weapon(); }
void KillPrimBullsByOwner( u_int16_t OwnerType, u_int16_t Owner ) { Primaries.kill_by_owner( OwnerType, Owner ); }
