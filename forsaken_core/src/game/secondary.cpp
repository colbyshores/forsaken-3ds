/* secondary.cpp -- secondary weapons: missiles, mines, targeting; see secondary.h. */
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
#include "rendering/screenpolys.h"
#include "rendering/polys.h"
#include "game/ships.h"
#include "data/mload.h"
#include "world/collision.h"
#include "rendering/lights.h"
#include "rendering/2dpolys.h"
#include "game/models.h"
#include "math/sphere.h"
#include "input/controls.h"
#include "world/visi.h"
#include "audio/sfx.h"
#include "game/triggers.h"
#include "game/pickups.h"
#include "game/enemies.h"
#include "game/secondary.h"
#include "game/primary.h"
#include "ui/title.h"
#include "rendering/text.h"
#include "game/spotfx.h"
#include "ai/ai.h"
#include "game/water.h"
#include "ui/local.h"
#include "util/util.h"
#include "util/timer.h"


constexpr auto MISSILE_SPEED = ( MAXMOVESPEED * 1.6F ); // Ship Speed * 1.6
/* Missiles and mines leave the ship this far out along their launch or drop
   direction. */
constexpr float SEC_LAUNCH_OFFSET = ( 75.0F * GLOBAL_SCALE );
#ifdef EDITION_REMASTER
/* items an enemy's scatter missile knocks out of the ship: the count
 * kexPuppet::OnScatter (0x0072a010) passes to kexPlayer::ScatterItems */
constexpr int16_t KEX_SCATTER_ITEMS = 10;
/* a KEX enemy missile particle's life, frames = 1000 ticks, in framelag
 * units (particles/solaris_enemy.particle) */
constexpr float KEX_MISSILE_LIFE = 1000.0F / KEX_TICK;
/* the "just scattered" timer kexPuppet::OnScatter sets after the scatter
 * (60.0 at 0x0072a1b4) and kexPuppet::Tick (0x0072fc70) counts down by 1
 * per 60 Hz tick: 60 ticks are 71 framelag */
constexpr float KEX_SCATTER_TIME = ( 60.0F * 71.0F / 60.0F );
#endif


#include "ui/localtitle.h"
#include "data/config.h"
#include "game/camera.h"
#include "game/oct2.h"
#include "rendering/2dtextures.h"

static_assert( MAXPICKUPS == 256, "SecondaryWeapons::SecWeaponsGot is MAXPICKUPS long" );

/*===================================================================
	Globals
===================================================================*/
const char *SecondaryDescription[MAXSECONDARYWEAPONS] = {
	LT_MENU_NEW_SecondaryWeaponKeys17 /*"mug missile:"*/,
	LT_MENU_NEW_SecondaryWeaponKeys18 /*"solaris missile:"*/,
	LT_MENU_NEW_SecondaryWeaponKeys29 /*"Thief"*/,
	LT_MENU_NEW_SecondaryWeaponKeys5 /*"scatter missile"*/,
	LT_MENU_NEW_SecondaryWeaponKeys6 /*"gravgon missile"*/,
	LT_MENU_NEW_SecondaryWeaponKeys21 /*"mfrl:"*/,
	LT_MENU_NEW_SecondaryWeaponKeys22 /*"Titan Missile:"*/,
	LT_MENU_NEW_SecondaryWeaponKeys23 /*"purge mine:"*/,
	LT_MENU_NEW_SecondaryWeaponKeys24 /*"pine mine:"*/,
	LT_MENU_NEW_SecondaryWeaponKeys25 /*"quantum mine:"*/,
	LT_MENU_NEW_SecondaryWeaponKeys30 /*"spider mine"*/,
};

// is weapon valid as far as order processing & keydefs concerned?
bool SecondaryValid[ MAXSECONDARYWEAPONS ] =
{

	true,	// mug
	true,	// solaris
	true,	// thief
	true,	// scatter
	true,	// gravgon
	true,	// mfrl
	true,	// titan
	true,	// purge
	true,	// pine
	true,	// quantum
	true,	// spider

};


SECONDARYWEAPONBULLET	SecBulls[MAXSECONDARYWEAPONBULLETS];
SHORTMINE	MinesCopy[ MAX_PLAYERS ][ MAXSECONDARYWEAPONBULLETS ];
u_int16_t		FirstSecBullUsed;

int16_t		SecondaryWeapons::SecondaryWeaponsGot[ MAXSECONDARYWEAPONS ];
int16_t		SecondaryWeapons::SecAmmoUsed[ MAXSECONDARYWEAPONS ];
int16_t		SecondaryWeapons::SecondaryAmmo[ MAXSECONDARYWEAPONS ];

SECONDARYWEAPONBULLET *	SecBullGroups[ MAXGROUPS ];

u_int16_t		SecondaryWeapons::GlobalSecBullsID = 0;

int8_t	*	SecondaryWeapons::DebugSecStrings[] = {

			(int8_t*)"Mug Missile",					// Secondary Weapons
			(int8_t*)"Heatseeker Missile",
			(int8_t*)"Thief Missile",
			(int8_t*)"Scatter Missile",
			(int8_t*)"Gravgon Missile",
			(int8_t*)"Rocket Launcher",
			(int8_t*)"TitanStar Missile",
			(int8_t*)"Purge Mine",
			(int8_t*)"Pine Mine",
			(int8_t*)"Quantum Mine",
			(int8_t*)"Spider Mine",
			(int8_t*)"Pine Mine Missile",
			(int8_t*)"TitanStar Shrapnel",
			(int8_t*)"Enemy Spiral",
			(int8_t*)"Photon Missile",
			(int8_t*)"Blue Photon Missile",
			(int8_t*)"FireBall",
};

int16_t SecondaryWeapons::SecondarySfxLookup [ MAXSECONDARYWEAPONS ] =
{
	SFX_Select_MugMissile,
	SFX_Select_SolarisMissile,
	SFX_DontHaveThat, // no sfx for thief missile
	SFX_Select_ScatterMissile,
	SFX_Select_GravgonMissile,
	SFX_Select_MFRL,
	SFX_Select_TitanStarMissile,
	SFX_Select_PurgeMine,
	SFX_Select_PineMine,
	SFX_Select_QuantumMine,
	SFX_BIKECOMP_SP,
};

int8_t SecondaryToFireLookup[ MAXSECONDARYWEAPONS ] = {

	MUGMISSILE,
	SOLARISMISSILE,
	THIEFMISSILE,
	SCATTERMISSILE,
	GRAVGONMISSILE,
	MULTIPLEMISSILE,
	TITANSTARMISSILE,
	PURGEMINE,
	PINEMINE,
	QUANTUMMINE,
	SPIDERMINE,
};



SECONDARYWEAPONATTRIB	SecondaryWeaponAttribs[ TOTALSECONDARYWEAPONS ] = {

/*===================================================================
	0 Mug Missile
===================================================================*/
	{
		SEC_MISSILE,	// u_int16_t	SecType				// Missile/Mine
		MIS_STRAIGHT,	// u_int16_t	State				// Starting state
		MISMOVE_STRAIGHT, // u_int16_t	Move Type			// Straight/Homing
		MISSILE_SPEED,	// float	StartSpeed;			// how fast do I move to start with
		0.0F,			// float	SpeedInc;			// how fast do I Accelerate
		MISSILE_SPEED,	// float	Speed;				// how fast do I move
		256.0F,			// float	Size;				// how big is my collide sphere
		0.0F,			// float	TurnSpeed			// how fast can I turn
		30,				// u_int16_t	FireDelay			// how fast can I fire
		0,				// u_int16_t	ViewCone			// View Cone ( Degrees )
		MODEL_Mug,		// u_int16_t	ModelNum;			// if 3D model which one....
		SEC_LIGHTSIZE,	// float	lightsize;			// how big is the light
		64.0F,			// float	r;					// what color does it emit....
		255.0F,			// float	g;					// what color does it emit....
		64.0F,			// float	b;					// what color does it emit....
		0.0F,			// float	Shield				// Shield
		64.0F,			// float	Damage				// Damage
		false,			// bool		Lensflare			// Lensflare
		0.0F,			// float	ColRadius			// Collision Radius
		SECFLAGS_Nothing, // u_int16_t Flags				// Initial Flags
	},

/*===================================================================
	1 Solaris Heatseeker Missile
===================================================================*/
	{
		SEC_MISSILE,	// u_int16_t	SecType				// Missile/Mine
		MIS_STRAIGHT,	// u_int16_t	State				// Starting state
		MISMOVE_HOMING,	// u_int16_t	Move Type			// Straight/Homing
		MISSILE_SPEED,	// float	StartSpeed;			// how fast do I move to start with
		0.0F,			// float	SpeedInc;			// how fast do I Accelerate
		MISSILE_SPEED,	// float	Speed;				// how fast do I move
		256.0F,			// float	Size;				// how big is my collide sphere
		1.5F,			// float	TurnSpeed			// how fase can I turn
		30,				// u_int16_t	FireDelay			// how fast can I fire
		120,			// u_int16_t	ViewCone			// View Cone ( Degrees )
		MODEL_Heatseaker, // u_int16_t	ModelNum;			// if 3D model which one....
		SEC_LIGHTSIZE,	// float	lightsize;			// how big is the light
		255.0F,			// float	r;					// what color does it emit....
		64.0F,			// float	g;					// what color does it emit....
		64.0F,			// float	b;					// what color does it emit....
		0.0F,			// float	Shield				// Shield
		64.0F,			// float	Damage				// Damage
		false,			// bool		Lensflare			// Lensflare
		0.0F,			// float	ColRadius			// Collision Radius
		SECFLAGS_Nothing, // u_int16_t Flags				// Initial Flags
	},

/*===================================================================
	2 Thief Missile
===================================================================*/
	{
		SEC_MISSILE,	// u_int16_t	SecType				// Missile/Mine
		MIS_STRAIGHT,	// u_int16_t	State				// Starting state
		MISMOVE_HOMING, // u_int16_t	Move Type			// Straight/Homing
		MISSILE_SPEED,	// float	StartSpeed;			// how fast do I move to start with
		0.0F,			// float	SpeedInc;			// how fast do I Accelerate
		MISSILE_SPEED,	// float	Speed;				// how fast do I move
		256.0F,			// float	Size;				// how big is my collide sphere
		3.0F,			// float	TurnSpeed			// how fase can I turn
		30,				// u_int16_t	FireDelay			// how fast can I fire
		360,			// u_int16_t	ViewCone			// View Cone ( Degrees )
//		MODEL_Thief,	// u_int16_t	ModelNum;			// if 3D model which one....
		MODEL_Eyeball,	// u_int16_t	ModelNum;			// if 3D model which one....
		SEC_LIGHTSIZE,	// float	lightsize;			// how big is the light
		255.0F,			// float	r;					// what color does it emit....
		255.0F,			// float	g;					// what color does it emit....
		255.0F,			// float	b;					// what color does it emit....
		0.0F,			// float	Shield				// Shield
		0.0F,			// float	Damage				// Damage
		false,			// bool		Lensflare			// Lensflare
		0.0F,			// float	ColRadius			// Collision Radius
		SECFLAGS_Nothing, // u_int16_t Flags				// Initial Flags
	},

/*===================================================================
	3 Scatter Missile
===================================================================*/
	{
		SEC_MISSILE,	// u_int16_t	SecType				// Missile/Mine
		MIS_STRAIGHT,	//u_int16_t	State				// Starting state
		MISMOVE_HOMING, // u_int16_t	Move Type			// Straight/Homing
		MISSILE_SPEED,	// float	StartSpeed;			// how fast do I move to start with
		0.0F,			// float	SpeedInc;			// how fast do I Accelerate
		MISSILE_SPEED,	// float	Speed;				// how fast do I move
		256.0F,			// float	Size;				// how big is my collide sphere
		2.0F,			// float	TurnSpeed			// how fase can I turn
		30,				// u_int16_t	FireDelay			// how fast can I fire
		180,			// u_int16_t	ViewCone			// View Cone ( Degrees )
		MODEL_Scatter,	// u_int16_t	ModelNum;			// if 3D model which one....
		SEC_LIGHTSIZE,	// float	lightsize;			// how big is the light
		255.0F,			// float	r;					// what color does it emit....
		64.0F,			// float	g;					// what color does it emit....
		64.0F,			// float	b;					// what color does it emit....
		0.0F,			// float	Shield				// Shield
		64.0F,			// float	Damage				// Damage
		true,			// bool		Lensflare			// Lensflare
		0.0F,			// float	ColRadius			// Collision Radius
		SECFLAGS_Nothing, // u_int16_t Flags				// Initial Flags
	},

/*===================================================================
	4 Gravgon Missile
===================================================================*/
	{
		SEC_MISSILE,	// u_int16_t	SecType				// Missile/Mine
		MIS_STRAIGHT,	// u_int16_t	State				// Starting state
		MISMOVE_STRAIGHT, // u_int16_t	Move Type			// Straight/Homing
		MISSILE_SPEED,	// float	StartSpeed;			// how fast do I move to start with
		0.0F ,			// float	SpeedInc;			// how fast do I Accelerate
		MISSILE_SPEED,	// float	Speed;				// how fast do I move
		256.0F,			// float	Size;				// how big is my collide sphere
		0.0F,			// float	TurnSpeed			// how fase can I turn
		30,				// u_int16_t	FireDelay			// how fast can I fire
		0,				// u_int16_t	ViewCone			// View Cone ( Degrees )
		MODEL_Gravgon,	// u_int16_t	ModelNum;			// if 3D model which one....
		SEC_LIGHTSIZE,	// float	lightsize;			// how big is the light
		64.0F,			// float	r;					// what color does it emit....
		64.0F,			// float	g;					// what color does it emit....
		255.0F,			// float	b;					// what color does it emit....
		0.0F,			// float	Shield				// Shield
		64.0F,			// float	Damage				// Damage
		false,			// bool		Lensflare			// Lensflare
		0.0F,			// float	ColRadius			// Collision Radius
		SECFLAGS_Nothing, // u_int16_t Flags				// Initial Flags
	},

/*===================================================================
	5 Multiple Missile Launcher
===================================================================*/
	{
		SEC_MISSILE,	// u_int16_t	SecType				// Missile/Mine
		MIS_DROP,		//u_int16_t	State				// Starting state
		MISMOVE_STRAIGHT, // u_int16_t	Move Type			// Straight/Homing
		MISSILE_SPEED,	// float	StartSpeed;			// how fast do I move to start with
		MISSILE_SPEED,	// float	SpeedInc;			// how fast do I Accelerate
		( MISSILE_SPEED * 2.0F ),	// float	Speed;				// how fast do I move
		256.0F,			// float	Size;				// how big is my collide sphere
		0.0F,			// float	TurnSpeed			// how fase can I turn
		1,				// u_int16_t	FireDelay			// how fast can I fire
		0,				// u_int16_t	ViewCone			// View Cone ( Degrees )
		MODEL_PineMissile,	// u_int16_t	ModelNum;			// if 3D model which one....
		0.0F,			// float	lightsize;	// how big is the light
		255.0F,			// float	r;					// what color does it emit....
		192.0F,			// float	g;					// what color does it emit....
		0.0F,			// float	b;					// what color does it emit....
		0.0F,			// float	Shield				// Shield
		32.0F,			// float	Damage				// Damage
		false,			// bool		Lensflare			// Lensflare
		0.0F,			// float	ColRadius			// Collision Radius
		SECFLAGS_Nothing, // u_int16_t Flags				// Initial Flags
	},

/*===================================================================
	6 TitanStar Missile
===================================================================*/
	{
		SEC_MISSILE,	// u_int16_t	SecType				// Missile/Mine
		MIS_STRAIGHT,	//u_int16_t	State				// Starting state
		MISMOVE_STRAIGHT, // u_int16_t	Move Type			// Straight/Homing
		MISSILE_SPEED * 0.75F,	// float	StartSpeed;			// how fast do I move to start with
		0.0F,			// float	SpeedInc;			// how fast do I Accelerate
		MISSILE_SPEED * 0.75F,	// float	Speed;				// how fast do I move
		256.0F,			// float	Size;				// how big is my collide sphere
		0.0F,			// float	TurnSpeed			// how fase can I turn
		30,				// u_int16_t	FireDelay			// how fast can I fire
		0,				// u_int16_t	ViewCone			// View Cone ( Degrees )
		MODEL_TitanStar,// u_int16_t	ModelNum;			// if 3D model which one....
		SEC_LIGHTSIZE * 1.5F,	// float	lightsize;			// how big is the light
		255.0F,			// float	r;					// what color does it emit....
		64.0F,			// float	g;					// what color does it emit....
		64.0F,			// float	b;					// what color does it emit....
		0.0F,			// float	Shield				// Shield
		256.0F,			// float	Damage				// Damage
		false,			// bool		Lensflare			// Lensflare
		0.0F,			// float	ColRadius			// Collision Radius
		SECFLAGS_Nothing, // u_int16_t Flags				// Initial Flags
	},

/*===================================================================
	7 Purge Mine
===================================================================*/
	{
		SEC_MINE,		// u_int16_t	SecType				// Missile/Mine
		MIS_STRAIGHT,	//u_int16_t	State				// Starting state
		MISMOVE_STRAIGHT, // u_int16_t	Move Type			// Straight/Homing
		MISSILE_SPEED,	// float	StartSpeed;			// how fast do I move to start with
		0.0F,			// float	SpeedInc;			// how fast do I Accelerate
		MISSILE_SPEED,	// float	Speed;				// how fast do I move
		256.0F,			// float	Size;				// how big is my collide sphere
		0.0F,			// float	TurnSpeed			// how fase can I turn
		30,				// u_int16_t	FireDelay			// how fast can I fire
		0,				// u_int16_t	ViewCone			// View Cone ( Degrees )
		MODEL_Purge,	// u_int16_t	ModelNum;			// if 3D model which one....
		SEC_LIGHTSIZE,	// float	lightsize;			// how big is the light
		255.0F,			// float	r;					// what color does it emit....
		64.0F,			// float	g;					// what color does it emit....
		64.0F,			// float	b;					// what color does it emit....
		1.0F,			// float	Shield				// Shield
		0.0F,			// float	Damage				// Damage
		false,			// bool		Lensflare			// Lensflare
		0.0F,			// float	ColRadius			// Collision Radius
		SECFLAGS_CanShoot | SECFLAGS_CanTarget, 		// Initial Flags
	},

/*===================================================================
	8 Pine Mine
===================================================================*/
	{
		SEC_MINE,		// u_int16_t	SecType				// Missile/Mine
		MIS_STRAIGHT,	//u_int16_t	State				// Starting state
		MISMOVE_STRAIGHT, // u_int16_t	Move Type			// Straight/Homing
		MISSILE_SPEED,	// float	StartSpeed;			// how fast do I move to start with
		0.0F,			// float	SpeedInc;			// how fast do I Accelerate
		MISSILE_SPEED,	// float	Speed;				// how fast do I move
		256.0F,			// float	Size;				// how big is my collide sphere
		0.75F,			// float	TurnSpeed			// how fase can I turn
		30,				// u_int16_t	FireDelay			// how fast can I fire
		360,			// u_int16_t	ViewCone			// View Cone ( Degrees )
		MODEL_Pine,		// u_int16_t	ModelNum;			// if 3D model which one....
		SEC_LIGHTSIZE,	// float	lightsize;			// how big is the light
		255.0F,			// float	r;					// what color does it emit....
		64.0F,			// float	g;					// what color does it emit....
		64.0F,			// float	b;					// what color does it emit....
		400.0F,			// float	Shield				// Shield
		0.0F,			// float	Damage				// Damage
		false,			// bool		Lensflare			// Lensflare
		0.0F,			// float	ColRadius			// Collision Radius
		SECFLAGS_CanShoot | SECFLAGS_CanTarget, 		// Initial Flags
	},
/*===================================================================
	9 Quantum Mine
===================================================================*/
	{
		SEC_MINE,		// u_int16_t	SecType				// Missile/Mine
		MIS_STRAIGHT,	//u_int16_t	State				// Starting state
		MISMOVE_STRAIGHT, // u_int16_t	Move Type			// Straight/Homing
		MISSILE_SPEED,	// float	StartSpeed;			// how fast do I move to start with
		0.0F,			// float	SpeedInc;			// how fast do I Accelerate
		MISSILE_SPEED,	// float	Speed;				// how fast do I move
		256.0F,			// float	Size;				// how big is my collide sphere
		0.0F,			// float	TurnSpeed			// how fase can I turn
		30,				// u_int16_t	FireDelay			// how fast can I fire
		0,				// u_int16_t	ViewCone			// View Cone ( Degrees )
		MODEL_Quantum,	// u_int16_t	ModelNum;			// if 3D model which one....
		SEC_LIGHTSIZE,	// float	lightsize;			// how big is the light
		32.0F,			// float	r;					// what color does it emit....
		32.0F,			// float	g;					// what color does it emit....
		255.0F,			// float	b;					// what color does it emit....
		40.0F,			// float	Shield				// Shield
		0.0F,			// float	Damage				// Damage
		false,			// bool		Lensflare			// Lensflare
		0.0F,			// float	ColRadius			// Collision Radius
		SECFLAGS_CanShoot | SECFLAGS_CanTarget, 		// Initial Flags
	},
/*===================================================================
	10 Spider Mine
===================================================================*/
	{
		SEC_MINE,		// u_int16_t	SecType				// Missile/Mine
		MIS_STRAIGHT,	//u_int16_t	State				// Starting state
		MISMOVE_STRAIGHT, // u_int16_t	Move Type			// Straight/Homing
		MISSILE_SPEED,	// float	StartSpeed;			// how fast do I move to start with
		0.0F,			// float	SpeedInc;			// how fast do I Accelerate
		MISSILE_SPEED,	// float	Speed;				// how fast do I move
		256.0F,			// float	Size;				// how big is my collide sphere
		0.0F,			// float	TurnSpeed			// how fase can I turn
		30,				// u_int16_t	FireDelay			// how fast can I fire
		0,				// u_int16_t	ViewCone			// View Cone ( Degrees )
//		MODEL_Spider,	// u_int16_t	ModelNum;			// if 3D model which one....
		MODEL_Eyeball,	// u_int16_t	ModelNum;			// if 3D model which one....
		SEC_LIGHTSIZE,	// float	lightsize;			// how big is the light
		32.0F,			// float	r;					// what color does it emit....
		32.0F,			// float	g;					// what color does it emit....
		255.0F,			// float	b;					// what color does it emit....
		40.0F,			// float	Shield				// Shield
		0.0F,			// float	Damage				// Damage
		false,			// bool		Lensflare			// Lensflare
		0.0F,			// float	ColRadius			// Collision Radius
		SECFLAGS_CanShoot | SECFLAGS_CanTarget, 		// Initial Flags
	},
/*===================================================================
	11 Pine Mine Missile
===================================================================*/
	{
		SEC_MISSILE,	// u_int16_t	SecType				// Missile/Mine
		MIS_STRAIGHT,	// u_int16_t	State				// Starting state
		MISMOVE_STRAIGHT, // u_int16_t	Move Type			// Straight/Homing
		MISSILE_SPEED,	// float	StartSpeed;			// how fast do I move to start with
		MISSILE_SPEED,	// float	SpeedInc;			// how fast do I Accelerate
		( MISSILE_SPEED * 2.0F ),	// float	Speed;				// how fast do I move
		256.0F,			// float	Size;				// how big is my collide sphere
		0.0F,			// float	TurnSpeed			// how fast can I turn
		30,				// u_int16_t	FireDelay			// how fast can I fire
		0,				// u_int16_t	ViewCone			// View Cone ( Degrees )
		MODEL_PineMissile,	// u_int16_t	ModelNum;			// if 3D model which one....
		SEC_LIGHTSIZE,	// float	lightsize;			// how big is the light
		64.0F,			// float	r;					// what color does it emit....
		255.0F,			// float	g;					// what color does it emit....
		64.0F,			// float	b;					// what color does it emit....
		0.0F,			// float	Shield				// Shield
		20.0F,			// float	Damage				// Damage
		false,			// bool		Lensflare			// Lensflare
		0.0F,			// float	ColRadius			// Collision Radius
		SECFLAGS_Nothing, // u_int16_t Flags				// Initial Flags
	},
/*===================================================================
	12 Titan Star Shapnel Missile
===================================================================*/
	{
		SEC_MISSILE,	// u_int16_t	SecType				// Missile/Mine
		MIS_STRAIGHT,	// u_int16_t	State				// Starting state
		MISMOVE_STRAIGHT, // u_int16_t	Move Type			// Straight/Homing
		( MISSILE_SPEED * 1.25F ),	// float	StartSpeed;			// how fast do I move to start with
		0.0F,			// float	SpeedInc;			// how fast do I Accelerate
		( MISSILE_SPEED * 1.25F ),	// float	Speed;				// how fast do I move
		256.0F,			// float	Size;				// how big is my collide sphere
		0.0F,			// float	TurnSpeed			// how fast can I turn
		30,				// u_int16_t	FireDelay			// how fast can I fire
		0,				// u_int16_t	ViewCone			// View Cone ( Degrees )
		MODEL_TitanStarShrapnel,	// u_int16_t	ModelNum;			// if 3D model which one....
		SEC_LIGHTSIZE,	// float	lightsize;			// how big is the light
		64.0F,			// float	r;					// what color does it emit....
		255.0F,			// float	g;					// what color does it emit....
		64.0F,			// float	b;					// what color does it emit....
		0.0F,			// float	Shield				// Shield
		20.0F,			// float	Damage				// Damage
		false,			// bool		Lensflare			// Lensflare
		SHIP_RADIUS,	// float	ColRadius			// Collision Radius
		SECFLAGS_Nothing, // u_int16_t Flags				// Initial Flags
	},

/*===================================================================
	13 Enemy Spiraling Missile
===================================================================*/
	{
		SEC_MISSILE,	// u_int16_t	SecType				// Missile/Mine
		MIS_SPIRALING,	// u_int16_t	State				// Starting state
		MISMOVE_STRAIGHT, // u_int16_t	Move Type			// Straight/Homing
		( MISSILE_SPEED * 0.75F ),	// float	StartSpeed;			// how fast do I move to start with
		0.0F,			// float	SpeedInc;			// how fast do I Accelerate
		( MISSILE_SPEED * 0.75F ),	// float	StartSpeed;			// how fast do I move to start with
		256.0F,			// float	Size;				// how big is my collide sphere
		0.0F,			// float	TurnSpeed			// how fast can I turn
		30,				// u_int16_t	FireDelay			// how fast can I fire
		0,				// u_int16_t	ViewCone			// View Cone ( Degrees )
		MODEL_EnemySpiralMissile, // u_int16_t	ModelNum;	// if 3D model which one....
		SEC_LIGHTSIZE,	// float	lightsize;			// how big is the light
		64.0F,			// float	r;					// what color does it emit....
		255.0F,			// float	g;					// what color does it emit....
		64.0F,			// float	b;					// what color does it emit....
		1.0F,			// float	Shield				// Shield
		64.0F,			// float	Damage				// Damage
		false,			// bool		Lensflare			// Lensflare
		0.0F,			// float	ColRadius			// Collision Radius
		SECFLAGS_CanShoot,						 		// Initial Flags
	},
/*===================================================================
	14 Enemy Homing Missile
===================================================================*/
	{
		SEC_MISSILE,	// u_int16_t	SecType				// Missile/Mine
		MIS_STRAIGHT,	// u_int16_t	State				// Starting state
		MISMOVE_HOMING,	// u_int16_t	Move Type			// Straight/Homing
		( MISSILE_SPEED * 0.5F ), // float	StartSpeed;	// how fast do I move to start with
		0.0F,			// float	SpeedInc;			// how fast do I Accelerate
		( MISSILE_SPEED * 0.5F ), // float	Speed;		// how fast do I move
		256.0F,			// float	Size;				// how big is my collide sphere
		2.0F,			// float	TurnSpeed			// how fase can I turn
		30,				// u_int16_t	FireDelay			// how fast can I fire
		360,			// u_int16_t	ViewCone			// View Cone ( Degrees )
		INDEX_NONE,	// u_int16_t	ModelNum;			// if 3D model which one....
		SEC_LIGHTSIZE,	// float	lightsize;			// how big is the light
		255.0F,			// float	r;					// what color does it emit....
		64.0F,			// float	g;					// what color does it emit....
		64.0F,			// float	b;					// what color does it emit....
		0.0F,			// float	Shield				// Shield
		64.0F,			// float	Damage				// Damage
		false,			// bool		Lensflare			// Lensflare
		0.0F,			// float	ColRadius			// Collision Radius
		SECFLAGS_CanShoot, // u_int16_t Flags				// Initial Flags
	},
/*===================================================================
	15 Enemy Blue Homing Missile
===================================================================*/
	{
		SEC_MISSILE,	// u_int16_t	SecType				// Missile/Mine
		MIS_STRAIGHT,	// u_int16_t	State				// Starting state
		MISMOVE_HOMING,	// u_int16_t	Move Type			// Straight/Homing
		( MISSILE_SPEED * 0.5F ), // float	StartSpeed;	// how fast do I move to start with
		0.0F,			// float	SpeedInc;			// how fast do I Accelerate
		( MISSILE_SPEED * 0.5F ), // float	Speed;		// how fast do I move
		256.0F,			// float	Size;				// how big is my collide sphere
		2.0F,			// float	TurnSpeed			// how fase can I turn
		30,				// u_int16_t	FireDelay			// how fast can I fire
		360,			// u_int16_t	ViewCone			// View Cone ( Degrees )
		INDEX_NONE,	// u_int16_t	ModelNum;			// if 3D model which one....
		SEC_LIGHTSIZE,	// float	lightsize;			// how big is the light
		64.0F,			// float	r;					// what color does it emit....
		64.0F,			// float	g;					// what color does it emit....
		255.0F,			// float	b;					// what color does it emit....
		128.0F,			// float	Shield				// Shield
		64.0F,			// float	Damage				// Damage
		false,			// bool		Lensflare			// Lensflare
		0.0F,			// float	ColRadius			// Collision Radius
		SECFLAGS_CanShoot, // u_int16_t Flags				// Initial Flags
	},
/*===================================================================
	16 Enemy FireBall
===================================================================*/
	{
		SEC_MISSILE,	// u_int16_t	SecType				// Missile/Mine
		MIS_STRAIGHT,	// u_int16_t	State				// Starting state
		MISMOVE_STRAIGHT, // u_int16_t	Move Type			// Straight/Homing
		( MISSILE_SPEED * 1.5F ), // float	StartSpeed;	// how fast do I move to start with
		0.0F,			// float	SpeedInc;			// how fast do I Accelerate
		( MISSILE_SPEED * 1.5F ), // float	Speed;		// how fast do I move
		256.0F,			// float	Size;				// how big is my collide sphere
		2.0F,			// float	TurnSpeed			// how fase can I turn
		30,				// u_int16_t	FireDelay			// how fast can I fire
		360,			// u_int16_t	ViewCone			// View Cone ( Degrees )
		INDEX_NONE,	// u_int16_t	ModelNum;			// if 3D model which one....
		SEC_LIGHTSIZE,	// float	lightsize;			// how big is the light
		255.0F,			// float	r;					// what color does it emit....
		64.0F,			// float	g;					// what color does it emit....
		64.0F,			// float	b;					// what color does it emit....
		0.0F,			// float	Shield				// Shield
		85.0F,			// float	Damage				// Damage
		false,			// bool		Lensflare			// Lensflare
		0.0F,			// float	ColRadius			// Collision Radius
		SECFLAGS_Nothing, // u_int16_t Flags				// Initial Flags
	},
/*===================================================================
	17 Enemy Tentacle
===================================================================*/
	{
		SEC_MISSILE,	// u_int16_t	SecType				// Missile/Mine
		MIS_STRAIGHT,	//u_int16_t	State				// Starting state
		MISMOVE_HOMING, // u_int16_t	Move Type			// Straight/Homing
		MISSILE_SPEED,	// float	StartSpeed;			// how fast do I move to start with
		0.0F,			// float	SpeedInc;			// how fast do I Accelerate
		MISSILE_SPEED,	// float	Speed;				// how fast do I move
		256.0F,			// float	Size;				// how big is my collide sphere
		2.0F,			// float	TurnSpeed			// how fase can I turn
		30,				// u_int16_t	FireDelay			// how fast can I fire
		360,			// u_int16_t	ViewCone			// View Cone ( Degrees )
		MODEL_Eyeball,	// u_int16_t	ModelNum;			// if 3D model which one....
		SEC_LIGHTSIZE,	// float	lightsize;			// how big is the light
		255.0F,			// float	r;					// what color does it emit....
		64.0F,			// float	g;					// what color does it emit....
		64.0F,			// float	b;					// what color does it emit....
		0.0F,			// float	Shield				// Shield
		64.0F,			// float	Damage				// Damage
		false,			// bool		Lensflare			// Lensflare
		0.0F,			// float	ColRadius			// Collision Radius
		SECFLAGS_NoIncoming, // u_int16_t Flags				// Initial Flags
	},
/*===================================================================
	18 DepthCharge
===================================================================*/
	{
		SEC_MISSILE,	// u_int16_t	SecType				// Missile/Mine
		MIS_GRAVITY,	//u_int16_t	State				// Starting state
		MISMOVE_HOMING, // u_int16_t	Move Type			// Straight/Homing
		( MISSILE_SPEED * 0.16F ),	// float	StartSpeed;		// how fast do I move to start with
		0.0F,			// float	SpeedInc;			// how fast do I Accelerate
		( MISSILE_SPEED * 0.16F ),	// float	Speed;	// how fast do I move
		256.0F,			// float	Size;				// how big is my collide sphere
		2.0F,			// float	TurnSpeed			// how fase can I turn
		30,				// u_int16_t	FireDelay			// how fast can I fire
		360,			// u_int16_t	ViewCone			// View Cone ( Degrees )
		MODEL_Purge,		// u_int16_t	ModelNum;			// if 3D model which one....
		SEC_LIGHTSIZE,	// float	lightsize;			// how big is the light
		255.0F,			// float	r;					// what color does it emit....
		64.0F,			// float	g;					// what color does it emit....
		64.0F,			// float	b;					// what color does it emit....
		0.0F,			// float	Shield				// Shield
		64.0F,			// float	Damage				// Damage
		false,			// bool		Lensflare			// Lensflare
		( SHIP_RADIUS * 0.5F ),	// float	ColRadius	// Collision Radius
		SECFLAGS_NoIncoming, // u_int16_t Flags			// Initial Flags
	},
};

/*===================================================================
	Procedure	:	Set up And Init all SecBulls
	Input		:	nothing
	Output		:	nothing
===================================================================*/
void SecondaryWeapons::init()
{
	u_int16_t	i;

	FirstSecBullUsed = INDEX_NONE;
	FirstSecBullFree = 0;
#ifdef EDITION_REMASTER
	/* kexPuppet::Reborn clears it (kexPuppet::Reset, 0x00729950) when a
	 * game starts and when the player enters a level. */
	KexScatterTimer = 0.0F;
#endif

	SetupSecBullGroups();

	for( i = 0 ; i < MAXSECONDARYWEAPONBULLETS ; i++ )
	{
		SecBulls[ i ].Used = false;
		SecBulls[ i ].Next = i + 1;
		SecBulls[ i ].Prev = INDEX_NONE;
		SecBulls[ i ].NextInGroup = nullptr;
		SecBulls[ i ].PrevInGroup = nullptr;
		SecBulls[ i ].State = MIS_STRAIGHT;
		SecBulls[ i ].Flags = SECFLAGS_Nothing;
		SecBulls[ i ].Index = i;
		SecBulls[ i ].Type = INDEX_NONE;
		SecBulls[ i ].SecType = SEC_MISSILE;
		SecBulls[ i ].DropCount = 0.0F;
		SecBulls[ i ].MoveType = MISMOVE_STRAIGHT;
		SecBulls[ i ].Owner = INDEX_NONE;
		SecBulls[ i ].LifeCount = 0.0F;
		SecBulls[ i ].ColFlag = 0;
		SecBulls[ i ].GroupImIn = INDEX_NONE;
		SecBulls[ i ].ModelNum = INDEX_NONE;
		SecBulls[ i ].ModelIndex = INDEX_NONE;
		SecBulls[ i ].fmpoly = INDEX_NONE;
		SecBulls[ i ].numfmpolys = 0;
		SecBulls[ i ].poly = INDEX_NONE;
		SecBulls[ i ].numpolys = 0;
		SecBulls[ i ].light = INDEX_NONE;
		SecBulls[ i ].Target = INDEX_NONE;
		SecBulls[ i ].TargetType = INDEX_NONE;
		SecBulls[ i ].SpeedWanted = 32.0F;
		SecBulls[ i ].SpeedInc = 32.0F;
		SecBulls[ i ].Speed = 32.0F;
		SecBulls[ i ].TurnSpeed = 0.0F;
		SecBulls[ i ].ViewCone = 0.0F;
		SecBulls[ i ].DirVector = Forward;
		SecBulls[ i ].UpVector = SlideUp;
		SecBulls[ i ].DropVector = SlideDown;
		SecBulls[ i ].NumOldPos = 0;
		SecBulls[ i ].DirQuat.From2Vectors(&Forward, &SecBulls[ i ].DirVector);
		SecBulls[ i ].DirQuat.ToMatrix(&SecBulls[ i ].Mat);
	}
	SecBulls[MAXSECONDARYWEAPONBULLETS-1].Next = INDEX_NONE;
}
/*===================================================================
	Procedure	:	Find a free SecBull and move it from the free list to
					the used list
	Input		:	nothing
	Output		:	u_int16_t number of SecBull free....
===================================================================*/
u_int16_t SecondaryWeapons::find_free()
{
	u_int16_t i;

	i = FirstSecBullFree;

	if ( i == INDEX_NONE)
		return i;

	if( SecBulls[i].Used )
	{
		// This Secondary Bullet has been Used before....
		Msg( "%s Bullet has been Used more than once\n", DebugSecStrings[SecBulls[i].Type] );
	}


	SecBulls[i].Prev = FirstSecBullUsed;
	if ( FirstSecBullUsed != INDEX_NONE)
	{
		SecBulls[FirstSecBullUsed].Next = i;
	}
	FirstSecBullUsed = i;
	FirstSecBullFree = SecBulls[i].Next;
	SecBulls[i].Used = true;
	return i ;
}

/*===================================================================
	Procedure	:	Kill a used SecBull and move it from the used list to
					the free list
	Input		:	u_int16_t number of SecBull free....
	Output		:	nothing
===================================================================*/
void SecondaryWeapons::kill_used( u_int16_t i )
{
	u_int16_t	its_prev;
	u_int16_t	its_next;


	if( !SecBulls[i].Used )
	{
		// This Secondary Bullet has been Freed before....
		Msg( "%s Bullet has been Freed more than once\n", DebugSecStrings[SecBulls[i].Type] );
	}

	its_prev = SecBulls[i].Prev;
	its_next = SecBulls[i].Next;

	if ( i == FirstSecBullUsed )
		FirstSecBullUsed = SecBulls[i].Prev;

	if( its_prev != INDEX_NONE)
		SecBulls[its_prev].Next = its_next;

	if( its_next != INDEX_NONE)
		SecBulls[its_next].Prev = its_prev;

	SecBulls[i].Prev = INDEX_NONE;
	SecBulls[i].Next = FirstSecBullFree;
	FirstSecBullFree	= i;
	SecBulls[i].Used = false;

}

/*===================================================================
	Procedure	:	Check if a new bullet is due....if it is init it
	Input		:	nothing
	Output		:	nothing
===================================================================*/
/* MUGMISSILE */
void SecondaryWeapons::FireSecondaryMugMissile( VECTOR & UpVector, VECTOR & Pos, VECTOR & Dir, VECTOR & DropVector )
{
	if( Toggle == 0 )
	{
		Toggle = 1;
		DropVector.x = -0.7071F;
		DropVector.y = -0.7071F;
		DropVector.z = 0.0F;
	}
	else
	{
		Toggle = 0;
		DropVector.x = +0.7071F;
		DropVector.y = -0.7071F;
		DropVector.z = 0.0F;
	}

	ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
	Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
	Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
	Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
	InitOneSecBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].SecBullIdCount,
					Ships[WhoIAm].Object.Group, &Ships[ WhoIAm ].Object.Pos,
					&Pos, &Dir, &UpVector, &DropVector, Ships[ WhoIAm ].Secondary, false );
}

/* SOLARISMISSILE */
void SecondaryWeapons::FireSecondarySolarisMissile( VECTOR & UpVector, VECTOR & Pos, VECTOR & Dir, VECTOR & DropVector )
{
	if( Toggle == 0 )
	{
		Toggle = 1;
		DropVector.x = -0.7071F;
		DropVector.y = -0.7071F;
		DropVector.z = 0.0F;
	}
	else
	{
		Toggle = 0;
		DropVector.x = +0.7071F;
		DropVector.y = -0.7071F;
		DropVector.z = 0.0F;
	}

	ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
	Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
	Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
	Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
	InitOneSecBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].SecBullIdCount,
					Ships[WhoIAm].Object.Group, &Ships[ WhoIAm ].Object.Pos,
					&Pos, &Dir, &UpVector, &DropVector, Ships[ WhoIAm ].Secondary, false );
}

/* MULTIPLEMISSILE */
[[gnu::always_inline]] static inline void FireSecondaryMultipleMissile( VECTOR & UpVector, VECTOR & Pos, VECTOR & Dir, VECTOR & DropVector )
{
	DropVector.x = ( ( ( (float) Random_Range( 512 ) ) / 640.0F ) - 0.4F );
	DropVector.y = -( ( ( (float) Random_Range( 512 ) ) / 1024.0F ) + 1.0F );
	DropVector.z = ( ( (float) Random_Range( 512 ) ) / 512.0F );
	NormaliseVector( &DropVector );

	ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
	Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
	Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
	Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
	InitOneSecBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].SecBullIdCount,
					Ships[WhoIAm].Object.Group, &Ships[ WhoIAm ].Object.Pos,
					&Pos, &Dir, &UpVector, &DropVector, Ships[ WhoIAm ].Secondary, false );
}

/* THIEFMISSILE */
[[gnu::always_inline]] static inline void FireSecondaryThiefMissile( VECTOR & UpVector, VECTOR & Pos, VECTOR & Dir, VECTOR & DropVector )
{
	DropVector.x = 0.0F;
	DropVector.y = -1.0F;
	DropVector.z = 0.0F;

	ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
	Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
	Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
	Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
	InitOneSecBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].SecBullIdCount,
					Ships[WhoIAm].Object.Group, &Ships[ WhoIAm ].Object.Pos,
					&Pos, &Dir, &UpVector, &DropVector, Ships[ WhoIAm ].Secondary, false );
}

/* SCATTERMISSILE */
[[gnu::always_inline]] static inline void FireSecondaryScatterMissile( VECTOR & UpVector, VECTOR & Pos, VECTOR & Dir, VECTOR & DropVector )
{
	DropVector.x = 0.0F;
	DropVector.y = -1.0F;
	DropVector.z = 0.0F;

	ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
	Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
	Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
	Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
	InitOneSecBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].SecBullIdCount,
					Ships[WhoIAm].Object.Group, &Ships[ WhoIAm ].Object.Pos,
					&Pos, &Dir, &UpVector, &DropVector, Ships[ WhoIAm ].Secondary, false );
}

/* GRAVGONMISSILE */
[[gnu::always_inline]] static inline void FireSecondaryGravgonMissile( VECTOR & UpVector, VECTOR & Pos, VECTOR & Dir, VECTOR & DropVector )
{
	DropVector.x = 0.0F;
	DropVector.y = -1.0F;
	DropVector.z = 0.0F;

	ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
	Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
	Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
	Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
	InitOneSecBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].SecBullIdCount,
					Ships[WhoIAm].Object.Group, &Ships[ WhoIAm ].Object.Pos,
					&Pos, &Dir, &UpVector, &DropVector, Ships[ WhoIAm ].Secondary, false );
}

/* TITANSTARMISSILE */
[[gnu::always_inline]] static inline void FireSecondaryTitanStarMissile( VECTOR & UpVector, VECTOR & Pos, VECTOR & Dir, VECTOR & DropVector, VECTOR & recoil )
{
	DropVector.x = 0.0F;
	DropVector.y = -1.0F;
	DropVector.z = 0.0F;

	ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
	Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
	Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
	Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
	InitOneSecBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].SecBullIdCount,
					Ships[WhoIAm].Object.Group, &Ships[ WhoIAm ].Object.Pos,
					&Pos, &Dir, &UpVector, &DropVector, Ships[ WhoIAm ].Secondary, false );
	recoil.x = 0.0F;
	recoil.y = 0.0F;
	recoil.z = -( 20.0F * GLOBAL_SCALE );
	ForceInternalOneOff( WhoIAm, &recoil );
}

/* PURGEMINE */
[[gnu::always_inline]] static inline void FireSecondaryPurgeMine( VECTOR & UpVector, VECTOR & Pos, VECTOR & Dir, VECTOR & DropVector )
{
	DropVector.x = 0.0F;
	DropVector.y = 0.0F;
	DropVector.z = -1.0F;

	ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
	Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
	Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
	Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
	InitOneSecBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].SecBullIdCount,
					Ships[WhoIAm].Object.Group, &Ships[ WhoIAm ].Object.Pos,
					&Pos, &Dir, &UpVector, &DropVector, Ships[ WhoIAm ].Secondary, true );
}

/* PINEMINE */
[[gnu::always_inline]] static inline void FireSecondaryPineMine( VECTOR & UpVector, VECTOR & Pos, VECTOR & Dir, VECTOR & DropVector )
{
	DropVector.x = 0.0F;
	DropVector.y = 0.0F;
	DropVector.z = -1.0F;

	ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
	Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
	Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
	Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
	InitOneSecBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].SecBullIdCount,
					Ships[WhoIAm].Object.Group, &Ships[ WhoIAm ].Object.Pos,
					&Pos, &Dir, &UpVector, &DropVector, Ships[ WhoIAm ].Secondary, true );
}

/* QUANTUMMINE */
[[gnu::always_inline]] static inline void FireSecondaryQuantumMine( VECTOR & UpVector, VECTOR & Pos, VECTOR & Dir, VECTOR & DropVector )
{
	DropVector.x = 0.0F;
	DropVector.y = 0.0F;
	DropVector.z = -1.0F;

	ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
	Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
	Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
	Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
	InitOneSecBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].SecBullIdCount,
					Ships[WhoIAm].Object.Group, &Ships[ WhoIAm ].Object.Pos,
					&Pos, &Dir, &UpVector, &DropVector, Ships[ WhoIAm ].Secondary, true );
}

/* SPIDERMINE */
[[gnu::always_inline]] static inline void FireSecondarySpiderMine( VECTOR & UpVector, VECTOR & Pos, VECTOR & Dir, VECTOR & DropVector )
{
	DropVector.x = 0.0F;
	DropVector.y = 0.0F;
	DropVector.z = -1.0F;

	ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
	Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
	Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
	Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
	InitOneSecBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].SecBullIdCount,
					Ships[WhoIAm].Object.Group, &Ships[ WhoIAm ].Object.Pos,
					&Pos, &Dir, &UpVector, &DropVector, Ships[ WhoIAm ].Secondary, true );
}

/* ENEMYSPIRALMISSILE */
[[gnu::always_inline]] static inline void FireSecondaryEnemySpiralMissile( VECTOR & UpVector, VECTOR & Pos, VECTOR & Dir, VECTOR & DropVector )
{
	DropVector.x = 0.0F;
	DropVector.y = 0.0F;
	DropVector.z = 0.0F;

	ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
	Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
	Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
	Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
	InitOneSecBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].SecBullIdCount,
					Ships[WhoIAm].Object.Group, &Ships[ WhoIAm ].Object.Pos,
					&Pos, &Dir, &UpVector, &DropVector, SecondaryToFireLookup[ Ships[ WhoIAm ].Secondary ], false );
}

/* ENEMYHOMINGMISSILE */
[[gnu::always_inline]] static inline void FireSecondaryEnemyHomingMissile( VECTOR & UpVector, VECTOR & Pos, VECTOR & Dir, VECTOR & DropVector )
{
	DropVector.x = 0.0F;
	DropVector.y = -1.0F;
	DropVector.z = 0.0F;

	ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
	Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
	Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
	Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
	InitOneSecBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].SecBullIdCount,
					Ships[WhoIAm].Object.Group, &Ships[ WhoIAm ].Object.Pos,
					&Pos, &Dir, &UpVector, &DropVector, SecondaryToFireLookup[ Ships[ WhoIAm ].Secondary ], false );
}

/* ENEMYBLUEHOMINGMISSILE */
[[gnu::always_inline]] static inline void FireSecondaryEnemyBlueHomingMissile( VECTOR & UpVector, VECTOR & Pos, VECTOR & Dir, VECTOR & DropVector )
{
	DropVector.x = 0.0F;
	DropVector.y = -1.0F;
	DropVector.z = 0.0F;

	ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
	Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
	Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
	Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
	InitOneSecBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].SecBullIdCount,
					Ships[WhoIAm].Object.Group, &Ships[ WhoIAm ].Object.Pos,
					&Pos, &Dir, &UpVector, &DropVector, SecondaryToFireLookup[ Ships[ WhoIAm ].Secondary ], false );
}

/* ENEMYFIREBALL */
[[gnu::always_inline]] static inline void FireSecondaryEnemyFireball( VECTOR & UpVector, VECTOR & Pos, VECTOR & Dir, VECTOR & DropVector )
{
	DropVector.x = 0.0F;
	DropVector.y = -1.0F;
	DropVector.z = 0.0F;

	ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
	Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
	Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
	Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
	InitOneSecBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].SecBullIdCount,
					Ships[WhoIAm].Object.Group, &Ships[ WhoIAm ].Object.Pos,
					&Pos, &Dir, &UpVector, &DropVector, SecondaryToFireLookup[ Ships[ WhoIAm ].Secondary ], false );
}

/* a weapon-select key: switch to that secondary weapon if the ship has it */
void SecondaryWeapons::FireSecondarySelect( int16_t & OnceOnlyFlag )
{
	if( control.select_secondary )
	{
		if( SecondaryWeaponsGot[ ( control.select_secondary - 1 ) ] )
		{
			if( SecondaryAmmo[ ( control.select_secondary - 1 ) ] )
			{
				if( !OnceOnlyFlag )
				{
					if( CheatFlags.SecondaryWeaponCheat )
					{
						if( Ships[ WhoIAm ].Secondary == ( control.select_secondary - 1 ) )
						{
							ToggleSecondaryWeapons( Ships[ WhoIAm ].Secondary );
						}
					}

					OnceOnlyFlag = 1;
					Ships[ WhoIAm ].Secondary = ( control.select_secondary - 1 );
					if( BikeCompSpeechSlider.value )
					{
						PlaySfx( SecondarySfxLookup[ Ships[ WhoIAm ].Secondary ], 1.0F );
					}else
					{
						PlaySfx( SFX_WeaponSelect, 1.0F );
					}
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

void SecondaryWeapons::fire()
{
	static int16_t	OnceOnlyFlag = 0;
	VECTOR	UpVector;
	VECTOR	Pos;
	VECTOR	Dir;
	VECTOR	DropVector;
	VECTOR	recoil;


	RegenerateQuedMines();

	if( WhoIAm == MAX_PLAYERS ) return;

	if( control.drop_secondary )
	{
		DropSecondary();
	}

	FireSecondarySelect( OnceOnlyFlag );

	if( control.select_next_secondary )
	{
		Ships[ WhoIAm ].Secondary = GetNextValidSeconadaryWeapon();
		if( BikeCompSpeechSlider.value )
		{
			PlaySfx( SecondarySfxLookup[ Ships[ WhoIAm ].Secondary ], 1.0F );
		}else
		{
			PlaySfx( SFX_WeaponSelect, 1.0F );
		}
	}

	if( control.select_prev_secondary )
	{
		Ships[ WhoIAm ].Secondary = GetPrevValidSecondaryWeapon();
		if( BikeCompSpeechSlider.value )
		{
			PlaySfx( SecondarySfxLookup[ Ships[ WhoIAm ].Secondary ], 1.0F );
		}else
		{
			PlaySfx( SFX_WeaponSelect, 1.0F );
		}
	}

	SecondarySelectControl();

	if( control.fire_mine )
	{
		DropMine();
		SecondaryFireDelay -= framelag;													// Added because mines could
		return;																			// be dropped the same time as
		// firing secondary missiles
	}

	if ( SecondaryFireDelay <= 0.0F )
	{
		if( Ships[ WhoIAm ].Object.Mode == NORMAL_MODE )
		{
			if( control.fire_secondary )
			{
				SecondaryFireDelay += (float) SecondaryWeaponAttribs[ SecondaryToFireLookup[ Ships[ WhoIAm ].Secondary ] ].FireDelay;

				if( SecondaryAmmo[ Ships[ WhoIAm ].Secondary ] )
				{
					ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &Forward, &Dir );
					ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &SlideUp, &UpVector );		/* Calc Up Vector */

					switch( Ships[WhoIAm].Secondary )
					{
					case PURGEMINE:
					case PINEMINE:
					case SPIDERMINE:
					case QUANTUMMINE:
						break;

					default:
						Ships[ WhoIAm ].Object.Flags |= SHIP_SecFire;
						if( Toggle ) Ships[ WhoIAm ].Object.Flags |= SHIP_SecToggle;
						else Ships[ WhoIAm ].Object.Flags &= ~SHIP_SecToggle;
						Ships[ WhoIAm ].SecID = Ships[ WhoIAm ].SecBullIdCount + 1;
						Ships[ WhoIAm ].SecWeapon = Ships[WhoIAm].Secondary;
						break;
					}

					switch( SecondaryToFireLookup[ Ships[ WhoIAm ].Secondary ] )
					{
						/*===================================================================
										Fire bottom Left, then Right, then Left, then...
						===================================================================*/
					case MUGMISSILE:
						FireSecondaryMugMissile( UpVector, Pos, Dir, DropVector );
						break;

						/*===================================================================
										Fire bottom Left and Right together
						===================================================================*/
					case SOLARISMISSILE:
						FireSecondarySolarisMissile( UpVector, Pos, Dir, DropVector );
						break;

						/*===================================================================
										Fire from bottom center at random trajectories
						===================================================================*/
					case MULTIPLEMISSILE:
						FireSecondaryMultipleMissile( UpVector, Pos, Dir, DropVector );
						break;

						/*===================================================================
										Fire from center below view
						===================================================================*/
					case THIEFMISSILE:
						FireSecondaryThiefMissile( UpVector, Pos, Dir, DropVector );
						break;

						/*===================================================================
										Fire from center below view
						===================================================================*/
					case SCATTERMISSILE:
						FireSecondaryScatterMissile( UpVector, Pos, Dir, DropVector );
						break;

						/*===================================================================
										Fire from center below view
						===================================================================*/
					case GRAVGONMISSILE:
						FireSecondaryGravgonMissile( UpVector, Pos, Dir, DropVector );
						break;

						/*===================================================================
										Fire from center below view
						===================================================================*/
					case TITANSTARMISSILE:
						FireSecondaryTitanStarMissile( UpVector, Pos, Dir, DropVector, recoil );
						break;

						/*===================================================================
										Drop Behind
						===================================================================*/
					case PURGEMINE:
						FireSecondaryPurgeMine( UpVector, Pos, Dir, DropVector );
						break;

						/*===================================================================
										Drop Behind
						===================================================================*/
					case PINEMINE:
						FireSecondaryPineMine( UpVector, Pos, Dir, DropVector );
						break;

						/*===================================================================
										Drop Behind
						===================================================================*/
					case QUANTUMMINE:
						FireSecondaryQuantumMine( UpVector, Pos, Dir, DropVector );
						break;

						/*===================================================================
										Drop Behind
						===================================================================*/
					case SPIDERMINE:
						FireSecondarySpiderMine( UpVector, Pos, Dir, DropVector );
						break;

						/*===================================================================
										Spiral Missile
						===================================================================*/
					case ENEMYSPIRALMISSILE:
						FireSecondaryEnemySpiralMissile( UpVector, Pos, Dir, DropVector );
						break;
						/*===================================================================
										Photon Missile
						===================================================================*/
					case ENEMYHOMINGMISSILE:
						FireSecondaryEnemyHomingMissile( UpVector, Pos, Dir, DropVector );
						break;
						/*===================================================================
										Blue Photon Missile
						===================================================================*/
					case ENEMYBLUEHOMINGMISSILE:
						FireSecondaryEnemyBlueHomingMissile( UpVector, Pos, Dir, DropVector );
						break;
						/*===================================================================
										Blue Photon Missile
						===================================================================*/
					case ENEMYFIREBALL:
						FireSecondaryEnemyFireball( UpVector, Pos, Dir, DropVector );
						break;
					}
				}
			}
			else
			{
				if( SecondaryFireDelay < 0.0F ) SecondaryFireDelay = 0.0F;
			}
		}
	}
	else
	{
		SecondaryFireDelay -= framelag;
	}
}

/*===================================================================
	Procedure	:	Clean up and kill a Sec Bull
	Input		:	nothing
	Output		:	nothing
===================================================================*/
void CleanUpSecBull( u_int16_t i )
{
	u_int16_t	light;
	u_int16_t	fmpoly;
	u_int16_t	nextfmpoly;
	u_int16_t	model;
	u_int16_t	poly;
	u_int16_t	nextpoly;
	int16_t	Count;

	light = SecBulls[i].light;
	fmpoly = SecBulls[i].fmpoly;
	poly = SecBulls[i].poly;
	model = SecBulls[i].ModelIndex;

	RemoveSecBullFromGroup( i, SecBulls[i].GroupImIn );

	if ( light != INDEX_NONE )
	{
		SetLightDie(SecBulls[i].light);					// Kill Light
		SecBulls[i].light = INDEX_NONE;
	}

	for( Count = 0; Count < SecBulls[i].numfmpolys; Count++ )
	{
		nextfmpoly = FmPolys[ fmpoly ].Prev;
		if( fmpoly != INDEX_NONE ) KillUsedFmPoly( fmpoly );
		fmpoly = nextfmpoly;
	}
	SecBulls[i].numfmpolys = 0;
	SecBulls[i].fmpoly = INDEX_NONE;

	if ( model != INDEX_NONE )
	{
		KillUsedModel( model );							// Kill Model
		SecBulls[i].ModelIndex = INDEX_NONE;
	}

	for( Count = 0; Count < SecBulls[i].numpolys; Count++ )
	{
		nextpoly = Polys[ poly ].Prev;
		if( poly != INDEX_NONE ) KillUsedPoly( poly );
		poly = nextpoly;
	}
	SecBulls[i].numpolys = 0;
	SecBulls[i].poly = INDEX_NONE;

	SecBulls[i].LifeCount = 0.0F;
	if( CameraMissile == i ) MissileCameraActive = 0;

	KillUsedSecBull( i );								// Kill Bullet
}

/*===================================================================
	Procedure	:	Init 1 Secondary Bullet..Mainly for networking...
	Input		:	u_int16_t		OwnerType
				:	u_int16_t		Owner
				:	u_int16_t		Bullet ID
				:	u_int16_t		Group
				:	VECTOR	*	Pos
				:	VECTOR	*	Offset
				:	VECTOR	*	Dir
				:	VECTOR	*	DropDir
				:	int8_t		Weapon
				:	bool		NetFlag ( Send to everyone? )
	Output		:	u_int16_t		SecBull Index ( -1 nothing )
===================================================================*/
u_int16_t	SecondaryWeapons::init_one( u_int16_t OwnerType, u_int16_t Owner, u_int16_t BulletID, u_int16_t Group,
						VECTOR * Pos, VECTOR * Offset, VECTOR * Dir, VECTOR * UpVector,
						VECTOR * DropDir, int8_t Weapon, bool NetFlag )
{
	u_int16_t	i;
	u_int16_t	light;
	u_int16_t	fmpoly;
	u_int16_t	model;
	int16_t	Count;
	int Player = WatchPlayerSelect.value; // the watched ship: its missiles get the missile camera


	if( !VectorLength( Dir ) )
	{
		return( INDEX_NONE );
	}

	i = FindFreeSecBull();

	if( i != INDEX_NONE )
	{
		if( ( OwnerType == OWNER_SHIP ) && ( Owner == Player/*WhoIAm*/ ) )
		{
			CameraMissile = i;
			MissileCameraActive = 1;
		}

		SecBulls[i].DropVector = *DropDir;
		SecBulls[i].DirVector = *Dir;
		SecBulls[i].UpVector = *UpVector;

		SecBulls[ i ].DirQuat.FromDirAndUp(&SecBulls[ i ].DirVector, &SecBulls[ i ].UpVector);
		SecBulls[ i ].DirQuat.ToMatrix(&SecBulls[ i ].Mat);							// Create Dir Matrix

		SecBulls[i].Type = Weapon;
		SecBulls[i].Flags = SecondaryWeaponAttribs[ Weapon ].Flags;
		SecBulls[i].SecType = SecondaryWeaponAttribs[ Weapon ].SecType;
		SecBulls[i].MoveType = SecondaryWeaponAttribs[ Weapon ].MoveType;
		SecBulls[i].ColRadius = SecondaryWeaponAttribs[ Weapon ].ColRadius;
		SecBulls[i].DropCount = 2.0F;
		SecBulls[i].TargetType = INDEX_NONE;
		SecBulls[i].Target = INDEX_NONE;
		SecBulls[i].Pos.x = ( Pos->x + Offset->x );
		SecBulls[i].Pos.y = ( Pos->y + Offset->y );
		SecBulls[i].Pos.z = ( Pos->z + Offset->z );
		SecBulls[i].Offset = *Offset;
		SecBulls[i].StartPos = SecBulls[i].Pos;
		SecBulls[i].StartDir = SecBulls[i].DirVector;
		SecBulls[i].StartMat = SecBulls[i].Mat;
		SecBulls[i].OwnerType = OwnerType;
		SecBulls[i].Owner = Owner;
		SecBulls[i].Weapon = Weapon;
		SecBulls[i].ID = BulletID;
		SecBulls[i].State = SecondaryWeaponAttribs[ Weapon ].State;
		SecBulls[i].SpeedInc = SecondaryWeaponAttribs[ Weapon ].SpeedInc;
		SecBulls[i].SpeedWanted = SecondaryWeaponAttribs[ Weapon ].Speed;
		SecBulls[i].Speed = SecondaryWeaponAttribs[ Weapon ].StartSpeed;
		SecBulls[i].TurnSpeed = SecondaryWeaponAttribs[ Weapon ].TurnSpeed;
		SecBulls[i].ViewCone = (float) COSD( SecondaryWeaponAttribs[ Weapon ].ViewCone / 2 );
		SecBulls[i].LifeCount = 0.0F;
		SecBulls[i].LifeSpan = 0.0F;
		SecBulls[i].ModelNum = SecondaryWeaponAttribs[ Weapon ].ModelNum;
		SecBulls[i].xsize = 32.0F;
		SecBulls[i].ysize = 32.0F;
		SecBulls[i].ColFlag = 0;
		SecBulls[i].ColPoint.x = 0.0F;
		SecBulls[i].ColPoint.y = 0.0F;
		SecBulls[i].ColPoint.z = 0.0F;
		SecBulls[i].GroupImIn = Group;
		SecBulls[i].Shield = SecondaryWeaponAttribs[ Weapon ].Shield;
		SecBulls[i].Damage = SecondaryWeaponAttribs[ Weapon ].Damage;
		SecBulls[i].Ammo = 0;
		SecBulls[i].NumOldPos = 0;
		SecBulls[i].fmpoly = INDEX_NONE;
		SecBulls[i].numfmpolys = 0;
		SecBulls[i].numpolys = 0;
		SecBulls[i].Time = 0.0F;
		SecBulls[i].Interval = (float) 1.0F;
		SecBulls[i].Lensflare = SecondaryWeaponAttribs[ Weapon ].Lensflare;
		SecBulls[i].NumBounces = 0;
		SecBulls[i].RetractPos = 0.0F;
		SecBulls[i].FramelagAddition = 0.0F;

		if( ( OwnerType == OWNER_SHIP ) && ( Owner == WhoIAm ) )
		{
			if( SecBulls[i].SecType != SEC_XMISSILE )
			{
				if( !CheatFlags.GodMode )
				{
					int8_t TempWeapon = ConvSecToNormWeapon( Weapon );
					if( TempWeapon < MAXSECONDARYWEAPONS )
					{
						if( SecBulls[i].SecType != SEC_MINE ) SecAmmoUsed[ TempWeapon ]++;
						if( SecondaryAmmo[ TempWeapon ] ) SecondaryAmmo[ TempWeapon ]--;
						if( !SecondaryAmmo[ TempWeapon ] ) SecondaryWeaponsGot[ TempWeapon ] = 0;
					}
				}
			}
		}

		SecBulls[i].GroupImIn = MoveGroup( &Mloadheader, Pos, Group, Offset );

		AddSecBullToGroup( i, SecBulls[i].GroupImIn );

		switch( Weapon )
		{
		case TITANSTARSHRAPNEL:
			SecBulls[i].LifeSpan = (float) 600.0F;
			break;

		case THIEFMISSILE:
			SecBulls[i].LifeSpan = 600.0F;
			break;

		case ENEMYTENTACLE:
			SecBulls[i].LifeSpan = 200.0F;
			break;

		case ENEMYSPIRALMISSILE:
		case ENEMYHOMINGMISSILE:
		case ENEMYBLUEHOMINGMISSILE:
		case MUGMISSILE:
		case SOLARISMISSILE:
		case SCATTERMISSILE:
		case GRAVGONMISSILE:
			PlayPannedSfx( SFX_MissileLaunch, SecBulls[i].GroupImIn , &SecBulls[i].Pos, 0.0F );
			break;

		case TITANSTARMISSILE:
			PlayPannedSfx( SFX_TitanLaunch, SecBulls[i].GroupImIn , &SecBulls[i].Pos, 1.0F );
			break;

		case MULTIPLEMISSILE:
			PlayPannedSfxWithVolModify(SFX_MFRLLaunch, SecBulls[i].GroupImIn, &SecBulls[i].Pos, 0.0F, 0.85F );
			break;

		case PINEMISSILE:
			PlayPannedSfx( SFX_MissileLaunch, SecBulls[i].GroupImIn , &SecBulls[i].Pos, 0.0F );
			break;

		case PURGEMINE:
			PlayPannedSfx( SFX_DropMine, SecBulls[i].GroupImIn , &SecBulls[i].Pos, 0.0F );
			break;

		case PINEMINE:
			PlayPannedSfx( SFX_DropMine, SecBulls[i].GroupImIn , &SecBulls[i].Pos, 0.0F );
			SecBulls[i].Ammo = 10;
			break;

		case QUANTUMMINE:
			PlayPannedSfx( SFX_DropMine, SecBulls[i].GroupImIn , &SecBulls[i].Pos, 0.0F );
			break;

		case SPIDERMINE:
			PlayPannedSfx( SFX_DropMine, SecBulls[i].GroupImIn , &SecBulls[i].Pos, 0.0F );
			break;

		case ENEMYFIREBALL:
			SecBulls[i].NumBounces = 2;
			PlayPannedSfx( SFX_MissileLaunch, SecBulls[i].GroupImIn , &SecBulls[i].Pos, 0.0F );
			break;

		case ENEMYDEPTHCHARGE:
			SecBulls[ i ].DirQuat.FromDirAndUp(&Forward, &SlideUp);
			SecBulls[ i ].DirQuat.ToMatrix(&SecBulls[ i ].Mat);			// Create Dir Matrix

			SecBulls[i].LifeSpan = ( ( ( (float) Random_Range( 10000 ) ) / 5000.0F ) + 2.0F ) * 60.0F;
			SecBulls[i].DirVector.x *= SecBulls[i].Speed;
			SecBulls[i].DirVector.y *= SecBulls[i].Speed;
			SecBulls[i].DirVector.z *= SecBulls[i].Speed;
			PlayPannedSfx( SFX_MissileLaunch, SecBulls[i].GroupImIn , &SecBulls[i].Pos, 0.0F );
			break;
		}

		light = INDEX_NONE;
		fmpoly = INDEX_NONE;
		model = INDEX_NONE;

		if( SecondaryWeaponAttribs[ Weapon ].lightsize != 0.0F )
		{
			light = FindFreeXLight();
			if( light != INDEX_NONE )
			{
				switch( Weapon )
				{
				case QUANTUMMINE:
					ApplyMatrix( &SecBulls[ i ].Mat, &Forward, &XLights[ light ].Dir ); /* Calc Direction Vector */
					NormaliseVector( &XLights[ light ].Dir );
					XLights[ light ].Type = SPOT_LIGHT;
					XLights[ light ].Pos = SecBulls[i].Pos;
					XLights[ light ].CosArc = (float)fast_cosf(D2R(30));
					XLights[ light ].Size = ( 4096.0F * GLOBAL_SCALE ); //PickupAttribs[ Type ].Lightsize;
					XLights[ light ].SizeCount = 0.0F;
					XLights[ light ].r = SecondaryWeaponAttribs[ Weapon ].r;
					XLights[ light ].g = SecondaryWeaponAttribs[ Weapon ].g;
					XLights[ light ].b = SecondaryWeaponAttribs[ Weapon ].b;
					XLights[ light ].Group = SecBulls[i].GroupImIn;
					break;

				default:
					XLights[light].Pos = SecBulls[i].Pos;
					XLights[light].Size = SecondaryWeaponAttribs[ Weapon ].lightsize;
					XLights[light].SizeCount = 0.0F;
					XLights[light].r = SecondaryWeaponAttribs[ Weapon ].r;
					XLights[light].g = SecondaryWeaponAttribs[ Weapon ].g;
					XLights[light].b = SecondaryWeaponAttribs[ Weapon ].b;
					XLights[light].Group = SecBulls[i].GroupImIn;
					break;
				}
			}
		}
		SecBulls[i].light = light;

		if( SecBulls[i].ModelNum != INDEX_NONE )
		{
			model =	FindFreeModel();

			if( model != INDEX_NONE )
			{
				Models[model].Owner = SecBulls[i].Owner;
				Models[model].OwnerType = SecBulls[i].OwnerType;
				Models[model].ModelNum = SecBulls[ i ].ModelNum;
				Models[model].Type = MODTYPE_Missile;
				Models[model].Flags = MODFLAG_Clip;
				Models[model].Visible = true;
				Models[model].Pos = SecBulls[ i ].Pos;
				Models[model].Mat = SecBulls[ i ].Mat;
				MatrixTranspose( &SecBulls[ i ].Mat, &Models[model].InvMat );
				Models[model].Func = MODFUNC_Nothing;
			}
		}
		SecBulls[i].ModelIndex = model;

		switch( Weapon )
		{
		case ENEMYTENTACLE:
			SecBulls[i].Interval = 8.0F;
			break;

		case SCATTERMISSILE:
			SecBulls[i].Interval = 8.0F;

			fmpoly = FindFreeFmPoly();					// Faceme polygon attached
			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 1000.0F;
				FmPolys[ fmpoly ].Pos = SecBulls[i].Pos;
				FmPolys[ fmpoly ].SeqNum = FM_ZERO;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].R = 64;
				FmPolys[ fmpoly ].G = 64;
				FmPolys[ fmpoly ].B = 255;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].xsize = ( 10.0F * GLOBAL_SCALE );
				FmPolys[ fmpoly ].ysize = ( 10.0F * GLOBAL_SCALE );
				FmPolys[ fmpoly ].Frm_Info = &Flare_Header;
				FmPolys[ fmpoly ].Group = SecBulls[i].GroupImIn;
				SecBulls[i].numfmpolys++;
				SecBulls[i].fmpoly = fmpoly;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			break;

		case ENEMYHOMINGMISSILE:
			fmpoly = FindFreeFmPoly();					// Faceme polygon attached

			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 10000.0F;
				FmPolys[ fmpoly ].Pos = SecBulls[i].Pos;
				FmPolys[ fmpoly ].SeqNum = FM_ZERO;
				FmPolys[ fmpoly ].Frame = 2.0F;
				FmPolys[ fmpoly ].AnimSpeed = 1.0F;
				FmPolys[ fmpoly ].R = 255;
				FmPolys[ fmpoly ].G = 128;
				FmPolys[ fmpoly ].B = 64;
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].Frm_Info = &LensFlare_Header;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].Rot = 0.0F;
				FmPolys[ fmpoly ].xsize = ( 12.0F * GLOBAL_SCALE );
				FmPolys[ fmpoly ].ysize = ( 12.0F * GLOBAL_SCALE );
				FmPolys[ fmpoly ].Dir.x = 0.0F;
				FmPolys[ fmpoly ].Dir.y = 0.0F;
				FmPolys[ fmpoly ].Dir.z = 0.0F;
				FmPolys[ fmpoly ].Speed = 0.0F;
				FmPolys[ fmpoly ].UpSpeed = 0.0F;
				FmPolys[ fmpoly ].Group = Group;
				SecBulls[i].numfmpolys++;
				SecBulls[i].fmpoly = fmpoly;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}

			for( Count = 0; Count < 10; Count++ )
			{
				fmpoly = FindFreeFmPoly();					// Faceme polygon attached

				if( fmpoly != INDEX_NONE )
				{
					FmPolys[ fmpoly ].LifeCount = 10000.0F;
					FmPolys[ fmpoly ].Pos = SecBulls[i].Pos;
					FmPolys[ fmpoly ].SeqNum = FM_PHOTON;
					FmPolys[ fmpoly ].Frame = 0.0F;
					FmPolys[ fmpoly ].AnimSpeed = 1.0F;
					FmPolys[ fmpoly ].R = 64;
					FmPolys[ fmpoly ].G = 64;
					FmPolys[ fmpoly ].B = 64;
					FmPolys[ fmpoly ].Trans = 255;
					FmPolys[ fmpoly ].Frm_Info = &BigFlash_Header;
					FmPolys[ fmpoly ].DirVector.x = ( ( ( (float) Random_Range( 10000 ) ) / 10000.0F ) - 0.5F );
					FmPolys[ fmpoly ].DirVector.y = ( ( ( (float) Random_Range( 10000 ) ) / 10000.0F ) - 0.5F );
					FmPolys[ fmpoly ].DirVector.z = ( ( ( (float) Random_Range( 10000 ) ) / 10000.0F ) - 0.5F );
					FmPolys[ fmpoly ].UpVector.x = ( ( ( (float) Random_Range( 10000 ) ) / 10000.0F ) - 0.5F );
					FmPolys[ fmpoly ].UpVector.y = ( ( ( (float) Random_Range( 10000 ) ) / 10000.0F ) - 0.5F );
					FmPolys[ fmpoly ].UpVector.z = ( ( ( (float) Random_Range( 10000 ) ) / 10000.0F ) - 0.5F );
					NormaliseVector( &FmPolys[ fmpoly ].DirVector );
					NormaliseVector( &FmPolys[ fmpoly ].UpVector );
					FmPolys[ fmpoly ].Flags = FM_FLAG_RELATIVE;
					FmPolys[ fmpoly ].Rot = (float) Random_Range( 360 );
					FmPolys[ fmpoly ].RotSpeed = ( ( (float) Random_Range( 10000 ) ) / 2500.0F ) + 2.0F;
					FmPolys[ fmpoly ].xsize = ( 2.0F * GLOBAL_SCALE );
					FmPolys[ fmpoly ].ysize = ( 12.0F * GLOBAL_SCALE );
					FmPolys[ fmpoly ].Dir.x = 0.0F;
					FmPolys[ fmpoly ].Dir.y = 0.0F;
					FmPolys[ fmpoly ].Dir.z = 0.0F;
					FmPolys[ fmpoly ].Speed = 0.0F;
					FmPolys[ fmpoly ].UpSpeed = 0.0F;
					FmPolys[ fmpoly ].Group = SecBulls[i].GroupImIn;
					SecBulls[i].numfmpolys++;
					SecBulls[i].fmpoly = fmpoly;
					AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
				}
			}
			break;

		case ENEMYBLUEHOMINGMISSILE:
			fmpoly = FindFreeFmPoly();					// Faceme polygon attached

			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 10000.0F;
				FmPolys[ fmpoly ].Pos = SecBulls[i].Pos;
				FmPolys[ fmpoly ].SeqNum = FM_ZERO;
				FmPolys[ fmpoly ].Frame = 2.0F;
				FmPolys[ fmpoly ].AnimSpeed = 1.0F;
				FmPolys[ fmpoly ].R = 96;
				FmPolys[ fmpoly ].G = 96;
				FmPolys[ fmpoly ].B = 255;
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].Frm_Info = &LensFlare_Header;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].Rot = 0.0F;
				FmPolys[ fmpoly ].xsize = ( 12.0F * GLOBAL_SCALE );
				FmPolys[ fmpoly ].ysize = ( 12.0F * GLOBAL_SCALE );
				FmPolys[ fmpoly ].Dir.x = 0.0F;
				FmPolys[ fmpoly ].Dir.y = 0.0F;
				FmPolys[ fmpoly ].Dir.z = 0.0F;
				FmPolys[ fmpoly ].Speed = 0.0F;
				FmPolys[ fmpoly ].UpSpeed = 0.0F;
				FmPolys[ fmpoly ].Group = Group;
				SecBulls[i].numfmpolys++;
				SecBulls[i].fmpoly = fmpoly;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}

			for( Count = 0; Count < 10; Count++ )
			{
				fmpoly = FindFreeFmPoly();					// Faceme polygon attached

				if( fmpoly != INDEX_NONE )
				{
					FmPolys[ fmpoly ].LifeCount = 10000.0F;
					FmPolys[ fmpoly ].Pos = SecBulls[i].Pos;
					FmPolys[ fmpoly ].SeqNum = FM_BLUEPHOTON;
					FmPolys[ fmpoly ].Frame = 0.0F;
					FmPolys[ fmpoly ].AnimSpeed = 1.0F;
					FmPolys[ fmpoly ].R = 128;
					FmPolys[ fmpoly ].G = 128;
					FmPolys[ fmpoly ].B = 128;
					FmPolys[ fmpoly ].Trans = 255;
					FmPolys[ fmpoly ].Frm_Info = &BlueSpark_Header;
					FmPolys[ fmpoly ].DirVector.x = ( ( ( (float) Random_Range( 10000 ) ) / 10000.0F ) - 0.5F );
					FmPolys[ fmpoly ].DirVector.y = ( ( ( (float) Random_Range( 10000 ) ) / 10000.0F ) - 0.5F );
					FmPolys[ fmpoly ].DirVector.z = ( ( ( (float) Random_Range( 10000 ) ) / 10000.0F ) - 0.5F );
					FmPolys[ fmpoly ].UpVector.x = ( ( ( (float) Random_Range( 10000 ) ) / 10000.0F ) - 0.5F );
					FmPolys[ fmpoly ].UpVector.y = ( ( ( (float) Random_Range( 10000 ) ) / 10000.0F ) - 0.5F );
					FmPolys[ fmpoly ].UpVector.z = ( ( ( (float) Random_Range( 10000 ) ) / 10000.0F ) - 0.5F );
					NormaliseVector( &FmPolys[ fmpoly ].DirVector );
					NormaliseVector( &FmPolys[ fmpoly ].UpVector );
					FmPolys[ fmpoly ].Flags = FM_FLAG_RELATIVE;
					FmPolys[ fmpoly ].Rot = (float) Random_Range( 360 );
					FmPolys[ fmpoly ].RotSpeed = ( ( (float) Random_Range( 10000 ) ) / 2500.0F ) + 2.0F;
					FmPolys[ fmpoly ].xsize = ( 4.0F * GLOBAL_SCALE );
					FmPolys[ fmpoly ].ysize = ( 12.0F * GLOBAL_SCALE );
					FmPolys[ fmpoly ].Dir.x = 0.0F;
					FmPolys[ fmpoly ].Dir.y = 0.0F;
					FmPolys[ fmpoly ].Dir.z = 0.0F;
					FmPolys[ fmpoly ].Speed = 0.0F;
					FmPolys[ fmpoly ].UpSpeed = 0.0F;
					FmPolys[ fmpoly ].Group = SecBulls[i].GroupImIn;
					SecBulls[i].numfmpolys++;
					SecBulls[i].fmpoly = fmpoly;
					AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
				}
			}
			break;

		case ENEMYFIREBALL:
			fmpoly = FindFreeFmPoly();					// Faceme polygon attached

			if( fmpoly != INDEX_NONE )
			{
				FmPolys[ fmpoly ].LifeCount = 10000.0F;
				FmPolys[ fmpoly ].Pos = SecBulls[i].Pos;
				FmPolys[ fmpoly ].SeqNum = FM_ZERO;
				FmPolys[ fmpoly ].Frame = 0.0F;
				FmPolys[ fmpoly ].AnimSpeed = 1.0F;
				FmPolys[ fmpoly ].R = 255;
				FmPolys[ fmpoly ].G = 128;
				FmPolys[ fmpoly ].B = 128;
				FmPolys[ fmpoly ].Trans = 255;
				FmPolys[ fmpoly ].Frm_Info = &Circle_Header;
				FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
				FmPolys[ fmpoly ].Rot = 0.0F;
				FmPolys[ fmpoly ].xsize = ( 8.0F * GLOBAL_SCALE );
				FmPolys[ fmpoly ].ysize = ( 8.0F * GLOBAL_SCALE );
				FmPolys[ fmpoly ].Dir.x = 0.0F;
				FmPolys[ fmpoly ].Dir.y = 0.0F;
				FmPolys[ fmpoly ].Dir.z = 0.0F;
				FmPolys[ fmpoly ].Speed = 0.0F;
				FmPolys[ fmpoly ].UpSpeed = 0.0F;
				FmPolys[ fmpoly ].Group = Group;
				SecBulls[i].numfmpolys++;
				SecBulls[i].fmpoly = fmpoly;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
			break;

		case TITANSTARSHRAPNEL:
		case THIEFMISSILE:
		case ENEMYSPIRALMISSILE:
		case MUGMISSILE:
		case SOLARISMISSILE:
		case MULTIPLEMISSILE:
		case GRAVGONMISSILE:
		case TITANSTARMISSILE:
		case PINEMISSILE:
		case PURGEMINE:
		case PINEMINE:
		case QUANTUMMINE:
		case SPIDERMINE:
		case ENEMYDEPTHCHARGE:
		default:
			break;
		}

		if( NetFlag )
		{
			SecBullPosDirSend( OwnerType, Owner, BulletID, Group, Pos, Offset, Dir, UpVector,
						DropDir, Weapon );
		}
	}
	return i;
}

/*===================================================================
	Procedure	:	Check Point to Sphere collision
	Input		:	VERT	*	Target Position
				:	float		Target Radius
				:	VERT	*	Point
	Output		:	bool		true/false
===================================================================*/
bool PointToSphere(	VERT * TargPos, float TargRadius, VERT * BulPos )
{
	float	d;
	float	xd, yd, zd;

	xd = ( TargPos->x - BulPos->x );
	yd = ( TargPos->y - BulPos->y );
	zd = ( TargPos->z - BulPos->z );
	d = ( xd * xd ) + ( yd * yd ) + ( zd * zd );
	if( d < 0.0F ) d = -d;
	if( d <= ( TargRadius * TargRadius ) ) return true;

	return false;
}

/*===================================================================
	Procedure	:	Process Secondary Bullets
	Input		:	nothing
	Output		:	nothing
===================================================================*/
void SecondaryWeapons::process()
{
	u_int16_t		i;
	u_int16_t		NextMissile;
	MATRIX		TempMat;
	u_int16_t		fmpoly;
	u_int16_t		nextfmpoly;
	int16_t		Count;
	float		NewFramelag;

	i = FirstSecBullUsed;

#ifdef EDITION_REMASTER
	if( KexScatterTimer > 0.0F ) KexScatterTimer -= framelag;
#endif

	if( ImTargeted )
	{
		TargetedDelay -= framelag;
		if( TargetedDelay <= 0.0F )
		{
			/* MissileNum is not saved or reset with a level, so after a load
			 * ImTargeted can name an empty slot, which is in no group */
			if( ( SecBulls[ MissileNum ].GroupImIn != INDEX_NONE ) &&
				!( SecBulls[ MissileNum ].Flags & SECFLAGS_NoIncoming ) )
			{
				PlayPannedSfx( SFX_Lockon, SecBulls[ MissileNum ].GroupImIn , &SecBulls[ MissileNum ].Pos, 0.0F );
			}
			TargetedDelay += ( ( MissileDistance / BLOCKSIZE ) * 2.0F );
		}
	}
	else
	{
		TargetedDelay = 0.0F;
	}

	ImTargeted = false;
	MissileDistance = 32767.0F;

	while( i != INDEX_NONE )
	{
		NextMissile = SecBulls[ i ].Prev;											/* Next Missile */

		NewFramelag = ( framelag + SecBulls[i].FramelagAddition );

		SecBulls[ i ].LifeCount += NewFramelag; //framelag;

		switch( SecBulls[ i ].SecType )
		{
		case SEC_MISSILE:
		case SEC_XMISSILE:
			if( !ProcessMissiles( i, &NextMissile ) )
			{
				i = NextMissile;
				continue;
			}
			break;

		case SEC_MINE:
			if( !ProcessMines( i ) )
			{
				i = NextMissile;
				continue;
			}
			break;

		default:
			i = NextMissile;
			continue;
			break;
		}

		/*===================================================================
					Update Attached Objects
		===================================================================*/
		if( i != INDEX_NONE )
		{
			if( SecBulls[i].light != INDEX_NONE )									/* Light Attached? */
			{
				XLights[SecBulls[i].light].Pos = SecBulls[i].Pos;					/* Update Light Position */
				XLights[SecBulls[i].light].Group = SecBulls[i].GroupImIn;			/* Update Light Group */
				if( XLights[ SecBulls[i].light ].Type == SPOT_LIGHT )
				{
					MatrixTranspose( &SecBulls[i].Mat, &TempMat );
					ApplyMatrix( &TempMat, &Forward, &XLights[ SecBulls[i].light ].Dir );
					NormaliseVector( &XLights[ SecBulls[i].light ].Dir );
				}
			}

			if( SecBulls[i].fmpoly != INDEX_NONE )
			{
				fmpoly = SecBulls[i].fmpoly;

				for( Count = 0; Count < SecBulls[i].numfmpolys; Count++ )
				{
					nextfmpoly = FmPolys[ fmpoly ].Prev;

					if ( fmpoly != INDEX_NONE )
					{
						FmPolys[ fmpoly ].Pos = SecBulls[i].Pos;
						FmPolys[ fmpoly ].Group = SecBulls[i].GroupImIn;
						if( ( SecBulls[i].Weapon == SCATTERMISSILE ) ||
							( SecBulls[i].Weapon == ENEMYTENTACLE ) )
						{
							FmPolys[ fmpoly ].Pos.x += ( -SecBulls[i].DirVector.x * ( 190.0F * GLOBAL_SCALE ) );
							FmPolys[ fmpoly ].Pos.y += ( -SecBulls[i].DirVector.y * ( 190.0F * GLOBAL_SCALE ) );
							FmPolys[ fmpoly ].Pos.z += ( -SecBulls[i].DirVector.z * ( 190.0F * GLOBAL_SCALE ) );
						}
					}
					fmpoly = nextfmpoly;
				}
			}

			if ( SecBulls[i].ModelIndex != INDEX_NONE )							/* 3D Model Attached? */
			{
				Models[SecBulls[i].ModelIndex].Mat	  = SecBulls[i].Mat;			/* Update Model Matrix */
				MatrixTranspose( &SecBulls[i].Mat, &Models[SecBulls[i].ModelIndex].InvMat );
				Models[SecBulls[i].ModelIndex].Pos	  = SecBulls[i].Pos;
				Models[SecBulls[i].ModelIndex].Group  = SecBulls[i].GroupImIn;
			}
		}

		i = NextMissile;														/* Next Missile */
	}
}

/*===================================================================
	Procedure	:	Process All Mines
	Input		:	u_int16_t		Secondary Weapon Bullet Index
	Output		:	bool		True/False
===================================================================*/
/* PURGEMINE -- false: ProcessMines returns false */
[[gnu::always_inline]] static inline bool MinePurge( u_int16_t & i, VECTOR & FrameLag_Rot, QUAT & TempQuat, int16_t & Val, float & Height, u_int16_t & Enemy, u_int16_t & Owner, float & Radius )
{
	FrameLag_Rot.x = 0.0F;
	FrameLag_Rot.y = ( 2.0F * framelag );
	FrameLag_Rot.z = 0.0F;
	TempQuat.MakeEuler(FrameLag_Rot.x, FrameLag_Rot.y, FrameLag_Rot.z);
	SecBulls[ i ].DirQuat.Multiply(&TempQuat, &SecBulls[ i ].DirQuat);
	SecBulls[ i ].DirQuat.ToMatrix(&SecBulls[ i ].Mat);				// Create Dir Matrix

	Val = (int16_t) ( SecBulls[i].LifeCount * 3.0F );
	Val %= 360;
	Height = (float) ( COSD( Val ) * ( 200.0F * GLOBAL_SCALE ) );
	SecBulls[i].Pos.x = SecBulls[i].StartPos.x + ( SecBulls[i].UpVector.x * Height );
	SecBulls[i].Pos.y = SecBulls[i].StartPos.y + ( SecBulls[i].UpVector.y * Height );
	SecBulls[i].Pos.z = SecBulls[i].StartPos.z + ( SecBulls[i].UpVector.z * Height );

	if( SecBulls[i].LifeCount >= 150.0F ) Owner = INDEX_NONE;
	else Owner = SecBulls[i].Owner;

	if( CheckProximityToShips( &SecBulls[i].Pos, SecBulls[i].GroupImIn, MINE_TRIGGER_RADIUS,
							   SecBulls[i].OwnerType, Owner ) )
	{
		DestroySecondary( i, &SecBulls[i].Pos );
		return( false );
	}
	else
	{
		Radius = MaxColDistance;
		Enemy = GetClosestEnemy( &SecBulls[i].Pos, SecBulls[i].GroupImIn, &Radius, SecBulls[i].OwnerType, Owner );

		if( Enemy != INDEX_NONE )
		{
			if( Radius < ( ( EnemyTypes[ Enemies[ Enemy ].Type ].Radius * 2.0F ) + MINE_TRIGGER_RADIUS ) )
			{
				if( !( Enemies[ Enemy ].AIFlags & AI_MINEISCLOSE ) ||
					( ( Enemies[ Enemy ].AIFlags & AI_MINEISCLOSE ) && ( Radius <= Enemies[ Enemy ].MineDistance ) ) )
				{
					Enemies[ Enemy ].MinePos = SecBulls[i].Pos;
					Enemies[ Enemy ].MineDistance = Radius;
					Enemies[ Enemy ].AIFlags |= AI_MINEISCLOSE;
					Enemies[ Enemy ].MineNum = i;
				}
			}
			if( Radius < MINE_TRIGGER_RADIUS ) DestroySecondary( i, &SecBulls[i].Pos );
		}
	}
	return true;
}

/* PINEMINE -- false: ProcessMines returns false */
[[gnu::always_inline]] static inline bool MinePine( u_int16_t & i, float & Cos, float & Angle, VECTOR & DirVector, QUATLERP & qlerp, VECTOR & DropVector, VECTOR & DropPos, float & ClosestCos, u_int16_t & Ship, u_int16_t & Enemy, u_int16_t & Secondary, u_int16_t & Owner, float & Radius, u_int16_t & BulletID )
{
	if( SecBulls[i].LifeCount >= 150.0F ) Owner = INDEX_NONE;
	else Owner = SecBulls[i].Owner;

	if( CheckProximityToShips( &SecBulls[i].Pos, SecBulls[i].GroupImIn, MINE_TRIGGER_RADIUS,
							   SecBulls[i].OwnerType, Owner ) )
	{
		DestroySecondary( i, &SecBulls[i].Pos );
		return( false );
	}
	else
	{
		Radius = MaxColDistance;
		Enemy = GetClosestEnemy( &SecBulls[i].Pos, SecBulls[i].GroupImIn, &Radius, SecBulls[i].OwnerType, Owner );

		if( Enemy != INDEX_NONE )
		{
			if( Radius < ( ( EnemyTypes[ Enemies[ Enemy ].Type ].Radius * 2.0F ) + MINE_TRIGGER_RADIUS ) )
			{
				if( !( Enemies[ Enemy ].AIFlags & AI_MINEISCLOSE ) ||
					( ( Enemies[ Enemy ].AIFlags & AI_MINEISCLOSE ) && ( Radius <= Enemies[ Enemy ].MineDistance ) ) )
				{
					Enemies[ Enemy ].MinePos = SecBulls[i].Pos;
					Enemies[ Enemy ].MineDistance = Radius;
					Enemies[ Enemy ].AIFlags |= AI_MINEISCLOSE;
					Enemies[ Enemy ].MineNum = i;
				}
			}
			if( Radius < MINE_TRIGGER_RADIUS ) DestroySecondary( i, &SecBulls[i].Pos );
		}
	}

	Ship = INDEX_NONE;
	Enemy = INDEX_NONE;
	Secondary = INDEX_NONE;

	switch( SecBulls[i].OwnerType )
	{
	case OWNER_SHIP:
		Ship = TargetClosestShip( &SecBulls[i].Pos, &SecBulls[i].DirVector, SecBulls[i].GroupImIn,
								  SecBulls[i].OwnerType, SecBulls[i].Owner, SecBulls[i].ViewCone,
								  &ClosestCos );
		Enemy = TargetClosestEnemy( &SecBulls[i].Pos, &SecBulls[i].DirVector, SecBulls[i].GroupImIn,
									SecBulls[i].ViewCone, &ClosestCos );
		if( Enemy != INDEX_NONE ) Ship = INDEX_NONE;
		Secondary = TargetClosestSecondary( &SecBulls[i].Pos, &SecBulls[i].DirVector, SecBulls[i].GroupImIn,
								  SecBulls[i].OwnerType, SecBulls[i].Owner, SecBulls[i].ViewCone,
								  &ClosestCos );
		if( Secondary != INDEX_NONE )
		{
			Ship = INDEX_NONE;
			Enemy = INDEX_NONE;
		}
		break;

	case OWNER_ENEMY:
		Ship = TargetClosestShip( &SecBulls[i].Pos, &SecBulls[i].DirVector, SecBulls[i].GroupImIn,
								  SecBulls[i].OwnerType, SecBulls[i].Owner, SecBulls[i].ViewCone,
								  &ClosestCos );
		Secondary = TargetClosestSecondary( &SecBulls[i].Pos, &SecBulls[i].DirVector, SecBulls[i].GroupImIn,
								  SecBulls[i].OwnerType, SecBulls[i].Owner, SecBulls[i].ViewCone,
								  &ClosestCos );
		if( Secondary != INDEX_NONE )
		{
			Ship = INDEX_NONE;
		}
		break;

	case OWNER_NOBODY:
		Ship = TargetClosestShip( &SecBulls[i].Pos, &SecBulls[i].DirVector, SecBulls[i].GroupImIn,
								  SecBulls[i].OwnerType, SecBulls[i].Owner, SecBulls[i].ViewCone,
								  &ClosestCos );
		Secondary = TargetClosestSecondary( &SecBulls[i].Pos, &SecBulls[i].DirVector, SecBulls[i].GroupImIn,
								  SecBulls[i].OwnerType, SecBulls[i].Owner, SecBulls[i].ViewCone,
								  &ClosestCos );
		if( Secondary != INDEX_NONE )
		{
			Ship = INDEX_NONE;
		}
		break;

	default:
		break;
	}

	if( Ship != INDEX_NONE )
	{
		DirVector.x = ( Ships[ Ship ].Object.Pos.x - SecBulls[ i ].Pos.x );
		DirVector.y = ( Ships[ Ship ].Object.Pos.y - SecBulls[ i ].Pos.y );
		DirVector.z = ( Ships[ Ship ].Object.Pos.z - SecBulls[ i ].Pos.z );
	}
	else
	{
		if( Enemy != INDEX_NONE )
		{
			DirVector.x = ( Enemies[ Enemy ].Object.Pos.x - SecBulls[ i ].Pos.x );
			DirVector.y = ( Enemies[ Enemy ].Object.Pos.y - SecBulls[ i ].Pos.y );
			DirVector.z = ( Enemies[ Enemy ].Object.Pos.z - SecBulls[ i ].Pos.z );
		}
		else
		{
			if( Secondary != INDEX_NONE )
			{
				DirVector.x = ( SecBulls[ Secondary ].Pos.x - SecBulls[ i ].Pos.x );
				DirVector.y = ( SecBulls[ Secondary ].Pos.y - SecBulls[ i ].Pos.y );
				DirVector.z = ( SecBulls[ Secondary ].Pos.z - SecBulls[ i ].Pos.z );
			}
		}
	}

	if( ( Ship != INDEX_NONE ) || ( Enemy != INDEX_NONE ) || ( Secondary != INDEX_NONE ) )
	{
		NormaliseVector( &DirVector );

		Cos = DotProduct( &DirVector, &SecBulls[ i ].DirVector );

		qlerp.end.From2Vectors(&Forward, &DirVector);

		qlerp.start	= SecBulls[ i ].DirQuat;				/* Current Quaternion */
		qlerp.crnt	= &SecBulls[ i ].DirQuat;				/* Address to store new Quaternion */
		qlerp.dir	= qlerp.start.Dot(&qlerp.end);

		if( Cos < -1.0F ) Cos = -1.0F;
		else if ( Cos > 1.0F ) Cos = 1.0F;
		/* @vfp-exempt R6 — inverse trig has no LUT form (fast trig is sin/cos only); LUT-izing is new numeric work needing a fidelity capture. measured n/a. Verified 2026-10-25. */
		Angle = (float) acosf( Cos );
		if( Angle ) qlerp.time = ( ( D2R( SecBulls[ i ].TurnSpeed ) * framelag ) / Angle );
		else qlerp.time = 1.0F;
		if( qlerp.time > 1.0F ) qlerp.time = 1.0F;

		qlerp.Step();
		SecBulls[ i ].DirQuat.ToMatrix(&SecBulls[ i ].Mat);
		ApplyMatrix( &SecBulls[ i ].Mat, &Forward, &SecBulls[ i ].DirVector );
		ApplyMatrix( &SecBulls[ i ].Mat, &SlideUp, &SecBulls[ i ].UpVector );

		if( R2D( Angle ) < 1.0F )
		{
			if( ( ( ( SecBulls[i].OwnerType == OWNER_SHIP ) && ( SecBulls[ i ].Owner == WhoIAm ) ) ) ||
				( ( ( SecBulls[i].OwnerType != OWNER_SHIP ) && IsHost ) ) )
			{
				BulletID = GetSecondaryBulletID( SecBulls[i].OwnerType, SecBulls[i].Owner );

				if( SecBulls[i].LifeCount > 60.0F )
				{
					DropPos.x = ( SecBulls[i].UpVector.x * ( -128.0F * GLOBAL_SCALE ) );
					DropPos.y = ( SecBulls[i].UpVector.y * ( -128.0F * GLOBAL_SCALE ) );
					DropPos.z = ( SecBulls[i].UpVector.z * ( -128.0F * GLOBAL_SCALE ) );
					DropVector.x = 0.0F;
					DropVector.y = 0.0F;
					DropVector.z = 0.0F;
					InitOneSecBull( SecBulls[i].OwnerType, SecBulls[i].Owner, BulletID,
									SecBulls[i].GroupImIn, &SecBulls[i].Pos, &DropPos,
									&SecBulls[i].DirVector, &SecBulls[i].UpVector, &DropVector, PINEMISSILE, true );
					SecBulls[i].LifeCount = 0.0F;
				}
			}
		}
	}
	return true;
}

/* QUANTUMMINE -- false: ProcessMines returns false */
[[gnu::always_inline]] static inline bool MineQuantum( u_int16_t & i, VECTOR & FrameLag_Rot, QUAT & TempQuat, int16_t & Val, float & Height, u_int16_t & Enemy, u_int16_t & Owner, float & Radius )
{
	FrameLag_Rot.x = 0.0F;
	FrameLag_Rot.y = ( 2.0F * framelag );
	FrameLag_Rot.z = 0.0F;
	TempQuat.MakeEuler(FrameLag_Rot.x, FrameLag_Rot.y, FrameLag_Rot.z);
	SecBulls[ i ].DirQuat.Multiply(&TempQuat, &SecBulls[ i ].DirQuat);
	SecBulls[ i ].DirQuat.ToMatrix(&SecBulls[ i ].Mat);				// Create Dir Matrix

	Val = (int16_t) ( SecBulls[i].LifeCount * 2.5F );
	Val %= 360;
	Height = (float) ( COSD( Val ) * ( 75.0F * GLOBAL_SCALE ) );
	SecBulls[i].Pos.x = SecBulls[i].StartPos.x + ( SecBulls[i].UpVector.x * Height );
	SecBulls[i].Pos.y = SecBulls[i].StartPos.y + ( SecBulls[i].UpVector.y * Height );
	SecBulls[i].Pos.z = SecBulls[i].StartPos.z + ( SecBulls[i].UpVector.z * Height );

	if( SecBulls[i].LifeCount >= 150.0F ) Owner = INDEX_NONE;
	else Owner = SecBulls[i].Owner;

	if( CheckProximityToShips( &SecBulls[i].Pos, SecBulls[i].GroupImIn, MINE_TRIGGER_RADIUS,
							   SecBulls[i].OwnerType, Owner ) )
	{
		DestroySecondary( i, &SecBulls[i].Pos );
		return( false );
	}
	else
	{
		Radius = MaxColDistance;
		Enemy = GetClosestEnemy( &SecBulls[i].Pos, SecBulls[i].GroupImIn, &Radius, SecBulls[i].OwnerType, Owner );

		if( Enemy != INDEX_NONE )
		{
			if( Radius < ( ( EnemyTypes[ Enemies[ Enemy ].Type ].Radius * 2.0F ) + MINE_TRIGGER_RADIUS ) )
			{
				if( !( Enemies[ Enemy ].AIFlags & AI_MINEISCLOSE ) ||
					( ( Enemies[ Enemy ].AIFlags & AI_MINEISCLOSE ) && ( Radius <= Enemies[ Enemy ].MineDistance ) ) )
				{
					Enemies[ Enemy ].MinePos = SecBulls[i].Pos;
					Enemies[ Enemy ].MineDistance = Radius;
					Enemies[ Enemy ].AIFlags |= AI_MINEISCLOSE;
					Enemies[ Enemy ].MineNum = i;
				}
			}
			if( Radius < MINE_TRIGGER_RADIUS ) DestroySecondary( i, &SecBulls[i].Pos );
		}
	}
	return true;
}

/* SPIDERMINE -- false: ProcessMines returns false */
[[gnu::always_inline]] static inline bool MineSpider( u_int16_t & i, VECTOR & FrameLag_Rot, QUAT & TempQuat, u_int16_t & Enemy, u_int16_t & Owner, float & Radius )
{
	FrameLag_Rot.x = 0.0F;
	FrameLag_Rot.y = ( 2.0F * framelag );
	FrameLag_Rot.z = 0.0F;
	TempQuat.MakeEuler(FrameLag_Rot.x, FrameLag_Rot.y, FrameLag_Rot.z);
	SecBulls[ i ].DirQuat.Multiply(&TempQuat, &SecBulls[ i ].DirQuat);
	SecBulls[ i ].DirQuat.ToMatrix(&SecBulls[ i ].Mat);				// Create Dir Matrix

	if( SecBulls[i].LifeCount >= 150.0F ) Owner = INDEX_NONE;
	else Owner = SecBulls[i].Owner;

	if( CheckProximityToShips( &SecBulls[i].Pos, SecBulls[i].GroupImIn, MINE_TRIGGER_RADIUS,
							   SecBulls[i].OwnerType, Owner ) )
	{
		DestroySecondary( i, &SecBulls[i].Pos );
		return( false );
	}
	else
	{
		Radius = MaxColDistance;
		Enemy = GetClosestEnemy( &SecBulls[i].Pos, SecBulls[i].GroupImIn, &Radius, SecBulls[i].OwnerType, Owner );

		if( Enemy != INDEX_NONE )
		{
			if( Radius < ( ( EnemyTypes[ Enemies[ Enemy ].Type ].Radius * 2.0F ) + MINE_TRIGGER_RADIUS ) )
			{
				if( !( Enemies[ Enemy ].AIFlags & AI_MINEISCLOSE ) ||
					( ( Enemies[ Enemy ].AIFlags & AI_MINEISCLOSE ) && ( Radius <= Enemies[ Enemy ].MineDistance ) ) )
				{
					Enemies[ Enemy ].MinePos = SecBulls[i].Pos;
					Enemies[ Enemy ].MineDistance = Radius;
					Enemies[ Enemy ].AIFlags |= AI_MINEISCLOSE;
					Enemies[ Enemy ].MineNum = i;
				}
			}
			if( Radius < MINE_TRIGGER_RADIUS ) DestroySecondary( i, &SecBulls[i].Pos );
		}
	}
	return true;
}

bool ProcessMines( u_int16_t i )
{
	float		Cos;
	float		Angle;
	VECTOR		DirVector;
	QUATLERP	qlerp;
	VECTOR		DropVector;
	VECTOR		DropPos;
	VECTOR		FrameLag_Rot;
	QUAT		TempQuat;
	int16_t		Val;
	float		Height;
	float		ClosestCos = -1.0F;
	u_int16_t		Ship, Enemy, Secondary;
	u_int16_t		Owner;
	float		Radius;
	u_int16_t		BulletID;

	if( SecBulls[i].FramelagAddition != 0.0F )
	{
		SecBulls[i].FramelagAddition = 0.0F;
	}

	if( SecBulls[i].LifeSpan )
	{
		if( SecBulls[i].LifeCount > SecBulls[i].LifeSpan )
		{
			DestroySecondary( i, &SecBulls[i].Pos );
			return( false );
		}
	}

	switch( SecBulls[ i ].Type )
	{
		/*===================================================================
				PURGE MINE, proximity detonation
		===================================================================*/
	case PURGEMINE:
		if( !MinePurge( i, FrameLag_Rot, TempQuat, Val, Height, Enemy, Owner, Radius ) )
			return false;
		break;

		/*===================================================================
				PINE MINE, Aim at nearest target and fire 1 missile per sec
		===================================================================*/
	case PINEMINE:
		if( !MinePine( i, Cos, Angle, DirVector, qlerp, DropVector, DropPos, ClosestCos, Ship, Enemy, Secondary, Owner, Radius, BulletID ) )
			return false;
		break;

		/*===================================================================
				QUANTUM MINE, proximity detonation
		===================================================================*/
	case QUANTUMMINE:
		if( !MineQuantum( i, FrameLag_Rot, TempQuat, Val, Height, Enemy, Owner, Radius ) )
			return false;
		break;

		/*===================================================================
				SPIDER MINE, proximity detonation, Moving
		===================================================================*/
	case SPIDERMINE:
		if( !MineSpider( i, FrameLag_Rot, TempQuat, Enemy, Owner, Radius ) )
			return false;
		break;
	}
	return( true );
}

/*===================================================================
	Procedure	:	Process All Missiles
	Input		:	u_int16_t		Secondary Weapon Bullet Index
	Output		:	bool		NotDestroyed/Destroyed?  ( true/false )
===================================================================*/
/* a missile hits a secondary weapon. True: the missile is gone (ProcessMissiles returns false). */
[[gnu::always_inline]] static inline bool MissileHitSecondary( u_int16_t & i, u_int16_t *& NextMissile, VECTOR & TempVector, u_int16_t & HitSecondary, VECTOR & MInt_Point, VECTOR & NewDir, u_int16_t & TempGroup )
{
	if( HitSecondary != INDEX_NONE )							/* Hit Secondary? */
	{
		SecBulls[ HitSecondary ].Shield -= SecBulls[i].Damage;
		if( SecBulls[ HitSecondary ].Shield < 0.0F ) SecBulls[ HitSecondary ].Shield = 0.0F;

		if( SecBulls[ HitSecondary ].Shield == 0.0F )
		{
			if( *NextMissile == HitSecondary )
			{
				*NextMissile = SecBulls[ HitSecondary ].Prev;
			}

			switch( SecBulls[ HitSecondary ].Weapon )
			{
			case ENEMYSPIRALMISSILE:
			case ENEMYHOMINGMISSILE:
			case ENEMYBLUEHOMINGMISSILE:
			case GRAVGONMISSILE:
			case MUGMISSILE:
			case MULTIPLEMISSILE:
			case SOLARISMISSILE:
			case ENEMYTENTACLE:
			case SCATTERMISSILE:
			default:
				MissileShockWave( (VECTOR *) &MInt_Point, MISSILE_SHOCKWAVE, SecBulls[ HitSecondary ].Owner,
								( SecBulls[ HitSecondary ].Damage / 2.5F ), SecBulls[ HitSecondary ].GroupImIn,
								SecBulls[ HitSecondary ].Weapon );
				DestroySecondary( HitSecondary, (VECTOR *) &MInt_Point );
				break;

			case ENEMYFIREBALL:
				DestroySecondary( HitSecondary, (VECTOR *) &MInt_Point );
				break;

			case ENEMYDEPTHCHARGE:
				DestroySecondary( HitSecondary, (VECTOR *) &MInt_Point );
				break;

			case THIEFMISSILE:
				DestroySecondary( HitSecondary, (VECTOR *) &MInt_Point );
				break;

			case PINEMISSILE:
				DestroySecondary( HitSecondary, (VECTOR *) &MInt_Point );
				break;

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
					NewDir.x = ( MInt_Point.x - SecBulls[ HitSecondary ].Pos.x );
					NewDir.y = ( MInt_Point.y - SecBulls[ HitSecondary ].Pos.y );
					NewDir.z = ( MInt_Point.z - SecBulls[ HitSecondary ].Pos.z );
					TempGroup = MoveGroup( &Mloadheader, &SecBulls[ HitSecondary ].Pos, SecBulls[ HitSecondary ].GroupImIn, &NewDir );
					CreateTitanStarShrapnel( HitSecondary, (VECTOR *) &MInt_Point, &SecBulls[ HitSecondary ].DirVector, TempGroup );
				}
				DestroySecondary( HitSecondary, (VECTOR *) &MInt_Point );
				break;

			case PURGEMINE:
			case PINEMINE:
			case QUANTUMMINE:
			case SPIDERMINE:
				DestroySecondary( HitSecondary, (VECTOR *) &MInt_Point );
				break;
			}
		}

		switch( SecBulls[ i ].Weapon )
		{
		case ENEMYSPIRALMISSILE:
		case ENEMYHOMINGMISSILE:
		case ENEMYBLUEHOMINGMISSILE:
		case GRAVGONMISSILE:
		case MUGMISSILE:
		case MULTIPLEMISSILE:
		case SOLARISMISSILE:
		case ENEMYTENTACLE:
		case SCATTERMISSILE:
		default:
			MissileShockWave( (VECTOR *) &MInt_Point, MISSILE_SHOCKWAVE, SecBulls[i].Owner, ( SecBulls[i].Damage / 2.5F ), SecBulls[i].GroupImIn, SecBulls[i].Weapon );
			DestroySecondary( i, (VECTOR *) &MInt_Point );
			break;

		case ENEMYFIREBALL:
			DestroySecondary( i, (VECTOR *) &MInt_Point );
			break;

		case ENEMYDEPTHCHARGE:
			DestroySecondary( i, (VECTOR *) &MInt_Point );
			break;

		case THIEFMISSILE:
			DestroySecondary( i, (VECTOR *) &MInt_Point );
			break;

		case PURGEMINE:
		case PINEMINE:
		case QUANTUMMINE:
		case SPIDERMINE:
		case PINEMISSILE:
		case TITANSTARSHRAPNEL:
			DestroySecondary( i, (VECTOR *) &MInt_Point );
			break;

		case TITANSTARMISSILE:
			TempVector.x = 0.0F;
			TempVector.y = 1.0F;
			TempVector.z = 0.0F;
			CreateExplosionDonut( &SecBulls[ i ].Pos, (VECTOR *) &TempVector, SecBulls[ i ].GroupImIn );
			if( ( ( SecBulls[i].OwnerType == OWNER_SHIP ) && ( SecBulls[i].Owner == WhoIAm ) ) ||
				( ( SecBulls[i].OwnerType == OWNER_ENEMY ) && ( IsHost ) ) ||
				( ( SecBulls[i].OwnerType == OWNER_NOBODY ) && ( IsHost ) ) )
			{
				NewDir.x = ( MInt_Point.x - SecBulls[i].Pos.x );
				NewDir.y = ( MInt_Point.y - SecBulls[i].Pos.y );
				NewDir.z = ( MInt_Point.z - SecBulls[i].Pos.z );
				TempGroup = MoveGroup( &Mloadheader, &SecBulls[i].Pos, SecBulls[i].GroupImIn, &NewDir );
				CreateTitanStarShrapnel( i, (VECTOR *) &MInt_Point, &SecBulls[ i ].DirVector, TempGroup );
			}
			DestroySecondary( i, (VECTOR *) &MInt_Point );
			break;
		}
		return true;
	}
	return false;
}

/* a missile hits a ship. True: the missile is gone (ProcessMissiles returns false). */
[[gnu::always_inline]] static inline bool MissileHitShip( u_int16_t & i, VECTOR & TempVector, u_int16_t & HitTarget, VECTOR & Int_Point, VECTOR & Recoil, VECTOR & NewDir, float & Damage, u_int16_t & TempGroup )
{
	if( HitTarget != INDEX_NONE )												/* Hit Target? */
	{
		PlayPannedSfx( SFX_ShipHit, Ships[ HitTarget ].Object.Group , &Int_Point, 0.0F );

		switch( ColPerspective )
		{
		case COLPERS_Forsaken:
			if( ( ( SecBulls[i].OwnerType == OWNER_SHIP ) && ( WhoIAm == SecBulls[i].Owner ) ) || ( SecBulls[i].OwnerType != OWNER_SHIP ) )
			{
				Damage = SecBulls[i].Damage;

				Recoil.x = ( SecBulls[i].DirVector.x * ( Damage / 10.0F ) );
				Recoil.y = ( SecBulls[i].DirVector.y * ( Damage / 10.0F ) );
				Recoil.z = ( SecBulls[i].DirVector.z * ( Damage / 10.0F ) );

				if( SecBulls[i].OwnerType == OWNER_ENEMY ) Damage *= NmeDamageModifier;

				if( HitTarget == WhoIAm )
				{
					HitMe( SecBulls[i].OwnerType, SecBulls[i].Owner, Damage, WEPTYPE_Secondary, SecBulls[i].Weapon );
					ForceExternalOneOff( WhoIAm, &Recoil );
				}
				else
				{
					IHitYou( (BYTE) HitTarget, Damage, &Recoil, &Int_Point, &SecBulls[i].DirVector, D2R( ( Damage / 10.0F ) ), WEPTYPE_Secondary, SecBulls[i].Weapon, ONEOFF_RECOIL );
				}
			}
			break;

		case COLPERS_Descent:
			if( HitTarget == WhoIAm )
			{
				Damage = SecBulls[i].Damage;

				Recoil.x = ( SecBulls[i].DirVector.x * ( Damage / 10.0F ) );
				Recoil.y = ( SecBulls[i].DirVector.y * ( Damage / 10.0F ) );
				Recoil.z = ( SecBulls[i].DirVector.z * ( Damage / 10.0F ) );

				if( SecBulls[i].OwnerType == OWNER_ENEMY ) Damage *= NmeDamageModifier;

				HitMe( SecBulls[i].OwnerType, SecBulls[i].Owner, Damage, WEPTYPE_Secondary, SecBulls[i].Weapon );
				ForceExternalOneOff( WhoIAm, &Recoil );
			}
			break;
		}

		if( ( ( WhoIAm != HitTarget ) || ( Current_Camera_View != WhoIAm ) ) )
		{
			if( Ships[ HitTarget ].Object.Shield )
			{
				switch( SecBulls[ i ].Weapon )
				{
				case THIEFMISSILE:
					CreateShieldEffect( (VECTOR *) &Ships[HitTarget].Object.Pos, &Int_Point, HitTarget, 2, 255, 192, 0 );
					break;

				case ENEMYSPIRALMISSILE:
				case ENEMYHOMINGMISSILE:
				case ENEMYBLUEHOMINGMISSILE:
				case ENEMYFIREBALL:
				case ENEMYDEPTHCHARGE:
				case MUGMISSILE:
				case SOLARISMISSILE:
				case ENEMYTENTACLE:
				case SCATTERMISSILE:
				case GRAVGONMISSILE:
				case TITANSTARMISSILE:
				case PINEMISSILE:
				case TITANSTARSHRAPNEL:
					CreateShieldEffect( (VECTOR *) &Ships[HitTarget].Object.Pos, &Int_Point, HitTarget, 5, 255, 255, 255 );
					break;
				case MULTIPLEMISSILE:
					CreateShieldEffect( (VECTOR *) &Ships[HitTarget].Object.Pos, &Int_Point, HitTarget, 1, 255, 255, 255 );
					break;
				}
			}
			else
			{
				switch( SecBulls[ i ].Weapon )
				{
				case ENEMYSPIRALMISSILE:
				case ENEMYHOMINGMISSILE:
				case ENEMYBLUEHOMINGMISSILE:
				case ENEMYFIREBALL:
				case ENEMYDEPTHCHARGE:
				case MUGMISSILE:
				case SOLARISMISSILE:
				case THIEFMISSILE:
				case ENEMYTENTACLE:
				case SCATTERMISSILE:
				case GRAVGONMISSILE:
				case TITANSTARMISSILE:
				case PINEMISSILE:
				case MULTIPLEMISSILE:
				case TITANSTARSHRAPNEL:
					TempVector.x = ( Int_Point.x - Ships[ HitTarget ].Object.Pos.x );
					TempVector.y = ( Int_Point.y - Ships[ HitTarget ].Object.Pos.y );
					TempVector.z = ( Int_Point.z - Ships[ HitTarget ].Object.Pos.z );
					NormaliseVector( &TempVector );
					CreateColSparks( &Int_Point, &TempVector, Ships[ HitTarget ].Object.Group );
					break;
				}
			}
		}

		switch( SecBulls[ i ].Weapon )
		{
		case ENEMYSPIRALMISSILE:
		case ENEMYHOMINGMISSILE:
		case ENEMYBLUEHOMINGMISSILE:
		case ENEMYFIREBALL:
		case ENEMYDEPTHCHARGE:
		case MUGMISSILE:
		case SOLARISMISSILE:
		case GRAVGONMISSILE:
		case MULTIPLEMISSILE:
		case PINEMISSILE:
		case TITANSTARSHRAPNEL:
		default:
			DestroySecondary( i, &Int_Point );
			return true;
			break;

		case TITANSTARMISSILE:
			if( ( ( SecBulls[i].OwnerType == OWNER_SHIP ) && ( SecBulls[i].Owner == WhoIAm ) ) ||
				( ( SecBulls[i].OwnerType == OWNER_ENEMY ) && ( IsHost ) ) ||
				( ( SecBulls[i].OwnerType == OWNER_NOBODY ) && ( IsHost ) ) )
			{
				NewDir.x = ( Int_Point.x - SecBulls[ i ].Pos.x );
				NewDir.y = ( Int_Point.y - SecBulls[ i ].Pos.y );
				NewDir.z = ( Int_Point.z - SecBulls[ i ].Pos.z );
				TempGroup = MoveGroup( &Mloadheader, &SecBulls[ i ].Pos, SecBulls[ i ].GroupImIn, &NewDir );
				TempVector.x = ( Int_Point.x - Ships[ HitTarget ].Object.Pos.x );
				TempVector.y = ( Int_Point.y - Ships[ HitTarget ].Object.Pos.y );
				TempVector.z = ( Int_Point.z - Ships[ HitTarget ].Object.Pos.z );
				NormaliseVector( &TempVector );
				CreateTitanStarShrapnel( i, &Int_Point, &TempVector, TempGroup );
			}
			DestroySecondary( i, &Int_Point );
			return true;
			break;

		case THIEFMISSILE:
			DestroySecondary( i, &Int_Point );
			return true;
			break;

		case ENEMYTENTACLE:
			SecBulls[ i ].State = MIS_RETRACTTENTACLE;
			SecBulls[ i ].RetractPos = 0.0F;
			break;

		case SCATTERMISSILE:
#ifdef EDITION_REMASTER
			/* An enemy's scatter missile (Boss_Ramqan's right cannon)
			 * knocks the local ship's weapons out, as Forsaken Remastered
			 * does: the Scatter particle's object impact carries
			 * WeaponDamage params[6] = 1, on which EVENT_WeaponDamage
			 * (0x006fa6b0) calls the hit object's OnScatter
			 * (kexPuppet::OnScatter 0x0072a010 -> ScatterItems, at most
			 * KEX_SCATTER_ITEMS items: scatter_items_kex). The 1998 engine
			 * has no enemy that fires one; the ship-owned path below would
			 * read Ships[] with an enemy index. */
			if( SecBulls[ i ].OwnerType == OWNER_ENEMY )
			{
				if( ( HitTarget == WhoIAm ) && !CheatFlags.GodMode )
				{
					TempVector.x = ( Enemies[ SecBulls[ i ].Owner ].Object.Pos.x - Ships[ WhoIAm ].Object.Pos.x );
					TempVector.y = ( Enemies[ SecBulls[ i ].Owner ].Object.Pos.y - Ships[ WhoIAm ].Object.Pos.y );
					TempVector.z = ( Enemies[ SecBulls[ i ].Owner ].Object.Pos.z - Ships[ WhoIAm ].Object.Pos.z );
					NormaliseVector( &TempVector );
					Secondaries.scatter_items_kex( &TempVector, KEX_SCATTER_ITEMS );
					PlayPannedSfx( SFX_Scattered, Ships[ HitTarget ].Object.Group , &Ships[ HitTarget ].Object.Pos, 0.0F );
				}
				DestroySecondary( i, &Int_Point );
				return true;
			}
#endif
			switch( ColPerspective )
			{
			case COLPERS_Forsaken:
				break;

			case COLPERS_Descent:
				if( HitTarget == WhoIAm )
				{
					if( !CheatFlags.GodMode )
					{
						TempVector.x = ( Ships[ SecBulls[ i ].Owner ].Object.Pos.x - Ships[ WhoIAm ].Object.Pos.x );
						TempVector.y = ( Ships[ SecBulls[ i ].Owner ].Object.Pos.y - Ships[ WhoIAm ].Object.Pos.y );
						TempVector.z = ( Ships[ SecBulls[ i ].Owner ].Object.Pos.z - Ships[ WhoIAm ].Object.Pos.z );
						NormaliseVector( &TempVector );
						ScatterWeapons( &TempVector, MAXSCATTERED );
						PlayPannedSfx( SFX_Scattered, Ships[ HitTarget ].Object.Group , &Ships[ HitTarget ].Object.Pos, 0.0F );
					}
				}
				break;
			}
			DestroySecondary( i, &Int_Point );
			return true;
			break;
		}
	}
	return false;
}

/* a missile hits the background or a background object. True: the missile is gone (ProcessMissiles returns false). */
[[gnu::always_inline]] static inline bool MissileHitWall( u_int16_t & i, VECTOR & NewPos, VECTOR & DirVector, VECTOR & TempVector, u_int16_t & HitWall, VECTOR & NewDir, u_int16_t & TempGroup )
{
	if( HitWall != INDEX_NONE )
	{
		switch( SecBulls[ i ].Weapon )
		{
		case ENEMYSPIRALMISSILE:
		case ENEMYHOMINGMISSILE:
		case ENEMYBLUEHOMINGMISSILE:
		case GRAVGONMISSILE:
		case MUGMISSILE:
		case MULTIPLEMISSILE:
		case SOLARISMISSILE:
		case SCATTERMISSILE:
		default:
			MissileShockWave( (VECTOR *) &SecBulls[i].ColPoint, MISSILE_SHOCKWAVE, SecBulls[i].Owner, ( SecBulls[i].Damage / 2.5F ), SecBulls[i].GroupImIn, SecBulls[i].Weapon );
			DestroySecondary( i, (VECTOR *) &SecBulls[i].ColPoint );
			return true;
			break;

		case ENEMYTENTACLE:
			SecBulls[ i ].State = MIS_RETRACTTENTACLE;
			SecBulls[ i ].RetractPos = 0.0F;

			CreateShockwave( SecBulls[i].OwnerType, SecBulls[i].Owner, &SecBulls[i].Pos, SecBulls[i].GroupImIn, TENTACLE_SHOCKWAVE, SecBulls[i].Weapon );
			break;

		case ENEMYFIREBALL:
			if( SecBulls[i].NumBounces )
			{
				SecBulls[i].NumBounces--;
				DirVector.x = ( SecBulls[i].ColPoint.x - SecBulls[i].Pos.x );
				DirVector.y = ( SecBulls[i].ColPoint.y - SecBulls[i].Pos.y );
				DirVector.z = ( SecBulls[i].ColPoint.z - SecBulls[i].Pos.z );
				NewPos.x = SecBulls[i].ColPoint.x;
				NewPos.y = SecBulls[i].ColPoint.y;
				NewPos.z = SecBulls[i].ColPoint.z;
				TempVector = SecBulls[i].DirVector;
				ReflectVector( &TempVector, &SecBulls[i].ColPointNormal, &SecBulls[i].DirVector );
				SecBulls[i].ColFlag = 0;
			}
			else
			{
				DestroySecondary( i, (VECTOR *) &SecBulls[i].ColPoint );
			}
			return true;
			break;

		case ENEMYDEPTHCHARGE:
			DestroySecondary( i, (VECTOR *) &SecBulls[i].ColPoint );
			return true;
			break;

		case THIEFMISSILE:
			DestroySecondary( i, (VECTOR *) &SecBulls[i].ColPoint );
			return true;
			break;

		case PINEMISSILE:
			DestroySecondary( i, (VECTOR *) &SecBulls[i].ColPoint );
			return true;
			break;

		case TITANSTARSHRAPNEL:
			if( SecBulls[i].LifeCount < 15.0F )
			{
				DirVector.x = ( SecBulls[i].ColPoint.x - SecBulls[i].Pos.x );
				DirVector.y = ( SecBulls[i].ColPoint.y - SecBulls[i].Pos.y );
				DirVector.z = ( SecBulls[i].ColPoint.z - SecBulls[i].Pos.z );
				NewPos.x = SecBulls[i].ColPoint.x;
				NewPos.y = SecBulls[i].ColPoint.y;
				NewPos.z = SecBulls[i].ColPoint.z;
				TempVector = SecBulls[i].DirVector;
				ReflectVector( &TempVector, &SecBulls[i].ColPointNormal, &SecBulls[i].DirVector );
				SecBulls[i].ColFlag = 0;
			}
			else
			{
				DestroySecondary( i, (VECTOR *) &SecBulls[i].ColPoint );
				return true;
			}
			break;

		case TITANSTARMISSILE:
			TempVector = SecBulls[i].DirVector;
			ReflectVector( &TempVector, &SecBulls[i].ColPointNormal, &TempVector );

			CreateExplosionDonut( &SecBulls[ i ].Pos, (VECTOR *) &SecBulls[ i ].ColPointNormal, SecBulls[ i ].GroupImIn );
			if( ( ( SecBulls[i].OwnerType == OWNER_SHIP )
					&& ( SecBulls[i].Owner == WhoIAm )
				) ||
				( ( SecBulls[i].OwnerType == OWNER_ENEMY ) && ( IsHost ) ) ||
				( ( SecBulls[i].OwnerType == OWNER_NOBODY ) && ( IsHost ) ) )
			{
				NewDir.x = ( SecBulls[ i ].ColPoint.x - SecBulls[ i ].Pos.x );
				NewDir.y = ( SecBulls[ i ].ColPoint.y - SecBulls[ i ].Pos.y );
				NewDir.z = ( SecBulls[ i ].ColPoint.z - SecBulls[ i ].Pos.z );
				TempGroup = MoveGroup( &Mloadheader, &SecBulls[ i ].Pos, SecBulls[ i ].GroupImIn, &NewDir );
				CreateTitanStarShrapnel( i, (VECTOR *) &SecBulls[ i ].ColPoint, (VECTOR *) &TempVector, TempGroup );
			}
			DestroySecondary( i, (VECTOR *) &SecBulls[i].ColPoint );
			return true;
			break;
		}
	}
	return false;
}

/* a missile hits an enemy. True: the missile is gone (ProcessMissiles returns false). */
[[gnu::always_inline]] static inline bool MissileHitEnemy( u_int16_t & i, VECTOR & TempVector, float & Speed, ENEMY		*& HitEnemy, VECTOR & EInt_Point, VECTOR & NewDir, float & LifeCount, u_int16_t & TempGroup )
{
	if( HitEnemy != nullptr )
	{
		TempVector.x = ( EInt_Point.x - HitEnemy->Object.Pos.x );
		TempVector.y = ( EInt_Point.y - HitEnemy->Object.Pos.y );
		TempVector.z = ( EInt_Point.z - HitEnemy->Object.Pos.z );
		NormaliseVector( &TempVector );

		ReflectVector( &SecBulls[i].DirVector, (NORMAL *) &TempVector, &NewDir );

		if( !( HitEnemy->Object.Flags & SHIP_Invul ) )
		{
			if( DamageEnemy( HitEnemy , -SecBulls[i].Damage , &EInt_Point , &SecBulls[i].DirVector , SecBulls[ i ].Speed , SecBulls[ i ].Owner , SecBulls[ i ].OwnerType ) )
			{
				CreateNewExplosion( &EInt_Point, &NewDir, SecBulls[i].GroupImIn );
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
				PlayPannedSfx( SFX_Ric, SecBulls[i].GroupImIn, (VECTOR *) &EInt_Point, 0.0F );
			}
		}

		switch( SecBulls[ i ].Weapon )
		{
		case ENEMYSPIRALMISSILE:
		case ENEMYHOMINGMISSILE:
		case ENEMYBLUEHOMINGMISSILE:
		case GRAVGONMISSILE:
		case MUGMISSILE:
		case MULTIPLEMISSILE:
		case SOLARISMISSILE:
		default:
			MissileShockWave( &EInt_Point, MISSILE_SHOCKWAVE, SecBulls[i].Owner, ( SecBulls[i].Damage / 2.5F ), SecBulls[i].GroupImIn, SecBulls[i].Weapon );
			DestroySecondary( i, &EInt_Point );
			return true;
			break;

		case ENEMYFIREBALL:
			DestroySecondary( i, &EInt_Point );
			return true;
			break;

		case ENEMYDEPTHCHARGE:
			DestroySecondary( i, &EInt_Point );
			return true;
			break;

		case ENEMYTENTACLE:
			SecBulls[ i ].State = MIS_RETRACTTENTACLE;
			SecBulls[ i ].RetractPos = 0.0F;
			break;

		case SCATTERMISSILE:
			if( HitEnemy->PickupHeld != INDEX_NONE )
			{
				if( !( HitEnemy->Object.Flags & SHIP_Scattered ) )
				{
					TempVector.x = Random_Jitter();
					TempVector.y = Random_Jitter();
					TempVector.z = Random_Jitter();
					NormaliseVector( &TempVector );
					if( MyGameStatus != STATUS_SinglePlayer ) LifeCount = (float) ( Random_Range( 600 ) + 600 );
					else LifeCount = -1.0F;
					Speed = ( (float) Random_Range( (u_int16_t) ( PICKUP_SPEED / 2.0F ) ) ) + ( PICKUP_SPEED / 2.0F );
					InitOnePickup( &HitEnemy->Object.Pos, HitEnemy->Object.Group, &TempVector, Speed, HitEnemy->PickupHeld, INDEX_NONE, ++Ships[WhoIAm].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
					if( IsHost ) DropPickupSend( &HitEnemy->Object.Pos, HitEnemy->Object.Group, &TempVector, 0.0F, HitEnemy->PickupHeld, ++Ships[WhoIAm].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
					if( HitEnemy->PickupHeld <= LASER ) HitEnemy->Object.Flags |= SHIP_Scattered;
					HitEnemy->PickupHeld = INDEX_NONE;
				}
			}
			else
			{
				TempVector.x = Random_Jitter();
				TempVector.y = Random_Jitter();
				TempVector.z = Random_Jitter();
				NormaliseVector( &TempVector );
				if( MyGameStatus != STATUS_SinglePlayer ) LifeCount = (float) ( Random_Range( 600 ) + 600 );
				else LifeCount = -1.0F;
				Speed = ( (float) Random_Range( (u_int16_t) ( PICKUP_SPEED / 2.0F ) ) ) + ( PICKUP_SPEED / 2.0F );
				InitOnePickup( &HitEnemy->Object.Pos, HitEnemy->Object.Group, &TempVector, Speed, PICKUP_Shield, INDEX_NONE, ++Ships[WhoIAm].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
				if( IsHost ) DropPickupSend( &HitEnemy->Object.Pos, HitEnemy->Object.Group, &TempVector, 0.0F, PICKUP_Shield, ++Ships[WhoIAm].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
			}
			MissileShockWave( &EInt_Point, MISSILE_SHOCKWAVE, SecBulls[i].Owner, ( SecBulls[i].Damage / 2.5F ), SecBulls[i].GroupImIn, SecBulls[i].Weapon );
			DestroySecondary( i, &EInt_Point );
			return true;
			break;

		case THIEFMISSILE:
			DestroySecondary( i, &EInt_Point );
			return true;
			break;

		case PINEMISSILE:
			DestroySecondary( i, &EInt_Point );
			return true;
			break;

		case TITANSTARSHRAPNEL:
			DestroySecondary( i, &EInt_Point );
			return true;
			break;

		case TITANSTARMISSILE:
			CreateExplosionDonut( &SecBulls[ i ].Pos, &TempVector, SecBulls[ i ].GroupImIn );
			if( ( ( SecBulls[i].OwnerType == OWNER_SHIP ) && ( SecBulls[i].Owner == WhoIAm ) ) ||
				( ( SecBulls[i].OwnerType == OWNER_ENEMY ) && ( IsHost ) ) ||
				( ( SecBulls[i].OwnerType == OWNER_NOBODY ) && ( IsHost ) ) )
			{
				NewDir.x = ( EInt_Point.x - SecBulls[ i ].Pos.x );
				NewDir.y = ( EInt_Point.y - SecBulls[ i ].Pos.y );
				NewDir.z = ( EInt_Point.z - SecBulls[ i ].Pos.z );
				TempGroup = MoveGroup( &Mloadheader, &SecBulls[ i ].Pos, SecBulls[ i ].GroupImIn, &NewDir );
				CreateTitanStarShrapnel( i, &EInt_Point, &NewDir, TempGroup );
			}
			DestroySecondary( i, &EInt_Point );
			return true;
			break;
		}
	}
	return false;
}

/* the smoke and flame trail of a missile in a visible group */
[[gnu::always_inline]] static inline void MissileTrails( u_int16_t & i, VECTOR & TempVector, float & Damage, float & NewFramelag )
{
	if( IsGroupVisible[ SecBulls[i].GroupImIn ] )
	{
		if( ( SecBulls[i].State != MIS_DROP ) &&
			( ( SecBulls[i].Speed != 0.0F ) || ( SecBulls[i].State == MIS_RETRACTTENTACLE ) ) )	/* No Smoke Trail when Dropping or Stationary */
		{
			if( !InWater( SecBulls[i].GroupImIn, &SecBulls[i].Pos, &Damage ) )
			{
				switch( SecBulls[i].Weapon )
				{
				case ENEMYTENTACLE:
					CreateTentacle( i );
					break;

				case SCATTERMISSILE:
					CreateScatterTrail( i );
					break;

				case ENEMYSPIRALMISSILE:
				case ENEMYHOMINGMISSILE:
				case ENEMYBLUEHOMINGMISSILE:
				case ENEMYFIREBALL:
				case ENEMYDEPTHCHARGE:
				case GRAVGONMISSILE:
				case SOLARISMISSILE:
				case THIEFMISSILE:
				case MUGMISSILE:
				case MULTIPLEMISSILE:
				case PINEMISSILE:
				case TITANSTARMISSILE:
				case TITANSTARSHRAPNEL:

					SecBulls[i].Time += NewFramelag; //framelag;
					if( SecBulls[i].Time >= SecBulls[i].Interval )
					{
						SecBulls[i].Time = FMOD( SecBulls[i].Time, SecBulls[i].Interval );

						switch( SecBulls[i].Weapon )
						{
						case GRAVGONMISSILE:
							CreateGravgonTrail( (VECTOR *) &SecBulls[i].Pos, (VECTOR *) &SecBulls[i].DirVector, SecBulls[i].GroupImIn );
							break;

						case SOLARISMISSILE:
							CreateSolarisTrail( (VECTOR *) &SecBulls[i].Pos, (VECTOR *) &SecBulls[i].DirVector, SecBulls[i].GroupImIn );
							break;

						case ENEMYTENTACLE:
						case SCATTERMISSILE:
						case ENEMYHOMINGMISSILE:
						case ENEMYBLUEHOMINGMISSILE:
							break;

						case THIEFMISSILE:
							CreateNewTrail( (VECTOR *) &SecBulls[i].Pos, (VECTOR *) &SecBulls[i].DirVector, SecBulls[i].GroupImIn );
							break;

						case ENEMYSPIRALMISSILE:
						case MUGMISSILE:
						case MULTIPLEMISSILE:
						case PINEMISSILE:
						case TITANSTARMISSILE:
							CreateTrail( (VECTOR *) &SecBulls[i].Pos, (VECTOR *) &SecBulls[i].DirVector, SecBulls[i].GroupImIn );
							break;

						case TITANSTARSHRAPNEL:
							CreateNewTrail( (VECTOR *) &SecBulls[i].Pos, (VECTOR *) &SecBulls[i].DirVector, SecBulls[i].GroupImIn );
							break;

						case ENEMYFIREBALL:
							CreateFireBall( &SecBulls[i].Pos, &SecBulls[i].DirVector, SecBulls[i].GroupImIn );
							break;

						case ENEMYDEPTHCHARGE:
							break;
						}
					}

					break;
				}
			}
			else
			{
				switch( SecBulls[i].Weapon )
				{
				case ENEMYTENTACLE:
					CreateTentacle( i );
					break;

				case SCATTERMISSILE:
					CreateScatterTrail( i );
					break;

				case ENEMYSPIRALMISSILE:
				case ENEMYHOMINGMISSILE:
				case ENEMYBLUEHOMINGMISSILE:
				case GRAVGONMISSILE:
				case SOLARISMISSILE:
				case THIEFMISSILE:
				case MUGMISSILE:
				case MULTIPLEMISSILE:
				case PINEMISSILE:
				case TITANSTARMISSILE:
				case TITANSTARSHRAPNEL:
				case ENEMYDEPTHCHARGE:

					SecBulls[i].Time += NewFramelag; //framelag;
					if( SecBulls[i].Time >= SecBulls[i].Interval )
					{
						SecBulls[i].Time = FMOD( SecBulls[i].Time, SecBulls[i].Interval );

						TempVector.x = ( SecBulls[i].Pos.x + ( -SecBulls[i].DirVector.x * ( 200.0F * GLOBAL_SCALE ) ) );
						TempVector.y = ( SecBulls[i].Pos.y + ( -SecBulls[i].DirVector.y * ( 200.0F * GLOBAL_SCALE ) ) );
						TempVector.z = ( SecBulls[i].Pos.z + ( -SecBulls[i].DirVector.z * ( 200.0F * GLOBAL_SCALE ) ) );

						switch( SecBulls[i].Weapon )
						{
						case GRAVGONMISSILE:
						case SOLARISMISSILE:
						case THIEFMISSILE:
						case ENEMYSPIRALMISSILE:
						case ENEMYHOMINGMISSILE:
						case ENEMYBLUEHOMINGMISSILE:
						case ENEMYDEPTHCHARGE:
						case MUGMISSILE:
						case MULTIPLEMISSILE:
						case PINEMISSILE:
						case TITANSTARMISSILE:
						case TITANSTARSHRAPNEL:
							CreateBubbleTrail( &TempVector, &SecBulls[i].DirVector, SecBulls[i].GroupImIn, 64, 64, 64 );
							break;
						}
					}
					break;

				case ENEMYFIREBALL:
					CreateSpotFXBurning( &SecBulls[i].Pos, &SecBulls[i].DirVector, SecBulls[i].GroupImIn );
					break;

				default:
					break;
				}
			}
		}
	}
}

/* MIS_DROP */
[[gnu::always_inline]] static inline void MissileDrop( u_int16_t & i, u_int16_t & Light, float & NewFramelag )
{
	if( SecBulls[ i ].DropCount == 0.0F )
	{
		SecBulls[ i ].State = MIS_ACCELERATE;						/* Start to accelerate */
		SecBulls[ i ].ColFlag = 0;

		Light = FindFreeXLight();									/* Generate Light */
		if( Light != INDEX_NONE )
		{
			XLights[ Light ].Pos = SecBulls[i].Pos;
			XLights[ Light ].Size = SecondaryWeaponAttribs[ SecBulls[i].Type ].lightsize;
			XLights[ Light ].SizeCount = 0.0F;
			XLights[ Light ].r = SecondaryWeaponAttribs[ SecBulls[i].Type ].r;
			XLights[ Light ].g = SecondaryWeaponAttribs[ SecBulls[i].Type ].g;
			XLights[ Light ].b = SecondaryWeaponAttribs[ SecBulls[i].Type ].b;
			XLights[ Light ].Group = SecBulls[i].GroupImIn;
		}
		SecBulls[i].light = Light;
	}
	else
	{
		SecBulls[ i ].DropCount -= NewFramelag; //framelag;
		if( SecBulls[ i ].DropCount < 0.0F )
		{
			SecBulls[ i ].FramelagAddition = (float) fabsf( SecBulls[i].DropCount );
			SecBulls[ i ].DropCount = 0.0F;
		}
	}
}

/* MIS_STRAIGHT */
[[gnu::always_inline]] static inline void MissileStraight( u_int16_t & i, float & ClosestCos, u_int16_t & Ship, u_int16_t & Enemy, u_int16_t & Secondary )
{
	if( SecBulls[ i ].MoveType == MISMOVE_HOMING )
	{
		ClosestCos = -1.0F;

		switch( SecBulls[i].OwnerType )
		{
		case OWNER_SHIP:
			Ship = TargetClosestShip( &SecBulls[i].Pos, &SecBulls[i].DirVector, SecBulls[i].GroupImIn,
									  SecBulls[i].OwnerType, SecBulls[i].Owner, SecBulls[i].ViewCone,
									  &ClosestCos );
			Enemy = TargetClosestEnemy( &SecBulls[i].Pos, &SecBulls[i].DirVector, SecBulls[i].GroupImIn,
										SecBulls[i].ViewCone, &ClosestCos );
			if( Enemy != INDEX_NONE ) Ship = INDEX_NONE;
			Secondary = TargetClosestSecondary( &SecBulls[i].Pos, &SecBulls[i].DirVector, SecBulls[i].GroupImIn,
									  SecBulls[i].OwnerType, SecBulls[i].Owner, SecBulls[i].ViewCone,
									  &ClosestCos );
			if( Secondary != INDEX_NONE )
			{
				Ship = INDEX_NONE;
				Enemy = INDEX_NONE;
			}
			if( Ship != INDEX_NONE )
			{
				if( !( SecBulls[ i ].Flags & SECFLAGS_NoIncoming ) )
					if( Ship == WhoIAm )
						if( AudioOpts.bSoundEnabled && BikeCompSpeechSlider.value )
							PlayPannedSfx( SFX_Incoming, Ships[ WhoIAm ].Object.Group , &Ships[ WhoIAm ].Object.Pos, 0.0F );

				SecBulls[ i ].State = MIS_HOMING;
				SecBulls[ i ].TargetType = OWNER_SHIP;
				SecBulls[ i ].Target = Ship;
			}
			else
			{
				if( Enemy != INDEX_NONE )
				{
					SecBulls[ i ].State = MIS_HOMING;
					SecBulls[ i ].TargetType = OWNER_ENEMY;
					SecBulls[ i ].Target = Enemy;
					Enemies[ Enemy ].AIFlags |= AI_TARGETED;
					Enemies[ Enemy ].TargetingPos = SecBulls[i].Pos;
					Enemies[ Enemy ].TargetingDir = SecBulls[i].DirVector;
				}
				else
				{
					if( Secondary != INDEX_NONE )
					{
						SecBulls[ i ].State = MIS_HOMING;
						SecBulls[ i ].TargetType = OWNER_MINE;
						SecBulls[ i ].Target = Secondary;
					}
				}
			}
			break;

		case OWNER_ENEMY:
			Ship = TargetClosestShip( &SecBulls[i].Pos, &SecBulls[i].DirVector, SecBulls[i].GroupImIn,
									  SecBulls[i].OwnerType, SecBulls[i].Owner, SecBulls[i].ViewCone,
									  &ClosestCos );
#ifdef EDITION_REMASTER
			/* a missile whose gun homes on its target (SECFLAGS_OwnerTargetOnly, FireGunSecondary) takes
			 * the ship only: KEX steers it at its owner's target and searches nothing else
			 * (kexParticle::AimAtTarget 0x711550) */
			if( SecBulls[i].Flags & SECFLAGS_OwnerTargetOnly )
				Secondary = INDEX_NONE;
			else
				Secondary = TargetClosestSecondary( &SecBulls[i].Pos, &SecBulls[i].DirVector, SecBulls[i].GroupImIn,
										  SecBulls[i].OwnerType, SecBulls[i].Owner, SecBulls[i].ViewCone,
										  &ClosestCos );
#else
			Secondary = TargetClosestSecondary( &SecBulls[i].Pos, &SecBulls[i].DirVector, SecBulls[i].GroupImIn,
									  SecBulls[i].OwnerType, SecBulls[i].Owner, SecBulls[i].ViewCone,
									  &ClosestCos );
#endif
			if( Secondary != INDEX_NONE )
			{
				Ship = INDEX_NONE;
			}

			if( Ship != INDEX_NONE )
			{
				if( !( SecBulls[ i ].Flags & SECFLAGS_NoIncoming ) )
					if( Ship == WhoIAm )
						if( AudioOpts.bSoundEnabled && BikeCompSpeechSlider.value )
							PlayPannedSfx( SFX_Incoming, Ships[ WhoIAm ].Object.Group , &Ships[ WhoIAm ].Object.Pos, 0.0F );

				SecBulls[ i ].State = MIS_HOMING;
				SecBulls[ i ].TargetType = OWNER_SHIP;
				SecBulls[ i ].Target = Ship;
			}
			else
			{
				if( Secondary != INDEX_NONE )
				{
					SecBulls[ i ].State = MIS_HOMING;
					SecBulls[ i ].TargetType = OWNER_MINE;
					SecBulls[ i ].Target = Secondary;
				}
			}
			break;

		case OWNER_NOBODY:
			Ship = TargetClosestShip( &SecBulls[i].Pos, &SecBulls[i].DirVector, SecBulls[i].GroupImIn,
									  SecBulls[i].OwnerType, SecBulls[i].Owner, SecBulls[i].ViewCone,
									  &ClosestCos );
			Secondary = TargetClosestSecondary( &SecBulls[i].Pos, &SecBulls[i].DirVector, SecBulls[i].GroupImIn,
									  SecBulls[i].OwnerType, SecBulls[i].Owner, SecBulls[i].ViewCone,
									  &ClosestCos );
			if( Secondary != INDEX_NONE )
			{
				Ship = INDEX_NONE;
			}

			if( Ship != INDEX_NONE )
			{
				if( !( SecBulls[ i ].Flags & SECFLAGS_NoIncoming ) )
					if( Ship == WhoIAm )
						if( AudioOpts.bSoundEnabled && BikeCompSpeechSlider.value )
							PlayPannedSfx( SFX_Incoming, Ships[ WhoIAm ].Object.Group , &Ships[ WhoIAm ].Object.Pos, 0.0F );

				SecBulls[ i ].State = MIS_HOMING;
				SecBulls[ i ].TargetType = OWNER_SHIP;
				SecBulls[ i ].Target = Ship;
			}
			else
			{
				if( Secondary != INDEX_NONE )
				{
					SecBulls[ i ].State = MIS_HOMING;
					SecBulls[ i ].TargetType = OWNER_MINE;
					SecBulls[ i ].Target = Secondary;
				}
			}
			break;

		default:
			break;
		}
	}
}

/* MIS_HOMING */
void SecondaryWeapons::MissileHoming( u_int16_t & i, QUATLERP & qlerp, VECTOR & NormVector, float & Cos, float & Angle, float & DistToTarget, float & NewFramelag )
{
	bool Locked;

#ifdef EDITION_REMASTER
	/* KEX steers an enemy missile at its target while there is one, with no
	 * cone and no line of sight (kexParticle::AimAtTarget 0x711550) */
	if( ( SecBulls[ i ].Flags & SECFLAGS_KexFlight ) && ( SecBulls[ i ].TargetType == OWNER_SHIP ) )
		Locked = Ships[ SecBulls[ i ].Target ].enable && ( Ships[ SecBulls[ i ].Target ].Object.Mode == NORMAL_MODE );
	else
#endif
		Locked = StillGotTarget( &SecBulls[ i ].Pos, &SecBulls[ i ].DirVector,
								 SecBulls[ i ].GroupImIn, SecBulls[i].TargetType, SecBulls[ i ].Target,
								 SecBulls[ i ].ViewCone );
	if( Locked )
	{
		switch( SecBulls[i].TargetType )
		{
		case OWNER_SHIP:
			NormVector.x = ( Ships[ SecBulls[i].Target ].Object.Pos.x - SecBulls[i].Pos.x );
			NormVector.y = ( Ships[ SecBulls[i].Target ].Object.Pos.y - SecBulls[i].Pos.y );
			NormVector.z = ( Ships[ SecBulls[i].Target ].Object.Pos.z - SecBulls[i].Pos.z );
			break;

		case OWNER_ENEMY:
			Enemies[ SecBulls[i].Target ].AIFlags |= AI_TARGETED;
			Enemies[ SecBulls[i].Target ].TargetingPos = SecBulls[ i ].Pos;
			Enemies[ SecBulls[i].Target ].TargetingDir = SecBulls[ i ].DirVector;

			NormVector.x = ( Enemies[ SecBulls[i].Target ].Object.Pos.x - SecBulls[i].Pos.x );
			NormVector.y = ( Enemies[ SecBulls[i].Target ].Object.Pos.y - SecBulls[i].Pos.y );
			NormVector.z = ( Enemies[ SecBulls[i].Target ].Object.Pos.z - SecBulls[i].Pos.z );
			break;

		case OWNER_MINE:
			NormVector.x = ( SecBulls[ SecBulls[i].Target ].Pos.x - SecBulls[i].Pos.x );
			NormVector.y = ( SecBulls[ SecBulls[i].Target ].Pos.y - SecBulls[i].Pos.y );
			NormVector.z = ( SecBulls[ SecBulls[i].Target ].Pos.z - SecBulls[i].Pos.z );
			break;
		}

		if( ( SecBulls[i].TargetType == OWNER_SHIP ) && ( SecBulls[i].Target == WhoIAm ) )
		{
			DistToTarget = VectorLength( &NormVector );
			if( DistToTarget < MissileDistance )
			{
				MissileDistance = DistToTarget;
				MissileNum = i;
				ImTargeted = true;
			}
		}

		NormaliseVector( &NormVector );

		Cos = DotProduct( &NormVector, &SecBulls[ i ].DirVector );

		qlerp.end.From2Vectors(&Forward, &NormVector);

		qlerp.start	= SecBulls[ i ].DirQuat;				/* Current Quaternion */
		qlerp.crnt	= &SecBulls[ i ].DirQuat;				/* Address to store new Quaternion */
		qlerp.dir	= qlerp.start.Dot(&qlerp.end);

		if( Cos < -1.0F ) Cos = -1.0F;
		else if ( Cos > 1.0F ) Cos = 1.0F;
		/* @vfp-exempt R6 — inverse trig has no LUT form (fast trig is sin/cos only); LUT-izing is new numeric work needing a fidelity capture. measured n/a. Verified 2026-10-25. */
		Angle = (float) acosf( Cos );
		if( Angle ) qlerp.time = ( ( D2R( SecBulls[ i ].TurnSpeed ) * NewFramelag ) / Angle ); //framelag ) / Angle );
		else qlerp.time = 1.0F;
		if( qlerp.time > 1.0F ) qlerp.time = 1.0F;

		qlerp.Step();
		SecBulls[ i ].DirQuat.ToMatrix(&SecBulls[ i ].Mat);
		ApplyMatrix( &SecBulls[ i ].Mat, &Forward, &SecBulls[ i ].DirVector );
		ApplyMatrix( &SecBulls[ i ].Mat, &SlideUp, &SecBulls[ i ].UpVector );
	}
	else
	{
		SecBulls[ i ].State = MIS_STRAIGHT;
		SecBulls[ i ].Target = INDEX_NONE;
		SecBulls[ i ].ColFlag = 0;
	}
}

/* MIS_GRAVITY */
[[gnu::always_inline]] static inline void MissileGravity( u_int16_t & i, VECTOR & DirVector, VECTOR & NormVector, float & Speed, MATRIX & UpMatrix, MATRIX & InvUpMatrix, QUAT & TempQuat, float & NewFramelag )
{
	TempQuat.From2Vectors(&Mloadheader.Group[ Models[i].Group ].up, &SlideUp);
	TempQuat.ToMatrix(&UpMatrix);
	MatrixTranspose( &UpMatrix, &InvUpMatrix );

	ApplyMatrix( &UpMatrix, &SecBulls[i].DirVector, &DirVector );

	NormVector.x = DirVector.x;
	NormVector.y = 0.0F;
	NormVector.z = DirVector.z;
	Speed = ( VectorLength( &NormVector ) * 0.995F );
	NormaliseVector( &NormVector );
	DirVector.x = ( NormVector.x * Speed );
	DirVector.z = ( NormVector.z * Speed );
	DirVector.y -= ( ( 0.08F * GLOBAL_SCALE ) * NewFramelag ); //framelag );

	ApplyMatrix( &InvUpMatrix, &DirVector, &SecBulls[i].DirVector );
}

/* MIS_SPIRALING */
[[gnu::always_inline]] static inline void MissileSpiraling( u_int16_t & i, VECTOR & TempVector, float & Angle, QUAT & TempQuat, VECTOR & Rotation, VECTOR & UpVector, VECTOR & TempPoint1, VECTOR & TempPoint2 )
{
	Angle = (float) D2R( ( ( SecBulls[i].LifeCount * 6.0F ) - ( fast_floorf( ( SecBulls[i].LifeCount * 6.0F ) / 360.0F ) * 360.0F ) ) );

	Rotation.x = (float) fast_sinf( Angle );
	Rotation.y = (float) fast_cosf( Angle );
	Rotation.z = 0.0F;
	ApplyMatrix( &SecBulls[i].StartMat, &Rotation, &UpVector );	// Calc Up Vector

	TempPoint1.x = ( UpVector.x * SPIRAL_RADIUS );
	TempPoint1.y = ( UpVector.y * SPIRAL_RADIUS );
	TempPoint1.z = ( UpVector.z * SPIRAL_RADIUS );

	Angle = (float) D2R( ( ( SecBulls[i].LifeCount * 6.0F ) + 30.0F ) - ( fast_floorf( ( ( SecBulls[i].LifeCount * 6.0F ) + 30.0F ) / 360.0F ) * 360.0F ) );

	Rotation.x = (float) fast_sinf( Angle );
	Rotation.y = (float) fast_cosf( Angle );
	Rotation.z = 0.0F;
	ApplyMatrix( &SecBulls[i].StartMat, &Rotation, &UpVector );	// Calc Up Vector

	TempPoint2.x = ( UpVector.x * SPIRAL_RADIUS ) + ( SecBulls[i].StartDir.x * ( 100.0F * GLOBAL_SCALE ) );
	TempPoint2.y = ( UpVector.y * SPIRAL_RADIUS ) + ( SecBulls[i].StartDir.y * ( 100.0F * GLOBAL_SCALE ) );
	TempPoint2.z = ( UpVector.z * SPIRAL_RADIUS ) + ( SecBulls[i].StartDir.z * ( 100.0F * GLOBAL_SCALE ) );

	TempVector.x = ( TempPoint1.x - TempPoint2.x );
	TempVector.y = ( TempPoint1.y - TempPoint2.y );
	TempVector.z = ( TempPoint1.z - TempPoint2.z );
	NormaliseVector( &TempVector );

	TempQuat.FromVector2(&TempVector);
	TempQuat.ToMatrix(&SecBulls[i].Mat);
	ApplyMatrix( &SecBulls[ i ].Mat, &Forward, &SecBulls[ i ].DirVector );
	ApplyMatrix( &SecBulls[ i ].Mat, &SlideUp, &SecBulls[ i ].UpVector );
}

/* MIS_RETRACTTENTACLE -- false: ProcessMissiles returns false */
[[gnu::always_inline]] static inline bool MissileRetractTentacle( u_int16_t & i, VECTOR & TempVector, u_int16_t & OldGroup, float & NewFramelag )
{
	SecBulls[i].Speed = 0.0F;

	if( SecBulls[ i ].NumOldPos )
	{
		TempVector.x = ( SecBulls[i].OldPos[ (int16_t) SecBulls[i].RetractPos ].Pos.x - SecBulls[i].Pos.x );
		TempVector.y = ( SecBulls[i].OldPos[ (int16_t) SecBulls[i].RetractPos ].Pos.y - SecBulls[i].Pos.y );
		TempVector.z = ( SecBulls[i].OldPos[ (int16_t) SecBulls[i].RetractPos ].Pos.z - SecBulls[i].Pos.z );
		SecBulls[i].GroupImIn = MoveGroup( &Mloadheader, &SecBulls[i].Pos, SecBulls[i].GroupImIn, &TempVector );

		if( OldGroup != SecBulls[ i ].GroupImIn )
		{
			MoveSecBullToGroup( i, OldGroup, SecBulls[ i ].GroupImIn );
			OldGroup = SecBulls[i].GroupImIn;
		}

		SecBulls[i].Pos = SecBulls[i].OldPos[ (int16_t) SecBulls[i].RetractPos ].Pos;
		SecBulls[i].DirVector = SecBulls[i].OldPos[ (int16_t) SecBulls[i].RetractPos ].Dir;
		SecBulls[ i ].DirQuat.FromDirAndUp(&SecBulls[ i ].DirVector, &SecBulls[ i ].UpVector);
		SecBulls[ i ].DirQuat.ToMatrix(&SecBulls[ i ].Mat);							// Create Dir Matrix

		if( (int16_t) SecBulls[i].RetractPos != ( MAXTENTOLDPOS - 1 ) )
		{
			SecBulls[i].RetractPos += ( 0.5F * NewFramelag ); //framelag );
		}

		if( SecBulls[i].RetractPos > (float) ( SecBulls[ i ].NumOldPos - 1 ) )
		{
			SecBulls[i].RetractPos = (float) ( SecBulls[ i ].NumOldPos - 1 );
			DestroySecondary( i, &SecBulls[i].Pos );
			return( false );
		}
	}
	else
	{
		DestroySecondary( i, &SecBulls[i].Pos );
		return( false );
	}
	return true;
}

/* per-weapon work before the state update: tentacle segments, scatter/homing/thief targeting, Titan shrapnel and depth-charge timers. True: ProcessMissiles returns false */
[[gnu::always_inline]] static inline bool MissileWeaponUpdate( u_int16_t & i, VECTOR & NormVector, QUAT & TempQuat, VECTOR & FrameLag_Rot, float & NewFramelag )
{
#ifdef EDITION_REMASTER
	/* at the end of its life a KEX enemy missile is gone, with no blast: its
	 * particle has no impact entry for expiry */
	if( ( SecBulls[ i ].Flags & SECFLAGS_KexFlight ) && ( SecBulls[ i ].LifeCount > SecBulls[ i ].LifeSpan ) )
	{
		CleanUpSecBull( i );
		return true;
	}
#endif
	switch( SecBulls[ i ].Weapon )
	{
	case ENEMYTENTACLE:
		if( ( SecBulls[i].NumOldPos == MAXTENTOLDPOS ) || ( SecBulls[i].State == MIS_RETRACTTENTACLE ) )
			break;

		SecBulls[i].Time += NewFramelag; //framelag;
		if( SecBulls[i].Time >= SecBulls[i].Interval )
		{
			SecBulls[i].Time -= ( SecBulls[i].Interval * (float) ( (int32_t) ( SecBulls[i].Time / SecBulls[i].Interval ) ) );
			memmove( &SecBulls[ i ].OldPos[ 1 ], &SecBulls[ i ].OldPos[ 0 ], ( ( MAXTENTOLDPOS - 1 ) * sizeof( OLDPOS ) ) );
			SecBulls[ i ].OldPos[ 0 ].Pos = SecBulls[ i ].Pos;
			SecBulls[ i ].OldPos[ 0 ].Dir = SecBulls[ i ].DirVector;
			SecBulls[ i ].OldPos[ 0 ].R = 128; //32;
			SecBulls[ i ].OldPos[ 0 ].G = 128; //32;
			SecBulls[ i ].OldPos[ 0 ].B = 128;
			if( SecBulls[ i ].NumOldPos != MAXTENTOLDPOS )
			{
				SecBulls[ i ].NumOldPos++;
				if( SecBulls[ i ].NumOldPos == MAXTENTOLDPOS )
				{
					SecBulls[ i ].State = MIS_RETRACTTENTACLE;
					SecBulls[ i ].RetractPos = 0.0F;

					CreateShockwave( SecBulls[i].OwnerType, SecBulls[i].Owner, &SecBulls[i].Pos, SecBulls[i].GroupImIn, TENTACLE_SHOCKWAVE, SecBulls[i].Weapon );
				}
			}
		}
		break;

	case SCATTERMISSILE:
		SecBulls[i].Time += NewFramelag; //framelag;
		if( SecBulls[i].Time >= SecBulls[i].Interval )
		{
			SecBulls[i].Time -= ( SecBulls[i].Interval * (float) ( (int32_t) ( SecBulls[i].Time / SecBulls[i].Interval ) ) );
			memmove( &SecBulls[ i ].OldPos[ 1 ], &SecBulls[ i ].OldPos[ 0 ], ( ( MAXOLDPOS - 1 ) * sizeof( OLDPOS ) ) );
			SecBulls[ i ].OldPos[ 0 ].Pos = SecBulls[ i ].Pos;
			SecBulls[ i ].OldPos[ 0 ].Dir = SecBulls[ i ].DirVector;
			SecBulls[ i ].OldPos[ 0 ].R = 128; //32;
			SecBulls[ i ].OldPos[ 0 ].G = 128; //32;
			SecBulls[ i ].OldPos[ 0 ].B = 128;
			if( SecBulls[ i ].NumOldPos != MAXOLDPOS ) SecBulls[ i ].NumOldPos++;
		}
		break;

	case ENEMYSPIRALMISSILE:
	case ENEMYHOMINGMISSILE:
	case ENEMYBLUEHOMINGMISSILE:
	case ENEMYFIREBALL:
	case MUGMISSILE:
	case SOLARISMISSILE:
	case GRAVGONMISSILE:
	case MULTIPLEMISSILE:
	case TITANSTARMISSILE:
	case PINEMISSILE:
		break;

	case THIEFMISSILE:
		if( SecBulls[i].LifeCount > SecBulls[i].LifeSpan )
		{
			CreateExplosion( &SecBulls[i].Pos, SecBulls[i].GroupImIn );
			CleanUpSecBull( i );
			return true;
		}
		break;

	case TITANSTARSHRAPNEL:
		if( SecBulls[i].LifeCount > SecBulls[i].LifeSpan )
		{
			DestroySecondary( i, &SecBulls[i].Pos );
			return true;
		}
		else
		{
			NormVector = SecBulls[i].DirVector;
			NormaliseVector( &NormVector );
			SecBulls[ i ].DirQuat.From2Vectors(&Forward, &NormVector);
			SecBulls[ i ].DirQuat.ToMatrix(&SecBulls[ i ].Mat);
		}
		break;

	case ENEMYDEPTHCHARGE:
		if( SecBulls[i].LifeCount > SecBulls[i].LifeSpan )
		{
			DestroySecondary( i, &SecBulls[i].Pos );
			return true;
		}
		else
		{
			FrameLag_Rot.x = 0.0F;
			FrameLag_Rot.y = ( 5.0F * NewFramelag ); //framelag );
			FrameLag_Rot.z = 0.0F;
			TempQuat.MakeEuler(FrameLag_Rot.x, FrameLag_Rot.y, FrameLag_Rot.z);
			SecBulls[ i ].DirQuat.Multiply(&TempQuat, &SecBulls[ i ].DirQuat);
			SecBulls[ i ].DirQuat.ToMatrix(&SecBulls[ i ].Mat);				// Create Dir Matrix
		}
		break;

	}
	return false;
}

/* advance the missile by state (drop, accelerate, straight, homing, gravity, spiral, tentacle retract). True: ProcessMissiles returns false */
bool SecondaryWeapons::MissileStateUpdate( u_int16_t & i, QUATLERP & qlerp, VECTOR & DirVector, VECTOR & TempVector, VECTOR & NormVector, float & Speed, float & Cos, float & Angle, float & DistToTarget, u_int16_t & Light, MATRIX & UpMatrix, MATRIX & InvUpMatrix, QUAT & TempQuat, float & ClosestCos, u_int16_t & Ship, u_int16_t & Enemy, u_int16_t & Secondary, u_int16_t & OldGroup, VECTOR & Rotation, VECTOR & UpVector, VECTOR & TempPoint1, VECTOR & TempPoint2, float & NewFramelag )
{
	switch( SecBulls[ i ].State )
	{
		/*===================================================================
				Missile Dropping ( MFRL )
		===================================================================*/
	case MIS_DROP:														/* Dropping */
		MissileDrop( i, Light, NewFramelag );
		break;

		/*===================================================================
				Missile Accelerating ( MFRL )
		===================================================================*/
	case MIS_ACCELERATE:												/* Accelerating */
		if( SecBulls[ i ].Speed < SecBulls[ i ].SpeedWanted )
		{
			SecBulls[ i ].Speed += SecBulls[ i ].SpeedInc;
			if( SecBulls[ i ].Speed > SecBulls[ i ].SpeedWanted )
			{
				SecBulls[ i ].Speed = SecBulls[ i ].SpeedWanted;
				SecBulls[ i ].State = MIS_STRAIGHT;
			}
		}
		break;

		/*===================================================================
				Missile Flying Staight ( All )
		===================================================================*/
	case MIS_STRAIGHT:													/* Straight ( possibly homing missile looking for target ) */
		MissileStraight( i, ClosestCos, Ship, Enemy, Secondary );
		break;

		/*===================================================================
				Missile Homing ( Heatseaker/Scatter/Thief )
		===================================================================*/
	case MIS_HOMING:													/* Homing toward target ( could lose target ) */
		MissileHoming( i, qlerp, NormVector, Cos, Angle, DistToTarget, NewFramelag );
		break;

		/*===================================================================
				Missile gravity
		===================================================================*/
	case MIS_GRAVITY:
		MissileGravity( i, DirVector, NormVector, Speed, UpMatrix, InvUpMatrix, TempQuat, NewFramelag );
		break;

		/*===================================================================
				Should never be in here
		===================================================================*/
	case MIS_SPIRALING:												/* Spiraling missile */
		MissileSpiraling( i, TempVector, Angle, TempQuat, Rotation, UpVector, TempPoint1, TempPoint2 );
		break;

		/*===================================================================
				Retract Tentacle
		===================================================================*/
	case MIS_RETRACTTENTACLE:
		if( !MissileRetractTentacle( i, TempVector, OldGroup, NewFramelag ) )
			return true;
		break;

		/*===================================================================
				Should never be in here
		===================================================================*/
	default:															/* Unknown/Undefined Missile */
		break;
	}
	return false;
}

bool SecondaryWeapons::process_missile( u_int16_t i, u_int16_t * NextMissile )
{
	QUATLERP		qlerp;
	VECTOR			NewPos;
	VECTOR			DirVector;
	VECTOR			TempVector;
	VECTOR			NormVector;
	VECTOR			temp;
	float			Length;
	float			Speed;
	float			Cos;
	float			Angle;
	float			DistToInt;
	float			DistToTarget;
	float			DistFromStart;
	u_int16_t			Light;
	u_int16_t			HitTarget;
	u_int16_t			HitWall;
	u_int16_t			HitSecondary;
	VECTOR			Int_Point;
	VECTOR			Int_Point2;
	VECTOR			MInt_Point;
	VECTOR			MInt_Point2;
	VECTOR			Recoil;
	BGOBJECT	*	BGObject;
	ENEMY		*	HitEnemy;
	VECTOR			EInt_Point;
	VECTOR			EInt_Point2;
	NORMAL			ENormal;
	MATRIX			UpMatrix;
	MATRIX			InvUpMatrix;
	QUAT			TempQuat;
	VECTOR			FrameLag_Rot;
	VECTOR			NewDir;
	float			Damage;
	float			ClosestCos = -1.0F;
	u_int16_t			Ship;
	u_int16_t			Enemy;
	u_int16_t			Secondary;
	u_int16_t			OldGroup;
	float			LifeCount;
	VECTOR			Rotation;
	VECTOR			UpVector;
	VECTOR			TempPoint1;
	VECTOR			TempPoint2;
	u_int16_t			TempGroup;
	u_int16_t			TempEnemyIndex;
	float			NewFramelag;

	NewFramelag = ( framelag + SecBulls[i].FramelagAddition );
	if( SecBulls[i].FramelagAddition != 0.0F )
	{
		SecBulls[i].FramelagAddition = 0.0F;
	}

	*NextMissile = SecBulls[ i ].Prev;

	OldGroup = SecBulls[ i ].GroupImIn;

	if( MissileWeaponUpdate( i, NormVector, TempQuat, FrameLag_Rot, NewFramelag ) )
		return( false );

	if( MissileStateUpdate( i, qlerp, DirVector, TempVector, NormVector, Speed, Cos, Angle, DistToTarget, Light, UpMatrix, InvUpMatrix, TempQuat, ClosestCos, Ship, Enemy, Secondary, OldGroup, Rotation, UpVector, TempPoint1, TempPoint2, NewFramelag ) )
		return( false );

	/*===================================================================
				Do Collision Routines
	===================================================================*/
	Speed = ( SecBulls[ i ].Speed * NewFramelag ); //framelag );

	if( SecBulls[i].State == MIS_DROP )
	{																		/* NewPos when dropping */
		if( Speed > ( SecBulls[ i ].Speed * 2.0F ) ) Speed = ( SecBulls[ i ].Speed * 2.0F );
		NewPos.x = SecBulls[ i ].Pos.x + ( SecBulls[ i ].DropVector.x * Speed );
		NewPos.y = SecBulls[ i ].Pos.y + ( SecBulls[ i ].DropVector.y * Speed );
		NewPos.z = SecBulls[ i ].Pos.z + ( SecBulls[ i ].DropVector.z * Speed );
	}
	else
	{
		NewPos.x = SecBulls[ i ].Pos.x + ( SecBulls[ i ].DirVector.x * Speed );
		NewPos.y = SecBulls[ i ].Pos.y + ( SecBulls[ i ].DirVector.y * Speed );
		NewPos.z = SecBulls[ i ].Pos.z + ( SecBulls[ i ].DirVector.z * Speed );
	}

	DirVector.x = ( NewPos.x - SecBulls[ i ].Pos.x );						/* Dir Vector to NewPosition */
	DirVector.y = ( NewPos.y - SecBulls[ i ].Pos.y );
	DirVector.z = ( NewPos.z - SecBulls[ i ].Pos.z );

	Length = VectorLength( &DirVector );									/* Length of Vector */

	switch( SecBulls[i].OwnerType )
	{
	case OWNER_SHIP:
		TriggerAreaPlayerShootsCheck( &SecBulls[i].Pos, &NewPos, SecBulls[i].GroupImIn, WEPTYPE_Secondary, SecBulls[i].Weapon );
		break;

	case OWNER_ENEMY:
		TriggerAreaEnemyShootsCheck( &SecBulls[i].Pos, &NewPos, SecBulls[i].GroupImIn, WEPTYPE_Secondary, SecBulls[i].Weapon );
		break;
	}

	DistToInt = 10000.0F;									/* Distance to Intersection */
	HitWall = INDEX_NONE;

	if( Length )
	{
		if( ( SecBulls[ i ].State == MIS_STRAIGHT ) || ( SecBulls[ i ].State == MIS_ACCELERATE ) )
		{
			if( !SecBulls[i].ColFlag )
			{
				temp.x = ( SecBulls[ i ].DirVector.x * MaxColDistance );
				temp.y = ( SecBulls[ i ].DirVector.y * MaxColDistance );
				temp.z = ( SecBulls[ i ].DirVector.z * MaxColDistance );

				if( !BackgroundCollide( &MCloadheadert0, &Mloadheader, &SecBulls[i].Pos,
									SecBulls[i].GroupImIn, &temp, (VECTOR *) &SecBulls[i].ColPoint,
									&SecBulls[i].ColGroup, &SecBulls[i].ColPointNormal, &TempVector, false, nullptr ) )
				{
					DebugPrintf( "Secondary weapon %d didn't collide with backgroup in group %d\n", SecBulls[i].Weapon, SecBulls[i].GroupImIn );
					if( DebugViews.DebugInfo ) CreateDebugLine( &SecBulls[i].Pos, &temp, SecBulls[i].GroupImIn, 255, 64, 64 );
					CleanUpSecBull( i );
					return( false );
				}
				else
				{
					SecBulls[i].ColFlag = 1;
					SecBulls[i].ColStart = SecBulls[i].Pos;
					SecBulls[i].ColDist = (float) fabsf( DistanceVert2Vector( (VERT*) &SecBulls[i].ColPoint, &SecBulls[i].Pos ) );
				}
			}

			DistFromStart = (float) fabsf( DistanceVert2Vector( (VERT*) &NewPos, &SecBulls[i].ColStart ) );

			if( SecBulls[i].ColDist < DistFromStart )
			{
				HitWall = 0;
				DistToInt = (float) fabsf( DistanceVert2Vector( (VERT*) &SecBulls[i].ColPoint, &SecBulls[i].Pos ) );
			}

			if( HitWall == INDEX_NONE )
			{
				if( OneGroupBGObjectCol( 0.0F, 0, SecBulls[i].GroupImIn, &SecBulls[i].Pos, &DirVector,
					 (VECTOR *) &SecBulls[i].ColPoint, &SecBulls[i].ColPointNormal, &TempVector, &BGObject, 0.0F ) )
				{
					HitWall = 0;
					DistToInt = (float) fabsf( DistanceVert2Vector( (VERT*) &SecBulls[i].ColPoint, &SecBulls[i].Pos ) );

					if( BGObject )
					{
						ChangeBGState( BGObject, SecBulls[i].OwnerType, SecBulls[i].Owner, SHOT, SecBulls[i].Damage );
					}
				}
			}

		}
		else
		{
			if( BackgroundCollide( &MCloadheadert0, &Mloadheader, &SecBulls[i].Pos, SecBulls[i].GroupImIn,
									&DirVector, (VECTOR *) &SecBulls[i].ColPoint, &SecBulls[i].ColGroup, &SecBulls[i].ColPointNormal,
									&TempVector, true, nullptr ) == true )
			{
				TempVector.x = ( SecBulls[i].ColPoint.x - SecBulls[i].Pos.x );
				TempVector.y = ( SecBulls[i].ColPoint.y - SecBulls[i].Pos.y );
				TempVector.z = ( SecBulls[i].ColPoint.z - SecBulls[i].Pos.z );
				DistToInt = VectorLength( &TempVector );
				HitWall = 0;
			}
		}

		if ( WaterObjectCollide( SecBulls[i].GroupImIn, &SecBulls[i].Pos, &DirVector, &Int_Point, SecBulls[i].Damage ) )
		{
			CreateSplash( (VECTOR *) &Int_Point, &SecBulls[i].DirVector, SecBulls[i].GroupImIn );
		}
	}

	HitTarget = CheckHitShip( SecBulls[i].OwnerType, SecBulls[i].Owner, &SecBulls[i].Pos, SecBulls[i].GroupImIn, &SecBulls[i].DirVector, &SecBulls[i].UpVector, Length, &Int_Point, &Int_Point2, &DistToInt, SecBulls[i].ColRadius, COLTYPE_Sphere );

	if( HitTarget != INDEX_NONE ) HitWall = INDEX_NONE;

	if( SecBulls[i].ColRadius ) HitSecondary = CheckHitSecondary( &SecBulls[i].Pos, SecBulls[i].GroupImIn, &SecBulls[i].DirVector, &SecBulls[i].UpVector, Length, &MInt_Point, &MInt_Point2, &DistToInt, SecBulls[i].ColRadius, COLTYPE_Sphere );
	else HitSecondary = CheckHitSecondary( &SecBulls[i].Pos, SecBulls[i].GroupImIn, &SecBulls[i].DirVector, &SecBulls[i].UpVector, Length, &MInt_Point, &MInt_Point2, &DistToInt, SecBulls[i].ColRadius, COLTYPE_Point );

	if( HitSecondary != INDEX_NONE )
	{
		HitWall = INDEX_NONE;
		HitTarget = INDEX_NONE;
	}

	if( SecBulls[i].ColRadius )	HitEnemy = CheckHitEnemy( SecBulls[i].OwnerType, SecBulls[i].Owner, &SecBulls[i].Pos, SecBulls[i].GroupImIn, &SecBulls[i].DirVector, &SecBulls[i].UpVector, Length, &EInt_Point, &EInt_Point2, &DistToInt, SecBulls[i].ColRadius, COLTYPE_Sphere );
	else HitEnemy = CheckHitEnemy( SecBulls[i].OwnerType, SecBulls[i].Owner, &SecBulls[i].Pos, SecBulls[i].GroupImIn, &SecBulls[i].DirVector, &SecBulls[i].UpVector, Length, &EInt_Point, &EInt_Point2, &DistToInt, SecBulls[i].ColRadius, COLTYPE_Point );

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

	/*===================================================================
				Hit Secondary
	===================================================================*/
	if( MissileHitSecondary( i, NextMissile, TempVector, HitSecondary, MInt_Point, NewDir, TempGroup ) )
		return( false );

	/*===================================================================
				Hit Ship
	===================================================================*/
	if( MissileHitShip( i, TempVector, HitTarget, Int_Point, Recoil, NewDir, Damage, TempGroup ) )
		return( false );

	/*===================================================================
				Hit Wall
	===================================================================*/
	if( MissileHitWall( i, NewPos, DirVector, TempVector, HitWall, NewDir, TempGroup ) )
		return( false );

	/*===================================================================
				Hit Enemy
	===================================================================*/
	if( MissileHitEnemy( i, TempVector, Speed, HitEnemy, EInt_Point, NewDir, LifeCount, TempGroup ) )
		return( false );

	SecBulls[i].GroupImIn = MoveGroup( &Mloadheader, &SecBulls[i].Pos, SecBulls[i].GroupImIn, &DirVector );
	SecBulls[i].Pos = NewPos;

	if( OldGroup != SecBulls[ i ].GroupImIn )
	{
		MoveSecBullToGroup( i, OldGroup, SecBulls[ i ].GroupImIn );
	}

	/*===================================================================
				Do Trails
	===================================================================*/
	MissileTrails( i, TempVector, Damage, NewFramelag );

	return( true );
}

/*===================================================================
	Procedure	:	Create Explosion
	Input		:	VECTOR	*	Position
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateExplosion( VECTOR * Pos, u_int16_t Group )
{
	u_int16_t	fmpoly;
	int16_t	Count;
	float	Scale;

	if( IsGroupVisible[ Group ] )
	{
		for( Count = 0; Count < ( Random_Range( 3 ) + 1 ); Count++ )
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
					FmPolys[ fmpoly ].xsize = NORM_EXPLO_SIZE;
					FmPolys[ fmpoly ].ysize = NORM_EXPLO_SIZE;
				}
				else
				{
					FmPolys[ fmpoly ].Pos.x += ( ( ( (float) Random_Range( 256 ) ) - 128.0F ) * GLOBAL_SCALE );
					FmPolys[ fmpoly ].Pos.y += ( ( ( (float) Random_Range( 256 ) ) - 128.0F ) * GLOBAL_SCALE );
					FmPolys[ fmpoly ].Pos.z += ( ( ( (float) Random_Range( 256 ) ) - 128.0F ) * GLOBAL_SCALE );
					FmPolys[ fmpoly ].Rot = (float) Random_Range( 360 );
					Scale = (float) ( Random_Range( 10 ) + 6 ) * GLOBAL_SCALE;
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
	Procedure	:	Create Small Explosion
	Input		:	VECTOR	*	Position
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateSmallExplosion( VECTOR * Pos, u_int16_t Group )
{
	u_int16_t	fmpoly;
	float	Scale;

	if( IsGroupVisible[ Group ] )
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
			FmPolys[ fmpoly ].Pos.x += ( ( ( (float) Random_Range( 256 ) ) - 128.0F ) * GLOBAL_SCALE );
			FmPolys[ fmpoly ].Pos.y += ( ( ( (float) Random_Range( 256 ) ) - 128.0F ) * GLOBAL_SCALE );
			FmPolys[ fmpoly ].Pos.z += ( ( ( (float) Random_Range( 256 ) ) - 128.0F ) * GLOBAL_SCALE );
			FmPolys[ fmpoly ].Rot = (float) Random_Range( 360 );
			Scale = (float) ( Random_Range( 10 ) + 6 ) * GLOBAL_SCALE;
			FmPolys[ fmpoly ].xsize = Scale;
			FmPolys[ fmpoly ].ysize = Scale;
			AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
		}
	}

	PlayPannedSfx( SFX_BangBang, Group , Pos, 0.0F );
}

/*===================================================================
	Procedure	:	Create Big Explosion
	Input		:	VECTOR	*	Position
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateBigExplosion( VECTOR * Pos, u_int16_t Group )
{
	int16_t	Count;
	int16_t	NumExplosions;
	u_int16_t	fmpoly;
	float	Scale;

	if( IsGroupVisible[ Group ] )
	{
		NumExplosions = ( Random_Range( 3 ) + 1 );

		for( Count = 0; Count < NumExplosions; Count++ )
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
				FmPolys[ fmpoly ].Pos.x += ( ( ( (float) Random_Range( 256 ) ) - 128.0F ) * GLOBAL_SCALE );
				FmPolys[ fmpoly ].Pos.y += ( ( ( (float) Random_Range( 256 ) ) - 128.0F ) * GLOBAL_SCALE );
				FmPolys[ fmpoly ].Pos.z += ( ( ( (float) Random_Range( 256 ) ) - 128.0F ) * GLOBAL_SCALE );
				FmPolys[ fmpoly ].Rot = (float) Random_Range( 360 );
				Scale = (float) ( Random_Range( 20 ) + 12 ) * GLOBAL_SCALE;
				FmPolys[ fmpoly ].xsize = Scale;
				FmPolys[ fmpoly ].ysize = Scale;
				AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
			}
		}
	}
}

/*===================================================================
	Procedure	:	Create Single Random sized Explosion
	Input		:	VECTOR	*	Position
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateSingleExplosion( VECTOR * Pos, u_int16_t Group )
{
	u_int16_t	fmpoly;
	float	Scale;

	if( IsGroupVisible[ Group ] )
	{
		fmpoly = FindFreeFmPoly();

		if( fmpoly != INDEX_NONE )
		{
			FmPolys[ fmpoly ].LifeCount = 1000.0F;
			FmPolys[ fmpoly ].SeqNum = FM_ANIM;
			FmPolys[ fmpoly ].Pos = *Pos;
			FmPolys[ fmpoly ].Frame = 0.0F;
			FmPolys[ fmpoly ].Frm_Info = &Exp_Header;
			FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
			FmPolys[ fmpoly ].R = 192;
			FmPolys[ fmpoly ].G = 192;
			FmPolys[ fmpoly ].B = 192;
			FmPolys[ fmpoly ].Trans = 255;
			FmPolys[ fmpoly ].Dir.x = 0.0F;
			FmPolys[ fmpoly ].Dir.y = 0.0F;
			FmPolys[ fmpoly ].Dir.z = 0.0F;
			FmPolys[ fmpoly ].Speed = 0.0F;
			FmPolys[ fmpoly ].Group = Group;
			FmPolys[ fmpoly ].Pos.x += ( ( ( (float) Random_Range( 256 ) ) - 128.0F ) * GLOBAL_SCALE );
			FmPolys[ fmpoly ].Pos.y += ( ( ( (float) Random_Range( 256 ) ) - 128.0F ) * GLOBAL_SCALE );
			FmPolys[ fmpoly ].Pos.z += ( ( ( (float) Random_Range( 256 ) ) - 128.0F ) * GLOBAL_SCALE );
			FmPolys[ fmpoly ].Rot = (float) Random_Range( 360 );
			Scale = ( ( (float) ( Random_Range( 12 ) + 4 ) ) * GLOBAL_SCALE );
			FmPolys[ fmpoly ].xsize = Scale;
			FmPolys[ fmpoly ].ysize = Scale;
			AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
		}
	}
}

/*===================================================================
	Procedure	:	Create Smoke Trail
	Input		:	VECTOR	*	Position
				:	VECTOR	*	Direction
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateTrail( VECTOR * Pos, VECTOR * Dir, u_int16_t Group )
{
	u_int16_t	fmpoly;

	fmpoly = FindFreeFmPoly();

	if( fmpoly != INDEX_NONE )
	{
		FmPolys[ fmpoly ].LifeCount = 1000.0F;
		FmPolys[ fmpoly ].Pos.x = ( Pos->x + ( -Dir->x * ( 200.0F * GLOBAL_SCALE ) ) );
		FmPolys[ fmpoly ].Pos.y = ( Pos->y + ( -Dir->y * ( 200.0F * GLOBAL_SCALE ) ) );
		FmPolys[ fmpoly ].Pos.z = ( Pos->z + ( -Dir->z * ( 200.0F * GLOBAL_SCALE ) ) );
		FmPolys[ fmpoly ].SeqNum = FM_SMOKE_TRAIL;
		FmPolys[ fmpoly ].Frame = 0.0F;
		FmPolys[ fmpoly ].R = 255;
		FmPolys[ fmpoly ].G = 255;
		FmPolys[ fmpoly ].B = 255;
		FmPolys[ fmpoly ].Trans = 255;
		FmPolys[ fmpoly ].Frm_Info = &Exp_Header;
		FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
		FmPolys[ fmpoly ].Rot = (float) Random_Range( 360 );
		FmPolys[ fmpoly ].xsize = SMOKE_TRAIL_SIZE;
		FmPolys[ fmpoly ].ysize = SMOKE_TRAIL_SIZE;
		FmPolys[ fmpoly ].Dir = *Dir;
		FmPolys[ fmpoly ].Speed = ( MISSILE_SPEED * 0.8F );
		FmPolys[ fmpoly ].Group = Group;
		AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
	}
}

/*===================================================================
	Procedure	:	Create Blood Trail
	Input		:	VECTOR	*	Position
				:	VECTOR	*	Direction
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateBloodTrail( VECTOR * Pos, VECTOR * Dir, u_int16_t Group )
{
	u_int16_t	fmpoly;

	fmpoly = FindFreeFmPoly();

	if( fmpoly != INDEX_NONE )
	{
		FmPolys[ fmpoly ].LifeCount = 1000.0F;
		FmPolys[ fmpoly ].Pos = *Pos;
		FmPolys[ fmpoly ].Dir = *Dir;
		FmPolys[ fmpoly ].SeqNum = FM_BLOOD;
		FmPolys[ fmpoly ].Frame = 0.0F;
		FmPolys[ fmpoly ].Frm_Info = &Blood_Header; //&Bits_Header;
		FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
		FmPolys[ fmpoly ].Dir.x += ( ( ( (float) Random_Range( 5120 ) ) / 10240.0F ) - 0.25F );
		FmPolys[ fmpoly ].Dir.y += ( ( ( (float) Random_Range( 5120 ) ) / 10240.0F ) - 0.25F );
		FmPolys[ fmpoly ].Dir.z += ( ( ( (float) Random_Range( 5120 ) ) / 10240.0F ) - 0.25F );
		FmPolys[ fmpoly ].Trans = 255;
		FmPolys[ fmpoly ].R = 192;
		FmPolys[ fmpoly ].G = 192;
		FmPolys[ fmpoly ].B = 192;
		FmPolys[ fmpoly ].Speed = ( ( ( (float) Random_Range( 5120 ) ) / 640.F ) + 2.0F ) * GLOBAL_SCALE;
		FmPolys[ fmpoly ].Rot = (float) Random_Range( 360 );
		FmPolys[ fmpoly ].xsize = BLOODSIZE;
		FmPolys[ fmpoly ].ysize = BLOODSIZE;
		FmPolys[ fmpoly ].Group = Group;
		NormaliseVector( &FmPolys[ fmpoly ].Dir );
		AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
	}
}

/*===================================================================
	Procedure	:	Create Blood splat
	Input		:	VECTOR	*	Position
				:	VECTOR	*	Direction
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateBloodSplat( VECTOR * Pos, VECTOR * Dir, u_int16_t Group )
{
	VECTOR	TempUp;
	VECTOR	TempVector;
	QUAT	TempQuat;
	MATRIX	TempMat;
	u_int16_t	fmpoly;
	float	Angle;

	if( IsGroupVisible[ Group ] )
	{
		Angle = DotProduct( Dir, &SlideUp );

		fmpoly = FindFreeFmPoly();

		if( fmpoly != INDEX_NONE )
		{
			TempQuat.From2Vectors(&Forward, Dir);
			TempQuat.ToMatrix(&TempMat);
			ApplyMatrix( &TempMat, &Mloadheader.Group[ Group ].up, &TempUp );

			FmPolys[ fmpoly ].LifeCount = 48.0F;
			FmPolys[ fmpoly ].Pos.x = Pos->x + ( Dir->x * ( 8.0F * GLOBAL_SCALE ) );
			FmPolys[ fmpoly ].Pos.y = Pos->y + ( Dir->y * ( 8.0F * GLOBAL_SCALE ) );
			FmPolys[ fmpoly ].Pos.z = Pos->z + ( Dir->z * ( 8.0F * GLOBAL_SCALE ) );
			FmPolys[ fmpoly ].Frame = 0.0F;

			if( ( Angle <= 0.9F ) && ( Angle >= -0.9F ) )
			{
				FmPolys[ fmpoly ].Frm_Info = &BloodDribble_Header;
				FmPolys[ fmpoly ].SeqNum = FM_BLOODDRIBBLE;
				CrossProduct( Dir, &Mloadheader.Group[ Group ].up, &TempVector );	/* Calc Temp Left Vector */
				CrossProduct( &TempVector, Dir, &TempUp );						/* Calc Up Vector */
			}
			else
			{
				FmPolys[ fmpoly ].Frm_Info = &BloodSplat_Header;
				FmPolys[ fmpoly ].SeqNum = FM_BLOODSPLAT;
			}

			FmPolys[ fmpoly ].Flags = ( FM_FLAG_DIRCONST | FM_FLAG_TWOSIDED );
			FmPolys[ fmpoly ].Trans = 255;
			FmPolys[ fmpoly ].Dir.x = 0.0F;
			FmPolys[ fmpoly ].Dir.y = 0.0F;
			FmPolys[ fmpoly ].Dir.z = 0.0F;
			FmPolys[ fmpoly ].DirVector = *Dir;
			FmPolys[ fmpoly ].UpVector = TempUp;
			FmPolys[ fmpoly ].R = 192; //255;
			FmPolys[ fmpoly ].G = 50; //255;
			FmPolys[ fmpoly ].B = 50; //255;
			FmPolys[ fmpoly ].Trans = 255;
			FmPolys[ fmpoly ].Speed = 0.0F;
			FmPolys[ fmpoly ].Rot = 0.0F;
			FmPolys[ fmpoly ].RotSpeed = 0.0F;
			FmPolys[ fmpoly ].xsize = BLOODSIZE * 2.0F;
			FmPolys[ fmpoly ].ysize = BLOODSIZE * 2.0F;
			FmPolys[ fmpoly ].Group = Group;
			AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
		}
	}
}

/*===================================================================
	Procedure	:	Create Gravgon Trail
	Input		:	VECTOR	*	Position
				:	VECTOR	*	Direction
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateGravgonTrail( VECTOR * Pos, VECTOR * Dir, u_int16_t Group )
{
	u_int16_t	fmpoly;

	fmpoly = FindFreeFmPoly();

	if( fmpoly != INDEX_NONE )
	{
		FmPolys[ fmpoly ].LifeCount = 1000.0F;
		FmPolys[ fmpoly ].Pos.x = ( Pos->x + ( -Dir->x * ( 200.0F * GLOBAL_SCALE ) ) );
		FmPolys[ fmpoly ].Pos.y = ( Pos->y + ( -Dir->y * ( 200.0F * GLOBAL_SCALE ) ) );
		FmPolys[ fmpoly ].Pos.z = ( Pos->z + ( -Dir->z * ( 200.0F * GLOBAL_SCALE ) ) );
		FmPolys[ fmpoly ].SeqNum = FM_GRAVGON_TRAIL;
		FmPolys[ fmpoly ].Frame = 0.0F;
		FmPolys[ fmpoly ].R = 255;
		FmPolys[ fmpoly ].G = 255;
		FmPolys[ fmpoly ].B = 255;
		FmPolys[ fmpoly ].Trans = 255;
		FmPolys[ fmpoly ].Frm_Info = &GravgonTrail_Header;
		FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
		FmPolys[ fmpoly ].Rot = 0.0F;
		FmPolys[ fmpoly ].xsize = GRAVGON_TRAIL_SIZE;
		FmPolys[ fmpoly ].ysize = GRAVGON_TRAIL_SIZE;
		FmPolys[ fmpoly ].Dir = *Dir;
		FmPolys[ fmpoly ].Speed = ( MISSILE_SPEED * 0.8F );
		FmPolys[ fmpoly ].Group = Group;
		AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
	}
}

/*===================================================================
	Procedure	:	Create Solaris Trail
	Input		:	VECTOR	*	Position
				:	VECTOR	*	Direction
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateSolarisTrail( VECTOR * Pos, VECTOR * Dir, u_int16_t Group )
{
	u_int16_t	fmpoly;

	fmpoly = FindFreeFmPoly();

	if( fmpoly != INDEX_NONE )
	{
		FmPolys[ fmpoly ].LifeCount = 1000.0F;
		FmPolys[ fmpoly ].Pos.x = ( Pos->x + ( -Dir->x * ( 200.0F * GLOBAL_SCALE ) ) );
		FmPolys[ fmpoly ].Pos.y = ( Pos->y + ( -Dir->y * ( 200.0F * GLOBAL_SCALE ) ) );
		FmPolys[ fmpoly ].Pos.z = ( Pos->z + ( -Dir->z * ( 200.0F * GLOBAL_SCALE ) ) );
		FmPolys[ fmpoly ].SeqNum = FM_SOLARIS_TRAIL;
		FmPolys[ fmpoly ].Frame = 0.0F;
		FmPolys[ fmpoly ].R = 255;
		FmPolys[ fmpoly ].G = 255;
		FmPolys[ fmpoly ].B = 255;
		FmPolys[ fmpoly ].Trans = 255;
		FmPolys[ fmpoly ].Frm_Info = &SolarisTrail_Header;
		FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
		FmPolys[ fmpoly ].Rot = 0.0F;
		FmPolys[ fmpoly ].xsize = SOLARIS_TRAIL_SIZE;
		FmPolys[ fmpoly ].ysize = SOLARIS_TRAIL_SIZE;
		FmPolys[ fmpoly ].Dir = *Dir;
		FmPolys[ fmpoly ].Speed = ( MISSILE_SPEED * 0.8F );
		FmPolys[ fmpoly ].Group = Group;
		AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
	}
}

/*===================================================================
	Procedure	:	Create New Smoke Trail
	Input		:	VECTOR	*	Position
				:	VECTOR	*	Direction
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateNewTrail( VECTOR * Pos, VECTOR * Dir, u_int16_t Group )
{
	u_int16_t	fmpoly;

	fmpoly = FindFreeFmPoly();

	if( fmpoly != INDEX_NONE )
	{
		FmPolys[ fmpoly ].LifeCount = 1000.0F;
		FmPolys[ fmpoly ].Pos.x = ( Pos->x + ( -Dir->x * ( 200.0F * GLOBAL_SCALE ) ) );
		FmPolys[ fmpoly ].Pos.y = ( Pos->y + ( -Dir->y * ( 200.0F * GLOBAL_SCALE ) ) );
		FmPolys[ fmpoly ].Pos.z = ( Pos->z + ( -Dir->z * ( 200.0F * GLOBAL_SCALE ) ) );
		FmPolys[ fmpoly ].SeqNum = FM_NEW_TRAIL;
		FmPolys[ fmpoly ].Frame = 0.0F;
		FmPolys[ fmpoly ].R = 255;
		FmPolys[ fmpoly ].G = 255;
		FmPolys[ fmpoly ].B = 255;
		FmPolys[ fmpoly ].Trans = 255;
		FmPolys[ fmpoly ].Frm_Info = &NewTrail_Header;
		FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
		FmPolys[ fmpoly ].Rot = (float) Random_Range( 360 );
		FmPolys[ fmpoly ].xsize = NEW_TRAIL_SIZE;
		FmPolys[ fmpoly ].ysize = NEW_TRAIL_SIZE;
		FmPolys[ fmpoly ].Dir = *Dir;
		FmPolys[ fmpoly ].Speed = ( MISSILE_SPEED * 0.8F );
		FmPolys[ fmpoly ].Group = Group;
		AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
	}
}

/*===================================================================
	Procedure	:	Create Gravgon Missile Effect
	Input		:	u_int16_t	SecBull Index
	Output		:	Nothing
===================================================================*/
void CreateGravgonField( u_int16_t i )
{
	u_int16_t	Model;

	Model =	FindFreeModel();
	if( Model != INDEX_NONE )
	{
		Models[ Model ].OwnerType = SecBulls[i].OwnerType;
		Models[ Model ].Owner = SecBulls[i].Owner;
		Models[ Model ].ModelNum = MODEL_Sphere;
		Models[ Model ].Type = MODTYPE_Field;
		Models[ Model ].Flags = MODFLAG_Nothing;
		Models[ Model ].Visible = true;
		Models[ Model ].Pos.x = SecBulls[i].ColPoint.x;
		Models[ Model ].Pos.y = SecBulls[i].ColPoint.y;
		Models[ Model ].Pos.z = SecBulls[i].ColPoint.z;
		Models[ Model ].Mat = MATRIX_Identity;
		MatrixTranspose( &Models[ Model ].Mat, &Models[ Model ].InvMat );
		Models[ Model ].Func = MODFUNC_Scale;
		Models[ Model ].MaxScale = 10.0F;
		Models[ Model ].Scale = Models[ Model ].MaxScale;
		Models[ Model ].Group = SecBulls[i].GroupImIn;
		Models[ Model ].LifeCount = 600.0F;
	}

	Model =	FindFreeModel();
	if( Model != INDEX_NONE )
	{
		Models[ Model ].OwnerType = SecBulls[i].OwnerType;
		Models[ Model ].Owner = SecBulls[i].Owner;
		Models[ Model ].ModelNum = MODEL_Sphere;
		Models[ Model ].Type = MODTYPE_Field;
		Models[ Model ].Flags = MODFLAG_Nothing;
		Models[ Model ].Visible = true;
		Models[ Model ].Pos.x = SecBulls[i].ColPoint.x;
		Models[ Model ].Pos.y = SecBulls[i].ColPoint.y;
		Models[ Model ].Pos.z = SecBulls[i].ColPoint.z;
		Models[ Model ].Mat = MATRIX_Identity;
		MatrixTranspose( &Models[ Model ].Mat, &Models[ Model ].InvMat );
		Models[ Model ].Func = MODFUNC_Scale2;
		Models[ Model ].MaxScale = 10.0F;
		Models[ Model ].Scale = ( Models[ Model ].MaxScale / 2.0F );
		Models[ Model ].Group = SecBulls[i].GroupImIn;
		Models[ Model ].LifeCount = 600.0F;
	}
}

/*===================================================================
	Procedure	:	Create Explosion Dome
	Input		:	u_int16_t	OwnerType
				:	u_int16_t	Owner
				:	VECTOR	Pos
				:	u_int16_t	Group
				:	float	Shockwave Size
				:	BYTE	Weapon
	Output		:	Nothing
===================================================================*/
void CreateShockwave( u_int16_t OwnerType, u_int16_t Owner, VECTOR * Pos, u_int16_t Group, float ShockwaveSize, BYTE Weapon )
{
	u_int16_t	Model;

	Model =	FindFreeModel();
	if( Model != INDEX_NONE )
	{
		Models[ Model ].OwnerType = OwnerType;
		Models[ Model ].Owner = Owner;
		Models[ Model ].ModelNum = MODEL_Sphere;
		Models[ Model ].Type = MODTYPE_Field;
		Models[ Model ].Flags = MODFLAG_Nothing;
		Models[ Model ].SecWeapon = Weapon;
		Models[ Model ].Visible = true;
		Models[ Model ].Pos.x = Pos->x;
		Models[ Model ].Pos.y = Pos->y;
		Models[ Model ].Pos.z = Pos->z;
		Models[ Model ].Mat = MATRIX_Identity;
		MatrixTranspose( &Models[ Model ].Mat, &Models[ Model ].InvMat );
		Models[ Model ].Func = MODFUNC_Explode;
		Models[ Model ].Scale = 0.0F;
		Models[ Model ].MaxScale = ShockwaveSize;
		Models[ Model ].Group = Group;
		Models[ Model ].LifeCount = -1.0F;
	}

	CreateBigFlash( Pos, Group, ShockwaveSize );
	CreateExplosion( Pos, Group );
}

/*===================================================================
	Procedure	:	Explode Secondary Weapon
	Input		:	u_int16_t		OwnerType
				:	u_int16_t		Owner
				:	u_int16_t		ID
				:	float		ShockwaveSize
	Output		:	Nothing
===================================================================*/
void SecondaryWeapons::explode( u_int16_t OwnerType, u_int16_t Owner, u_int16_t ID, float ShockwaveSize )
{
	u_int16_t	i;
	u_int16_t	Next;

	i = FirstSecBullUsed;

	while( i != INDEX_NONE )
	{
		Next = SecBulls[ i ].Prev;							/* Next Secondary Bullet */

		if( ( SecBulls[ i ].OwnerType == OwnerType ) && ( SecBulls[ i ].Owner == Owner ) && ( SecBulls[ i ].ID == ID ) )
		{
			if( ShockwaveSize )
			{
				SecBulls[i].ColPoint.x = SecBulls[i].Pos.x;
				SecBulls[i].ColPoint.y = SecBulls[i].Pos.y;
				SecBulls[i].ColPoint.z = SecBulls[i].Pos.z;
				CreateShockwave( SecBulls[i].OwnerType, SecBulls[i].Owner, &SecBulls[i].Pos, SecBulls[i].GroupImIn, ShockwaveSize, SecBulls[i].Weapon );
			}

			if( ( SecBulls[ i ].SecType == SEC_MINE ) &&
				( SecBulls[ i ].OwnerType == OWNER_SHIP ) &&
				( SecBulls[ i ].Owner == WhoIAm ) )
			{
				SecAmmoUsed[ SecBulls[i].Weapon ]++;
			}

			CleanUpSecBull( i );
			return;
		}

		i = Next;
	}
}

/*===================================================================
	Procedure	:	Kill all mines/missiles owned by specific person
	Input		:	u_int16_t		Owner
	Output		:	Nothing
===================================================================*/
void SecondaryWeapons::kill_owners( u_int16_t Owner )
{
	u_int16_t	i;
	u_int16_t	Next;

	i = FirstSecBullUsed;

	while( i != INDEX_NONE )
	{
		Next = SecBulls[ i ].Prev;							/* Next Secondary Bullet */

		if( ( SecBulls[ i ].OwnerType == OWNER_SHIP ) && ( SecBulls[ i ].Owner == Owner ) )
		{
			if( ( SecBulls[i].SecType == SEC_MINE ) && ( IsHost ) )	SecAmmoUsed[ SecBulls[i].Weapon ]++;
			DestroySecondary( i, &SecBulls[ i ].Pos );
		}

		// bustage! we are pointing to our selves!
		// most likely we are zero and never initialized
		if(i == Next)
		{
			break;
		}

		i = Next;
	}
}

/*===================================================================
	Procedure	:	Scatter all weapons and powerups
	Input		:	VECTOR	*	Genereal Direction to scatter
				:				weapons ( Normalised )
				:	int16_t		Max Weapons allowed to throw out.
	Output		:	Nothing
===================================================================*/
/* drop the flags the ship carries (capture the flag) */
[[gnu::always_inline]] static inline void ScatterFlags( VECTOR *& Dir, int8_t & PickupNum, VECTOR & DirVector, int16_t & TotalPickups, float & LifeCount, float & Speed, u_int16_t & i, int & team )
{
	if ( CTF && Ships[ WhoIAm ].Object.Flags & SHIP_CarryingFlags )
	{
		for ( team = 0; team < MAX_TEAMS; team++ )
		{
			if ( Ships[ WhoIAm ].Object.Flags & TeamFlagMask[ team ] )
			{
				DirVector.x = ( Dir->x + Random_Jitter() );
				DirVector.y = ( Dir->y + Random_Jitter() );
				DirVector.z = ( Dir->z + Random_Jitter() );
				NormaliseVector( &DirVector );
				PickupNum = TeamFlagPickup[ team ];
				LifeCount = -1.0F;
				Speed = ( (float) Random_Range( (u_int16_t) ( PICKUP_SPEED / 2.0F ) ) ) + ( PICKUP_SPEED / 2.0F );
				i = InitOnePickup( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, WhoIAm, ++Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
				if( ( i != INDEX_NONE ) && ( i != (u_int16_t) -2 ) )
				{
					DropPickupSend( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group ,&DirVector, Speed, PickupNum, Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
					TotalPickups++;
					PickupState.lose( TeamFlagPickup[ team ] );
					Ships[ WhoIAm ].Object.Flags &= ~TeamFlagMask[ team ];
				}
				else
				{
					DebugPrintf( "Unable to scatter %s flag\n", TeamName[ team ] );
				}
			}
		}
	}
}

/* drop the ship's power pods */
[[gnu::always_inline]] static inline void ScatterPowerPods( VECTOR *& Dir, int16_t & MaxPickupsAllowed, int8_t & PickupNum, VECTOR & DirVector, int16_t & TotalPickups, float & LifeCount, float & Speed, u_int16_t & i )
{
	while( Ships[ WhoIAm ].Object.PowerLevel )
	{
		if( TotalPickups < MaxPickupsAllowed )
		{
			if( Ships[ WhoIAm ].Object.PowerLevel >= 3 )
			{
				Ships[ WhoIAm ].Object.PowerLevel -= 3;
				DirVector.x = ( Dir->x + Random_Jitter() );
				DirVector.y = ( Dir->y + Random_Jitter() );
				DirVector.z = ( Dir->z + Random_Jitter() );
				NormaliseVector( &DirVector );
				PickupNum = PICKUP_GoldenPowerPod;
				if( MyGameStatus != STATUS_SinglePlayer ) LifeCount = (float) ( Random_Range( 600 ) + 600 );
				else LifeCount = -1.0F;
				Speed = ( (float) Random_Range( (u_int16_t) ( PICKUP_SPEED / 2.0F ) ) ) + ( PICKUP_SPEED / 2.0F );
				i = InitOnePickup( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, WhoIAm, ++Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
				if( ( i != INDEX_NONE ) && ( i != (u_int16_t) -2 ) )
				{
					DropPickupSend( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
					TotalPickups++;
				}
			}
			else
			{
				Ships[ WhoIAm ].Object.PowerLevel--;
				DirVector.x = ( Dir->x + Random_Jitter() );
				DirVector.y = ( Dir->y + Random_Jitter() );
				DirVector.z = ( Dir->z + Random_Jitter() );
				NormaliseVector( &DirVector );
				PickupNum = PICKUP_PowerPod;
				if( MyGameStatus != STATUS_SinglePlayer ) LifeCount = (float) ( Random_Range( 600 ) + 600 );
				else LifeCount = -1.0F;
				Speed = ( (float) Random_Range( (u_int16_t) ( PICKUP_SPEED / 2.0F ) ) ) + ( PICKUP_SPEED / 2.0F );
				i = InitOnePickup( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, WhoIAm, ++Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
				if( ( i != INDEX_NONE ) && ( i != (u_int16_t) -2 ) )
				{
					DropPickupSend( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
					TotalPickups++;
				}
			}
		}
	}
}

/* drop the ship's nitro */
[[gnu::always_inline]] static inline void ScatterNitro( VECTOR *& Dir, int16_t & MaxPickupsAllowed, int8_t & PickupNum, VECTOR & DirVector, int16_t & TotalPickups, float & LifeCount, float & Speed, u_int16_t & i )
{
	if( NitroFuel )
	{
		if( MyGameStatus == STATUS_SinglePlayer )
		{
			while( NitroFuel )
			{
				if( TotalPickups < MaxPickupsAllowed )
				{
					DirVector.x = ( Dir->x + Random_Jitter() );
					DirVector.y = ( Dir->y + Random_Jitter() );
					DirVector.z = ( Dir->z + Random_Jitter() );
					NormaliseVector( &DirVector );
					PickupNum = PICKUP_Nitro;
					if( MyGameStatus != STATUS_SinglePlayer ) LifeCount = (float) ( Random_Range( 600 ) + 600 );
					else LifeCount = -1.0F;
					Speed = ( (float) Random_Range( (u_int16_t) ( PICKUP_SPEED / 2.0F ) ) ) + ( PICKUP_SPEED / 2.0F );
					i = InitOnePickup( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, WhoIAm, ++Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
					if( ( i != INDEX_NONE ) && ( i != (u_int16_t) -2 ) )
					{
						DropPickupSend( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
						TotalPickups++;
					}
					NitroFuel -= 50.0F;
					if( NitroFuel < 0.0F ) NitroFuel = 0.0F;
				}
				else
				{
					NitroFuelUsed += NitroFuel;
					NitroFuel = 0.0F;
				}
			}
		}
		else
		{
			NitroFuelUsed += NitroFuel;
			NitroFuel = 0.0F;
		}
	}
}

/* drop the stealth mantle */
[[gnu::always_inline]] static inline void ScatterStealthMantle( VECTOR *& Dir, int16_t & MaxPickupsAllowed, int8_t & PickupNum, VECTOR & DirVector, int16_t & TotalPickups, float & LifeCount, float & Speed, u_int16_t & i )
{
	if(	( Ships[ WhoIAm ].Object.Flags & SHIP_Stealth ) )
	{
		Ships[ WhoIAm ].Object.Flags &= ~SHIP_Stealth;
		Ships[ WhoIAm ].StealthTime = 0.0F;

		if( TotalPickups < MaxPickupsAllowed )
		{
			DirVector.x = ( Dir->x + Random_Jitter() );
			DirVector.y = ( Dir->y + Random_Jitter() );
			DirVector.z = ( Dir->z + Random_Jitter() );
			NormaliseVector( &DirVector );
			PickupNum = PICKUP_Mantle;
			if( MyGameStatus != STATUS_SinglePlayer ) LifeCount = (float) ( Random_Range( 600 ) + 600 );
			else LifeCount = -1.0F;
			Speed = ( (float) Random_Range( (u_int16_t) ( PICKUP_SPEED / 2.0F ) ) ) + ( PICKUP_SPEED / 2.0F );
			i = InitOnePickup( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, WhoIAm, ++Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
			if( ( i != INDEX_NONE ) && ( i != (u_int16_t) -2 ) )
			{
				DropPickupSend( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
				TotalPickups++;
			}
		}
		else
		{
			PickupState.owe_stealth();
		}
	}
}

/* drop the orbit pulsars */
[[gnu::always_inline]] static inline void ScatterOrbitPulsars( VECTOR *& Dir, int16_t & MaxPickupsAllowed, int16_t & Count, int8_t & PickupNum, VECTOR & DirVector, int16_t & TotalPickups, float & LifeCount, float & Speed, u_int16_t & i )
{
	if(	( Ships[ WhoIAm ].NumMultiples ) )
	{
		for( Count = 0; Count < Ships[ WhoIAm ].NumMultiples; Count++ )
		{
			if( TotalPickups < MaxPickupsAllowed )
			{
				DirVector.x = ( Dir->x + Random_Jitter() );
				DirVector.y = ( Dir->y + Random_Jitter() );
				DirVector.z = ( Dir->z + Random_Jitter() );
				NormaliseVector( &DirVector );
				PickupNum = PICKUP_Orb;
				if( MyGameStatus != STATUS_SinglePlayer ) LifeCount = (float) ( Random_Range( 600 ) + 600 );
				else LifeCount = -1.0F;
				Speed = ( (float) Random_Range( (u_int16_t) ( PICKUP_SPEED / 2.0F ) ) ) + ( PICKUP_SPEED / 2.0F );
				i = InitOnePickup( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, WhoIAm, ++Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
				if( ( i != INDEX_NONE ) && ( i != (u_int16_t) -2 ) )
				{
					DropPickupSend( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
					TotalPickups++;
				}
			}
			else
			{
				PickupState.owe_orb();
			}

			if( Ships[ WhoIAm ].OrbModels[ Count ] != INDEX_NONE )
			{
				KillUsedModel( Ships[ WhoIAm ].OrbModels[ Count ] );
				Ships[ WhoIAm ].OrbModels[ Count ] = INDEX_NONE;
			}
		}

		Ships[ WhoIAm ].NumMultiples = 0;
	}
}

void SecondaryWeapons::scatter_weapons( VECTOR * Dir, int16_t MaxPickupsAllowed )
{
	int16_t	Count;
	int8_t	PickupNum;
	VECTOR	DirVector;
	int16_t	NumSecWeapons;
	int16_t	TotalPickups = 0;
	float	LifeCount;
	float	Speed;
	u_int16_t	i;
	int		team;

	PickupState.delay_regen( 5.0F * ANIM_SECOND );

	if( MyGameStatus == STATUS_SinglePlayer ) MaxPickupsAllowed = MAXPICKUPS;

	if( ( Ships[ WhoIAm ].Object.Flags & SHIP_SuperNashram ) )
	{

		/* new code */
		/* this code will cause golden to be taken away and regenerate somewhere else */

		/* take away our golden abilities
		   and add golden to the global regen list */
		LoseSuperNashram();

		/* up the count of total pickups dropped */
		TotalPickups++;

		/* end new code */

	}

	if ( BountyHunt && Ships[ WhoIAm ].Object.Flags & SHIP_CarryingBounty )
	{
		DirVector.x = ( Dir->x + Random_Jitter() );
		DirVector.y = ( Dir->y + Random_Jitter() );
		DirVector.z = ( Dir->z + Random_Jitter() );
		NormaliseVector( &DirVector );
		PickupNum = PICKUP_Bounty;
		LifeCount = -1.0F;
		Speed = ( (float) Random_Range( (u_int16_t) ( PICKUP_SPEED / 2.0F ) ) ) + ( PICKUP_SPEED / 2.0F );
		i = InitOnePickup( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, WhoIAm, ++Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
		if( ( i != INDEX_NONE ) && ( i != (u_int16_t) -2 ) )
		{
			DropPickupSend( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group ,&DirVector, Speed, PickupNum, Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
			TotalPickups++;
		}
		PickupState.lose( PICKUP_Bounty );
		Ships[ WhoIAm ].Object.Flags &= ~SHIP_CarryingBounty;
	}

	if ( CaptureTheFlag && Ships[ WhoIAm ].Object.Flags & SHIP_CarryingFlag )
	{
		DirVector.x = ( Dir->x + Random_Jitter() );
		DirVector.y = ( Dir->y + Random_Jitter() );
		DirVector.z = ( Dir->z + Random_Jitter() );
		NormaliseVector( &DirVector );
		PickupNum = PICKUP_Flag;
		LifeCount = -1.0F;
		Speed = ( (float) Random_Range( (u_int16_t) ( PICKUP_SPEED / 2.0F ) ) ) + ( PICKUP_SPEED / 2.0F );
		i = InitOnePickup( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, WhoIAm, ++Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
		if( ( i != INDEX_NONE ) && ( i != (u_int16_t) -2 ) )
		{
			DropPickupSend( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group ,&DirVector, Speed, PickupNum, Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
			TotalPickups++;
		}
		PickupState.lose( PICKUP_Flag );
		Ships[ WhoIAm ].Object.Flags &= ~SHIP_CarryingFlag;
	}

	ScatterFlags( Dir, PickupNum, DirVector, TotalPickups, LifeCount, Speed, i, team );

	for( Count = 1; Count < MAXPRIMARYWEAPONS; Count++ )
	{
		if( Primaries.got_weapon( Count ) && ( TotalPickups < MaxPickupsAllowed ) )
		{
			DirVector.x = ( Dir->x + Random_Jitter() );
			DirVector.y = ( Dir->y + Random_Jitter() );
			DirVector.z = ( Dir->z + Random_Jitter() );
			NormaliseVector( &DirVector );
			PickupNum = ( PICKUP_Trojax + ( Count - 1 ) );
			if( MyGameStatus != STATUS_SinglePlayer ) LifeCount = (float) ( Random_Range( 600 ) + 600 );
			else LifeCount = -1.0F;
			Speed = ( (float) Random_Range( (u_int16_t) ( PICKUP_SPEED / 2.0F ) ) ) + ( PICKUP_SPEED / 2.0F );
			i = InitOnePickup( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, WhoIAm, ++Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
			if( ( i != INDEX_NONE ) && ( i != (u_int16_t) -2 ) )
			{
				DropPickupSend( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group ,&DirVector, Speed, PickupNum, Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
				TotalPickups++;
			}
			Primaries.take_weapon( Count );
		}
	}

	ScatterPowerPods( Dir, MaxPickupsAllowed, PickupNum, DirVector, TotalPickups, LifeCount, Speed, i );

	Ships[ WhoIAm ].Object.PowerLevel = 0;

	if( TotalPickups < MaxPickupsAllowed )
	{
		DirVector.x = ( Dir->x + Random_Jitter() );
		DirVector.y = ( Dir->y + Random_Jitter() );
		DirVector.z = ( Dir->z + Random_Jitter() );
		NormaliseVector( &DirVector );
		PickupNum = PICKUP_Shield;
		if( MyGameStatus != STATUS_SinglePlayer ) LifeCount = (float) ( Random_Range( 600 ) + 600 );
		else LifeCount = -1.0F;
		Speed = ( (float) Random_Range( (u_int16_t) ( PICKUP_SPEED / 2.0F ) ) ) + ( PICKUP_SPEED / 2.0F );
		i = InitOnePickup( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, WhoIAm, ++Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
		if( ( i != INDEX_NONE ) && ( i != (u_int16_t) -2 ) )
		{
			DropPickupSend( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
			TotalPickups++;
		}
	}

	NumSecWeapons = GenerateSecondaryPickups( (int16_t) ( MaxPickupsAllowed - TotalPickups ) );

	for( Count = 0; Count < NumSecWeapons; Count++ )
	{
		DirVector.x = ( Dir->x + Random_Jitter() );
		DirVector.y = ( Dir->y + Random_Jitter() );
		DirVector.z = ( Dir->z + Random_Jitter() );
		NormaliseVector( &DirVector );
		PickupNum = SecWeaponsGot[ Count ];
		if( MyGameStatus != STATUS_SinglePlayer ) LifeCount = (float) ( Random_Range( 600 ) + 600 );
		else LifeCount = -1.0F;
		Speed = ( (float) Random_Range( (u_int16_t) ( PICKUP_SPEED / 2.0F ) ) ) + ( PICKUP_SPEED / 2.0F );
		i = InitOnePickup( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, WhoIAm, ++Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
		if( ( i != INDEX_NONE ) && ( i != (u_int16_t) -2 ) )
		{
			DropPickupSend( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
			TotalPickups++;
		}
	}

	ScatterNitro( Dir, MaxPickupsAllowed, PickupNum, DirVector, TotalPickups, LifeCount, Speed, i );

	ScatterStealthMantle( Dir, MaxPickupsAllowed, PickupNum, DirVector, TotalPickups, LifeCount, Speed, i );

	if(	Ships[ WhoIAm ].Invul && PickupState.invul_from_pickup() )
	{
		Ships[ WhoIAm ].Invul = false;
		Ships[ WhoIAm ].InvulTimer = 0.0F;
		PickupState.owe_invul();
		PickupState.end_pickup_invul();
	}

	ScatterOrbitPulsars( Dir, MaxPickupsAllowed, Count, PickupNum, DirVector, TotalPickups, LifeCount, Speed, i );

	Ships[ WhoIAm ].Primary = PULSAR;
	Ships[ WhoIAm ].Secondary = MUGMISSILE;
}

#ifdef EDITION_REMASTER
/* The weapon a KEX secondary slot holds and the 1998 pickup that stands
 * for it (the pickups generate_pickups drops). */
struct SCATTERKEXSECONDARY {
	int8_t	Weapon;
	int8_t	Pickup;
};

/* Forsaken Remastered's droppable weapons in its slot order (the
 * selectSlot values of defs/primaryWeaponInfo.txt and
 * secondaryWeaponInfo.txt; the Pulsar is bDefault and never dropped).
 * KEX has no Thief missile or Spider mine slot, so those are kept. */
static constexpr int8_t ScatterKexPrimaries[] = {
	SUSS_GUN, TRANSPULSE_CANNON, TROJAX, LASER, PYROLITE_RIFLE
};
static constexpr SCATTERKEXSECONDARY ScatterKexSecondaries[] = {
	{ MUGMISSILE, PICKUP_Mugs },
	{ SOLARISMISSILE, PICKUP_HeatseakerPickup },
	{ SCATTERMISSILE, PICKUP_Scatter },
	{ MULTIPLEMISSILE, PICKUP_Launcher },
	{ GRAVGONMISSILE, PICKUP_Gravgon },
	{ TITANSTARMISSILE, PICKUP_TitanStar },
	{ PURGEMINE, PICKUP_PurgePickup },
	{ PINEMINE, PICKUP_PinePickup },
	{ QUANTUMMINE, PICKUP_QuantumPickup },
};

/* throw one pickup out of the local ship, as scatter_weapons does; KEX
 * counts every item it scatters whether or not the pickup spawns */
static void ScatterKexDrop( VECTOR * Dir, int16_t PickupNum, int16_t & Total )
{
	VECTOR		DirVector;
	float		Speed;
	float		LifeCount;
	u_int16_t	i;

	DirVector.x = ( Dir->x + Random_Jitter() );
	DirVector.y = ( Dir->y + Random_Jitter() );
	DirVector.z = ( Dir->z + Random_Jitter() );
	NormaliseVector( &DirVector );
	if( MyGameStatus != STATUS_SinglePlayer ) LifeCount = (float) ( Random_Range( 600 ) + 600 );
	else LifeCount = -1.0F;
	Speed = ( (float) Random_Range( (u_int16_t) ( PICKUP_SPEED / 2.0F ) ) ) + ( PICKUP_SPEED / 2.0F );
	i = InitOnePickup( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, WhoIAm, ++Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
	if( ( i != INDEX_NONE ) && ( i != (u_int16_t) -2 ) )
		DropPickupSend( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
	Total++;
}

/*===================================================================
	Procedure	:	Scatter the local ship's items the way Forsaken
				:	Remastered does when a scatter missile hits it
	Input		:	VECTOR	*	Direction to throw them
				:	int16_t		Most items to throw out
	Output		:	Nothing

	kexPlayer::ScatterItems (0x0071ec40), which kexPuppet::OnScatter
	(0x0072a010) calls with 10. Items go in this order, each only while
	fewer than MaxItems have gone: every primary but the Pulsar; a shield
	pickup if the ship is dead, or is hit again while the "just scattered"
	timer from the last scatter runs and has shield; each secondary that has
	ammo, in slot order (one pickup, and the whole weapon and its ammo go);
	power pods (the power level drops by each one thrown); nitro (one
	pickup per 50 fuel, and all the fuel goes even past the cap); the
	stealth mantle and pickup invulnerability (lost even past the cap);
	orbit pulsars (only the ones thrown go). Weapons past the cap stay.
	Afterwards that timer runs for KEX_SCATTER_TIME; while it runs the
	ship collects no pickups (kexPuppet::CheckPickups 0x0072aca0,
	CheckPickup through just_scattered).
	The multiplayer-only golden pod, bounty and flag steps are left out:
	enemies, and so this hit, only exist in single player.
===================================================================*/
void SecondaryWeapons::scatter_items_kex( VECTOR * Dir, int16_t MaxItems )
{
	int16_t		Total = 0;
	int			Count;
	int8_t		Weapon;
	u_int16_t	Orb;

	PickupState.delay_regen( 5.0F * ANIM_SECOND );

	for( Count = 0; Count < (int) ( sizeof( ScatterKexPrimaries ) / sizeof( ScatterKexPrimaries[ 0 ] ) ); Count++ )
	{
		Weapon = ScatterKexPrimaries[ Count ];
		if( ( Total < MaxItems ) && Primaries.got_weapon( Weapon ) )
		{
			ScatterKexDrop( Dir, PICKUP_Trojax + ( Weapon - 1 ), Total );
			Primaries.take_weapon( Weapon );
		}
	}

	/* ScatterItems 0x0071eee2..0x0071ef06: a dead ship, or one still on the
	 * "just scattered" timer from an earlier scatter that has shield */
	if( ( Total < MaxItems ) && ( ( Ships[ WhoIAm ].Object.Mode != NORMAL_MODE ) ||
		( ( KexScatterTimer > 0.0F ) && ( Ships[ WhoIAm ].Object.Shield > 0.0F ) ) ) )
		ScatterKexDrop( Dir, PICKUP_Shield, Total );

	for( Count = 0; Count < (int) ( sizeof( ScatterKexSecondaries ) / sizeof( ScatterKexSecondaries[ 0 ] ) ); Count++ )
	{
		Weapon = ScatterKexSecondaries[ Count ].Weapon;
		if( ( Total < MaxItems ) && SecondaryWeaponsGot[ Weapon ] && ( SecondaryAmmo[ Weapon ] >= 1 ) )
		{
			ScatterKexDrop( Dir, ScatterKexSecondaries[ Count ].Pickup, Total );
			SecondaryAmmo[ Weapon ] = 0;
			SecondaryWeaponsGot[ Weapon ] = 0;
		}
	}

	while( ( Total < MaxItems ) && Ships[ WhoIAm ].Object.PowerLevel )
	{
		Ships[ WhoIAm ].Object.PowerLevel--;
		ScatterKexDrop( Dir, PICKUP_PowerPod, Total );
	}

	while( NitroFuel > 0.0F )
	{
		if( Total < MaxItems )
		{
			ScatterKexDrop( Dir, PICKUP_Nitro, Total );
			NitroFuel -= 50.0F;
		}
		else
		{
			NitroFuelUsed += NitroFuel;
			NitroFuel = 0.0F;
		}
	}
	NitroFuel = 0.0F;

	if( Ships[ WhoIAm ].Object.Flags & SHIP_Stealth )
	{
		if( Total < MaxItems ) ScatterKexDrop( Dir, PICKUP_Mantle, Total );
		Ships[ WhoIAm ].Object.Flags &= ~SHIP_Stealth;
		Ships[ WhoIAm ].StealthTime = 0.0F;
	}

	if( Ships[ WhoIAm ].Invul && PickupState.invul_from_pickup() )
	{
		if( Total < MaxItems ) ScatterKexDrop( Dir, PICKUP_Inv, Total );
		Ships[ WhoIAm ].Invul = false;
		Ships[ WhoIAm ].InvulTimer = 0.0F;
		PickupState.end_pickup_invul();
	}

	while( ( Total < MaxItems ) && Ships[ WhoIAm ].NumMultiples )
	{
		ScatterKexDrop( Dir, PICKUP_Orb, Total );
		Orb = --Ships[ WhoIAm ].NumMultiples;
		if( Ships[ WhoIAm ].OrbModels[ Orb ] != INDEX_NONE )
		{
			KillUsedModel( Ships[ WhoIAm ].OrbModels[ Orb ] );
			Ships[ WhoIAm ].OrbModels[ Orb ] = INDEX_NONE;
		}
	}

	if( !Primaries.got_weapon( Ships[ WhoIAm ].Primary ) ) Ships[ WhoIAm ].Primary = PULSAR;
	if( !SecondaryAmmo[ Ships[ WhoIAm ].Secondary ] ) Ships[ WhoIAm ].Secondary = MUGMISSILE;

	KexScatterTimer = KEX_SCATTER_TIME;
}
#endif

/*===================================================================
	Procedure	:	Create List of Pickups from secondary weapons
	Input		:	Nothing
	Output		:	int16_t		Number of generated pickups
===================================================================*/
int16_t SecondaryWeapons::generate_pickups( int16_t NumAllowed )
{
	int16_t	NumSecWeapons = 0;
	int16_t	Count = 0;

	while( SecondaryAmmo[ QUANTUMMINE ] )
	{
		if( NumAllowed > 0 )
		{
			SecWeaponsGot[ NumSecWeapons ] = PICKUP_QuantumPickup;
			SecondaryAmmo[ QUANTUMMINE ]--;
			NumSecWeapons++;
			NumAllowed--;
		}
		else
		{
			SecAmmoUsed[ QUANTUMMINE ] += SecondaryAmmo[ QUANTUMMINE ];
			SecondaryAmmo[ QUANTUMMINE ] = 0;
		}
	}

	while( SecondaryAmmo[ SPIDERMINE ] )
	{
		if( NumAllowed > 0 )
		{
			SecWeaponsGot[ NumSecWeapons ] = PICKUP_SpiderPod;
			SecondaryAmmo[ SPIDERMINE ]--;
			NumSecWeapons++;
			NumAllowed--;
		}
		else
		{
			SecAmmoUsed[ SPIDERMINE ] += SecondaryAmmo[ SPIDERMINE ];
			SecondaryAmmo[ SPIDERMINE ] = 0;
		}
	}

	while( SecondaryAmmo[ GRAVGONMISSILE ] )
	{
		if( NumAllowed > 0 )
		{
			SecWeaponsGot[ NumSecWeapons ] = PICKUP_Gravgon;
			SecondaryAmmo[ GRAVGONMISSILE ]--;
			NumSecWeapons++;
			NumAllowed--;
		}
		else
		{
			SecAmmoUsed[ GRAVGONMISSILE ] += SecondaryAmmo[ GRAVGONMISSILE ];
			SecondaryAmmo[ GRAVGONMISSILE ]	= 0;
		}
	}

	while( SecondaryAmmo[ TITANSTARMISSILE ] )
	{
		if( NumAllowed > 0 )
		{
			SecWeaponsGot[ NumSecWeapons ] = PICKUP_TitanStar;
			SecondaryAmmo[ TITANSTARMISSILE ]--;
			NumSecWeapons++;
			NumAllowed--;
		}
		else
		{
			SecAmmoUsed[ TITANSTARMISSILE ] += SecondaryAmmo[ TITANSTARMISSILE ];
			SecondaryAmmo[ TITANSTARMISSILE ] = 0;
		}
	}

	while( SecondaryAmmo[ SCATTERMISSILE ] )
	{
		if( NumAllowed > 0 )
		{
			SecWeaponsGot[ NumSecWeapons ] = PICKUP_Scatter;
			SecondaryAmmo[ SCATTERMISSILE ]--;
			NumSecWeapons++;
			NumAllowed--;
		}
		else
		{
			SecAmmoUsed[ SCATTERMISSILE ] += SecondaryAmmo[ SCATTERMISSILE ];
			SecondaryAmmo[ SCATTERMISSILE ] = 0;
		}
	}

	while( SecondaryAmmo[ THIEFMISSILE ] )
	{
		if( NumAllowed > 0 )
		{
			SecWeaponsGot[ NumSecWeapons ] = PICKUP_Thief;
			SecondaryAmmo[ THIEFMISSILE ]--;
			NumSecWeapons++;
			NumAllowed--;
		}
		else
		{
			SecAmmoUsed[ THIEFMISSILE ] += SecondaryAmmo[ THIEFMISSILE ];
			SecondaryAmmo[ THIEFMISSILE ] = 0;
		}
	}

	while( SecondaryAmmo[ MULTIPLEMISSILE ] )
	{
		if( ( NumAllowed > 0 ) && ( SecondaryAmmo[ MULTIPLEMISSILE ] >= 50 ) )
		{
			SecWeaponsGot[ NumSecWeapons ] = PICKUP_Launcher;
			SecondaryAmmo[ MULTIPLEMISSILE ] -= 50;
			if( SecondaryAmmo[ MULTIPLEMISSILE ] < 0 ) SecondaryAmmo[ MULTIPLEMISSILE ] = 0;
			NumSecWeapons++;
			NumAllowed--;
		}
		else
		{
			SecAmmoUsed[ MULTIPLEMISSILE ] += SecondaryAmmo[ MULTIPLEMISSILE ];
			SecondaryAmmo[ MULTIPLEMISSILE ] = 0;
		}
	}

	while( SecondaryAmmo[ SOLARISMISSILE ] )
	{
		if( ( NumAllowed > 0 ) && ( SecondaryAmmo[ SOLARISMISSILE ] >= 3 ) )
		{
			SecWeaponsGot[ NumSecWeapons ] = PICKUP_HeatseakerPickup;
			SecondaryAmmo[ SOLARISMISSILE ] -= 3;
			if( SecondaryAmmo[ SOLARISMISSILE ] < 0 ) SecondaryAmmo[ SOLARISMISSILE ] = 0;
			NumSecWeapons++;
			NumAllowed--;
		}
		else
		{
			SecAmmoUsed[ SOLARISMISSILE ] += SecondaryAmmo[ SOLARISMISSILE ];
			SecondaryAmmo[ SOLARISMISSILE ] = 0;
		}
	}

	while( SecondaryAmmo[ PINEMINE ] )
	{
		if( ( NumAllowed > 0 ) && ( SecondaryAmmo[ PINEMINE ] >= 3 ) )
		{
			SecWeaponsGot[ NumSecWeapons ] = PICKUP_PinePickup;
			SecondaryAmmo[ PINEMINE ] -= 3;
			if( SecondaryAmmo[ PINEMINE ] < 0 ) SecondaryAmmo[ PINEMINE ] = 0;
			NumSecWeapons++;
			NumAllowed--;
		}
		else
		{
			SecAmmoUsed[ PINEMINE ] += SecondaryAmmo[ PINEMINE ];
			SecondaryAmmo[ PINEMINE ] = 0;
		}
	}

	while( SecondaryAmmo[ MUGMISSILE ] )
	{
		if( ( NumAllowed > 0 ) && ( SecondaryAmmo[ MUGMISSILE ] >= 3 ) )
		{
			SecWeaponsGot[ NumSecWeapons ] = PICKUP_Mugs;
			SecondaryAmmo[ MUGMISSILE ] -= 3;
			if( SecondaryAmmo[ MUGMISSILE ] < 0 ) SecondaryAmmo[ MUGMISSILE ] = 0;
			NumSecWeapons++;
			NumAllowed--;
		}
		else
		{
			SecAmmoUsed[ MUGMISSILE ] += SecondaryAmmo[ MUGMISSILE ];
			SecondaryAmmo[ MUGMISSILE ] = 0;
		}
	}

	while( SecondaryAmmo[ PURGEMINE ] )
	{
		if( ( NumAllowed > 0 ) && ( SecondaryAmmo[ PURGEMINE ] >= 3 ) )
		{
			SecWeaponsGot[ NumSecWeapons ] = PICKUP_PurgePickup;
			SecondaryAmmo[ PURGEMINE ] -= 3;
			if( SecondaryAmmo[ PURGEMINE ] < 0 ) SecondaryAmmo[ PURGEMINE ] = 0;
			NumSecWeapons++;
			NumAllowed--;
		}
		else
		{
			SecAmmoUsed[ PURGEMINE ] += SecondaryAmmo[ PURGEMINE ];
			SecondaryAmmo[ PURGEMINE ] = 0;
		}
	}

	for( Count = 0; Count < MAXSECONDARYWEAPONS; Count++ )
	{
		SecondaryWeaponsGot[ Count ] = 0;
	}
	return NumSecWeapons;
}


/*===================================================================
	Procedure	:	Get Current Secondary Ammo Level
	Input		:	Nothing
	Output		:	int16_t	Ammo Number
===================================================================*/
int16_t SecondaryWeapons::cur_ammo()
{
	return( SecondaryAmmo[ Ships[ WhoIAm ].Secondary ] );
}

/*===================================================================
	Procedure	:	Auto-select the next secondary of the same kind
				:	( missile / mine ) when the current one runs out
	Input		:	Nothing
	Output		:	void
===================================================================*/
void SecondaryWeapons::select_control()
{
	int16_t	Count;
	u_int16_t	CurrentSecType, NewSecType;

	CurrentSecType = SecondaryWeaponAttribs[ Ships[ WhoIAm ].Secondary ].SecType;

	if( player_config->secondary_priority[ Ships[ WhoIAm ].Secondary ] != -1 )
	{
		if( !SecondaryAmmo[ Ships[ WhoIAm ].Secondary ] )
		{
			for( Count = 0; Count < MAXSECONDARYWEAPONS; Count++ )
			{
				if( player_config->secondary_order[ Count ] != -1 )
				{
					if( SecondaryWeaponsGot[ player_config->secondary_order[ Count ] ] )
					{
						if( SecondaryAmmo[ player_config->secondary_order[ Count ] ] )
						{
							NewSecType = SecondaryWeaponAttribs[ player_config->secondary_order[ Count ] ].SecType;
							if( CurrentSecType == NewSecType )
							{
								Ships[ WhoIAm ].Secondary = (BYTE) player_config->secondary_order[ Count ];
								return;
							}
						}
					}
				}
			}
		}
	}
}

/*===================================================================
	Procedure	:	Get best mine you have
	Input		:	Nothing
	Output		:	u_int16_t	Mine ( -1 None )
===================================================================*/
u_int16_t SecondaryWeapons::best_mine()
{
	u_int16_t	Mine = INDEX_NONE;
	int16_t	Count = 0;
	u_int16_t	Weapon;
	u_int16_t	Type;

	Type = SecondaryWeaponAttribs[ Ships[ WhoIAm ].Secondary ].SecType;

	if( ( Type == SEC_MINE ) && ( SecondaryAmmo[ Ships[ WhoIAm ].Secondary ] ) )
	{
		Mine = Ships[ WhoIAm ].Secondary;
	}
	else
	{
		while( ( Count < MAXSECONDARYWEAPONS ) && ( Mine == INDEX_NONE ) )
		{
			Weapon = player_config->secondary_order[ Count ];

			if( Weapon != INDEX_NONE )
			{
				Type = SecondaryWeaponAttribs[ Weapon ].SecType;

				if( Type == SEC_MINE )
				{
					if( SecondaryAmmo[ Weapon ] )
					{
						Mine = Weapon;
					}
				}
			}
			Count++;
		}
	}

	return( Mine );
}

/*===================================================================
	Procedure	:	Drop best mine you have
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void SecondaryWeapons::drop_mine()
{
	u_int16_t	Mine;
	VECTOR	UpVector;
	VECTOR	Pos;
	VECTOR	Dir;
	VECTOR	DropVector;

	Mine = GetBestMine();

	if( Mine == INDEX_NONE ) return;

	ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &Forward, &Dir );
	ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &SlideUp, &UpVector );		/* Calc Up Vector */

	switch( Mine )
	{

		/*===================================================================
						Drop Behind
		===================================================================*/
	case PURGEMINE:
		DropVector.x = 0.0F;
		DropVector.y = 0.0F;
		DropVector.z = -1.0F;

		ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
		Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
		Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
		Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
		InitOneSecBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].SecBullIdCount,
						Ships[WhoIAm].Object.Group, &Ships[ WhoIAm ].Object.Pos,
						&Pos, &Dir, &UpVector, &DropVector, (BYTE) Mine, true );
		break;

		/*===================================================================
						Drop Behind
		===================================================================*/
	case PINEMINE:
		DropVector.x = 0.0F;
		DropVector.y = 0.0F;
		DropVector.z = -1.0F;

		ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
		Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
		Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
		Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
		InitOneSecBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].SecBullIdCount,
						Ships[WhoIAm].Object.Group, &Ships[ WhoIAm ].Object.Pos,
						&Pos, &Dir, &UpVector, &DropVector, (BYTE) Mine, true );
		break;

		/*===================================================================
						Drop Behind
		===================================================================*/
	case QUANTUMMINE:
		DropVector.x = 0.0F;
		DropVector.y = 0.0F;
		DropVector.z = -1.0F;

		ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
		Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
		Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
		Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
		InitOneSecBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].SecBullIdCount,
						Ships[WhoIAm].Object.Group, &Ships[ WhoIAm ].Object.Pos,
						&Pos, &Dir, &UpVector, &DropVector, (BYTE) Mine, true );
		break;

		/*===================================================================
						Drop Behind
		===================================================================*/
	case SPIDERMINE:
		DropVector.x = 0.0F;
		DropVector.y = 0.0F;
		DropVector.z = -1.0F;

		ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
		Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
		Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
		Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
		InitOneSecBull( OWNER_SHIP, WhoIAm, ++Ships[ WhoIAm ].SecBullIdCount,
						Ships[WhoIAm].Object.Group, &Ships[ WhoIAm ].Object.Pos,
						&Pos, &Dir, &UpVector, &DropVector, (BYTE) Mine, true );
		break;
	}
}

u_int16_t		SecondaryWeapons::TargScrPolys[ 4 ] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };
int			SecondaryWeapons::TeamColours[ 4 ] = { 1, 2, 3 ,4 };

/*===================================================================
	Procedure	:	Get Final Matrix
	Input		:	MATRIX	*	Final Matrix
	Output		:	Nothing
===================================================================*/
void GetFinalMatrix( MATRIX * FinalMatrix )
{
	VECTOR	Trans;
	VECTOR	Trans2;
	MATRIX	TempMatrix;

	Trans.x = -CurrentCamera.Pos.x;
	Trans.y = -CurrentCamera.Pos.y;
	Trans.z = -CurrentCamera.Pos.z;
	ApplyMatrix( &CurrentCamera.InvMat, &Trans, &Trans2 );			/* Set Translation */

	TempMatrix = CurrentCamera.Mat;
	TempMatrix._41 = Trans2.x;
	TempMatrix._42 = Trans2.y;
	TempMatrix._43 = Trans2.z;

	MatrixMultiply( &TempMatrix, &ProjMatrix, FinalMatrix );
}

/*===================================================================
	Procedure	:	Targeting Computer
	Input		:	u_int16_t	ClosestShip
				:	u_int16_t	ClosestEnemy
	Output		:	Nothing
===================================================================*/
void SecondaryWeapons::targeting_computer( u_int16_t ClosestShip, u_int16_t ClosestEnemy )
{
	MATRIX	FinalMatrix;
	VECTOR	LastPos;
	VECTOR	TempVector;
	VECTOR	TextPos;
	float	Distance;
	float	Time;

	GetFinalMatrix( &FinalMatrix );

	if( TargetComputerOn && ( ClosestShip != INDEX_NONE ) )
	{
		if( HitBox == INDEX_NONE )
		{
			HitBox = FindFreeScrPoly();
			if( HitBox != INDEX_NONE )
			{
				AddScrPolyToTPage( HitBox, GetTPage( Target_Header, 0 ) );
			}
			Conv3DTo2D( &Ships[ ClosestShip ].Object.Pos, &LastPos, &FinalMatrix );
		}
		else
		{
			LastPos = ScrPolys[ HitBox ].Pos;
		}

		if( HitBox != INDEX_NONE )
		{
			TempVector.x = ( Ships[	ClosestShip ].Object.Pos.x - Ships[ WhoIAm ].Object.Pos.x );
			TempVector.y = ( Ships[	ClosestShip ].Object.Pos.y - Ships[ WhoIAm ].Object.Pos.y );
			TempVector.z = ( Ships[	ClosestShip ].Object.Pos.z - Ships[ WhoIAm ].Object.Pos.z );
			Distance = VectorLength( &TempVector );
			Time = ( Distance / PrimaryWeaponAttribs[ Ships[ WhoIAm ].Primary ].Speed[ Ships[ WhoIAm ].Object.PowerLevel ]	);
			TempVector.x = ( Ships[ ClosestShip ].Object.Pos.x + ( Ships[ ClosestShip ].Move_Off.x * Time ) );
			TempVector.y = ( Ships[ ClosestShip ].Object.Pos.y + ( Ships[ ClosestShip ].Move_Off.y * Time ) );
			TempVector.z = ( Ships[ ClosestShip ].Object.Pos.z + ( Ships[ ClosestShip ].Move_Off.z * Time ) );

			Conv3DTo2D( &TempVector, &TextPos, &FinalMatrix );

			TempVector.x = ( ( TextPos.x - LastPos.x ) ) / 3.0F;
			TempVector.y = ( ( TextPos.y - LastPos.y ) ) / 3.0F;
			TextPos.x = ( LastPos.x + TempVector.x );
			TextPos.y = ( LastPos.y + TempVector.y );

			ScrPolys[ HitBox ].Flags = SCRFLAG_Nothing;
			ScrPolys[ HitBox ].Type = SCRTYPE_Normal;
			ScrPolys[ HitBox ].Pos.x = TextPos.x;
			ScrPolys[ HitBox ].Pos.y = TextPos.y;
			ScrPolys[ HitBox ].R = 255;
			ScrPolys[ HitBox ].G = 255;
			ScrPolys[ HitBox ].B = 255;
			ScrPolys[ HitBox ].Trans = 255;
			ScrPolys[ HitBox ].SeqNum = ScrSeq::Nothing;
			ScrPolys[ HitBox ].Frame = 4.0F;
			ScrPolys[ HitBox ].Frm_Info = &Target_Header;
			ScrPolys[ HitBox ].Xscale = 1.0F;
			ScrPolys[ HitBox ].Yscale = 1.0F;
		}
	}
	else
	{
		if( TargetComputerOn && ( ClosestEnemy != INDEX_NONE ) )
		{
			if( HitBox == INDEX_NONE )
			{
				HitBox = FindFreeScrPoly();
				if( HitBox != INDEX_NONE )
				{
					AddScrPolyToTPage( HitBox, GetTPage( Target_Header, 0 ) );
				}
				Conv3DTo2D( &Enemies[ ClosestEnemy ].Object.Pos, &LastPos, &FinalMatrix );
			}
			else
			{
				LastPos = ScrPolys[ HitBox ].Pos;
			}

			if( HitBox != INDEX_NONE )
			{
				TempVector.x = ( Enemies[ ClosestEnemy ].Object.Pos.x - Ships[ WhoIAm ].Object.Pos.x );
				TempVector.y = ( Enemies[ ClosestEnemy ].Object.Pos.y - Ships[ WhoIAm ].Object.Pos.y );
				TempVector.z = ( Enemies[ ClosestEnemy ].Object.Pos.z - Ships[ WhoIAm ].Object.Pos.z );
				Distance = VectorLength( &TempVector );
				Time = ( Distance / PrimaryWeaponAttribs[ Ships[ WhoIAm ].Primary ].Speed[ Ships[ WhoIAm ].Object.PowerLevel ]	);
				TempVector.x = ( Enemies[ ClosestEnemy ].Object.Pos.x ); //+ ( Enemies[ ClosestEnemy ].Move_Off.x * Time ) );
				TempVector.y = ( Enemies[ ClosestEnemy ].Object.Pos.y ); //+ ( Enemies[ ClosestEnemy ].Move_Off.y * Time ) );
				TempVector.z = ( Enemies[ ClosestEnemy ].Object.Pos.z ); //+ ( Enemies[ ClosestEnemy ].Move_Off.z * Time ) );

				Conv3DTo2D( &TempVector, &TextPos, &FinalMatrix );

				TempVector.x = ( ( TextPos.x - LastPos.x ) ) / 3.0F;
				TempVector.y = ( ( TextPos.y - LastPos.y ) ) / 3.0F;
				TextPos.x = ( LastPos.x + TempVector.x );
				TextPos.y = ( LastPos.y + TempVector.y );

				ScrPolys[ HitBox ].Flags = SCRFLAG_Nothing;
				ScrPolys[ HitBox ].Type = SCRTYPE_Normal;
				ScrPolys[ HitBox ].Pos.x = TextPos.x;
				ScrPolys[ HitBox ].Pos.y = TextPos.y;
				ScrPolys[ HitBox ].R = 255;
				ScrPolys[ HitBox ].G = 255;
				ScrPolys[ HitBox ].B = 255;
				ScrPolys[ HitBox ].Trans = 255;
				ScrPolys[ HitBox ].SeqNum = ScrSeq::Nothing;
				ScrPolys[ HitBox ].Frame = 4.0F;
				ScrPolys[ HitBox ].Frm_Info = &Target_Header;
				ScrPolys[ HitBox ].Xscale = 1.0F;
				ScrPolys[ HitBox ].Yscale = 1.0F;
			}
		}
		else
		{
			if( HitBox != INDEX_NONE )
			{
				KillUsedScrPoly( HitBox );
				HitBox = INDEX_NONE;
			}
		}
	}
}

/*===================================================================
	Procedure	:	Heatseaker Target
	Input		:	u_int16_t	ClosestShip
				:	u_int16_t	ClosestEnemy
	Output		:	Nothing
===================================================================*/
void SecondaryWeapons::heatseeker_target( u_int16_t ClosestShip, u_int16_t ClosestEnemy )
{
	int16_t	Count;
	bool	TempFlag;
	VECTOR	Trans;
	VECTOR	Trans2;
	VECTOR	Pos1, Pos2, Pos3, Pos4;
	VECTOR	TextPos1, TextPos2, TextPos3, TextPos4;
	MATRIX	FinalMatrix;

	if( ClosestShip != INDEX_NONE )
	{
		GetFinalMatrix( &FinalMatrix );

		ApplyMatrix( &CurrentCamera.Mat, &SlideUp, &Trans );
		ApplyMatrix( &CurrentCamera.Mat, &SlideRight, &Trans2 );

		Pos1.x = ( Ships[ ClosestShip ].Object.Pos.x + ( Trans.x * SHIP_RADIUS ) - ( Trans2.x * SHIP_RADIUS ) );
		Pos1.y = ( Ships[ ClosestShip ].Object.Pos.y + ( Trans.y * SHIP_RADIUS ) - ( Trans2.y * SHIP_RADIUS ) );
		Pos1.z = ( Ships[ ClosestShip ].Object.Pos.z + ( Trans.z * SHIP_RADIUS ) - ( Trans2.z * SHIP_RADIUS ) );

		Pos2.x = ( Ships[ ClosestShip ].Object.Pos.x + ( Trans.x * SHIP_RADIUS ) + ( Trans2.x * SHIP_RADIUS ) );
		Pos2.y = ( Ships[ ClosestShip ].Object.Pos.y + ( Trans.y * SHIP_RADIUS ) + ( Trans2.y * SHIP_RADIUS ) );
		Pos2.z = ( Ships[ ClosestShip ].Object.Pos.z + ( Trans.z * SHIP_RADIUS ) + ( Trans2.z * SHIP_RADIUS ) );

		Pos3.x = ( Ships[ ClosestShip ].Object.Pos.x - ( Trans.x * SHIP_RADIUS ) + ( Trans2.x * SHIP_RADIUS ) );
		Pos3.y = ( Ships[ ClosestShip ].Object.Pos.y - ( Trans.y * SHIP_RADIUS ) + ( Trans2.y * SHIP_RADIUS ) );
		Pos3.z = ( Ships[ ClosestShip ].Object.Pos.z - ( Trans.z * SHIP_RADIUS ) + ( Trans2.z * SHIP_RADIUS ) );

		Pos4.x = ( Ships[ ClosestShip ].Object.Pos.x - ( Trans.x * SHIP_RADIUS ) - ( Trans2.x * SHIP_RADIUS ) );
		Pos4.y = ( Ships[ ClosestShip ].Object.Pos.y - ( Trans.y * SHIP_RADIUS ) - ( Trans2.y * SHIP_RADIUS ) );
		Pos4.z = ( Ships[ ClosestShip ].Object.Pos.z - ( Trans.z * SHIP_RADIUS ) - ( Trans2.z * SHIP_RADIUS ) );

		Conv3DTo2D( &Pos1, &TextPos1, &FinalMatrix );
		Conv3DTo2D( &Pos2, &TextPos2, &FinalMatrix );
		Conv3DTo2D( &Pos3, &TextPos3, &FinalMatrix );
		Conv3DTo2D( &Pos4, &TextPos4, &FinalMatrix );

		if( TargScrPolys[ 0 ] == INDEX_NONE )
		{
			TempFlag = true;

			for( Count = 0; Count < 4; Count++ )
			{
				TargScrPolys[ Count ] = FindFreeScrPoly();

				if( TargScrPolys[ Count ] == INDEX_NONE )
				{
					TempFlag = false;
				}
				else
				{
					AddScrPolyToTPage( TargScrPolys[ Count ], GetTPage( Target_Header, 0 ) );
				}
			}

			if( TempFlag )
			{
				for( Count = 0; Count < 4; Count++ )
				{
					ScrPolys[ TargScrPolys[ Count ] ].Flags = SCRFLAG_Nothing;
					ScrPolys[ TargScrPolys[ Count ] ].Type = SCRTYPE_Normal;
					ScrPolys[ TargScrPolys[ Count ] ].R = 255;
					ScrPolys[ TargScrPolys[ Count ] ].G = 255;
					ScrPolys[ TargScrPolys[ Count ] ].B = 255;
					ScrPolys[ TargScrPolys[ Count ] ].SeqNum = ScrSeq::Nothing;
					ScrPolys[ TargScrPolys[ Count ] ].Trans = 255;
					ScrPolys[ TargScrPolys[ Count ] ].Frame = (float) Count;
					ScrPolys[ TargScrPolys[ Count ] ].Frm_Info = &Target_Header;
					ScrPolys[ TargScrPolys[ Count ] ].Xscale = 1.0F;
					ScrPolys[ TargScrPolys[ Count ] ].Yscale = 1.0F;
				}
			}
			else
			{
				for( Count = 0; Count < 4; Count++ )
				{
					if( TargScrPolys[ Count ] != INDEX_NONE )
					{
						KillUsedScrPoly( TargScrPolys[ Count ] );
						TargScrPolys[ Count ] = INDEX_NONE;
					}
				}
			}
		}

		if( TargScrPolys[ 0 ] != INDEX_NONE )
		{
			ScrPolys[ TargScrPolys[ 0 ] ].Pos.x = TextPos1.x;
			ScrPolys[ TargScrPolys[ 0 ] ].Pos.y = TextPos1.y;

			ScrPolys[ TargScrPolys[ 1 ] ].Pos.x = TextPos2.x;
			ScrPolys[ TargScrPolys[ 1 ] ].Pos.y = TextPos2.y;

			ScrPolys[ TargScrPolys[ 2 ] ].Pos.x = TextPos3.x;
			ScrPolys[ TargScrPolys[ 2 ] ].Pos.y = TextPos3.y;

			ScrPolys[ TargScrPolys[ 3 ] ].Pos.x = TextPos4.x;
			ScrPolys[ TargScrPolys[ 3 ] ].Pos.y = TextPos4.y;
		}
	}
	else
	{
		if( ClosestEnemy != INDEX_NONE )
		{
			GetFinalMatrix( &FinalMatrix );

			ApplyMatrix( &CurrentCamera.Mat, &SlideUp, &Trans );
			ApplyMatrix( &CurrentCamera.Mat, &SlideRight, &Trans2 );

			Pos1.x = ( Enemies[ ClosestEnemy ].Object.Pos.x + ( Trans.x * SHIP_RADIUS ) - ( Trans2.x * SHIP_RADIUS ) );
			Pos1.y = ( Enemies[ ClosestEnemy ].Object.Pos.y + ( Trans.y * SHIP_RADIUS ) - ( Trans2.y * SHIP_RADIUS ) );
			Pos1.z = ( Enemies[ ClosestEnemy ].Object.Pos.z + ( Trans.z * SHIP_RADIUS ) - ( Trans2.z * SHIP_RADIUS ) );

			Pos2.x = ( Enemies[ ClosestEnemy ].Object.Pos.x + ( Trans.x * SHIP_RADIUS ) + ( Trans2.x * SHIP_RADIUS ) );
			Pos2.y = ( Enemies[ ClosestEnemy ].Object.Pos.y + ( Trans.y * SHIP_RADIUS ) + ( Trans2.y * SHIP_RADIUS ) );
			Pos2.z = ( Enemies[ ClosestEnemy ].Object.Pos.z + ( Trans.z * SHIP_RADIUS ) + ( Trans2.z * SHIP_RADIUS ) );

			Pos3.x = ( Enemies[ ClosestEnemy ].Object.Pos.x - ( Trans.x * SHIP_RADIUS ) + ( Trans2.x * SHIP_RADIUS ) );
			Pos3.y = ( Enemies[ ClosestEnemy ].Object.Pos.y - ( Trans.y * SHIP_RADIUS ) + ( Trans2.y * SHIP_RADIUS ) );
			Pos3.z = ( Enemies[ ClosestEnemy ].Object.Pos.z - ( Trans.z * SHIP_RADIUS ) + ( Trans2.z * SHIP_RADIUS ) );

			Pos4.x = ( Enemies[ ClosestEnemy ].Object.Pos.x - ( Trans.x * SHIP_RADIUS ) - ( Trans2.x * SHIP_RADIUS ) );
			Pos4.y = ( Enemies[ ClosestEnemy ].Object.Pos.y - ( Trans.y * SHIP_RADIUS ) - ( Trans2.y * SHIP_RADIUS ) );
			Pos4.z = ( Enemies[ ClosestEnemy ].Object.Pos.z - ( Trans.z * SHIP_RADIUS ) - ( Trans2.z * SHIP_RADIUS ) );

			Conv3DTo2D( &Pos1, &TextPos1, &FinalMatrix );
			Conv3DTo2D( &Pos2, &TextPos2, &FinalMatrix );
			Conv3DTo2D( &Pos3, &TextPos3, &FinalMatrix );
			Conv3DTo2D( &Pos4, &TextPos4, &FinalMatrix );

			if( TargScrPolys[ 0 ] == INDEX_NONE )
			{
				TempFlag = true;

				for( Count = 0; Count < 4; Count++ )
				{
					TargScrPolys[ Count ] = FindFreeScrPoly();

					if( TargScrPolys[ Count ] == INDEX_NONE )
					{
						TempFlag = false;
					}
					else
					{
						AddScrPolyToTPage( TargScrPolys[ Count ], GetTPage( Target_Header, 0 ) );
					}
				}

				if( TempFlag )
				{
					for( Count = 0; Count < 4; Count++ )
					{
						ScrPolys[ TargScrPolys[ Count ] ].Flags = SCRFLAG_Nothing;
						ScrPolys[ TargScrPolys[ Count ] ].Type = SCRTYPE_Normal;
						ScrPolys[ TargScrPolys[ Count ] ].R = 255;
						ScrPolys[ TargScrPolys[ Count ] ].G = 255;
						ScrPolys[ TargScrPolys[ Count ] ].B = 255;
						ScrPolys[ TargScrPolys[ Count ] ].SeqNum = ScrSeq::Nothing;
						ScrPolys[ TargScrPolys[ Count ] ].Trans = 255;
						ScrPolys[ TargScrPolys[ Count ] ].Frame = (float) Count;
						ScrPolys[ TargScrPolys[ Count ] ].Frm_Info = &Target_Header;
						ScrPolys[ TargScrPolys[ Count ] ].Xscale = 1.0F;
						ScrPolys[ TargScrPolys[ Count ] ].Yscale = 1.0F;
					}
				}
				else
				{
					for( Count = 0; Count < 4; Count++ )
					{
						if( TargScrPolys[ Count ] != INDEX_NONE )
						{
							KillUsedScrPoly( TargScrPolys[ Count ] );
							TargScrPolys[ Count ] = INDEX_NONE;
						}
					}
				}
			}

			if( TargScrPolys[ 0 ] != INDEX_NONE )
			{
				ScrPolys[ TargScrPolys[ 0 ] ].Pos.x = TextPos1.x;
				ScrPolys[ TargScrPolys[ 0 ] ].Pos.y = TextPos1.y;

				ScrPolys[ TargScrPolys[ 1 ] ].Pos.x = TextPos2.x;
				ScrPolys[ TargScrPolys[ 1 ] ].Pos.y = TextPos2.y;

				ScrPolys[ TargScrPolys[ 2 ] ].Pos.x = TextPos3.x;
				ScrPolys[ TargScrPolys[ 2 ] ].Pos.y = TextPos3.y;

				ScrPolys[ TargScrPolys[ 3 ] ].Pos.x = TextPos4.x;
				ScrPolys[ TargScrPolys[ 3 ] ].Pos.y = TextPos4.y;
			}
		}
		else
		{
			if( TargScrPolys[ 0 ] != INDEX_NONE )
			{
				for( Count = 0; Count < 4; Count++ )
				{
					if( TargScrPolys[ Count ] != INDEX_NONE )
					{
						KillUsedScrPoly( TargScrPolys[ Count ] );
						TargScrPolys[ Count ] = INDEX_NONE;
					}
				}
			}
		}
	}
}

/* A projected screen coordinate as the HUD keeps it: a ship close to the
 * camera plane projects far off screen, past what an int16_t holds (an
 * out-of-range float conversion); the text is off screen either way. */
static int16_t HudScreenCoord( float coord )
{
	if( !( coord > -32768.0F ) ) return -32768;		// also NaN
	if( coord > 32767.0F ) return 32767;
	return (int16_t) coord;
}

/*===================================================================
	Procedure	:	Pick the look-ahead and heat-seeker targets and
				:	draw their HUD boxes
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void SecondaryWeapons::hud_names()
{
	u_int16_t	Count;
	VECTOR	DirVector;
	VECTOR	TempVector;
	u_int16_t	ClosestShip;
	float	ClosestCos;
	u_int16_t	LookAheadShip;
	float	LookAheadCos;
	float	ViewConeCos;
	float	Cos;
	VECTOR	Trans;
	VECTOR	ShipDir;
	VECTOR	NewVector;
	MATRIX	FinalMatrix;
	VECTOR	Int_Point;
	NORMAL	Int_Normal;
	u_int16_t	EndGroup;
	VECTOR	Pos1;
	VECTOR	Pos2;
	VECTOR	TextPos1;
	VECTOR	TextPos2;
	BYTE	MyTeam = 0;
	BYTE	ShipsTeam = 1;
	ENEMY * Enemy;
	u_int16_t	LookAheadEnemy;
	u_int16_t	ClosestEnemy;
	u_int16_t	TempEnemyIndex;

	ClosestEnemy = INDEX_NONE;
	LookAheadEnemy = INDEX_NONE;

	NumVisibleShips = 0;

	ClosestShip = INDEX_NONE;
	ClosestCos = -1.0F;
	LookAheadShip = INDEX_NONE;
	LookAheadCos = -1.0F;

	GetFinalMatrix( &FinalMatrix );

	if( !SecondaryWeaponsGot[ Ships[ WhoIAm ].Secondary ] ) ViewConeCos = 1.0F;
	else ViewConeCos = (float) COSD( SecondaryWeaponAttribs[ Ships[ WhoIAm ].Secondary ].ViewCone / 2 );

	ApplyMatrix( &CurrentCamera.Mat, &Forward, &ShipDir );

	if( TeamGame ) MyTeam = TeamNumber[ WhoIAm ];

	for( Count = 0; Count < MAX_PLAYERS; Count++ )
	{
		if( ((GameStatus[Count] == STATUS_Normal )||(GameStatus[Count] == STATUS_SinglePlayer ) ) && ( Ships[ Count ].enable ) && ( Ships[ Count ].Object.Mode == NORMAL_MODE ) )
		{
			if( TeamGame ) ShipsTeam = TeamNumber[ Count ];

			if( Count != Current_Camera_View )
			{													/* Vector from missile to ship */
				if( !SoundInfo[ Ships[ Count ].Object.Group ][ Ships[ Current_Camera_View ].Object.Group ] || outside_map )
				{
					DirVector.x = ( Ships[ Count ].Object.Pos.x - CurrentCamera.Pos.x );
					DirVector.y = ( Ships[ Count ].Object.Pos.y - CurrentCamera.Pos.y );
					DirVector.z = ( Ships[ Count ].Object.Pos.z - CurrentCamera.Pos.z );
					NewVector = DirVector;
					NormaliseVector( &NewVector );

					Cos = DotProduct( &NewVector, &ShipDir );

					if( Cos > 0.0F )
					{
						if( !BackgroundCollide( &MCloadheadert0, &Mloadheader, &CurrentCamera.Pos, CurrentCamera.GroupImIn,
										&DirVector, &Int_Point, &EndGroup, &Int_Normal, &TempVector, true, nullptr )  || outside_map )
						{
							if( ValidGroupCollision( &Ships[ Count ].Object.Pos, Ships[ Count ].Object.Group, &Ships[ Count ].Object.Pos, &CurrentCamera.Pos, CurrentCamera.GroupImIn ) || outside_map )
							{
								if( CaptureTheFlag ) ShowFlagOnShip( Count );
								if( BountyHunt ) ShowBountyOnShip( Count );
								if( CTF ) ShowCTFFlagsOnShip( Count );

								if( ( Cos > LookAheadCos ) && ( MyTeam != ShipsTeam ) && !( Ships[ Count ].Object.Flags & SHIP_Stealth ) )
								{
									LookAheadShip = Count;
									LookAheadCos = Cos;
								}

								if( ( Cos > ViewConeCos ) && ( Cos > ClosestCos ) && ( MyTeam != ShipsTeam ) && ( ViewConeCos != 1.0F ) && !( Ships[ Count ].Object.Flags & SHIP_Stealth ) )
								{
									ClosestShip = Count;
									ClosestCos = Cos;
								}

								ApplyMatrix( &CurrentCamera.Mat, &SlideUp, &Trans );
								Pos1.x = ( Ships[ Count ].Object.Pos.x + ( Trans.x * SHIP_RADIUS ) );
								Pos1.y = ( Ships[ Count ].Object.Pos.y + ( Trans.y * SHIP_RADIUS ) );
								Pos1.z = ( Ships[ Count ].Object.Pos.z + ( Trans.z * SHIP_RADIUS ) );

								Pos2.x = ( Ships[ Count ].Object.Pos.x + ( -Trans.x * SHIP_RADIUS ) );
								Pos2.y = ( Ships[ Count ].Object.Pos.y + ( -Trans.y * SHIP_RADIUS ) );
								Pos2.z = ( Ships[ Count ].Object.Pos.z + ( -Trans.z * SHIP_RADIUS ) );

								Conv3DTo2D( &Pos1, &TextPos1, &FinalMatrix );
								Conv3DTo2D( &Pos2, &TextPos2, &FinalMatrix );

								VisibleShipsPos[ NumVisibleShips ].Ship = Count;
								VisibleShipsPos[ NumVisibleShips ].ScreenX = HudScreenCoord( TextPos1.x );
								VisibleShipsPos[ NumVisibleShips ].ScreenY = HudScreenCoord( TextPos1.y - 5.0F );
								VisibleShipsPos[ NumVisibleShips ].InfoX = HudScreenCoord( TextPos2.x );
								VisibleShipsPos[ NumVisibleShips ].InfoY = HudScreenCoord( TextPos2.y + 3.0F );
								NumVisibleShips++;
							}
						}
					}
				}
			}
			else
			{
				if( CaptureTheFlag ) ShowFlag( Count );
				if( BountyHunt ) ShowBounty( Count );
				if( CTF ) ShowCTFFlags( Count );
			}
		}
	}


	if( MyGameStatus == STATUS_SinglePlayer )
	{
		Enemy = FirstEnemyUsed;

		while( Enemy )
		{
			if( ( Enemy->Status & ENEMY_STATUS_Enable ) )
			{
				if( !SoundInfo[ Enemy->Object.Group ][ Ships[ Current_Camera_View ].Object.Group ] || outside_map )
				{
					DirVector.x = ( Enemy->Object.Pos.x - CurrentCamera.Pos.x );
					DirVector.y = ( Enemy->Object.Pos.y - CurrentCamera.Pos.y );
					DirVector.z = ( Enemy->Object.Pos.z - CurrentCamera.Pos.z );
					NewVector = DirVector;
					NormaliseVector( &NewVector );

					Cos = DotProduct( &NewVector, &ShipDir );

					if( Cos > 0.0F )
					{
						if( !BackgroundCollide( &MCloadheadert0, &Mloadheader, &CurrentCamera.Pos, CurrentCamera.GroupImIn,
										&DirVector, &Int_Point, &EndGroup, &Int_Normal, &TempVector, true, nullptr )  || outside_map )
						{
							if( ( Cos > LookAheadCos ) )
							{
								LookAheadEnemy = Enemy->Index;
								LookAheadCos = Cos;
								LookAheadShip = INDEX_NONE;
							}

							if( ( Cos > ViewConeCos ) && ( Cos > ClosestCos ) && ( ViewConeCos != 1.0F ) )
							{
								ClosestEnemy = Enemy->Index;
								ClosestShip = INDEX_NONE;
								ClosestCos = Cos;
							}
						}
						else
						{
							TempEnemyIndex = CheckAnyEnemyHit();

							if( TempEnemyIndex == Enemy->Index )
							{
								if( ( Cos > LookAheadCos ) )
								{
									LookAheadEnemy = Enemy->Index;
									LookAheadCos = Cos;
									LookAheadShip = INDEX_NONE;
								}

								if( ( Cos > ViewConeCos ) && ( Cos > ClosestCos ) && ( ViewConeCos != 1.0F ) )
								{
									ClosestEnemy = Enemy->Index;
									ClosestShip = INDEX_NONE;
									ClosestCos = Cos;
								}
							}
						}
					}
				}
			}

			Enemy = Enemy->NextUsed;
		}
	}

	TargetingComputer( LookAheadShip, LookAheadEnemy );		// Ahead box and stats
	HeatseakerTarget( ClosestShip, ClosestEnemy );			// Homimg missile target box;
}

/*===================================================================
	Procedure	:	Display OnScreenText
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void DispInGameText( VECTOR * Pos, int8_t * Text )
{
	MATRIX	FinalMatrix;
	VECTOR	DirVector;
	VECTOR	CameraDir;
	VECTOR	Int_Point;
	u_int16_t	Int_Group;
	NORMAL	Int_Normal;
	VECTOR	TempVector;
	VECTOR	OffVector;
	float	Cos;
	VECTOR	TextPos;

	GetFinalMatrix( &FinalMatrix );
	ApplyMatrix( &CurrentCamera.Mat, &Forward, &CameraDir );

	DirVector.x = ( Pos->x - CurrentCamera.Pos.x );
	DirVector.y = ( Pos->y - CurrentCamera.Pos.y );
	DirVector.z = ( Pos->z - CurrentCamera.Pos.z );
	OffVector = DirVector;
	NormaliseVector( &DirVector );

	Cos = DotProduct( &DirVector, &CameraDir );

	if( ( Cos > 0.0F ) || outside_map )
	{
		if( !BackgroundCollide( &MCloadheadert0, &Mloadheader, &CurrentCamera.Pos, CurrentCamera.GroupImIn,
						&OffVector, &Int_Point, &Int_Group, &Int_Normal, &TempVector, true, nullptr ) || outside_map )
		{
			Conv3DTo2D( Pos, &TextPos, &FinalMatrix );

			CenterPrint4x5Text2( (char*)Text, (int) TextPos.x, (int) TextPos.y, 1 );
		}
	}
}

/*===================================================================
	Procedure	:	Display HUD names and info for ships
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void SecondaryWeapons::disp_hud_names()
{
	int16_t	Count;
	int8_t	TempString[ 32 ];
	u_int16_t	Ship;
	BYTE	MyTeam;
	BYTE	ShipsTeam;
	char buf[10];

	if( TeamGame )
	{
		MyTeam = TeamNumber[ WhoIAm ];

		for( Count = 0; Count < NumVisibleShips; Count++ )
		{
			Ship = VisibleShipsPos[ Count ].Ship;
			ShipsTeam = TeamNumber[ Ship ];
			// a player on no team yet (255) has no team colour
			int ShipsColour = ( ShipsTeam < MAX_TEAMS ) ? TeamColours[ ShipsTeam ] : GRAY;

			if( TeamNumber[ Ship ] == MyTeam )
			{
				CenterPrint4x5Text2( &Names[ Ship ][ 0 ], VisibleShipsPos[ Count ].ScreenX, VisibleShipsPos[ Count ].ScreenY, ShipsColour );
			}

			if( TargetComputerOn && !( Ships[ Ship ].Object.Flags & SHIP_Stealth ) )
			{
				snprintf( (char*)&TempString[ 0 ], sizeof( TempString ), "%2.0f %2.0f", Ships[ Ship ].Object.Shield, Ships[ Ship ].Object.Hull );
				CenterPrint4x5Text2( (char*)&TempString[ 0 ], VisibleShipsPos[ Count ].InfoX, VisibleShipsPos[ Count ].InfoY, ShipsColour );
			}
		}
	}
	else
	{
		if(HudOpts.ShowPlayerHealthAboveBikes)
		{
			// for all visible ships
			for( Count = 0; Count < NumVisibleShips; Count++ )
			{
				// get the ship
				Ship = VisibleShipsPos[ Count ].Ship;

				// format the ship health as a percentage
				snprintf( (char*) &buf[0] , sizeof( buf ),"%d", (u_int16_t) fast_ceilf((((PlayerHealths[Ship].Hull + PlayerHealths[Ship].Shield)/2.56F))));

				// display using whatever scaled font player has chosen
				if(HudOpts.ScaleFontPlayerHealthAboveBikes)
					Print4x5Text( &buf[0] , VisibleShipsPos[ Count ].ScreenX - 24, VisibleShipsPos[ Count ].ScreenY, ShipHealthColour[Ship] );
				// display using small font
				else
					Print4x5TextSmall( &buf[0] , VisibleShipsPos[ Count ].ScreenX - 12, VisibleShipsPos[ Count ].ScreenY, ShipHealthColour[Ship] );
			}
		}

		if( TargetComputerOn )
		{
			for( Count = 0; Count < NumVisibleShips; Count++ )
			{
				Ship = VisibleShipsPos[ Count ].Ship;

				if( !( Ships[ Ship ].Object.Flags & SHIP_Stealth ) )
				{
					CenterPrint4x5Text2( &Names[ Ship ][ 0 ], VisibleShipsPos[ Count ].ScreenX, VisibleShipsPos[ Count ].ScreenY, ( Ship & 7 ) );

					snprintf( (char*)&TempString[ 0 ], sizeof( TempString ), "%2.0f %2.0f", Ships[ Ship ].Object.Shield, Ships[ Ship ].Object.Hull );
					CenterPrint4x5Text2( (char*)&TempString[ 0 ], VisibleShipsPos[ Count ].InfoX, VisibleShipsPos[ Count ].InfoY, ( Ship & 7 ) );
				}
			}
		}
	}
}

/*===================================================================
	Procedure	:	Find Ship closest to center of target
	Input		:	VECTOR	*	Pos
				:	VECTOR	*	Dir
				:	u_int16_t		Group
				:	u_int16_t		My Type
				:	u_int16_t		My Index
				:	float		View Cone Cosine
				:	float	*	Closest Cos
	Output		:	u_int16_t		Ship Index (-1 if none)
===================================================================*/
u_int16_t TargetClosestShip( VECTOR * Pos, VECTOR * Dir, u_int16_t Group, u_int16_t MeType, u_int16_t Me, float ViewConeCos, float * ClosestCos )
{
	int16_t	Count;
	float	Cos;
	u_int16_t	ClosestShip = INDEX_NONE;
	VECTOR	TempVector;
	VECTOR	DirVector;
	VECTOR	NormVector;
	VECTOR	Int_Point;
	NORMAL	Int_Normal;
	u_int16_t	Int_Group;
	BYTE	MyTeam = 0;
	BYTE	ShipsTeam = 1;

	if( MeType == OWNER_SHIP )
	{
		if( TeamGame ) MyTeam = TeamNumber[ Me ];
	}

	for( Count = 0; Count < MAX_PLAYERS; Count++ )
	{
		if( TeamGame ) ShipsTeam = TeamNumber[ Count ];

		if( ( ( MeType == OWNER_SHIP ) && ( Count != Me ) && ( MyTeam != ShipsTeam ) ) || ( MeType != OWNER_SHIP ) )
		{
			if ( (Ships[Count].enable ) && (Ships[Count].Object.Mode != LIMBO_MODE) && ((GameStatus[Count] == STATUS_Normal )||(GameStatus[Count] == STATUS_SinglePlayer ) ) )
			{
				if( !SoundInfo[ Ships[ Count ].Object.Group ][ Group ] )
				{
					{
						DirVector.x = ( Ships[ Count ].Object.Pos.x - Pos->x );
						DirVector.y = ( Ships[ Count ].Object.Pos.y - Pos->y );
						DirVector.z = ( Ships[ Count ].Object.Pos.z - Pos->z );
						NormVector = DirVector;
						NormaliseVector( &NormVector );

						Cos = DotProduct( &NormVector, Dir );

						if( ( Cos >= ViewConeCos ) && ( Cos > *ClosestCos ) )
						{
							if( !BackgroundCollide( &MCloadheadert0, &Mloadheader, Pos, Group, &DirVector,
											&Int_Point, &Int_Group, &Int_Normal, &TempVector, true, nullptr ) )
							{
								*ClosestCos = Cos;
								ClosestShip = Count;
							}
						}
					}
				}
			}
		}
	}
	return( ClosestShip );
}

/*===================================================================
	Procedure	:	Check if target ship still visible
	Input		:	VECTOR	*	Pos
				:	VECTOR	*	Dir
				:	u_int16_t		Group
				:	u_int16_t		Target Type
				:	u_int16_t		Target Ship Index
				:	float		View Cone Cosine
	Output		:	bool		True/False
===================================================================*/
bool StillGotTarget( VECTOR * Pos, VECTOR * Dir, u_int16_t Group, u_int16_t TargetType, u_int16_t Target, float ViewConeCos )
{
	float	Cos;
	VECTOR	TempVector;
	VECTOR	DirVector;
	VECTOR	NormVector;
	VECTOR	Int_Point;
	NORMAL	Int_Normal;
	u_int16_t	Int_Group;
	u_int16_t	TempEnemyIndex;

	switch( TargetType )
	{
	case OWNER_SHIP:
		if ( (Ships[Target].enable ) && (Ships[Target].Object.Mode == NORMAL_MODE) && ((GameStatus[Target] == STATUS_Normal )||(GameStatus[Target] == STATUS_SinglePlayer ) ) )
		{
			if( !SoundInfo[ Ships[ Target ].Object.Group ][ Group ] )
			{
				DirVector.x = ( Ships[ Target ].Object.Pos.x - Pos->x );
				DirVector.y = ( Ships[ Target ].Object.Pos.y - Pos->y );
				DirVector.z = ( Ships[ Target ].Object.Pos.z - Pos->z );
				NormVector = DirVector;
				NormaliseVector( &NormVector );

				Cos = DotProduct( &NormVector, Dir );

				if( Cos >= ViewConeCos )
				{
					if( !BackgroundCollide( &MCloadheadert0, &Mloadheader, Pos, Group, &DirVector,
									&Int_Point, &Int_Group, &Int_Normal, &TempVector, true, nullptr ) )
					{
						return( true );
					}
				}
			}
		}
		break;

	case OWNER_ENEMY:
		if( !SoundInfo[ Enemies[ Target ].Object.Group ][ Group ] )
		{
			DirVector.x = ( Enemies[ Target ].Object.Pos.x - Pos->x );
			DirVector.y = ( Enemies[ Target ].Object.Pos.y - Pos->y );
			DirVector.z = ( Enemies[ Target ].Object.Pos.z - Pos->z );
			NormVector = DirVector;
			NormaliseVector( &NormVector );

			Cos = DotProduct( &NormVector, Dir );

			if( Cos >= ViewConeCos )
			{
				if( !BackgroundCollide( &MCloadheadert0, &Mloadheader, Pos, Group, &DirVector,
								&Int_Point, &Int_Group, &Int_Normal, &TempVector, true, nullptr ) )
				{
					return( true );
				}
				else
				{
					TempEnemyIndex = CheckAnyEnemyHit();

					if( TempEnemyIndex == Enemies[ Target ].Index )
					{
						return( true );
					}
				}
			}
		}
		break;

	case OWNER_MINE:
		if( !SoundInfo[ SecBulls[ Target ].GroupImIn ][ Group ] )
		{
			DirVector.x = ( SecBulls[ Target ].Pos.x - Pos->x );
			DirVector.y = ( SecBulls[ Target ].Pos.y - Pos->y );
			DirVector.z = ( SecBulls[ Target ].Pos.z - Pos->z );
			NormVector = DirVector;
			NormaliseVector( &NormVector );

			Cos = DotProduct( &NormVector, Dir );

			if( Cos >= ViewConeCos )
			{
				if( !BackgroundCollide( &MCloadheadert0, &Mloadheader, Pos, Group, &DirVector,
								&Int_Point, &Int_Group, &Int_Normal, &TempVector, true, nullptr ) )
				{
					return( true );
				}
			}
		}
		break;
	}

	return( false );
}

/*===================================================================
	Procedure	:	Create Scatter Trail ( Secondary Weapons Only )
	Input		:	u_int16_t		SecBull Index
	Output		:	Nothing
===================================================================*/
VECTOR	SecondaryWeapons::OutlineOffsets[ NUMSCATTERPOINTS ] = {

	{ ( +0.0F * 6.0F ), ( -1.0F * 6.0F ), 0.0F },
	{ ( +1.0F * 6.0F ), ( +1.0F * 6.0F ), 0.0F },
	{ ( -1.0F * 6.0F ), ( +1.0F * 6.0F ), 0.0F },

};

void SecondaryWeapons::create_scatter_trail( u_int16_t i )
{
	int16_t		Count;
	int16_t		Count2;
	u_int16_t		Poly;
	u_int16_t		NextPoly;
	VECTOR		PointPos[ NUMSCATTERPOINTS * 2 ];
	VECTOR	*	SrcPtr;
	VECTOR	*	DstPtr;
	VECTOR	*	TempPtr;
	QUAT		TempQuat;
	MATRIX		TempMat;
	u_int8_t		Red1, Green1, Blue1, Trans1;
	u_int8_t		Red2, Green2, Blue2, Trans2;
	float		TransFloat;
	float		Frame;

	Poly = SecBulls[i].poly;
	for( Count = 0; Count < SecBulls[ i ].numpolys; Count++ )
	{
		if( Poly != INDEX_NONE )
		{
			NextPoly = Polys[ Poly ].Prev;
			KillUsedPoly( Poly );
			Poly = NextPoly;
		}
	}
	SecBulls[i].numpolys = 0;
	SecBulls[i].poly = INDEX_NONE;

	SrcPtr = &PointPos[ 0 ];
	DstPtr = &PointPos[ NUMSCATTERPOINTS ];

	TempQuat.From2Vectors(&Forward, &SecBulls[i].DirVector);
	TempQuat.ToMatrix(&TempMat);

	for( Count = 0; Count < NUMSCATTERPOINTS; Count++ )
	{
		ApplyMatrix( &TempMat, &OutlineOffsets[ Count ], &DstPtr[ Count ] );
		DstPtr[ Count ].x += SecBulls[i].Pos.x + ( -SecBulls[i].DirVector.x * ( 190.0F * GLOBAL_SCALE ) );
		DstPtr[ Count ].y += SecBulls[i].Pos.y + ( -SecBulls[i].DirVector.y * ( 190.0F * GLOBAL_SCALE ) );
		DstPtr[ Count ].z += SecBulls[i].Pos.z + ( -SecBulls[i].DirVector.z * ( 190.0F * GLOBAL_SCALE ) );
	}

	Trans1 = 255;
	Red1 = 255;
	Green1 = 255;
	Blue1 = 255;

	Frame = (float) ( ( SecBulls[i].LifeCount / 2.0F ) - (float) ( fast_floorf( ( SecBulls[i].LifeCount / 2.0F ) / ScatterTrail_Header->Num_Frames )
					* ScatterTrail_Header->Num_Frames ) );

	for( Count = 0; Count < SecBulls[ i ].NumOldPos; Count++ )
	{
		Trans2 = ( ( SecBulls[ i ].NumOldPos - Count ) * ( 255 / MAXOLDPOS ) );
		TransFloat = ( ( (float) Trans2 ) / 256.0F );
		Red2 = (u_int8_t) ( TransFloat * (float) SecBulls[i].OldPos[ Count ].R );
		Green2 = (u_int8_t) ( TransFloat * (float) SecBulls[i].OldPos[ Count ].G );
		Blue2 = (u_int8_t) ( TransFloat * (float) SecBulls[i].OldPos[ Count ].B );

		TempPtr = DstPtr;
		DstPtr = SrcPtr;
		SrcPtr = TempPtr;

		TempQuat.From2Vectors(&Forward, &SecBulls[i].OldPos[ Count ].Dir);
		TempQuat.ToMatrix(&TempMat);

		for( Count2 = 0; Count2 < NUMSCATTERPOINTS; Count2++ )
		{
			ApplyMatrix( &TempMat, &OutlineOffsets[ Count2 ], &DstPtr[ Count2 ] );

			DstPtr[ Count2 ].x += SecBulls[i].OldPos[ Count ].Pos.x + ( -SecBulls[i].OldPos[ Count ].Dir.x * ( 190.0F * GLOBAL_SCALE ) );
			DstPtr[ Count2 ].y += SecBulls[i].OldPos[ Count ].Pos.y + ( -SecBulls[i].OldPos[ Count ].Dir.y * ( 190.0F * GLOBAL_SCALE ) );
			DstPtr[ Count2 ].z += SecBulls[i].OldPos[ Count ].Pos.z + ( -SecBulls[i].OldPos[ Count ].Dir.z * ( 190.0F * GLOBAL_SCALE ) );
		}

		for( Count2 = 0; Count2 < NUMSCATTERPOINTS; Count2++ )
		{
			Poly = FindFreePoly();
			if( Poly != INDEX_NONE )
			{
				Polys[ Poly ].Pos1.x = SrcPtr[ Count2 ].x;
				Polys[ Poly ].Pos1.y = SrcPtr[ Count2 ].y;
				Polys[ Poly ].Pos1.z = SrcPtr[ Count2 ].z;
				Polys[ Poly ].Pos2.x = DstPtr[ Count2 ].x;
				Polys[ Poly ].Pos2.y = DstPtr[ Count2 ].y;
				Polys[ Poly ].Pos2.z = DstPtr[ Count2 ].z;
				Polys[ Poly ].Pos3.x = DstPtr[ ( Count2 + 1 ) % NUMSCATTERPOINTS ].x;
				Polys[ Poly ].Pos3.y = DstPtr[ ( Count2 + 1 ) % NUMSCATTERPOINTS ].y;
				Polys[ Poly ].Pos3.z = DstPtr[ ( Count2 + 1 ) % NUMSCATTERPOINTS ].z;
				Polys[ Poly ].Pos4.x = SrcPtr[ ( Count2 + 1 ) % NUMSCATTERPOINTS ].x;
				Polys[ Poly ].Pos4.y = SrcPtr[ ( Count2 + 1 ) % NUMSCATTERPOINTS ].y;
				Polys[ Poly ].Pos4.z = SrcPtr[ ( Count2 + 1 ) % NUMSCATTERPOINTS ].z;

				Polys[ Poly ].Col1.R = Red1;
				Polys[ Poly ].Col1.G = Green1;
				Polys[ Poly ].Col1.B = Blue1;
				Polys[ Poly ].Col2.R = Red2;
				Polys[ Poly ].Col2.G = Green2;
				Polys[ Poly ].Col2.B = Blue2;
				Polys[ Poly ].Col3.R = Red2;
				Polys[ Poly ].Col3.G = Green2;
				Polys[ Poly ].Col3.B = Blue2;
				Polys[ Poly ].Col4.R = Red1;
				Polys[ Poly ].Col4.G = Green1;
				Polys[ Poly ].Col4.B = Blue1;
				Polys[ Poly ].Trans1 = Trans1;
				Polys[ Poly ].Trans2 = Trans2;
				Polys[ Poly ].Trans3 = Trans2;
				Polys[ Poly ].Trans4 = Trans1;
				Polys[ Poly ].Flags = POLY_FLAG_DONTCLIP;
				Polys[ Poly ].Frm_Info = &ScatterTrail_Header;
				Polys[ Poly ].Frame = Frame;
				Polys[ Poly ].SeqNum = POLY_SCATTER_TRAIL;
				Polys[ Poly ].Group = SecBulls[i].GroupImIn;

				SecBulls[ i ].numpolys++;
				SecBulls[ i ].poly = Poly;

				AddPolyToTPage( Poly, GetTPage( *Polys[ Poly ].Frm_Info, (int16_t) Polys[ Poly ].Frame ) );
			}
		}
		Trans1 = Trans2;
		Red1 = Red2;
		Green1 = Green2;
		Blue1 = Blue2;
	}
}

/*===================================================================
	Procedure	:	Create Tentacle
	Input		:	u_int16_t		SecBull Index
	Output		:	Nothing
===================================================================*/
VECTOR	SecondaryWeapons::TentOutlineOffsets[ NUMSCATTERPOINTS ] = {

	{ ( +0.0F * 10.0F ), ( -1.0F * 10.0F ), 0.0F },
	{ ( +1.0F * 10.0F ), ( +1.0F * 10.0F ), 0.0F },
	{ ( -1.0F * 10.0F ), ( +1.0F * 10.0F ), 0.0F },

};

void SecondaryWeapons::create_tentacle( u_int16_t i )
{
	int16_t		Count;
	int16_t		Count2;
	u_int16_t		Poly;
	u_int16_t		NextPoly;
	VECTOR		PointPos[ NUMSCATTERPOINTS * 2 ];
	VECTOR	*	SrcPtr;
	VECTOR	*	DstPtr;
	VECTOR	*	TempPtr;
	QUAT		TempQuat;
	MATRIX		TempMat;
	u_int8_t		Red1, Green1, Blue1, Trans1;
	u_int8_t		Red2, Green2, Blue2, Trans2;

	Poly = SecBulls[i].poly;
	for( Count = 0; Count < SecBulls[ i ].numpolys; Count++ )
	{
		if( Poly != INDEX_NONE )
		{
			NextPoly = Polys[ Poly ].Prev;
			KillUsedPoly( Poly );
			Poly = NextPoly;
		}
	}
	SecBulls[i].numpolys = 0;
	SecBulls[i].poly = INDEX_NONE;

	SrcPtr = &PointPos[ 0 ];
	DstPtr = &PointPos[ NUMSCATTERPOINTS ];

	TempQuat.From2Vectors(&Forward, &SecBulls[i].DirVector);
	TempQuat.ToMatrix(&TempMat);

	for( Count = 0; Count < NUMSCATTERPOINTS; Count++ )
	{
		ApplyMatrix( &TempMat, &TentOutlineOffsets[ Count ], &DstPtr[ Count ] );
		DstPtr[ Count ].x += SecBulls[i].Pos.x + ( -SecBulls[i].DirVector.x * ( 190.0F * GLOBAL_SCALE ) );
		DstPtr[ Count ].y += SecBulls[i].Pos.y + ( -SecBulls[i].DirVector.y * ( 190.0F * GLOBAL_SCALE ) );
		DstPtr[ Count ].z += SecBulls[i].Pos.z + ( -SecBulls[i].DirVector.z * ( 190.0F * GLOBAL_SCALE ) );
	}

	Trans1 = 255;
	Red1 = 64;
	Green1 = 64;
	Blue1 = 64;
	Trans2 = 255;
	Red2 = 64;
	Green2 = 64;
	Blue2 = 64;


	for( Count = (int16_t) SecBulls[i].RetractPos; Count < SecBulls[ i ].NumOldPos; Count++ )
	{
		TempPtr = DstPtr;
		DstPtr = SrcPtr;
		SrcPtr = TempPtr;

		TempQuat.From2Vectors(&Forward, &SecBulls[i].OldPos[ Count ].Dir);
		TempQuat.ToMatrix(&TempMat);

		for( Count2 = 0; Count2 < NUMSCATTERPOINTS; Count2++ )
		{
			ApplyMatrix( &TempMat, &TentOutlineOffsets[ Count2 ], &DstPtr[ Count2 ] );

			DstPtr[ Count2 ].x += SecBulls[i].OldPos[ Count ].Pos.x + ( -SecBulls[i].OldPos[ Count ].Dir.x * ( 190.0F * GLOBAL_SCALE ) );
			DstPtr[ Count2 ].y += SecBulls[i].OldPos[ Count ].Pos.y + ( -SecBulls[i].OldPos[ Count ].Dir.y * ( 190.0F * GLOBAL_SCALE ) );
			DstPtr[ Count2 ].z += SecBulls[i].OldPos[ Count ].Pos.z + ( -SecBulls[i].OldPos[ Count ].Dir.z * ( 190.0F * GLOBAL_SCALE ) );
		}

		for( Count2 = 0; Count2 < NUMSCATTERPOINTS; Count2++ )
		{
			Poly = FindFreePoly();
			if( Poly != INDEX_NONE )
			{
				Polys[ Poly ].Pos1.x = SrcPtr[ Count2 ].x;
				Polys[ Poly ].Pos1.y = SrcPtr[ Count2 ].y;
				Polys[ Poly ].Pos1.z = SrcPtr[ Count2 ].z;
				Polys[ Poly ].Pos2.x = DstPtr[ Count2 ].x;
				Polys[ Poly ].Pos2.y = DstPtr[ Count2 ].y;
				Polys[ Poly ].Pos2.z = DstPtr[ Count2 ].z;
				Polys[ Poly ].Pos3.x = DstPtr[ ( Count2 + 1 ) % NUMSCATTERPOINTS ].x;
				Polys[ Poly ].Pos3.y = DstPtr[ ( Count2 + 1 ) % NUMSCATTERPOINTS ].y;
				Polys[ Poly ].Pos3.z = DstPtr[ ( Count2 + 1 ) % NUMSCATTERPOINTS ].z;
				Polys[ Poly ].Pos4.x = SrcPtr[ ( Count2 + 1 ) % NUMSCATTERPOINTS ].x;
				Polys[ Poly ].Pos4.y = SrcPtr[ ( Count2 + 1 ) % NUMSCATTERPOINTS ].y;
				Polys[ Poly ].Pos4.z = SrcPtr[ ( Count2 + 1 ) % NUMSCATTERPOINTS ].z;

				Polys[ Poly ].Col1.R = Red1;
				Polys[ Poly ].Col1.G = Green1;
				Polys[ Poly ].Col1.B = Blue1;
				Polys[ Poly ].Col2.R = Red2;
				Polys[ Poly ].Col2.G = Green2;
				Polys[ Poly ].Col2.B = Blue2;
				Polys[ Poly ].Col3.R = Red2;
				Polys[ Poly ].Col3.G = Green2;
				Polys[ Poly ].Col3.B = Blue2;
				Polys[ Poly ].Col4.R = Red1;
				Polys[ Poly ].Col4.G = Green1;
				Polys[ Poly ].Col4.B = Blue1;
				Polys[ Poly ].Trans1 = Trans1;
				Polys[ Poly ].Trans2 = Trans2;
				Polys[ Poly ].Trans3 = Trans2;
				Polys[ Poly ].Trans4 = Trans1;
				Polys[ Poly ].Flags = POLY_FLAG_DONTCLIP;
				Polys[ Poly ].Frm_Info = &Tentacle_Header;
				Polys[ Poly ].Frame = 0;
				Polys[ Poly ].SeqNum = POLY_SCATTER_TRAIL;
				Polys[ Poly ].Group = SecBulls[i].GroupImIn;

				SecBulls[ i ].numpolys++;
				SecBulls[ i ].poly = Poly;

				AddPolyToTPage( Poly, GetTPage( *Polys[ Poly ].Frm_Info, (int16_t) Polys[ Poly ].Frame ) );
			}
		}
	}
}

/*===================================================================
	Procedure	:	Create Big Flash
	Input		:	VECTOR	*	Position
				:	u_int16_t		Group
				:	float		Size
	Output		:	Nothing
===================================================================*/
void CreateBigFlash( VECTOR * Pos, u_int16_t Group, float Size )
{
	u_int16_t	fmpoly;

	fmpoly = FindFreeFmPoly();

	if( fmpoly != INDEX_NONE )
	{
		FmPolys[ fmpoly ].LifeCount = 16.0F;
		FmPolys[ fmpoly ].Pos = *Pos;
		FmPolys[ fmpoly ].SeqNum = FM_FLASH;
		FmPolys[ fmpoly ].Frame = 0.0F;
		FmPolys[ fmpoly ].R = 255;
		FmPolys[ fmpoly ].G = 255;
		FmPolys[ fmpoly ].B = 255;
		FmPolys[ fmpoly ].Trans = 255;
		FmPolys[ fmpoly ].Frm_Info = &BigFlash_Header;
		FmPolys[ fmpoly ].Flags = FM_FLAG_MOVEOUT;
		FmPolys[ fmpoly ].Rot = 0.0F;
		FmPolys[ fmpoly ].xsize = Size;
		FmPolys[ fmpoly ].ysize = Size;
		FmPolys[ fmpoly ].Dir.x = 0.0F;
		FmPolys[ fmpoly ].Dir.y = 0.0F;
		FmPolys[ fmpoly ].Dir.z = 0.0F;
		FmPolys[ fmpoly ].Speed = 0.0F;
		FmPolys[ fmpoly ].Group = Group;
		AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
	}
}

/*===================================================================
	Procedure	:	Create Muzzle Flash
	Input		:	VECTOR	*	Position
				:	u_int16_t		Group
				:	float		Size
	Output		:	Nothing
===================================================================*/
void CreateMuzzleFlash( VECTOR * Pos, u_int16_t Group, float Size )
{
	u_int16_t	fmpoly;

	fmpoly = FindFreeFmPoly();

	if( fmpoly != INDEX_NONE )
	{
		FmPolys[ fmpoly ].LifeCount = 3.0F;
		FmPolys[ fmpoly ].Pos = *Pos;
		FmPolys[ fmpoly ].SeqNum = FM_MUZZLEFLASH;
		FmPolys[ fmpoly ].Frame = 0.0F;
		FmPolys[ fmpoly ].R = 255;
		FmPolys[ fmpoly ].G = 255;
		FmPolys[ fmpoly ].B = 255;
		FmPolys[ fmpoly ].Trans = 255;
		FmPolys[ fmpoly ].Frm_Info = &GreyFlare_Header;
		FmPolys[ fmpoly ].Flags = FM_FLAG_MOVEOUT;
		FmPolys[ fmpoly ].Rot = (float) Random_Range( 360 );
		FmPolys[ fmpoly ].xsize = Size;
		FmPolys[ fmpoly ].ysize = Size;
		FmPolys[ fmpoly ].Dir.x = 0.0F;
		FmPolys[ fmpoly ].Dir.y = 0.0F;
		FmPolys[ fmpoly ].Dir.z = 0.0F;
		FmPolys[ fmpoly ].Speed = 0.0F;
		FmPolys[ fmpoly ].Group = Group;
		AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
	}
}


/*===================================================================
	Procedure	:	Fire Secondary weapons of other players
	Input		:	u_int16_t		Ship Number
	Output		:	Nothing
===================================================================*/
void FireSecondaryWeapons( u_int8_t Ship )
{
	VECTOR	Pos;
	VECTOR	Dir;
	VECTOR	UpVector;
	VECTOR	DropVector;
	u_int16_t	ID;
	int16_t	Toggle;
	u_int16_t	i = INDEX_NONE;

	if( ( Ships[Ship].Object.Flags & SHIP_SecToggle ) ) Toggle = 1;
	else Toggle = 0;
	ID = Ships[Ship].SecID;

	ApplyMatrix( &Ships[Ship].Object.FinalMat, &Forward, &Dir );
	ApplyMatrix( &Ships[Ship].Object.FinalMat, &SlideUp, &UpVector );		/* Calc Up Vector */

	switch( Ships[Ship].Secondary )
	{
		/*===================================================================
						Fire bottom Left, then Right, then Left, then...
		===================================================================*/
	case MUGMISSILE:
		if( Toggle == 0 )
		{
			Toggle = 1;
			DropVector.x = -0.7071F;
			DropVector.y = -0.7071F;
			DropVector.z = 0.0F;
		}
		else
		{
			Toggle = 0;
			DropVector.x = +0.7071F;
			DropVector.y = -0.7071F;
			DropVector.z = 0.0F;
		}

		ApplyMatrix( &Ships[Ship].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
		Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
		Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
		Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
		i = InitOneSecBull( OWNER_SHIP, Ship, ID, Ships[ Ship ].Object.Group,
							&Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
							&DropVector, Ships[ Ship ].Secondary, false );
		break;

		/*===================================================================
						Fire bottom Left and Right together
		===================================================================*/
	case SOLARISMISSILE:
		if( Toggle == 0 )
		{
			Toggle = 1;
			DropVector.x = -0.7071F;
			DropVector.y = -0.7071F;
			DropVector.z = 0.0F;
		}
		else
		{
			Toggle = 0;
			DropVector.x = +0.7071F;
			DropVector.y = -0.7071F;
			DropVector.z = 0.0F;
		}

		ApplyMatrix( &Ships[Ship].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
		Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
		Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
		Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
		i = InitOneSecBull( OWNER_SHIP, Ship, ID, Ships[ Ship ].Object.Group,
							&Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
							&DropVector, Ships[ Ship ].Secondary, false );
		break;

		/*===================================================================
						Fire from bottom center at random trajectories
		===================================================================*/
	case MULTIPLEMISSILE:
		DropVector.x = ( ( ( (float) Random_Range( 512 ) ) / 640.0F ) - 0.4F );
		DropVector.y = -( ( ( (float) Random_Range( 512 ) ) / 1024.0F ) + 1.0F );
		DropVector.z = ( ( (float) Random_Range( 512 ) ) / 512.0F );
		NormaliseVector( &DropVector );

		ApplyMatrix( &Ships[Ship].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
		Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
		Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
		Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
		i = InitOneSecBull( OWNER_SHIP, Ship, ID, Ships[ Ship ].Object.Group,
							&Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
							&DropVector, Ships[ Ship ].Secondary, false );
		break;

		/*===================================================================
						Fire from center below view
		===================================================================*/
	case THIEFMISSILE:
		DropVector.x = 0.0F;
		DropVector.y = -1.0F;
		DropVector.z = 0.0F;

		ApplyMatrix( &Ships[Ship].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
		Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
		Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
		Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
		i = InitOneSecBull( OWNER_SHIP, Ship, ID, Ships[ Ship ].Object.Group,
							&Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
							&DropVector, Ships[ Ship ].Secondary, false );
		break;

		/*===================================================================
						Fire from center below view
		===================================================================*/
	case SCATTERMISSILE:
		DropVector.x = 0.0F;
		DropVector.y = -1.0F;
		DropVector.z = 0.0F;

		ApplyMatrix( &Ships[Ship].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
		Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
		Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
		Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
		i = InitOneSecBull( OWNER_SHIP, Ship, ID, Ships[ Ship ].Object.Group,
						&Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
						&DropVector, Ships[ Ship ].Secondary, false );
		break;

		/*===================================================================
						Fire from center below view
		===================================================================*/
	case GRAVGONMISSILE:
		DropVector.x = 0.0F;
		DropVector.y = -1.0F;
		DropVector.z = 0.0F;

		ApplyMatrix( &Ships[Ship].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
		Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
		Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
		Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
		i = InitOneSecBull( OWNER_SHIP, Ship, ID, Ships[ Ship ].Object.Group,
							&Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
							&DropVector, Ships[ Ship ].Secondary, false );
		break;

		/*===================================================================
						Fire from center below view
		===================================================================*/
	case TITANSTARMISSILE:
		DropVector.x = 0.0F;
		DropVector.y = -1.0F;
		DropVector.z = 0.0F;

		ApplyMatrix( &Ships[Ship].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
		Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
		Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
		Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
		i = InitOneSecBull( OWNER_SHIP, Ship, ID, Ships[ Ship ].Object.Group,
							&Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
							&DropVector, Ships[ Ship ].Secondary, false );
		break;

		/*===================================================================
						Spiral Missile
		===================================================================*/
	case ENEMYSPIRALMISSILE:
		DropVector.x = 0.0F;
		DropVector.y = 0.0F;
		DropVector.z = 0.0F;

		ApplyMatrix( &Ships[Ship].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
		Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
		Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
		Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
		i = InitOneSecBull( OWNER_SHIP, Ship, ID, Ships[ Ship ].Object.Group,
							&Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
							&DropVector, Ships[ Ship ].Secondary, false );
		break;

		/*===================================================================
						Photon Missile
		===================================================================*/
	case ENEMYHOMINGMISSILE:
		DropVector.x = 0.0F;
		DropVector.y = -1.0F;
		DropVector.z = 0.0F;

		ApplyMatrix( &Ships[Ship].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
		Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
		Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
		Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
		i = InitOneSecBull( OWNER_SHIP, Ship, ID, Ships[ Ship ].Object.Group,
							&Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
							&DropVector, Ships[ Ship ].Secondary, false );
		break;
		/*===================================================================
						Blue Photon Missile
		===================================================================*/
	case ENEMYBLUEHOMINGMISSILE:
		DropVector.x = 0.0F;
		DropVector.y = -1.0F;
		DropVector.z = 0.0F;

		ApplyMatrix( &Ships[Ship].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
		Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
		Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
		Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
		i = InitOneSecBull( OWNER_SHIP, Ship, ID, Ships[ Ship ].Object.Group,
							&Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
							&DropVector, Ships[ Ship ].Secondary, false );
		break;
		/*===================================================================
						Fireball Missile
		===================================================================*/
	case ENEMYFIREBALL:
		DropVector.x = 0.0F;
		DropVector.y = -1.0F;
		DropVector.z = 0.0F;

		ApplyMatrix( &Ships[Ship].Object.FinalMat, &DropVector, &DropVector ); /* Calc Drop Vector */
		Pos.x = ( DropVector.x * SEC_LAUNCH_OFFSET );
		Pos.y = ( DropVector.y * SEC_LAUNCH_OFFSET );
		Pos.z = ( DropVector.z * SEC_LAUNCH_OFFSET );
		i = InitOneSecBull( OWNER_SHIP, Ship, ID, Ships[ Ship ].Object.Group,
							&Ships[ Ship ].Object.Pos, &Pos, &Dir, &UpVector,
							&DropVector, Ships[ Ship ].Secondary, false );
		break;
	}

	if( i != INDEX_NONE )
	{
		SecBulls[ i ].FramelagAddition = GlobalFramelagAddition;
	}
}

/*===================================================================
	Procedure	:	Destroy secondary missile/mine and clean up.
	Input		:	u_int16_t		Secondary weapon index
				:	VECTOR	*	Detonation point
	Output		:	Nothing
===================================================================*/
void DestroySecondary( u_int16_t i, VECTOR * Int_Point )
{
	if( MyGameStatus != STATUS_SinglePlayer )
	{
		if( ( Ships[ WhoIAm ].Object.Flags & SHIP_SecFire ) &&
			( SecBulls[ i ].OwnerType == OWNER_SHIP ) &&
			( SecBulls[ i ].Owner == WhoIAm ) &&
			( SecBulls[ i ].ID == Ships[ WhoIAm ].SecBullIdCount ) )
		{
			return;
		}
	}

	switch( SecBulls[ i ].Weapon )
	{
	case ENEMYSPIRALMISSILE:
		CreateExplosion( Int_Point, SecBulls[i].GroupImIn );
		CleanUpSecBull( i );
		break;

	case ENEMYHOMINGMISSILE:
		CreateExplosion( Int_Point, SecBulls[i].GroupImIn );
		CleanUpSecBull( i );
		break;

	case ENEMYBLUEHOMINGMISSILE:
		CreateExplosion( Int_Point, SecBulls[i].GroupImIn );
		CleanUpSecBull( i );
		break;

	case ENEMYFIREBALL:
		CreateExplosion( Int_Point, SecBulls[i].GroupImIn );
		CleanUpSecBull( i );
		break;

	case ENEMYDEPTHCHARGE:
		PlayPannedSfx( SFX_BangBang, SecBulls[i].GroupImIn , &SecBulls[ i ].Pos, 0.0F );
		ExplodeSecondary( SecBulls[ i ].OwnerType, SecBulls[ i ].Owner, SecBulls[ i ].ID, DEPTHCHARGE_SHOCKWAVE );
		break;

	case MUGMISSILE:
		CreateExplosion( Int_Point, SecBulls[i].GroupImIn );
		CleanUpSecBull( i );
		break;

	case SOLARISMISSILE:
		CreateExplosion( Int_Point, SecBulls[i].GroupImIn );
		CleanUpSecBull( i );
		break;

	case THIEFMISSILE:
		CreateExplosion( Int_Point, SecBulls[i].GroupImIn );
		CleanUpSecBull( i );
		break;

	case ENEMYTENTACLE:
		CleanUpSecBull( i );
		break;

	case SCATTERMISSILE:
		CreateExplosion( Int_Point, SecBulls[i].GroupImIn );
		CleanUpSecBull( i );
		break;

	case GRAVGONMISSILE:
		SecBulls[i].ColPoint.x = Int_Point->x;
		SecBulls[i].ColPoint.y = Int_Point->y;
		SecBulls[i].ColPoint.z = Int_Point->z;
		CreateGravgonField( i );
		CreateExplosion( Int_Point, SecBulls[i].GroupImIn );
		CleanUpSecBull( i );
		break;

	case MULTIPLEMISSILE:
		CreateSmallExplosion( Int_Point, SecBulls[i].GroupImIn );
		CleanUpSecBull( i );
		break;

	case TITANSTARMISSILE:
		CreateExplosion( Int_Point, SecBulls[i].GroupImIn );
		CleanUpSecBull( i );
		break;

	case PINEMISSILE:
		CreateSmallExplosion( Int_Point, SecBulls[i].GroupImIn );
		CleanUpSecBull( i );
		break;

	case TITANSTARSHRAPNEL:
		PlayPannedSfx( SFX_Exp3, SecBulls[i].GroupImIn , &SecBulls[ i ].Pos, 0.0F );
		ExplodeSecondary( SecBulls[ i ].OwnerType, SecBulls[ i ].Owner, SecBulls[ i ].ID, TITANSTAR_SHOCKWAVE );
		break;

	case PINEMINE:
		PlayPannedSfx( SFX_Exp5, SecBulls[i].GroupImIn , &SecBulls[ i ].Pos, 0.0F );
		ExplodeSecondary( SecBulls[ i ].OwnerType, SecBulls[ i ].Owner, SecBulls[ i ].ID, ( PINE_SHOCKWAVE + ( SecBulls[ i ].Ammo / 2 ) ) );
		break;

	case PURGEMINE:
		PlayPannedSfx( SFX_Exp4, SecBulls[i].GroupImIn , &SecBulls[ i ].Pos, 0.0F );
		ExplodeSecondary( SecBulls[ i ].OwnerType, SecBulls[ i ].Owner, SecBulls[ i ].ID, PURGE_SHOCKWAVE );
		break;

	case QUANTUMMINE:
		PlayPannedSfx( SFX_QuantumMineExplode, SecBulls[i].GroupImIn , &SecBulls[ i ].Pos, 0.0F );
		ExplodeSecondary( SecBulls[ i ].OwnerType, SecBulls[ i ].Owner, SecBulls[ i ].ID, QUANTUM_SHOCKWAVE );
		break;

	case SPIDERMINE:
		PlayPannedSfx( SFX_Exp6, SecBulls[i].GroupImIn , &SecBulls[ i ].Pos, 0.0F );
		ExplodeSecondary( SecBulls[ i ].OwnerType, SecBulls[ i ].Owner, SecBulls[ i ].ID, SPIDER_SHOCKWAVE );
		break;

	default:
		CleanUpSecBull( i );
		break;
	}
}

/*===================================================================
	Procedure	:	Generate Mine list for new player
	Input		:	u_int16_t			Ship
				:	SHORTMINE	*	Mine Array to be filled in
				:	BYTE		*	Mine Number to be filled in
				:	BYTE			Section of Mines
	Output		:	Nothing

===================================================================*/

void SecondaryWeapons::gen_mine_list( u_int16_t Ship, SHORTMINE * MineSlots, BYTE * NumMines, BYTE Section )
{
	int16_t	Count;
	int16_t	i;
	int16_t	NumUsed = 0;
	float	Diff_Float;

	Diff_Float = (float) timer_run( &last_mine_timer ) / ticksperframe;

	Section = ( ( ( MAXSECONDARYWEAPONBULLETS + ( MAXGENMINECOUNT - 1 ) ) / MAXGENMINECOUNT ) - Section );

	for( Count = 0; Count < MAXGENMINECOUNT; Count++ )
	{
		i = ( Count + ( Section * MAXGENMINECOUNT ) );

		if( i < MAXSECONDARYWEAPONBULLETS )
		{
			if( MinesCopy[ Ship ][ i ].Owner != INDEX_NONE )
			{
				MineSlots[ NumUsed ].Owner		= MinesCopy[ Ship ][ i ].Owner;
				MineSlots[ NumUsed ].Group		= MinesCopy[ Ship ][ i ].Group;
				MineSlots[ NumUsed ].Pos		= MinesCopy[ Ship ][ i ].Pos;
				MineSlots[ NumUsed ].Offset		= MinesCopy[ Ship ][ i ].Offset;
				MineSlots[ NumUsed ].LifeCount	= ( MinesCopy[ Ship ][ i ].LifeCount + Diff_Float );
				MineSlots[ NumUsed ].Dir		= MinesCopy[ Ship ][ i ].Dir;
				MineSlots[ NumUsed ].UpVector	= MinesCopy[ Ship ][ i ].UpVector;
				MineSlots[ NumUsed ].DropDir	= MinesCopy[ Ship ][ i ].DropDir;
				MineSlots[ NumUsed ].BulletID	= MinesCopy[ Ship ][ i ].BulletID;
				MineSlots[ NumUsed ].Weapon		= MinesCopy[ Ship ][ i ].Weapon;
				NumUsed++;
			}
		}
	}

	*NumMines = (BYTE) NumUsed;
}

/*===================================================================
	Procedure	:	Generate Mines from list for new player
	Input		:	SHORTMINE	*	Mine Array
				:	BYTE			Number of Mines
	Output		:	Nothing
===================================================================*/
void SecondaryWeapons::regen_mine_list( SHORTMINE * Slots, BYTE Num )
{
	int16_t		Count;
	u_int16_t		i;

	for( Count = 0; Count < Num; Count++ )
	{
		i = InitOneSecBull( OWNER_SHIP, (BYTE) Slots[ Count ].Owner, Slots[ Count ].BulletID,
							Slots[ Count ].Group, &Slots[ Count ].Pos,
							&Slots[ Count ].Offset, &Slots[ Count ].Dir, &Slots[ Count ].UpVector,
							&Slots[ Count ].DropDir, (int8_t) Slots[ Count ].Weapon, false );
		if( i != INDEX_NONE )
		{
			SecBulls[i].LifeCount = Slots[ Count ].LifeCount;
		}
	}
}

/*===================================================================
	Procedure	:	Age received mines by the time since the mine
				:	list arrived ( last_mine_timer )
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void SecondaryWeapons::sync_mines()
{
	u_int16_t		i;
	u_int16_t		Next;
	float		Diff_Float;

	Diff_Float = (float) timer_run( &last_mine_timer ) / ticksperframe;

	i = FirstSecBullUsed;

	while( i != INDEX_NONE )
	{
		Next = SecBulls[ i ].Prev;							/* Next Secondary Bullet */

		if( SecBulls[ i ].SecType == SEC_MINE )
		{
			SecBulls[i].LifeCount += Diff_Float;
		}

		i = Next;
	}
}

/*===================================================================
	Procedure	:	Regenerate qued Mines
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void RegenerateQuedMines( void )
{
	int16_t				Count;
	SHORTMINE		*	I_Ptr;
	SHORTKILLMINE	*	K_Ptr;

	if( !Ships[ WhoIAm ].Mines && NumMissedMines )
	{
		for( Count = 0; Count < NumMissedMines; Count++ )
		{
			switch( MissedMines[ Count ].Type )
			{
			case MM_TYPE_INIT:
				I_Ptr = (SHORTMINE *) MissedMines[ Count ].Struct;

				// queued off the network before the level was loaded: check
				// its group against the level now
				if( I_Ptr->Group >= Mloadheader.num_groups )
				{
					DebugPrintf( "queued mine dropped (group %u)\n", (unsigned) I_Ptr->Group );
					break;
				}

				DebugPrintf( "Regenerated MissedInitMine() %d\n", Count );

				InitOneSecBull( I_Ptr->OwnerType, I_Ptr->Owner, I_Ptr->BulletID,
								I_Ptr->Group, &I_Ptr->Pos, &I_Ptr->Offset, &I_Ptr->Dir,
								&I_Ptr->UpVector, &I_Ptr->DropDir, (char) I_Ptr->Weapon, false );
				break;

			case MM_TYPE_KILL:
				K_Ptr = (SHORTKILLMINE *) MissedMines[ Count ].Struct;
				KillOwnerIDSecBulls( K_Ptr->OwnerType, K_Ptr->Owner, K_Ptr->ID );
				break;
			}
		}

		NumMissedMines = 0;
		NumMissedInitMines = 0;
	}
}

/*===================================================================
	Procedure	:	Copy Mines into copy of mines
	Input		:	u_int16_t		Player
	Output		:	Nothing
===================================================================*/
void SecondaryWeapons::copy_mines( u_int16_t Player )
{
	u_int16_t	i;
	u_int16_t	Next;
	int16_t	Num = 0;

	timer_run( &last_mine_timer );

	for( i = 0; i < MAXSECONDARYWEAPONBULLETS; i++ )
	{
		MinesCopy[ Player ][ i ].Owner = INDEX_NONE;
	}

	i = FirstSecBullUsed;

	while( i != INDEX_NONE )
	{
		Next = SecBulls[ i ].Prev;							/* Next Secondary Bullet */

		if( SecBulls[ i ].SecType == SEC_MINE )
		{
			MinesCopy[ Player ][ Num ].Owner	= SecBulls[ i ].Owner;
			MinesCopy[ Player ][ Num ].Group	= SecBulls[ i ].GroupImIn;
			MinesCopy[ Player ][ Num ].Pos		= SecBulls[ i ].Pos;
			MinesCopy[ Player ][ Num ].Offset	= SecBulls[ i ].Offset;
			MinesCopy[ Player ][ Num ].LifeCount= SecBulls[ i ].LifeCount;
			MinesCopy[ Player ][ Num ].Dir		= SecBulls[ i ].DirVector;
			MinesCopy[ Player ][ Num ].UpVector	= SecBulls[ i ].UpVector;
			MinesCopy[ Player ][ Num ].DropDir	= SecBulls[ i ].DropVector;
			MinesCopy[ Player ][ Num ].BulletID	= SecBulls[ i ].ID;
			MinesCopy[ Player ][ Num ].Weapon	= SecBulls[ i ].Weapon;
			Num++;
		}

		i = Next;
	}
}

/*===================================================================
	Procedure	:	Kill mine/missiles by owner/id
	Input		:	u_int16_t		OwnerType
				:	u_int16_t		Owner
				:	u_int16_t		ID
	Output		:	Nothing
===================================================================*/
void SecondaryWeapons::kill_owner_id( u_int16_t OwnerType, u_int16_t Owner, u_int16_t ID )
{
	u_int16_t	i;
	u_int16_t	Next;

	i = FirstSecBullUsed;

	while( i != INDEX_NONE )
	{
		Next = SecBulls[ i ].Prev;							/* Next Secondary Bullet */

		if( ( SecBulls[ i ].OwnerType == OwnerType ) && ( SecBulls[ i ].Owner == Owner ) && ( SecBulls[ i ].ID == ID ) )
		{
			if( ( SecBulls[i].SecType == SEC_MINE ) && ( Owner == WhoIAm ) ) SecAmmoUsed[ SecBulls[i].Weapon ]++;
			CleanUpSecBull( i );
		}

		i = Next;
	}
}

/*===================================================================
	Procedure	:	Check if within range of mine
	Input		:	VECTOR	*	Pos
	Output		:	bool		True/False ( True if collision )
===================================================================*/
bool CheckForMines( VECTOR * Pos )
{
	u_int16_t		i;
	u_int16_t		Next;
	VECTOR		DistVector;
	float		DistToMine;

	i = FirstSecBullUsed;

	while( i != INDEX_NONE )
	{
		Next = SecBulls[ i ].Prev;							/* Next Secondary Bullet */

		if( SecBulls[ i ].SecType == SEC_MINE )
		{
			DistVector.x = ( Pos->x - SecBulls[ i ].Pos.x );
			DistVector.y = ( Pos->y - SecBulls[ i ].Pos.y );
			DistVector.z = ( Pos->z - SecBulls[ i ].Pos.z );
			DistToMine = VectorLength( &DistVector );

			if( DistToMine < ( BLOCKSIZE * 6.0F ) )			// 6 Blocks
			{
				return true;
			}
		}

		i = Next;
	}

	return false;
}

/*===================================================================
	Procedure	:	Smoke / damage effects for a damaged ship
	Input		:	u_int16_t		Ship
	Output		:	Nothing
===================================================================*/
void SecondaryWeapons::damaged_effects( u_int16_t i )
{
	u_int16_t	fmpoly;
	VECTOR	TempUp;
	VECTOR	MoveDir;
	VECTOR	LookDir;
	float	Cos;

	ShipSmokeInterval = (float) 1;

	if( ( Ships[ i ].enable ) &&
		( Ships[ i ].Object.Mode != LIMBO_MODE ) &&
		( Ships[ i ].Object.Mode != GAMEOVER_MODE ) &&
		( ( GameStatus[i] == STATUS_Normal ) || ( GameStatus[i] == STATUS_SinglePlayer ) ) )
	{
		if( Ships[i].Object.Mode == DEATH_MODE )
		{
			MoveDir = Ships[i].LastMove;
			NormaliseVector( &MoveDir );
			LookDir.x = ( Ships[i].Object.Pos.x + ( MoveDir.x * ( SHIP_RADIUS * 0.65F ) ) );
			LookDir.y = ( Ships[i].Object.Pos.y + ( MoveDir.y * ( SHIP_RADIUS * 0.65F ) ) );
			LookDir.z = ( Ships[i].Object.Pos.z + ( MoveDir.z * ( SHIP_RADIUS * 0.65F ) ) );
			MoveDir.x = -MoveDir.x;
			MoveDir.y = -MoveDir.y;
			MoveDir.z = -MoveDir.z;
			CreateSpotFXBurning( &LookDir, &MoveDir, Ships[ i ].Object.Group );
		}

		if( Ships[ i ].Object.Hull < 64 )
		{
			if( IsGroupVisible[ Ships[ i ].Object.Group ] )
			{
				ShipSmokeTimes[ i ] += framelag;

				if( ShipSmokeTimes[ i ] >= ShipSmokeInterval )
				{
					ShipSmokeTimes[ i ] = 0.0F;

					MoveDir = Ships[i].LastMove;
					ApplyMatrix( &Ships[ i ].Object.FinalMat, &Forward, &LookDir );
					NormaliseVector( &MoveDir );
					NormaliseVector( &LookDir );

					Cos = DotProduct( &MoveDir, &LookDir );

					if( Cos > -0.1F )														// Only when moving forward
					{
						fmpoly = FindFreeFmPoly();

						if( fmpoly != INDEX_NONE )
						{
							FmPolys[ fmpoly ].LifeCount = 1000.0F;
							ApplyMatrix( &Ships[ i ].Object.FinalMat, &Backward, &FmPolys[ fmpoly ].Dir );
							ApplyMatrix( &Ships[ i ].Object.FinalMat, &SlideUp, &TempUp );
							FmPolys[ fmpoly ].UpVector = SlideUp;
							FmPolys[ fmpoly ].Pos.x = ( Ships[ i ].Object.Pos.x + ( FmPolys[ fmpoly ].Dir.x * ( 250.0F * GLOBAL_SCALE ) ) + ( TempUp.x * ( -26.0F * GLOBAL_SCALE ) ) );
							FmPolys[ fmpoly ].Pos.y = ( Ships[ i ].Object.Pos.y + ( FmPolys[ fmpoly ].Dir.y * ( 250.0F * GLOBAL_SCALE ) ) + ( TempUp.y * ( -26.0F * GLOBAL_SCALE ) ) );
							FmPolys[ fmpoly ].Pos.z = ( Ships[ i ].Object.Pos.z + ( FmPolys[ fmpoly ].Dir.z * ( 250.0F * GLOBAL_SCALE ) ) + ( TempUp.z * ( -26.0F * GLOBAL_SCALE ) ) );
							FmPolys[ fmpoly ].SeqNum = FM_BLACK_SMOKE;
							FmPolys[ fmpoly ].Frame = 0.0F;
							FmPolys[ fmpoly ].R = ( 64 - (BYTE)Ships[ i ].Object.Hull ) * 3;
							FmPolys[ fmpoly ].G = ( 64 - (BYTE)Ships[ i ].Object.Hull ) * 3;
							FmPolys[ fmpoly ].B = ( 64 - (BYTE)Ships[ i ].Object.Hull ) * 3;
							FmPolys[ fmpoly ].Trans = 255;
							FmPolys[ fmpoly ].Frm_Info = &Exp_Header;
							FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
							FmPolys[ fmpoly ].Rot = (float) Random_Range( 360 );
							FmPolys[ fmpoly ].xsize = SMOKE_TRAIL_SIZE;
							FmPolys[ fmpoly ].ysize = SMOKE_TRAIL_SIZE;
							FmPolys[ fmpoly ].Speed = ( ( ( ( (float) Random_Range( 4000 ) ) / 1000.0F ) + 2.0F ) * GLOBAL_SCALE ); //( 16.0F * GLOBAL_SCALE );
							FmPolys[ fmpoly ].UpSpeed = 0.0F;
							FmPolys[ fmpoly ].Group = Ships[ i ].Object.Group;
							AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
						}
					}
				}
			}
		}
		else
		{
			ShipSmokeTimes[ i ] = 0.0F;
		}
	}
}

/*===================================================================
	Procedure	:	Drop Currently selected secondary weapon
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void SecondaryWeapons::drop_secondary()
{
	float	Speed;
	float	LifeCount;
	int16_t	Count = 0;
	int16_t	PickupNum;
	int16_t	Secondary;
	VECTOR	DirVector;

	Secondary = Ships[ WhoIAm ].Secondary;

	switch( Secondary )
	{
	case QUANTUMMINE:
		if( SecondaryWeaponsGot[ Secondary ] && SecondaryAmmo[ Secondary ] )
		{
			PickupNum = PICKUP_QuantumPickup;
			Count = 1;
		}
		break;

	case GRAVGONMISSILE:
		if( SecondaryWeaponsGot[ Secondary ] && SecondaryAmmo[ Secondary ] )
		{
			PickupNum = PICKUP_Gravgon;
			Count = 1;
		}
		break;

	case TITANSTARMISSILE:
		if( SecondaryWeaponsGot[ Secondary ] && SecondaryAmmo[ Secondary ] )
		{
			PickupNum = PICKUP_TitanStar;
			Count = 1;
		}
		break;

	case SCATTERMISSILE:
		if( SecondaryWeaponsGot[ Secondary ] && SecondaryAmmo[ Secondary ] )
		{
			PickupNum = PICKUP_Scatter;
			Count = 1;
		}
		break;

	case THIEFMISSILE:
		if( SecondaryWeaponsGot[ Secondary ] && SecondaryAmmo[ Secondary ] )
		{
			PickupNum = PICKUP_Thief;
			Count = 1;
		}
		break;

	case SPIDERMINE:
		if( SecondaryWeaponsGot[ Secondary ] && ( SecondaryAmmo[ Secondary ] >= 3 ) )
		{
			PickupNum = PICKUP_SpiderPod;
			Count = 3;
		}
		break;

	case MULTIPLEMISSILE:
		if( SecondaryWeaponsGot[ Secondary ] && ( SecondaryAmmo[ Secondary ] >= 50 ) )
		{
			PickupNum = PICKUP_Launcher;
			Count = 50;
		}
		break;

	case SOLARISMISSILE:
		if( SecondaryWeaponsGot[ Secondary ] && ( SecondaryAmmo[ Secondary ] >= 3 ) )
		{
			PickupNum = PICKUP_HeatseakerPickup;
			Count = 3;
		}
		break;

	case PINEMINE:
		if( SecondaryWeaponsGot[ Secondary ] && ( SecondaryAmmo[ Secondary ] >= 3 ) )
		{
			PickupNum = PICKUP_PinePickup;
			Count = 3;
		}
		break;

	case MUGMISSILE:
		if( SecondaryWeaponsGot[ Secondary ] && ( SecondaryAmmo[ Secondary ] >= 3 ) )
		{
			PickupNum = PICKUP_Mugs;
			Count = 3;
		}
		break;

	case PURGEMINE:
		if( SecondaryWeaponsGot[ Secondary ] && ( SecondaryAmmo[ Secondary ] >= 3 ) )
		{
			PickupNum = PICKUP_PurgePickup;
			Count = 3;
		}
		break;
	}

	if( Count )
	{
		SecondaryAmmo[ Secondary ] -= Count;
		if( !SecondaryAmmo[ Secondary ] ) SecondaryWeaponsGot[ Secondary ] = 0;
		ApplyMatrix( &Ships[WhoIAm].Object.FinalMat, &Forward, &DirVector );
		LifeCount = -1.0F;
		Speed = PICKUP_SPEED;
		InitOnePickup( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group, &DirVector, Speed, PickupNum, WhoIAm, ++Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
		DropPickupSend( &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group ,&DirVector, Speed, PickupNum, Ships[ WhoIAm ].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
	}
}

/*===================================================================
	Procedure	:	Create TitanStar Shrapnel
	Input		:	u_int16_t		SecBull Index
				:	VECTOR	*	Pos
				:	VECTOR	*	Dir
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateTitanStarShrapnel( u_int16_t i, VECTOR * Pos, VECTOR * Dir, u_int16_t Group )
{
	int16_t	Count;
	int16_t	NumLeft;
	int16_t	ShipTargCount;
	VECTOR	UpVector = { 0.0F, 1.0F, 0.0F };
	VECTOR	DropVector = { 0.0F, 0.0F, 0.0F };
	VECTOR	DirVector;
	ENEMY	*	Enemy;
	ENEMY	*	NextEnemy;
	BYTE	MyTeam = 0;
	BYTE	ShipsTeam = 1;

	u_int16_t	FirstID;
	VECTOR	Directions[ NUMTITANBITS ];

	if( SecBulls[i].OwnerType == OWNER_SHIP )
		if( TeamGame ) MyTeam = TeamNumber[ SecBulls[i].Owner ];

	NumLeft = NUMTITANBITS;
	ShipTargCount = 0;

	FirstID = Ships[ SecBulls[i].Owner ].SecBullIdCount + 1;

	// for each baby titan to create
	while( NumLeft )
	{

		// send one baby titan after each multi-player player
		for( Count = 0; Count < MAX_PLAYERS; Count++ )
		{
			if( TeamGame ) ShipsTeam = TeamNumber[ Count ];

			if( ( ( SecBulls[i].OwnerType == OWNER_SHIP ) && ( Count != SecBulls[i].Owner ) && ( MyTeam != ShipsTeam ) ) || ( SecBulls[i].OwnerType != OWNER_SHIP ) )
			{
				if( NumLeft )
				{
					if( (Ships[Count].enable ) && (Ships[Count].Object.Mode != LIMBO_MODE) && ((GameStatus[Count] == STATUS_Normal )||(GameStatus[Count] == STATUS_SinglePlayer ) ) && !Ships[Count].Invul )
					{
						if( !SoundInfo[ Ships[ Count ].Object.Group ][ Group ] )
						{
							DirVector.x = ( Ships[ Count ].Object.Pos.x - SecBulls[i].Pos.x );
							DirVector.y = ( Ships[ Count ].Object.Pos.y - SecBulls[i].Pos.y );
							DirVector.z = ( Ships[ Count ].Object.Pos.z - SecBulls[i].Pos.z );
							NormaliseVector( &DirVector );

							if( ShipTargCount )
							{
								DirVector.x += ( ( ( (float) Random_Range( 10000 ) ) / 12500.0F ) - 0.4F );
								DirVector.y += ( ( ( (float) Random_Range( 10000 ) ) / 12500.0F ) - 0.4F );
								DirVector.z += ( ( ( (float) Random_Range( 10000 ) ) / 12500.0F ) - 0.4F );
								NormaliseVector( &DirVector );
							}

							InitOneSecBull( SecBulls[i].OwnerType, (BYTE) SecBulls[i].Owner, ++Ships[ SecBulls[i].Owner ].SecBullIdCount,
											Group, Pos, &DropVector, &DirVector, &UpVector,
											&DropVector, TITANSTARSHRAPNEL, false );
							Directions[ NumLeft-1 ] = DirVector;
							NumLeft--;
						}
					}
				}
			}
		}

		// send the rest of baby titans towards any enemies
		Enemy = FirstEnemyUsed;
		while( ( Enemy != nullptr ) && ( NumLeft ) )
		{
			NextEnemy = Enemy->NextUsed;

			if( ( Enemy->Status & ENEMY_STATUS_Enable ) )
			{
				if( !( ( SecBulls[i].OwnerType == OWNER_ENEMY ) && ( SecBulls[i].Owner == Enemy->Index ) ) )
				{
					if( !SoundInfo[ Enemy->Object.Group ][ Group ] )
					{
						DirVector.x = ( Enemy->Object.Pos.x - SecBulls[i].Pos.x );
						DirVector.y = ( Enemy->Object.Pos.y - SecBulls[i].Pos.y );
						DirVector.z = ( Enemy->Object.Pos.z - SecBulls[i].Pos.z );
						NormaliseVector( &DirVector );

						if( ShipTargCount )
						{
							DirVector.x += ( ( ( (float) Random_Range( 10000 ) ) / 12500.0F ) - 0.4F );
							DirVector.y += ( ( ( (float) Random_Range( 10000 ) ) / 12500.0F ) - 0.4F );
							DirVector.z += ( ( ( (float) Random_Range( 10000 ) ) / 12500.0F ) - 0.4F );
							NormaliseVector( &DirVector );
						}

						InitOneSecBull( SecBulls[i].OwnerType, (BYTE) SecBulls[i].Owner, ++Ships[ SecBulls[i].Owner ].SecBullIdCount,
										Group, Pos, &DropVector, &DirVector, &UpVector,
										&DropVector, TITANSTARSHRAPNEL, false );
						Directions[ NumLeft-1 ] = DirVector;

						Enemy->AIFlags |= AI_TARGETED_ONEOFF;
						Enemy->TargetingPos = SecBulls[ i ].Pos;
						Enemy->TargetingDir = SecBulls[ i ].DirVector;

						NumLeft--;
					}
				}
			}
			Enemy = NextEnemy;
		}

		ShipTargCount++;

		// send any left over baby titans at random directions
		if( NumLeft == NUMTITANBITS )
		{
			for( Count = 0; Count < NUMTITANBITS; Count++ )
			{
				DirVector.x = Dir->x + ( ( ( (float) Random_Range( 10000 ) ) / 12500.0F ) - 0.4F );
				DirVector.y = Dir->y + ( ( ( (float) Random_Range( 10000 ) ) / 12500.0F ) - 0.4F );
				DirVector.z = Dir->z + ( ( ( (float) Random_Range( 10000 ) ) / 12500.0F ) - 0.4F );
				NormaliseVector( &DirVector );

				InitOneSecBull( SecBulls[i].OwnerType, (BYTE) SecBulls[i].Owner, ++Ships[ SecBulls[i].Owner ].SecBullIdCount,
								Group, Pos, &DropVector, &DirVector, &UpVector,
								&DropVector, TITANSTARSHRAPNEL, false );
				Directions[ Count ] = DirVector;

			}
			break;
		}
	}

	if( ( SecBulls[ i ].OwnerType == OWNER_SHIP ) && ( SecBulls[ i ].Owner == WhoIAm ) )
	{
		TitanBitsSend( SecBulls[i].OwnerType, SecBulls[i].Owner, FirstID, Group, Pos,
							&DropVector, &UpVector, &DropVector, TITANSTARSHRAPNEL, &Directions[ 0 ] );
	}

}


/*===================================================================
	Procedure	:	Create New Smoke Ring
	Input		:	VECTOR	*	Position
				:	VECTOR	*	DirVector
				:	VECTOR	*	UpVector
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateSmokeRing( VECTOR * Pos, VECTOR * DirVector, VECTOR * UpVector, u_int16_t Group )
{
	int16_t	Count;
	VECTOR	TempDir;
	QUAT	TempQuat;
	MATRIX	TempMat;
	u_int16_t	fmpoly;

	TempQuat.FromDirAndUp(DirVector, UpVector);
	TempQuat.ToMatrix(&TempMat);

	for( Count = 0; Count < 20; Count++ )
	{
		TempDir.x = (float) fast_sinf( D2R( Count * 18 ) );
		TempDir.y = 0.0F;
		TempDir.z = (float) fast_cosf( D2R( Count * 18 ) );

		ApplyMatrix( &TempMat, &TempDir, &TempDir );

		fmpoly = FindFreeFmPoly();

		if( fmpoly != INDEX_NONE )
		{
			FmPolys[ fmpoly ].LifeCount = 1000.0F;
			FmPolys[ fmpoly ].Pos = *Pos;
			FmPolys[ fmpoly ].SeqNum = FM_SMOKE_RING;
			FmPolys[ fmpoly ].Frame = 0.0F;
			FmPolys[ fmpoly ].AnimSpeed = 8.0F;
			FmPolys[ fmpoly ].R = 255;
			FmPolys[ fmpoly ].G = 255;
			FmPolys[ fmpoly ].B = 255;
			FmPolys[ fmpoly ].Trans = 255;
			FmPolys[ fmpoly ].Frm_Info = &NewTrail_Header;
			FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
			FmPolys[ fmpoly ].Rot = (float) Random_Range( 360 );
			FmPolys[ fmpoly ].xsize = NEW_TRAIL_SIZE * 4.0F;
			FmPolys[ fmpoly ].ysize = NEW_TRAIL_SIZE * 4.0F;
			FmPolys[ fmpoly ].Dir = TempDir;
			FmPolys[ fmpoly ].Speed = ( MISSILE_SPEED * 0.4F );
			FmPolys[ fmpoly ].Group = Group;
			AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
		}
	}
}

/*===================================================================
	Procedure	:	Create Splash
	Input		:	VECTOR	*	Position
				:	VECTOR	*	DirVector
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateSplash( VECTOR * Pos, VECTOR * DirVector, u_int16_t Group )
{
	int16_t	Count;
	VECTOR	TempDir;
	u_int16_t	fmpoly;
	VECTOR	RevDir;
	VECTOR	NewPos;
	float	Scalar;
	u_int8_t	Red;
	u_int8_t	Green;
	u_int8_t	Blue;

	GetWaterColour( Group, &Red, &Green, &Blue );

	NewPos.x = Pos->x;
	NewPos.y = Pos->y + 1.0F;
	NewPos.z = Pos->z;

	RevDir.x = -DirVector->x;
	RevDir.y = -DirVector->y;
	RevDir.z = -DirVector->z;
	NormaliseVector( &RevDir );

	for( Count = 0; Count < 20; Count++ )
	{
		TempDir.x = (float) fast_cosf( D2R( Count * 18 ) );
		TempDir.y = 0.0F;
		TempDir.z = (float) fast_sinf( D2R( Count * 18 ) );

		Scalar = 1.5F + ( DotProduct( &TempDir, &RevDir ) * -( ( ( (float) Random_Range( 10000 ) ) / 2000.0F ) ) + 1.5F );
		TempDir.y = 1.0F;

		NormaliseVector( &TempDir );
		TempDir.x *= Scalar;
		TempDir.y *= Scalar;
		TempDir.z *= Scalar;

		fmpoly = FindFreeFmPoly();

		if( fmpoly != INDEX_NONE )
		{
			FmPolys[ fmpoly ].LifeCount = ( (float) Random_Range( 180 ) ) + 60.0F;
			FmPolys[ fmpoly ].Pos = NewPos;
			FmPolys[ fmpoly ].SeqNum = FM_SPOTFX_WATERSPLASH;
			FmPolys[ fmpoly ].Frm_Info = &Bits_Header;
			FmPolys[ fmpoly ].Frame = 0.0F;
			FmPolys[ fmpoly ].AnimSpeed = ( ( (float) Random_Range( 10000 ) ) / 1000.0F ) + 8.0F;
			FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
			FmPolys[ fmpoly ].Trans = 255;
			FmPolys[ fmpoly ].Dir = TempDir;
			FmPolys[ fmpoly ].R = ( 32 + ( Red / 2 ) );
			FmPolys[ fmpoly ].G = ( 32 + ( Green / 2 ) );
			FmPolys[ fmpoly ].B = ( 32 + ( Blue / 2 ) );
			FmPolys[ fmpoly ].Start_R = FmPolys[ fmpoly ].R;
			FmPolys[ fmpoly ].Start_G = FmPolys[ fmpoly ].G;
			FmPolys[ fmpoly ].Start_B = FmPolys[ fmpoly ].B;
			FmPolys[ fmpoly ].Speed = 0.0F;
			FmPolys[ fmpoly ].Rot = 0.0F;
			FmPolys[ fmpoly ].xsize = ( ( ( (float) Random_Range( 16 ) ) + 8.0F ) * GLOBAL_SCALE );
			FmPolys[ fmpoly ].ysize = FmPolys[ fmpoly ].xsize;
			FmPolys[ fmpoly ].Group = Group;
			AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
		}

	}
}

/*===================================================================
	Procedure	:	Find Enemy closest to center of target
	Input		:	VECTOR	*	Pos
				:	VECTOR	*	Dir
				:	u_int16_t		Group
				:	float		View Cone Cosine
				:	float	*	Closest Cos
	Output		:	u_int16_t		Enemy Index (-1 if none)
===================================================================*/
u_int16_t TargetClosestEnemy( VECTOR * Pos, VECTOR * Dir, u_int16_t Group, float ViewConeCos, float * ClosestCos )
{
	float		Cos;
	u_int16_t		ClosestEnemy = INDEX_NONE;
	VECTOR		TempVector;
	VECTOR		DirVector;
	VECTOR		NormVector;
	VECTOR		Int_Point;
	NORMAL		Int_Normal;
	u_int16_t		Int_Group;
	ENEMY	*	Enemy;
	ENEMY	*	NextEnemy;
	u_int16_t		TempEnemyIndex;

	Enemy = FirstEnemyUsed;

	while( Enemy != nullptr )
	{
		NextEnemy = Enemy->NextUsed;

		if( ( Enemy->Status & ENEMY_STATUS_Enable ) )
		{
			if( !SoundInfo[ Enemy->Object.Group ][ Group ] )
			{
				DirVector.x = ( Enemy->Object.Pos.x - Pos->x );
				DirVector.y = ( Enemy->Object.Pos.y - Pos->y );
				DirVector.z = ( Enemy->Object.Pos.z - Pos->z );
				NormVector = DirVector;
				NormaliseVector( &NormVector );

				Cos = DotProduct( &NormVector, Dir );

				if( ( Cos >= ViewConeCos ) && ( Cos > *ClosestCos ) )
				{
					if( !BackgroundCollide( &MCloadheadert0, &Mloadheader, Pos, Group, &DirVector,
											&Int_Point, &Int_Group, &Int_Normal, &TempVector, true, nullptr ) )
					{
						*ClosestCos = Cos;
						ClosestEnemy = Enemy->Index;
					}
					else
					{
						TempEnemyIndex = CheckAnyEnemyHit();

						if( TempEnemyIndex == Enemy->Index )
						{
							*ClosestCos = Cos;
							ClosestEnemy = TempEnemyIndex;
						}
					}
				}
			}
		}

		Enemy = NextEnemy;
	}
	return( ClosestEnemy );
}

/*===================================================================
	Procedure	:	Find Secondary closest to center of target
	Input		:	VECTOR	*	Pos
				:	VECTOR	*	Dir
				:	u_int16_t		Group
				:	u_int16_t		My Type
				:	u_int16_t		My Index
				:	float		View Cone Cosine
				:	float	*	Closest Cos
	Output		:	u_int16_t		SecBulls (Secondary) Index (-1 if none)
===================================================================*/
u_int16_t TargetClosestSecondary( VECTOR * Pos, VECTOR * Dir, u_int16_t Group, u_int16_t MeType, u_int16_t Me, float ViewConeCos, float * ClosestCos )
{
	float		Cos;
	u_int16_t		ClosestSecondary = INDEX_NONE;
	VECTOR		TempVector;
	VECTOR		DirVector;
	VECTOR		NormVector;
	VECTOR		Int_Point;
	NORMAL		Int_Normal;
	u_int16_t		Int_Group;

	int16_t		Count;
	GROUPLIST * GroupsVisible;
	u_int16_t	  * GroupList;
	u_int16_t		CurrentGroup;
	SECONDARYWEAPONBULLET * SecBull;
	BYTE		MyTeam = 0;
	BYTE		ShipsTeam = 1;

	if( MeType == OWNER_SHIP )
	{
		if( TeamGame ) MyTeam = TeamNumber[ Me ];
	}

	GroupsVisible = VisibleGroups( Group );

	GroupList = GroupsVisible->group;

	for( Count = 0; Count < GroupsVisible->groups; Count++ )
	{
		CurrentGroup = GroupList[ Count ];

		SecBull = SecBullGroups[ CurrentGroup ];

		while( SecBull )
		{
			if( SecBull->Flags & SECFLAGS_CanTarget )
			{
				if( TeamGame ) ShipsTeam = TeamNumber[ SecBull->Owner ];

				if( ( TeamGame && ( MyTeam != ShipsTeam ) ) || !TeamGame )
				{
					if( ( SecBull->OwnerType != MeType ) || ( SecBull->Owner != Me ) )
					{
						DirVector.x = ( SecBull->Pos.x - Pos->x );
						DirVector.y = ( SecBull->Pos.y - Pos->y );
						DirVector.z = ( SecBull->Pos.z - Pos->z );
						NormVector = DirVector;
						NormaliseVector( &NormVector );

						Cos = DotProduct( &NormVector, Dir );

						if( ( Cos >= ViewConeCos ) && ( Cos > *ClosestCos ) )
						{
							if( !BackgroundCollide( &MCloadheadert0, &Mloadheader, Pos, Group, &DirVector,
													&Int_Point, &Int_Group, &Int_Normal, &TempVector, true, nullptr ) )
							{
								*ClosestCos = Cos;
								ClosestSecondary = SecBull->Index;
							}
						}
					}
				}
			}

			SecBull = SecBull->NextInGroup;
		}
	}

	return( ClosestSecondary );
}

/*===================================================================
	Procedure	:	Test proximity to ships
	Input		:	VECTOR	*	Pos
				:	u_int16_t		Group
				:	float		Radius
				:	u_int16_t		My Type
				:	u_int16_t		My Index ( -1 Even Me )
	Output		:	bool		True/False
===================================================================*/
bool CheckProximityToShips( VECTOR * Pos, u_int16_t Group, float Radius, u_int16_t OwnerType, u_int16_t Owner )
{
	u_int16_t	Count;
	VECTOR	TempVector;
	VECTOR	IntPoint;
	NORMAL	IntPointNormal;
	u_int16_t	EndGroup;
	float	DistToShip;
	VECTOR	DirVector;

	for( Count = 0; Count < MAX_PLAYERS; Count++ )
	{
		if( !( ( OwnerType == OWNER_SHIP ) && ( Owner == Count ) ) )
		{
			if( (Ships[Count].enable ) && (Ships[Count].Object.Mode != LIMBO_MODE) && ((GameStatus[Count] == STATUS_Normal )||(GameStatus[Count] == STATUS_SinglePlayer ) ) )
			{
				if( !SoundInfo[ Ships[ Count ].Object.Group ][ Group ] )
				{
					DirVector.x = ( Ships[ Count ].Object.Pos.x - Pos->x );
					DirVector.y = ( Ships[ Count ].Object.Pos.y - Pos->y );
					DirVector.z = ( Ships[ Count ].Object.Pos.z - Pos->z );

					DistToShip = VectorLength( &DirVector );

					if( DistToShip < Radius )
					{
						if( BackgroundCollide( &MCloadheadert0, &Mloadheader, Pos, Group,
										&DirVector, (VECTOR *) &IntPoint, &EndGroup, &IntPointNormal,
										&TempVector, true, nullptr ) == false )
						{
							return( true );
						}
					}
				}
			}
		}
	}
	return( false );
}

/*===================================================================
	Procedure	:	Test proximity to Enemies
	Input		:	VECTOR	*	Pos
				:	u_int16_t		Group
				:	float	*	Radius
				:	u_int16_t		My Type
				:	u_int16_t		My Index ( -1 Even Me )
	Output		:	u_int16_t		Enemy
===================================================================*/
u_int16_t GetClosestEnemy( VECTOR * Pos, u_int16_t Group, float * Radius, u_int16_t OwnerType, u_int16_t Owner )
{
	VECTOR		TempVector;
	VECTOR		IntPoint;
	NORMAL		IntPointNormal;
	u_int16_t		EndGroup;
	ENEMY	*	Enemy;
	ENEMY	*	NextEnemy;
	float		DistToEnemy;
	VECTOR		DirVector;
	u_int16_t		Closest = INDEX_NONE;
	u_int16_t		TempEnemyIndex;

	Enemy = FirstEnemyUsed;

	while( Enemy != nullptr )
	{
		NextEnemy = Enemy->NextUsed;

		if( !( ( OwnerType == OWNER_ENEMY ) && ( Owner == Enemy->Index ) ) )
		{
			if( ( Enemy->Status & ENEMY_STATUS_Enable ) )
			{
				if( !SoundInfo[ Enemy->Object.Group ][ Group ] )
				{
					DirVector.x = ( Enemy->Object.Pos.x - Pos->x );
					DirVector.y = ( Enemy->Object.Pos.y - Pos->y );
					DirVector.z = ( Enemy->Object.Pos.z - Pos->z );

					DistToEnemy = VectorLength( &DirVector );

					if( DistToEnemy < *Radius )
					{
						if( !BackgroundCollide( &MCloadheadert0, &Mloadheader, Pos, Group,
										&DirVector, (VECTOR *) &IntPoint, &EndGroup, &IntPointNormal,
										&TempVector, true, nullptr ) )
						{
							Closest = Enemy->Index;
							*Radius = DistToEnemy;
						}
						else
						{
							TempEnemyIndex = CheckAnyEnemyHit();

							if( TempEnemyIndex == Enemy->Index )
							{
								Closest = TempEnemyIndex;
								*Radius = DistToEnemy;
							}
						}
					}
				}
			}
		}

		Enemy = NextEnemy;
	}
	return( Closest );
}

/*===================================================================
	Procedure	:	Create FireBall
	Input		:	VECTOR	*	Position
				:	VECTOR	*	Direction
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void CreateFireBall( VECTOR * Pos, VECTOR * Dir, u_int16_t Group )
{
	int16_t	Count;
	u_int16_t	fmpoly;
	VECTOR	Offset;
	float	Dist;

	for( Count = 0; Count < 10; Count++ )
	{
		Offset.x = ( ( (float) Random_Range( 10000 ) / 5000.0F ) - 1.0F );	// -1 to +1
		Offset.y = ( ( (float) Random_Range( 10000 ) / 5000.0F ) - 1.0F );
		Offset.z = ( ( (float) Random_Range( 10000 ) / 5000.0F ) - 1.0F );
		NormaliseVector( &Offset );
		Dist = (float) Random_Range( 40 );
		Offset.x *= Dist;
		Offset.y *= Dist;
		Offset.z *= Dist;
		Offset.x += ( Dir->x * 20.0F );
		Offset.y += ( Dir->y * 20.0F );
		Offset.z += ( Dir->z * 20.0F );

		fmpoly = FindFreeFmPoly();

		if( fmpoly != INDEX_NONE )
		{
			FmPolys[ fmpoly ].LifeCount = Dist;
			FmPolys[ fmpoly ].Pos.x = ( Pos->x + Offset.x );
			FmPolys[ fmpoly ].Pos.y = ( Pos->y + Offset.y );
			FmPolys[ fmpoly ].Pos.z = ( Pos->z + Offset.z );
			FmPolys[ fmpoly ].SeqNum = FM_FIREBALL;
			FmPolys[ fmpoly ].AnimSpeed = ( 2.0F - ( Dist / 22.0F ) );
			FmPolys[ fmpoly ].Frame = 0.0F;
			FmPolys[ fmpoly ].R = 128;
			FmPolys[ fmpoly ].G = 64;
			FmPolys[ fmpoly ].B = 64;
			FmPolys[ fmpoly ].Start_R = 128;
			FmPolys[ fmpoly ].Start_G = 64;
			FmPolys[ fmpoly ].Start_B = 64;
			FmPolys[ fmpoly ].Trans = 255;
			FmPolys[ fmpoly ].Frm_Info = &Exp_Header;
			FmPolys[ fmpoly ].Flags = FM_FLAG_ZERO;
			FmPolys[ fmpoly ].Rot = (float) Random_Range( 360 );
			FmPolys[ fmpoly ].xsize = ( 6.0F * GLOBAL_SCALE );
			FmPolys[ fmpoly ].ysize = ( 6.0F * GLOBAL_SCALE );
			FmPolys[ fmpoly ].Dir.x = -Dir->x;
			FmPolys[ fmpoly ].Dir.y = -Dir->y;
			FmPolys[ fmpoly ].Dir.z = -Dir->z;
			NormaliseVector( &FmPolys[ fmpoly ].Dir );
			FmPolys[ fmpoly ].Speed = ( -10.0F * GLOBAL_SCALE );
			FmPolys[ fmpoly ].UpSpeed = 0.0F;
			FmPolys[ fmpoly ].Group = Group;
			AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
		}
	}

	fmpoly = FindFreeFmPoly();

	if( fmpoly != INDEX_NONE )
	{
		FmPolys[ fmpoly ].LifeCount = 1000.0F;
		FmPolys[ fmpoly ].Pos = *Pos;
		FmPolys[ fmpoly ].SeqNum = FM_ANIMSPEED;
		FmPolys[ fmpoly ].AnimSpeed = 1.0F;
		FmPolys[ fmpoly ].Frame = 0.0F;
		FmPolys[ fmpoly ].Frm_Info = &Exp_Header;
		FmPolys[ fmpoly ].Flags = FM_FLAG_MOVEOUT;
		FmPolys[ fmpoly ].R = 64;
		FmPolys[ fmpoly ].G = 64;
		FmPolys[ fmpoly ].B = 64;
		FmPolys[ fmpoly ].Start_R = 64;
		FmPolys[ fmpoly ].Start_G = 64;
		FmPolys[ fmpoly ].Start_B = 64;
		FmPolys[ fmpoly ].Trans = 255;
		FmPolys[ fmpoly ].Dir = *Dir;
		FmPolys[ fmpoly ].Speed = 0.0F;
		FmPolys[ fmpoly ].Group = Group;
		FmPolys[ fmpoly ].Rot = (float) Random_Range( 360 );
		FmPolys[ fmpoly ].xsize = ( 6.0F * GLOBAL_SCALE );
		FmPolys[ fmpoly ].ysize = ( 6.0F * GLOBAL_SCALE );
		AddFmPolyToTPage( fmpoly, GetTPage( *FmPolys[ fmpoly ].Frm_Info, 0 ) );
	}
}

/*===================================================================
	Procedure	:	Setup Group link lists for secondary weapoons
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void SecondaryWeapons::setup_groups()
{
	int16_t	Count;

	for( Count = 0; Count < MAXGROUPS; Count++ )
	{
		SecBullGroups[ Count ] = nullptr;
		NumSecBullsPerGroup[ Count ] = 0;
	}
}

/*===================================================================
	Procedure	:	Add Secondary bullet to group link list
	Input		:	u_int16_t		SecBull Index
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void SecondaryWeapons::add_to_group( u_int16_t i, u_int16_t Group )
{
	if( Group == INDEX_NONE ) return;
	SecBulls[ i ].PrevInGroup = nullptr;
	SecBulls[ i ].NextInGroup = SecBullGroups[ Group ];
	if( SecBulls[ i ].NextInGroup ) SecBulls[ i ].NextInGroup->PrevInGroup = &SecBulls[ i ];
	SecBullGroups[ Group ] = &SecBulls[ i ];
	NumSecBullsPerGroup[ Group ]++;
}

/*===================================================================
	Procedure	:	Remove Secondary bullet from group link list
	Input		:	u_int16_t		SecBull Index
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void SecondaryWeapons::remove_from_group( u_int16_t i, u_int16_t Group )
{
	if( Group == INDEX_NONE ) return;
	if( SecBulls[ i ].PrevInGroup ) SecBulls[ i ].PrevInGroup->NextInGroup = SecBulls[ i ].NextInGroup;
	else SecBullGroups[ Group ] = SecBulls[ i ].NextInGroup;
	if( SecBulls[ i ].NextInGroup ) SecBulls[ i ].NextInGroup->PrevInGroup = SecBulls[ i ].PrevInGroup;
	SecBulls[ i ].PrevInGroup = nullptr;
	SecBulls[ i ].NextInGroup = nullptr;
	NumSecBullsPerGroup[ Group ]--;
}

/*===================================================================
	Procedure	:	Move Secondary bullet from 1 group to another
	Input		:	u_int16_t		SecBull Index
				:	u_int16_t		OldGroup
				:	u_int16_t		NewGroup
	Output		:	Nothing
===================================================================*/
void MoveSecBullToGroup( u_int16_t i, u_int16_t OldGroup, u_int16_t NewGroup )
{
	if( OldGroup == INDEX_NONE ) return;
	RemoveSecBullFromGroup( i, OldGroup );
	if( NewGroup == INDEX_NONE ) return;
	AddSecBullToGroup( i, NewGroup );
}

/*===================================================================
	Procedure	:	Get Secondary Bullet ID
	Input		:	u_int16_t		OwnerType
				:	u_int16_t		Owner
	Output		:	Nothing
===================================================================*/
u_int16_t SecondaryWeapons::bullet_id( u_int16_t OwnerType, u_int16_t Owner )
{
	u_int16_t	BulletID = 0;

	switch( OwnerType )
	{
	case OWNER_NOBODY:
	case OWNER_BGOBJECT:
	case OWNER_MINE:
	case OWNER_MODELSPOTFX:
		BulletID = GlobalSecBullsID++;
		break;

	case OWNER_SHIP:
		BulletID = ++Ships[ Owner ].SecBullIdCount;
		break;

	case OWNER_ENEMY:
		BulletID = ++Enemies[ Owner ].BulletID;
		break;
	}

	return( BulletID );
}

/*===================================================================
	Procedure	:	Save SecBulls Array & Connected Global Variables
	Input		:	FILE	*	File Pointer
	Output		:	FILE	*	Updated File Pointer
===================================================================*/
FILE * SecondaryWeapons::save( FILE * fp )
{
	u_int16_t	i;
	u_int16_t	TempIndex = INDEX_NONE;

	if( fp )
	{
		for( i = 0; i < MAXSECONDARYWEAPONS; i++ )
		{
			fwrite( &SecondaryWeaponsGot[ i ], sizeof( int16_t ), 1, fp );
			fwrite( &SecAmmoUsed[ i ], sizeof( int16_t ), 1, fp );
			fwrite( &SecondaryAmmo[ i ], sizeof( int16_t ), 1, fp );
		}

		for( i = 0; i < MAXPICKUPS; i++ )
		{
			fwrite( &SecWeaponsGot[ i ], sizeof( int8_t ), 1, fp );
		}

		for( i = 0; i < MAXGROUPS; i++ )
		{
			fwrite( &NumSecBullsPerGroup[ i ], sizeof( int16_t ), 1, fp );
			if( SecBullGroups[ i ] ) fwrite( &SecBullGroups[ i ]->Index, sizeof( u_int16_t ), 1, fp );
			else fwrite( &TempIndex, sizeof( u_int16_t ), 1, fp );
		}


		fwrite( &FirstSecBullUsed, sizeof( FirstSecBullUsed ), 1, fp );
		fwrite( &FirstSecBullFree, sizeof( FirstSecBullFree ), 1, fp );
		fwrite( &SecondaryFireDelay, sizeof( SecondaryFireDelay ), 1, fp );
		fwrite( &TargetComputerOn, sizeof( TargetComputerOn ), 1, fp );
		fwrite( &ImTargeted, sizeof( ImTargeted ), 1, fp );
		fwrite( &TargetedDelay, sizeof( TargetedDelay ), 1, fp );
		fwrite( &GlobalSecBullsID, sizeof( GlobalSecBullsID ), 1, fp );

		i = FirstSecBullUsed;

		while( i != INDEX_NONE )
		{
			fwrite( &SecBulls[ i ].Used, sizeof( bool ), 1, fp );
			fwrite( &SecBulls[ i ].Next, sizeof( u_int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].Prev, sizeof( u_int16_t ), 1, fp );
			if( SecBulls[i].NextInGroup ) fwrite( &SecBulls[ i ].NextInGroup->Index, sizeof( u_int16_t ), 1, fp );
			else fwrite( &TempIndex, sizeof( u_int16_t ), 1, fp );
			if( SecBulls[i].PrevInGroup ) fwrite( &SecBulls[ i ].PrevInGroup->Index, sizeof( u_int16_t ), 1, fp );
			else fwrite( &TempIndex, sizeof( u_int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].Flags, sizeof( u_int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].Index, sizeof( u_int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].SecType, sizeof( u_int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].Type, sizeof( u_int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].MoveType, sizeof( u_int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].State, sizeof( u_int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].OwnerType, sizeof( u_int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].Owner, sizeof( u_int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].ID, sizeof( u_int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].Weapon, sizeof( int8_t ), 1, fp );
			fwrite( &SecBulls[ i ].Lensflare, sizeof( bool ), 1, fp );
			fwrite( &SecBulls[ i ].LifeCount, sizeof( float ), 1, fp );
			fwrite( &SecBulls[ i ].LifeSpan, sizeof( float ), 1, fp );
			fwrite( &SecBulls[ i ].SpeedInc, sizeof( float ), 1, fp );
			fwrite( &SecBulls[ i ].SpeedWanted, sizeof( float ), 1, fp );
			fwrite( &SecBulls[ i ].Speed, sizeof( float ), 1, fp );
			fwrite( &SecBulls[ i ].DropCount, sizeof( float ), 1, fp );
			fwrite( &SecBulls[ i ].DropVector, sizeof( VECTOR ), 1, fp );
			fwrite( &SecBulls[ i ].Size, sizeof( float ), 1, fp );
			fwrite( &SecBulls[ i ].Pos, sizeof( VECTOR ), 1, fp );
			fwrite( &SecBulls[ i ].Offset, sizeof( VECTOR ), 1, fp );
			fwrite( &SecBulls[ i ].StartPos, sizeof( VECTOR ), 1, fp );
			fwrite( &SecBulls[ i ].StartDir, sizeof( VECTOR ), 1, fp );
			fwrite( &SecBulls[ i ].StartMat, sizeof( MATRIX ), 1, fp );
			fwrite( &SecBulls[ i ].ColStart, sizeof( VECTOR ), 1, fp );
			fwrite( &SecBulls[ i ].ColDist, sizeof( float ), 1, fp );
			fwrite( &SecBulls[ i ].ColFlag, sizeof( u_int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].ColGroup, sizeof( u_int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].ColPoint, sizeof( VECTOR ), 1, fp );
			fwrite( &SecBulls[ i ].ColPointNormal, sizeof( NORMAL ), 1, fp );
			fwrite( &SecBulls[ i ].GroupImIn, sizeof( u_int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].ModelNum, sizeof( u_int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].ModelIndex, sizeof( u_int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].Mat, sizeof( MATRIX ), 1, fp );
			fwrite( &SecBulls[ i ].fmpoly, sizeof( u_int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].numfmpolys, sizeof( int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].poly, sizeof( u_int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].numpolys, sizeof( int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].xsize, sizeof( float ), 1, fp );
			fwrite( &SecBulls[ i ].ysize, sizeof( float ), 1, fp );
			fwrite( &SecBulls[ i ].light, sizeof( u_int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].lightsize, sizeof( float ), 1, fp );
			fwrite( &SecBulls[ i ].r, sizeof( float ), 1, fp );
			fwrite( &SecBulls[ i ].g, sizeof( float ), 1, fp );
			fwrite( &SecBulls[ i ].b, sizeof( float ), 1, fp );
			fwrite( &SecBulls[ i ].TurnSpeed, sizeof( float ), 1, fp );
			fwrite( &SecBulls[ i ].ViewCone, sizeof( float ), 1, fp );
			fwrite( &SecBulls[ i ].TargetType, sizeof( u_int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].Target, sizeof( u_int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].DirQuat, sizeof( QUAT ), 1, fp );
			fwrite( &SecBulls[ i ].DirVector, sizeof( VECTOR ), 1, fp );
			fwrite( &SecBulls[ i ].UpVector, sizeof( VECTOR ), 1, fp );
			fwrite( &SecBulls[ i ].Shield, sizeof( float ), 1, fp );
			fwrite( &SecBulls[ i ].Damage, sizeof( float ), 1, fp );
			fwrite( &SecBulls[ i ].Ammo, sizeof( u_int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].NumBounces, sizeof( int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].NumOldPos, sizeof( int16_t ), 1, fp );
			fwrite( &SecBulls[ i ].RetractPos, sizeof( float ), 1, fp );
			fwrite( &SecBulls[ i ].ColRadius, sizeof( float ), 1, fp );
			fwrite( &SecBulls[ i ].Interval, sizeof( float ), 1, fp );
			fwrite( &SecBulls[ i ].Time, sizeof( float ), 1, fp );
			fwrite( &SecBulls[ i ].OldPos[ 0 ], sizeof( SecBulls[ i ].OldPos ), 1, fp );
			i = SecBulls[ i ].Prev;
		}

		i = FirstSecBullFree;

		while( i != INDEX_NONE )
		{
			fwrite( &SecBulls[ i ].Next, sizeof( SecBulls[ i ].Next ), 1, fp );
			i = SecBulls[ i ].Next;
		}
	}

	return( fp );
}

/* A missile reference, saved as its slot number or INDEX_NONE. */
static bool load_missile_ref( FILE * fp, SECONDARYWEAPONBULLET * & Dst )
{
	int		Slot;

	if( !save_read_slot( fp, Slot, MAXSECONDARYWEAPONBULLETS ) )
		return false;
	Dst = ( Slot != -1 ) ? &SecBulls[ Slot ] : nullptr;
	return true;
}

static int missile_slot( const SECONDARYWEAPONBULLET * Item )
{
	return Item ? (int) ( Item - SecBulls ) : -1;
}

static const SaveChains MissileChains =
{
	MAXSECONDARYWEAPONBULLETS, MAXGROUPS,
	[]( int Slot ) { return missile_slot( SecBulls[ Slot ].NextInGroup ); },
	[]( int Slot ) { return missile_slot( SecBulls[ Slot ].PrevInGroup ); },
	[]( int Slot ) { return (int) SecBulls[ Slot ].GroupImIn; },
};

/*===================================================================
	Procedure	:	Load SecBulls Array & Connected Global Variables
	Input		:	FILE	*	File Pointer
	Output		:	FILE	*	Updated File Pointer
===================================================================*/
FILE * SecondaryWeapons::restore( FILE * fp )
{
	u_int16_t	i;
	u_int16_t	Next;
	u_int16_t	Newer;
	u_int16_t	OwnerType;
	u_int16_t	Owner;
	u_int16_t	TargetType;
	u_int16_t	Target;
	u_int16_t	ModelNum;
	int			Count;
	bool		Ok = true;
	SaveListWalk	Used;
	SaveListWalk	Free;
	int				Heads[ MAXGROUPS ];

	if( fp )
	{
		for( i = 0; i < MAXSECONDARYWEAPONS; i++ )
		{
			file_read( &SecondaryWeaponsGot[ i ], sizeof( int16_t ), 1, fp );
			file_read( &SecAmmoUsed[ i ], sizeof( int16_t ), 1, fp );
			file_read( &SecondaryAmmo[ i ], sizeof( int16_t ), 1, fp );
		}

		for( i = 0; i < MAXPICKUPS; i++ )
		{
			file_read( &SecWeaponsGot[ i ], sizeof( int8_t ), 1, fp );
		}

		for( i = 0; i < MAXGROUPS; i++ )
		{
			file_read( &NumSecBullsPerGroup[ i ], sizeof( int16_t ), 1, fp );
			Ok &= load_missile_ref( fp, SecBullGroups[ i ] );
		}


		Ok &= save_read_index( fp, FirstSecBullUsed, MAXSECONDARYWEAPONBULLETS );
		Ok &= save_read_index( fp, FirstSecBullFree, MAXSECONDARYWEAPONBULLETS );
		file_read( &SecondaryFireDelay, sizeof( SecondaryFireDelay ), 1, fp );
		file_read( &TargetComputerOn, sizeof( TargetComputerOn ), 1, fp );
		file_read( &ImTargeted, sizeof( ImTargeted ), 1, fp );
		file_read( &TargetedDelay, sizeof( TargetedDelay ), 1, fp );
		file_read( &GlobalSecBullsID, sizeof( GlobalSecBullsID ), 1, fp );
		if( !Ok || !file_read_ok( fp ) )
		{
			fclose( fp );
			return( nullptr );
		}

		i = FirstSecBullUsed;
		Newer = INDEX_NONE;

		while( i != INDEX_NONE )
		{
			if( !Used.take( i, MAXSECONDARYWEAPONBULLETS ) )
			{
				fclose( fp );
				return( nullptr );
			}
			Ok &= save_read_bool( fp, SecBulls[ i ].Used ) && SecBulls[ i ].Used;
			/* the list head's back link is left over from the free list */
			Ok &= save_read_index( fp, SecBulls[ i ].Next, MAXSECONDARYWEAPONBULLETS );
			Ok &= ( Newer == INDEX_NONE ) || ( SecBulls[ i ].Next == Newer );
			Ok &= save_read_index( fp, SecBulls[ i ].Prev, MAXSECONDARYWEAPONBULLETS );

			Ok &= load_missile_ref( fp, SecBulls[ i ].NextInGroup );
			Ok &= load_missile_ref( fp, SecBulls[ i ].PrevInGroup );

			file_read( &SecBulls[ i ].Flags, sizeof( u_int16_t ), 1, fp );
			Ok &= save_read( fp, SecBulls[ i ].Index ) && ( SecBulls[ i ].Index == i );
			file_read( &SecBulls[ i ].SecType, sizeof( u_int16_t ), 1, fp );
			Ok &= save_read_range( fp, SecBulls[ i ].Type, 0, TOTALSECONDARYWEAPONS );
			file_read( &SecBulls[ i ].MoveType, sizeof( u_int16_t ), 1, fp );
			file_read( &SecBulls[ i ].State, sizeof( u_int16_t ), 1, fp );
			if( !save_read( fp, OwnerType ) || !save_read( fp, Owner ) || !SavedOwnerOk( OwnerType, Owner ) )
				Ok = false;
			else
			{
				SecBulls[ i ].OwnerType = OwnerType;
				SecBulls[ i ].Owner = Owner;
			}
			file_read( &SecBulls[ i ].ID, sizeof( u_int16_t ), 1, fp );
			Ok &= save_read_range( fp, SecBulls[ i ].Weapon, 0, TOTALSECONDARYWEAPONS );
			Ok &= save_read_bool( fp, SecBulls[ i ].Lensflare );
			file_read( &SecBulls[ i ].LifeCount, sizeof( float ), 1, fp );
			file_read( &SecBulls[ i ].LifeSpan, sizeof( float ), 1, fp );
			Ok &= save_read_float( fp, SecBulls[ i ].SpeedInc, -SAVE_COORD_LIMIT, SAVE_COORD_LIMIT );
			Ok &= save_read_float( fp, SecBulls[ i ].SpeedWanted, -SAVE_COORD_LIMIT, SAVE_COORD_LIMIT );
			Ok &= save_read_float( fp, SecBulls[ i ].Speed, -SAVE_COORD_LIMIT, SAVE_COORD_LIMIT );
			file_read( &SecBulls[ i ].DropCount, sizeof( float ), 1, fp );
			file_read( &SecBulls[ i ].DropVector, sizeof( VECTOR ), 1, fp );
			file_read( &SecBulls[ i ].Size, sizeof( float ), 1, fp );
			Ok &= save_read_coord( fp, SecBulls[ i ].Pos );
			Ok &= save_read_coord( fp, SecBulls[ i ].Offset );
			file_read( &SecBulls[ i ].StartPos, sizeof( VECTOR ), 1, fp );
			file_read( &SecBulls[ i ].StartDir, sizeof( VECTOR ), 1, fp );
			file_read( &SecBulls[ i ].StartMat, sizeof( MATRIX ), 1, fp );
			Ok &= save_read_coord( fp, SecBulls[ i ].ColStart );
			file_read( &SecBulls[ i ].ColDist, sizeof( float ), 1, fp );
			file_read( &SecBulls[ i ].ColFlag, sizeof( u_int16_t ), 1, fp );
			Ok &= save_read_index( fp, SecBulls[ i ].ColGroup, MAXGROUPS );
			file_read( &SecBulls[ i ].ColPoint, sizeof( VECTOR ), 1, fp );
			file_read( &SecBulls[ i ].ColPointNormal, sizeof( NORMAL ), 1, fp );
			Ok &= save_read_index( fp, SecBulls[ i ].GroupImIn, Mloadheader.num_groups );
			if( !save_read( fp, ModelNum ) || ( ( ModelNum != INDEX_NONE ) && !SavedModelOk( ModelNum ) ) )
				Ok = false;
			else
				SecBulls[ i ].ModelNum = ModelNum;
			Ok &= save_read_index( fp, SecBulls[ i ].ModelIndex, MAXNUMOFMODELS );
			file_read( &SecBulls[ i ].Mat, sizeof( MATRIX ), 1, fp );
			Ok &= save_read_index( fp, SecBulls[ i ].fmpoly, MAXNUMOF2DPOLYS );
			Ok &= save_read_range( fp, SecBulls[ i ].numfmpolys, 0, MAXNUMOF2DPOLYS + 1 );
			Ok &= save_read_index( fp, SecBulls[ i ].poly, MAXPOLYS );
			Ok &= save_read_range( fp, SecBulls[ i ].numpolys, 0, MAXPOLYS + 1 );
			file_read( &SecBulls[ i ].xsize, sizeof( float ), 1, fp );
			file_read( &SecBulls[ i ].ysize, sizeof( float ), 1, fp );
			Ok &= save_read_index( fp, SecBulls[ i ].light, MAXXLIGHTS );
			file_read( &SecBulls[ i ].lightsize, sizeof( float ), 1, fp );
			file_read( &SecBulls[ i ].r, sizeof( float ), 1, fp );
			file_read( &SecBulls[ i ].g, sizeof( float ), 1, fp );
			file_read( &SecBulls[ i ].b, sizeof( float ), 1, fp );
			file_read( &SecBulls[ i ].TurnSpeed, sizeof( float ), 1, fp );
			file_read( &SecBulls[ i ].ViewCone, sizeof( float ), 1, fp );
			/* a missile that lost its target keeps the type, with no target */
			if( !save_read( fp, TargetType ) || !save_read( fp, Target ) ||
				( ( TargetType != INDEX_NONE ) && ( Target != INDEX_NONE ) && !SavedOwnerOk( TargetType, Target ) ) )
				Ok = false;
			else
			{
				SecBulls[ i ].TargetType = TargetType;
				SecBulls[ i ].Target = Target;
			}
			file_read( &SecBulls[ i ].DirQuat, sizeof( QUAT ), 1, fp );
			file_read( &SecBulls[ i ].DirVector, sizeof( VECTOR ), 1, fp );
			file_read( &SecBulls[ i ].UpVector, sizeof( VECTOR ), 1, fp );
			file_read( &SecBulls[ i ].Shield, sizeof( float ), 1, fp );
			file_read( &SecBulls[ i ].Damage, sizeof( float ), 1, fp );
			file_read( &SecBulls[ i ].Ammo, sizeof( u_int16_t ), 1, fp );
			file_read( &SecBulls[ i ].NumBounces, sizeof( int16_t ), 1, fp );
			Ok &= save_read_range( fp, SecBulls[ i ].NumOldPos, 0, MAXTENTOLDPOS + 1 );
			/* indexes OldPos */
			Ok &= save_read_float( fp, SecBulls[ i ].RetractPos, 0.0F, (float) ( MAXTENTOLDPOS - 1 ) );
			file_read( &SecBulls[ i ].ColRadius, sizeof( float ), 1, fp );
			file_read( &SecBulls[ i ].Interval, sizeof( float ), 1, fp );
			file_read( &SecBulls[ i ].Time, sizeof( float ), 1, fp );
			file_read( &SecBulls[ i ].OldPos[ 0 ], sizeof( SecBulls[ i ].OldPos ), 1, fp );
			/* a retracting tentacle moves back through these */
			for( Count = 0; Ok && ( Count < SecBulls[ i ].NumOldPos ); Count++ )
				Ok &= save_coord_ok( SecBulls[ i ].OldPos[ Count ].Pos );
			if( !Ok || !file_read_ok( fp ) )
			{
				fclose( fp );
				return( nullptr );
			}
			Newer = i;
			i = SecBulls[ i ].Prev;
		}

		/* a missile outside every group (INDEX_NONE) is in no chain */
		for( int Group = 0; Group < MAXGROUPS; Group++ )
			Heads[ Group ] = missile_slot( SecBullGroups[ Group ] );
		if( !save_chains_ok( MissileChains, Heads, Used ) )
		{
			fclose( fp );
			return( nullptr );
		}

		i = FirstSecBullFree;

		while( i != INDEX_NONE )
		{
			if( Used.taken( i ) || !Free.take( i, MAXSECONDARYWEAPONBULLETS ) )
			{
				fclose( fp );
				return( nullptr );
			}
			SecBulls[ i ].Used = false;
			SecBulls[ i ].Prev = INDEX_NONE;
			SecBulls[ i ].NextInGroup = nullptr;
			SecBulls[ i ].PrevInGroup = nullptr;
			SecBulls[ i ].State = MIS_STRAIGHT;
			SecBulls[ i ].Flags = SECFLAGS_Nothing;
			SecBulls[ i ].Index = i;
			SecBulls[ i ].Type = INDEX_NONE;
			SecBulls[ i ].SecType = SEC_MISSILE;
			SecBulls[ i ].DropCount = 0.0F;
			SecBulls[ i ].MoveType = MISMOVE_STRAIGHT;
			SecBulls[ i ].Owner = INDEX_NONE;
			SecBulls[ i ].LifeCount = 0.0F;
			SecBulls[ i ].ColFlag = 0;
			SecBulls[ i ].GroupImIn = INDEX_NONE;
			SecBulls[ i ].ModelNum = INDEX_NONE;
			SecBulls[ i ].ModelIndex = INDEX_NONE;
			SecBulls[ i ].fmpoly = INDEX_NONE;
			SecBulls[ i ].numfmpolys = 0;
			SecBulls[ i ].poly = INDEX_NONE;
			SecBulls[ i ].numpolys = 0;
			SecBulls[ i ].light = INDEX_NONE;
			SecBulls[ i ].Target = INDEX_NONE;
			SecBulls[ i ].TargetType = INDEX_NONE;
			SecBulls[ i ].SpeedWanted = 32.0F;
			SecBulls[ i ].SpeedInc = 32.0F;
			SecBulls[ i ].Speed = 32.0F;
			SecBulls[ i ].TurnSpeed = 0.0F;
			SecBulls[ i ].ViewCone = 0.0F;
			SecBulls[ i ].DirVector = Forward;
			SecBulls[ i ].UpVector = SlideUp;
			SecBulls[ i ].DropVector = SlideDown;
			SecBulls[ i ].NumOldPos = 0;
			SecBulls[ i ].DirQuat.From2Vectors(&Forward, &SecBulls[ i ].DirVector);
			SecBulls[ i ].DirQuat.ToMatrix(&SecBulls[ i ].Mat);

			if( !save_read_index( fp, Next, MAXSECONDARYWEAPONBULLETS ) )
			{
				fclose( fp );
				return( nullptr );
			}
			SecBulls[ i ].Next = Next;
			i = Next;
		}

		/* A missile can be homing on a mine that has gone. In play the free
		 * slot keeps its group, but a free slot is not saved, and reset it
		 * has none, which StillGotTarget would index SoundInfo with. The
		 * missile loses its target, as MissileHoming loses one. */
		for( i = 0; i < MAXSECONDARYWEAPONBULLETS; i++ )
		{
			if( Used.taken( i ) && ( SecBulls[ i ].TargetType == OWNER_MINE ) &&
				( SecBulls[ i ].Target != INDEX_NONE ) && !Used.taken( SecBulls[ i ].Target ) )
			{
				SecBulls[ i ].Target = INDEX_NONE;
				SecBulls[ i ].TargetType = INDEX_NONE;
				if( SecBulls[ i ].State == MIS_HOMING )
				{
					SecBulls[ i ].State = MIS_STRAIGHT;
					SecBulls[ i ].ColFlag = 0;
				}
			}
		}
	}

	return( fp );
}

/*===================================================================
	Procedure	:	Get Next Valid Secondary Weapon
	Input		:	Nothing
	Output		:	u_int8_t	Primary Weapon
===================================================================*/
u_int8_t SecondaryWeapons::next_valid_weapon()
{
	int8_t	TempWeapon;

	TempWeapon = Ships[ WhoIAm ].Secondary;

	TempWeapon++;
	if( TempWeapon >= MAX_SECONDARY_WEAPONS ) TempWeapon = 0;

	while( !SecondaryWeaponsGot[ TempWeapon ] && ( TempWeapon != Ships[ WhoIAm ].Secondary ) )
	{
		TempWeapon++;
		if( TempWeapon >= MAX_SECONDARY_WEAPONS ) TempWeapon = 0;
	}

	return( TempWeapon );
}

/*===================================================================
	Procedure	:	Get Prev Valid Secondary Weapon
	Input		:	Nothing
	Output		:	u_int8_t	Primary Weapon
===================================================================*/
u_int8_t SecondaryWeapons::prev_valid_weapon()
{
	int8_t	TempWeapon;

	TempWeapon = Ships[ WhoIAm ].Secondary;

	if( TempWeapon == 0 ) TempWeapon = ( MAX_SECONDARY_WEAPONS - 1 );
	else TempWeapon--;

	while( !SecondaryWeaponsGot[ TempWeapon ] && ( TempWeapon != Ships[ WhoIAm ].Secondary ) )
	{
		if( TempWeapon == 0 ) TempWeapon = ( MAX_SECONDARY_WEAPONS - 1 );
		else TempWeapon--;
	}

	return( TempWeapon );
}

/*===================================================================
	Procedure	:	Conv Secondary Weapon number from cheat to norm
	Input		:	int8_t	Secondary Weapon
	Output		:	u_int8_t	Secondary Weapon ( Valid One )
===================================================================*/
int8_t ConvSecToNormWeapon( int8_t Secondary )
{
	int8_t	NewSecondary;

	NewSecondary = Secondary;

	switch( Secondary )
	{
	case ENEMYSPIRALMISSILE:
		NewSecondary = MUGMISSILE;
		break;
	case ENEMYFIREBALL:
		NewSecondary = MUGMISSILE;
		break;
	case ENEMYHOMINGMISSILE:
		NewSecondary = SOLARISMISSILE;
		break;
	case ENEMYBLUEHOMINGMISSILE:
		NewSecondary = SOLARISMISSILE;
		break;

	default:
		break;
	}

	return( NewSecondary );
}

/*===================================================================
	Procedure	:	Toggle Secondary Weapon Type
	Input		:	int8_t	Secondary Weapon
	Output		:	Nothing
===================================================================*/
void ToggleSecondaryWeapons( int8_t Secondary )
{
	switch( SecondaryToFireLookup[ Secondary ] )
	{
	case MUGMISSILE:
		SecondaryToFireLookup[ Secondary ] = ENEMYSPIRALMISSILE;
		break;
	case ENEMYSPIRALMISSILE:
		SecondaryToFireLookup[ Secondary ] = ENEMYFIREBALL;
		break;
	case ENEMYFIREBALL:
		SecondaryToFireLookup[ Secondary ] = MUGMISSILE;
		break;
	case SOLARISMISSILE:
		SecondaryToFireLookup[ Secondary ] = ENEMYHOMINGMISSILE;
		break;
	case ENEMYHOMINGMISSILE:
		SecondaryToFireLookup[ Secondary ] = ENEMYBLUEHOMINGMISSILE;
		break;
	case ENEMYBLUEHOMINGMISSILE:
		SecondaryToFireLookup[ Secondary ] = SOLARISMISSILE;
		break;
	default:
		break;
	}
}

SecondaryWeapons Secondaries;

/* FindFreeSecBull, AddSecBullToGroup and RemoveSecBullFromGroup hold the pool
 * helpers' bodies and stay out of line, as the phase-1 members did: the x86
 * -O3 build otherwise inlines them into the per-bullet InitOneSecBull
 * (1129 -> 1162) and MoveSecBullToGroup (26 -> 48). */
void InitSecBulls( void ) { Secondaries.init(); }
[[gnu::noinline]] u_int16_t FindFreeSecBull( void ) { return Secondaries.find_free(); }
void KillUsedSecBull( u_int16_t i ) { Secondaries.kill_used( i ); }
void FireSecondary( void ) { Secondaries.fire(); }
void ProcessSecondaryBullets( void ) { Secondaries.process(); }
u_int16_t InitOneSecBull( u_int16_t OwnerType, u_int16_t Owner, u_int16_t BulletID, u_int16_t Group,
						VECTOR * Pos, VECTOR * Offset, VECTOR * Dir, VECTOR * UpVector,
						VECTOR * DropDir, int8_t Weapon, bool NetFlag ) { return Secondaries.init_one( OwnerType, Owner, BulletID, Group, Pos, Offset, Dir, UpVector, DropDir, Weapon, NetFlag ); }
bool ProcessMissiles( u_int16_t i, u_int16_t * NextMissile ) { return Secondaries.process_missile( i, NextMissile ); }
#ifdef EDITION_REMASTER
/* An enemy missile as KEX launches it: locked on the ship its owner is after,
 * its speed and turn rate applied 60 times a second, and a limited life. */
void LaunchKexMissile( u_int16_t Missile, u_int16_t Ship )
{
	SECONDARYWEAPONBULLET & Bull = SecBulls[ Missile ];

	Bull.Flags |= SECFLAGS_KexFlight;
	Bull.Speed *= KEX_TICK;
	Bull.SpeedWanted *= KEX_TICK;
	Bull.TurnSpeed *= KEX_TICK;
	Bull.LifeSpan = KEX_MISSILE_LIFE;
	Bull.State = MIS_HOMING;
	Bull.TargetType = OWNER_SHIP;
	Bull.Target = Ship;
	if( !( Bull.Flags & SECFLAGS_NoIncoming ) && ( Ship == WhoIAm ) && AudioOpts.bSoundEnabled && BikeCompSpeechSlider.value )
		PlayPannedSfx( SFX_Incoming, Ships[ WhoIAm ].Object.Group, &Ships[ WhoIAm ].Object.Pos, 0.0F );
}
#endif
void ExplodeSecondary( u_int16_t OwnerType, u_int16_t Owner, u_int16_t ID, float ShockwaveSize ) { Secondaries.explode( OwnerType, Owner, ID, ShockwaveSize ); }
void KillOwnersSecBulls( u_int16_t Owner ) { Secondaries.kill_owners( Owner ); }
void ScatterWeapons( VECTOR * Dir, int16_t MaxPickupsAllowed ) { Secondaries.scatter_weapons( Dir, MaxPickupsAllowed ); }
int16_t GenerateSecondaryPickups( int16_t NumAllowed ) { return Secondaries.generate_pickups( NumAllowed ); }
int16_t GetCurSecAmmo( void ) { return Secondaries.cur_ammo(); }
void SecondarySelectControl( void ) { Secondaries.select_control(); }
u_int16_t GetBestMine( void ) { return Secondaries.best_mine(); }
void DropMine( void ) { Secondaries.drop_mine(); }
void TargetingComputer( u_int16_t ClosestShip, u_int16_t ClosestEnemy ) { Secondaries.targeting_computer( ClosestShip, ClosestEnemy ); }
void HeatseakerTarget( u_int16_t ClosestShip, u_int16_t ClosestEnemy ) { Secondaries.heatseeker_target( ClosestShip, ClosestEnemy ); }
void HUDNames( void ) { Secondaries.hud_names(); }
void DispHUDNames( void ) { Secondaries.disp_hud_names(); }
void CreateScatterTrail( u_int16_t i ) { Secondaries.create_scatter_trail( i ); }
void CreateTentacle( u_int16_t i ) { Secondaries.create_tentacle( i ); }
void GenMineList( u_int16_t Ship, SHORTMINE * MineSlots, BYTE * NumMines, BYTE Section ) { Secondaries.gen_mine_list( Ship, MineSlots, NumMines, Section ); }
void RegenMineList( SHORTMINE * Slots, BYTE Num ) { Secondaries.regen_mine_list( Slots, Num ); }
void SyncMines( void ) { Secondaries.sync_mines(); }
void CopyMines( u_int16_t Player ) { Secondaries.copy_mines( Player ); }
void KillOwnerIDSecBulls( u_int16_t OwnerType, u_int16_t Owner, u_int16_t ID ) { Secondaries.kill_owner_id( OwnerType, Owner, ID ); }
void DoDamagedEffects( u_int16_t i ) { Secondaries.damaged_effects( i ); }
void DropSecondary( void ) { Secondaries.drop_secondary(); }
void SetupSecBullGroups( void ) { Secondaries.setup_groups(); }
[[gnu::noinline]] void AddSecBullToGroup( u_int16_t i, u_int16_t Group ) { Secondaries.add_to_group( i, Group ); }
[[gnu::noinline]] void RemoveSecBullFromGroup( u_int16_t i, u_int16_t Group ) { Secondaries.remove_from_group( i, Group ); }
u_int16_t GetSecondaryBulletID( u_int16_t OwnerType, u_int16_t Owner ) { return Secondaries.bullet_id( OwnerType, Owner ); }
FILE * SaveSecBulls( FILE * fp ) { return Secondaries.save( fp ); }
FILE * LoadSecBulls( FILE * fp ) { return Secondaries.restore( fp ); }
u_int8_t GetNextValidSeconadaryWeapon( void ) { return Secondaries.next_valid_weapon(); }
u_int8_t GetPrevValidSecondaryWeapon( void ) { return Secondaries.prev_valid_weapon(); }
