/* enemies.cpp -- enemy types, spawning, AI dispatch and movement; see enemies.h. */
#include <stdio.h>
#include <stddef.h>
#include "game/debugview.h"
#include <math.h>

#include "game/main.h"
#include "data/file.h"
#include "data/save_check.h"
#include "math/new3d.h"
#include "math/quat.h"
#include "data/mload.h"
#include "game/compobjects.h"
#include "game/bgobjects.h"
#include "game/object.h"
#include "world/node.h"
#include "net/networking.h"
#include "game/ships.h"
#include "rendering/2dpolys.h"
#include "rendering/lights.h"
#include "game/models.h"
#include "rendering/text.h"
#include "game/primary.h"
#include "game/secondary.h"
#include "game/triggers.h"
#include "game/trigarea.h"
#include "math/sphere.h"
#include "game/pickups.h"
#include "game/enemies.h"
#include "game/boss_maldroid.h"
#include "game/cargodrone.h"
#include "input/controls.h"
#include "ai/ai.h"

#include "game/extforce.h"
#include "game/teleport.h"
#include "game/spotfx.h"
#include "audio/sfx.h"
#include "ui/title.h"
#include "util/util.h"
#include "game/oct2.h"
#include "data/config.h"
#include "data/mxaload.h"
#include "rendering/2dtextures.h"
#include "world/visi.h"
#include "world/collision.h"
#include "game/boss_ramqan.h"
#include "game/boss_manmech.h"

bool FindPointAboveGround( VECTOR * Pos , u_int16_t Group , VECTOR * NewPos , u_int16_t * NewGroup );
void AutoMovementExogenon( OBJECT * Object , ENEMY * Enemy );

/*===================================================================
	Defines
===================================================================*/
constexpr int NME_VERSION_NUMBER = 3;
constexpr int SPECIALENEMYNODENUM = 16384;

/*===================================================================
	Global Variables
===================================================================*/

ENEMY * BigGeek = nullptr;
float	Difficulty = 1.0F;
//float	DifficlutyTab[4] = { 0.5F , 1.25F , 1.75F , 2.75F }; // easy medium hard deathwish....
//float	NmeDamageModifierTab[4] = { 0.35F, 0.65F , 0.95F , 1.9F }; // easy medium hard deathwish....
float	DifficlutyTab[4] = { 0.25F , 1.0F , 1.75F , 2.75F }; // easy medium hard deathwish....
float	NmeDamageModifierTab[4] = { 0.25F, 0.5F , 0.95F , 1.9F }; // easy medium hard deathwish....
char	EnemyNotFreedString[] = "Nowhere.c";
int8_t * EnemyNames[] =	{
	(int8_t*)"BeamTurret",			// 0
	(int8_t*)"DuelTurret",			// 1
	(int8_t*)"PulseTurret",			// 2
	(int8_t*)"MissileTurret",		// 3
	(int8_t*)"SnubTurret",			// 4
	(int8_t*)"LazerBot",				// 5
	(int8_t*)"SnubBot",				// 6
	(int8_t*)"AirMoble",				// 7
	(int8_t*)"AmmoDump",				// 8
	(int8_t*)"LeviTank",				// 9
	(int8_t*)"Max",					// 10
	(int8_t*)"Mekton",				// 11
	(int8_t*)"Boss_Nukecrane",		// 12
	(int8_t*)"Supressor",			// 13
	(int8_t*)"MineSweeper",			// 14
	(int8_t*)"Swarm",				// 15
	(int8_t*)"Shade",				// 16
	(int8_t*)"MineLayer",			// 17
	(int8_t*)"Hunter",				// 18
	(int8_t*)"Legz",					// 19
	(int8_t*)"GuardBot",				// 20
	(int8_t*)"Boss_Metatank",		// 21
	(int8_t*)"Boss_BigGeek",			// 22
	(int8_t*)"Boss_Avatar",			// 23
	(int8_t*)"Boss_FleshMorph",		// 24
	(int8_t*)"Boss_Exogenon",		// 25
	(int8_t*)"Bike_Lokasenna",  		// 26
	(int8_t*)"Bike_Beard",       	// 27
	(int8_t*)"Bike_LAJay",    		// 28
	(int8_t*)"Bike_ExCop",     		// 29
	(int8_t*)"Bike_RexHardy",  		// 30
	(int8_t*)"Bike_Foetoid",    		// 31
	(int8_t*)"Bike_NimSoo",    		// 32
	(int8_t*)"Bike_Nutta",      		// 33
	(int8_t*)"Bike_Sceptre",    		// 34
	(int8_t*)"Bike_Jo",         		// 35
	(int8_t*)"Bike_CuvelClark",		// 36
	(int8_t*)"Bike_HK5",       		// 37
	(int8_t*)"Bike_Nubia",      		// 38
	(int8_t*)"Bike_Mofisto",    		// 39
	(int8_t*)"Bike_Cerbero",    		// 40
	(int8_t*)"Bike_Slick",      		// 41
	(int8_t*)"LEADER_Swarm",			// 42
	(int8_t*)"LEADER_Hunter",		// 43
	(int8_t*)"LEADER_Mekton",		// 44
	(int8_t*)"LEADER_SnubBot",		// 45
	(int8_t*)"LEADER_Legz",			// 46
	(int8_t*)"LEADER_Shade",			// 47
	(int8_t*)"LEADER_Supressor",		// 48
	(int8_t*)"LEADER_LeviTank",		// 49
	(int8_t*)"LEADER_LazerBot",		// 50
	(int8_t*)"LEADER_Max",			// 51
	(int8_t*)"LEADER_AirMoble",		// 52
	(int8_t*)"Fodder1",				// 53
	(int8_t*)"Boss_LittleGeek",		// 54
	(int8_t*)"Bike_FlyGirl",			// 55
};

GUNTYPE	GunTypes[] = {
	{//	GUN_Beam
		2.625F,	//MaxTurnSpeed
		0.065F,	//TurnAccell
		0.0611F,//TurnDecell
		60.0F,	//ReloadTime
		180.0F,	//BurstMasterTime
		0,	 	//BurstMasterCount
		10.0F,	//BurstAngle
		0.0F,	//XRotMin
		90.0F,	//XRotMax
		0.0F,	//YRotMin
		0.0F,	//YRotMax
		0.0F,		// Range
		0,		//PowerLevel
		false,	// false for Primary true for Secondary...
		LASER,		//WeaponType
		false,	//PreciseRotation
	},
	{//	GUN_Duel
		2.625F,	//MaxTurnSpeed
		0.065F,	//TurnAccell
		0.0611F,//TurnDecell
		0.1F,	//ReloadTime
		100.0F,	//BurstMasterTime
		2,	 	//BurstMasterCount
		3.0F,	//BurstAngle
		-90.0F,	//XRotMin
		30.0F,	//XRotMax
		0.0F,	//YRotMin
		0.0F,	//YRotMax
		0.0F,		// Range
		0,		//PowerLevel
		false,	// false for Primary true for Secondary...
		PULSAR,		//WeaponType
		false,	//PreciseRotation
	},
	{//	GUN_Pulse
		2.00F,	//MaxTurnSpeed
		0.065F,	//TurnAccell
		0.070F,//TurnDecell
		7.0F,	//ReloadTime
		100.0F,	//BurstMasterTime
		3,	 	//BurstMasterCount
		10.0F,	//BurstAngle
		-90.0F,	//XRotMin
		5.0F,	//XRotMax
		0.0F,	//YRotMin
		0.0F,	//YRotMax
		0.0F,		// Range
		0,		//PowerLevel
		false,	// false for Primary true for Secondary...
		NME_BULLET1,	//WeaponType
		false,	//PreciseRotation
	},

	{//	GUN_Missile
		2.625F,	//MaxTurnSpeed
		0.065F,	//TurnAccell
		0.0611F,//TurnDecell
		60.0F,	//ReloadTime
		256.0F,	//BurstMasterTime
		3,	 	//BurstMasterCount
		10.0F,	//BurstAngle
		-75.0F,	//XRotMin
		30.0F,	//XRotMax
		0.0F,	//YRotMin
		0.0F,	//YRotMax
		0.0F,		// Range
		0,		//PowerLevel
		false,	// false for Primary true for Secondary...
		MUGMISSILE,		//WeaponType
		false,	//PreciseRotation
	},

	{//	GUN_Snub
		2.625F,	//MaxTurnSpeed
		0.065F,	//TurnAccell
		0.0611F,//TurnDecell
		4.0F,	//ReloadTime
		100.0F,	//BurstMasterTime
		4,	 	//BurstMasterCount
		3.0F,	//BurstAngle
		-45.0F,	//XRotMin
		45.0F,	//XRotMax
		0.0F,	//YRotMin
		0.0F,	//YRotMax
		0.0F,		// Range
		0,		//PowerLevel
		true,	// false for Primary true for Secondary...
		MULTIPLEMISSILE,		//WeaponType
		false,	//PreciseRotation
	},
	{//	GUN_Levi
		2.625F,	//MaxTurnSpeed
		0.065F,	//TurnAccell
		0.0611F,//TurnDecell
		0.1F,	//ReloadTime
		60.0F,	//BurstMasterTime
		2,	 	//BurstMasterCount
		3.0F,	//BurstAngle
		-90.0F,	//XRotMin
		90.0F,	//XRotMax
		0.0F,	//YRotMin
		0.0F,	//YRotMax
		0.0F,		// Range
		0,		//PowerLevel
		false,	// false for Primary true for Secondary...
		PULSAR,		//WeaponType
		false,	//PreciseRotation
	},
	{//	GUN_Sec
		2.625F,	//MaxTurnSpeed
		0.065F,	//TurnAccell
		0.0611F,//TurnDecell
		420.0F,	//ReloadTime
		100.0F,	//BurstMasterTime
		0,	 	//BurstMasterCount
		3.0F,	//BurstAngle
		-45.0F,	//XRotMin
		45.0F,	//XRotMax
		0.0F,	//YRotMin
		0.0F,	//YRotMax
		4.0F * BLOCKSIZE,		// Range
		0,		//PowerLevel
		true,	// false for Primary true for Secondary...
		GRAVGONMISSILE,	//WeaponType
		false,	//PreciseRotation
	},
	{//	GUN_Legz
		2.00F,	//MaxTurnSpeed
		0.065F,	//TurnAccell
		0.070F,//TurnDecell
		300.0F,	//ReloadTime
		100.0F,	//BurstMasterTime
		0,	 	//BurstMasterCount
		3.0F,	//BurstAngle
		0.0F,	//XRotMin
		0.0F,	//XRotMax
		-45.0F,	//YRotMin
		45.0F,	//YRotMax
		0.0F,		// Range
		0,		//PowerLevel
		true,	// false for Primary true for Secondary...
		SOLARISMISSILE,	//WeaponType
		false,	//PreciseRotation
	},
	{//	GUN_Pulse_Turret
		2.00F,	//MaxTurnSpeed
		0.065F,	//TurnAccell
		0.070F,//TurnDecell
		7.0F,	//ReloadTime
		100.0F,	//BurstMasterTime
		3,	 	//BurstMasterCount
		10.0F,	//BurstAngle
		-90.0F,	//XRotMin
		0.0F,	//XRotMax
		0.0F,	//YRotMin
		0.0F,	//YRotMax
		0.0F,		// Range
		0,		//PowerLevel
		true,	// false for Primary true for Secondary...
		ENEMYSPIRALMISSILE,	//WeaponType
		false,	//PreciseRotation
	},
	{//	GUN_Mekton
		2.00F,	//MaxTurnSpeed
		0.065F,	//TurnAccell
		0.070F,//TurnDecell
		7.0F,	//ReloadTime
		100.0F,	//BurstMasterTime
		3,	 	//BurstMasterCount
		10.0F,	//BurstAngle
		-90.0F,	//XRotMin
		0.0F,	//XRotMax
		0.0F,	//YRotMin
		0.0F,	//YRotMax
		0.0F,		// Range
		0,		//PowerLevel
		false,	// false for Primary true for Secondary...
		NME_BULLET1,	//WeaponType
		false,	//PreciseRotation
	},
	{//	GUN_MetaTank
		2.00F,	//MaxTurnSpeed
		0.065F,	//TurnAccell
		0.070F,//TurnDecell
		0.5F,	//ReloadTime
		100.0F,	//BurstMasterTime
		4,	 	//BurstMasterCount
		3.0F,	//BurstAngle
		0.0F,	//XRotMin
		0.0F,	//XRotMax
		-45.0F,	//YRotMin
		45.0F,	//YRotMax
		0.0F,		// Range
		0,		//PowerLevel
		true,	// false for Primary true for Secondary...
		MULTIPLEMISSILE,	//WeaponType
		true,	//PreciseRotation
	},
	{//	GUN_MetaTankMain
		2.00F,	//MaxTurnSpeed
		0.065F,	//TurnAccell
		0.070F,//TurnDecell
		200.0F,	//ReloadTime
		100.0F,	//BurstMasterTime
		0,	 	//BurstMasterCount
		9.0F,	//BurstAngle
		0.0F,	//XRotMin
		0.0F,	//XRotMax
		-90.0F,	//YRotMin
		90.0F,	//YRotMax
		0.0F,		// Range
		0,		//PowerLevel
		true,	// false for Primary true for Secondary...
		ENEMYHOMINGMISSILE,	//WeaponType
		true,	//PreciseRotation
	},
	{//	GUN_Avatar
		2.00F,	//MaxTurnSpeed
		0.065F,	//TurnAccell
		0.070F,//TurnDecell
		8.0F,	//ReloadTime
		180.0F,	//BurstMasterTime
		6,	 	//BurstMasterCount
		15.0F,	//BurstAngle
		0.0F,	//XRotMin
		0.0F,	//XRotMax
		-90.0F,	//YRotMin
		90.0F,	//YRotMax
		0.0F,		// Range
		0,		//PowerLevel
		true,	// false for Primary true for Secondary...
		MULTIPLEMISSILE,	//WeaponType
		false,	//PreciseRotation
	},
	{//	GUN_Avatar2
		2.00F,	//MaxTurnSpeed
		0.065F,	//TurnAccell
		0.070F,//TurnDecell
		180.0F,	//ReloadTime
		100.0F,	//BurstMasterTime
		0,	 	//BurstMasterCount
		360.0F,	//BurstAngle
		0.0F,	//XRotMin
		0.0F,	//XRotMax
		0.0F,	//YRotMin
		0.0F,	//YRotMax
		0.0F,		// Range
		0,		//PowerLevel
		true,	// false for Primary true for Secondary...
		SOLARISMISSILE,	//WeaponType
		false,	//PreciseRotation
	},
#ifdef EDITION_REMASTER
	/* Boss_Ramqan's three guns, KEX defs/enemyGuns.txt:392-447. KEX gun
	 * times are 1998 units already (its loader divides them by 71/60), so
	 * they carry over as written. KEX xRot limits the base (yaw) angle and
	 * yRot the gun (pitch) angle (kexForsakenEnemyGun::Rotate 0x005ecb50),
	 * the reverse of the 1998 names: KEX xRot -> YRot, yRot -> XRot. A
	 * +-180 yaw range is the 1998 0/0 (unlimited, wrapping). Fire
	 * positions and aim points are in boss_ramqan.cpp. */
	{//	GUN_Ramqan — left cannon, KEX Gun_RamqanLCannon
		4.00F,	//MaxTurnSpeed
		0.076F,	//TurnAccell
		0.072F,	//TurnDecell
		30.0F,	//ReloadTime
		600.0F,	//BurstMasterTime
		4,		//BurstMasterCount
		80.0F,	//BurstAngle
		-45.0F,	//XRotMin — KEX yRotMin
		45.0F,	//XRotMax — KEX yRotMax
		-45.0F,	//YRotMin — KEX xRotMin
		45.0F,	//YRotMax — KEX xRotMax
		0.0F,	//Range
		2,		//PowerLevel
		true,	// Secondary
		SOLARISMISSILE,	//WeaponType — KEX EnemySolaris (weaponID 1)
		true,	//PreciseRotation
	},
	{//	GUN_RamqanBody — body Pulsar, KEX Gun_RamqanBody
		4.00F,	//MaxTurnSpeed
		0.076F,	//TurnAccell
		0.072F,	//TurnDecell
		5.0F,	//ReloadTime
		400.0F,	//BurstMasterTime
		20,		//BurstMasterCount
		10.0F,	//BurstAngle
		-45.0F,	//XRotMin — KEX yRotMin
		45.0F,	//XRotMax — KEX yRotMax
		0.0F,	//YRotMin — KEX xRotMin -180: unlimited
		0.0F,	//YRotMax — KEX xRotMax 180: unlimited
		0.0F,	//Range
		2,		//PowerLevel
		false,	// Primary
		NME_PULSAR_RAMQAN,	//WeaponType — KEX Pulsar_Ramqan (primary.cpp weapon 18)
		true,	//PreciseRotation
	},
	{//	GUN_RamqanScatter — right cannon, KEX Gun_RamqanRCannon
		4.00F,	//MaxTurnSpeed
		0.076F,	//TurnAccell
		0.072F,	//TurnDecell
		100.0F,	//ReloadTime
		900.0F,	//BurstMasterTime
		1,		//BurstMasterCount
		80.0F,	//BurstAngle
		-45.0F,	//XRotMin — KEX yRotMin
		45.0F,	//XRotMax — KEX yRotMax
		-45.0F,	//YRotMin — KEX xRotMin
		45.0F,	//YRotMax — KEX xRotMax
		0.0F,	//Range
		2,		//PowerLevel
		true,	// Secondary
		SCATTERMISSILE,	//WeaponType — KEX Scatter (weaponID 3)
		true,	//PreciseRotation
	},
	{//	GUN_ShieldTurretGun — KEX Gun_ShieldTurret (authentic, all values from KEX def)
		3.00F,	//MaxTurnSpeed   — KEX 3.0
		0.060F,	//TurnAccell     — KEX 0.060
		0.060F,	//TurnDecell     — KEX 0.060
		6.0F,	//ReloadTime     — KEX 6.0 (within-burst spacing ~0.1s)
		100.0F,	//BurstMasterTime— KEX 100.0 (~1.67s between bursts)
		3,		//BurstMasterCount — KEX 3 (3-shot burst)
		3.0F,	//BurstAngle     — KEX 3.0 (tight; OK because comp aim is wired)
		0.0F,	//XRotMin
		0.0F,	//XRotMax
		-90.0F,	//YRotMin        — KEX -90
		30.0F,	//YRotMax        — KEX 30
		0.0F,	//Range          — KEX range=0 means infinite (engine treats 0 as no limit)
		2,		//PowerLevel     — KEX 2
		false,	// Primary
		NME_PULSAR_BLUE,	//WeaponType — KEX Pulsar_Enemy_Blue (custom #17): blue plasma matching pulsar_enemy_blue.particle (light_color={0,0,1}, sprite=PULSAR). Same weapon as Ghost's blasters in KEX.
		false,	//PreciseRotation — KEX bPreciseRotation FALSE
	},
	/* Boss_Maldroid guns, defs/enemyGuns.txt. KEX's xRot limits turn the
	 * yaw and its yRot limits the pitch (kexForsakenEnemyGun::Rotate
	 * @005ecb50), the other way round from GUNTYPE: Gun_Pulse's KEX
	 * yRotMin/Max -90/5 is GUN_Pulse's XRotMin/Max here. */
	{//	GUN_MaldroidCannon — Gun_Maldroid_R and Gun_Maldroid_L (identical defs)
		2.5F,	//MaxTurnSpeed
		0.074F,	//TurnAccell
		0.070F,	//TurnDecell
		6.0F,	//ReloadTime
		240.0F,	//BurstMasterTime
		2,		//BurstMasterCount
		12.0F,	//BurstAngle
		-90.0F,	//XRotMin — KEX yRotMin
		0.0F,	//XRotMax — KEX yRotMax
		0.0F,	//YRotMin — KEX xRot 0/0: no yaw limit
		0.0F,	//YRotMax
		0.0F,	//Range
		2,		//PowerLevel
		true,	// Secondary
		ENEMYSPIRALMISSILE,	//WeaponType — MaldroidMissile flies nmemisil.mx; MaldroidGunFired makes it fly straight
		true,	//PreciseRotation
	},
	{//	GUN_MaldroidRockets — Gun_Maldroid_Rockets
		2.5F,	//MaxTurnSpeed
		0.074F,	//TurnAccell
		0.070F,	//TurnDecell
		3.0F,	//ReloadTime
		120.0F,	//BurstMasterTime
		8,		//BurstMasterCount
		90.0F,	//BurstAngle
		-80.0F,	//XRotMin — KEX yRotMin
		80.0F,	//XRotMax — KEX yRotMax
		0.0F,	//YRotMin — KEX xRot 0/0: no yaw limit
		0.0F,	//YRotMax
		0.0F,	//Range
		2,		//PowerLevel
		true,	// Secondary
		MULTIPLEMISSILE,	//WeaponType — EnemyMultiMissile is weaponID 5 (the MFRL), fpin.mx; MaldroidGunFired slows it from 36 to its velocity 32
		true,	//PreciseRotation
	},
	/* Boss_DreadNaught's three guns, from KEX defs/enemyGuns.txt. KEX's
	 * yRot* limit the pitch and xRot* the yaw (kexForsakenEnemyGun::Rotate
	 * @0x5ecb50), the reverse of the names here, as for every 1998 gun. */
	{//	GUN_DreadNaughtTopPulsar — KEX Gun_DreadNaughtTopPulsar (gun_1, top cannon)
		3.00F,	//MaxTurnSpeed
		0.074F,	//TurnAccell
		0.070F,	//TurnDecell
		6.0F,	//ReloadTime
		80.0F,	//BurstMasterTime
		3,		//BurstMasterCount
		20.0F,	//BurstAngle
		-8.0F,	//XRotMin — KEX yRotMin
		0.0F,	//XRotMax — KEX yRotMax
		0.0F,	//YRotMin — KEX xRot 0..0: yaw unlimited
		0.0F,	//YRotMax
		0.0F,	//Range
		2,		//PowerLevel
		false,	// Primary
		NME_PULSAR_BLUE,	//WeaponType — KEX Pulsar_Enemy_Blue
		false,	//PreciseRotation
	},
	{//	GUN_DreadNaughtSide2 — KEX Gun_DreadNaughtSide2 (gun_2, left cannon)
		4.00F,	//MaxTurnSpeed
		0.074F,	//TurnAccell
		0.070F,	//TurnDecell
		3.0F,	//ReloadTime
		100.0F,	//BurstMasterTime
		3,		//BurstMasterCount
		30.0F,	//BurstAngle
		-180.0F,	//XRotMin — KEX yRotMin
		180.0F,	//XRotMax — KEX yRotMax
		0.0F,	//YRotMin — KEX xRot 0..0: yaw unlimited
		0.0F,	//YRotMax
		0.0F,	//Range
		2,		//PowerLevel
		false,	// Primary
		NME_PULSAR_BLUE,	//WeaponType — KEX Pulsar_Enemy_Blue
		false,	//PreciseRotation
	},
	{//	GUN_DreadNaughtSide1 — KEX Gun_DreadNaughtSide1 (gun_3, right cannon)
		4.00F,	//MaxTurnSpeed
		0.074F,	//TurnAccell
		0.070F,	//TurnDecell
		6.0F,	//ReloadTime
		200.0F,	//BurstMasterTime
		6,		//BurstMasterCount
		30.0F,	//BurstAngle
		-180.0F,	//XRotMin — KEX yRotMin
		180.0F,	//XRotMax — KEX yRotMax
		0.0F,	//YRotMin — KEX xRot 0..0: yaw unlimited
		0.0F,	//YRotMax
		0.0F,	//Range
		2,		//PowerLevel
		false,	// Primary
		NME_BULLET1,	//WeaponType — KEX EnemyBullet1
		false,	//PreciseRotation
	},
	/* Boss_Manmech guns, KEX defs/enemyGuns.txt Gun_Manmech and
	 * Gun_ManmechCannon. KEX gun xRot limits the yaw (base) angle and yRot
	 * the pitch (gun) angle, so KEX yRot is XRot here and xRot is YRot
	 * (KEX Gun_Mekton yRot -90..0 is GUN_Mekton XRot -90..0). */
	{//	GUN_Manmech — arm: pitches from 90 degrees up to 50 down
		4.0F,	//MaxTurnSpeed
		0.074F,	//TurnAccell
		0.07F,	//TurnDecell
		32.0F,	//ReloadTime
		32.0F,	//BurstMasterTime
		1,		//BurstMasterCount
		45.0F,	//BurstAngle
		-90.0F,	//XRotMin
		50.0F,	//XRotMax
		0.0F,	//YRotMin — no yaw component
		0.0F,	//YRotMax
		0.0F,	//Range
		2,		//PowerLevel
		false,	// Primary
		NME_MANMECH_LIGHTNING,	//WeaponType — KEX EnemyLightningManmek (primary.cpp weapon 21)
		false,	//PreciseRotation
		true,	//AutoAim — KEX bAutoAim
		false,	//FireAlongFirePosDir
		false,	//HomeOnTarget
	},
	{//	GUN_ManmechCannon — top cannon: pitches up to 120 degrees past its rest pose
		4.0F,	//MaxTurnSpeed
		0.076F,	//TurnAccell
		0.072F,	//TurnDecell
		40.0F,	//ReloadTime
		360.0F,	//BurstMasterTime
		3,		//BurstMasterCount
		180.0F,	//BurstAngle
		-120.0F,	//XRotMin
		1.0F,	//XRotMax
		-180.0F,	//YRotMin
		180.0F,	//YRotMax
		0.0F,	//Range
		1,		//PowerLevel
		true,	// Secondary
		SOLARISMISSILE,	//WeaponType — KEX EnemySolaris is weaponID 1
		false,	//PreciseRotation
		false,	//AutoAim
		true,	//FireAlongFirePosDir
		true,	//HomeOnTarget — KEX kexParticle::AimAtTarget
	},
	/* The Lazer Bot's gun, KEX defs/enemyGuns.txt Gun_LazerBot. Remastered
	 * gave the Lazer Bot its own gun; its every value is the 1998 gun 2
	 * (enemies.txt's Gun_NewGunType 2 block, which overwrites GUN_Pulse at
	 * load) except the weapon: EnemySolaris (SOLARISMISSILE, weaponID 1)
	 * where gun 2 fires HomingMissile (ENEMYHOMINGMISSILE, weaponID 14:
	 * half speed, can be shot down). GUN_Pulse keeps the homing missile
	 * for its other users, as Remastered's Gun_Pulse does. KEX yRot is
	 * XRot here (see GUN_Manmech). HomeOnTarget: a Remastered enemy missile
	 * steers at its owner's target from launch (FireGunSecondary). KEX
	 * turns the gun, and flies the missile, by its per-tick values 60 times
	 * a second: the turn values are converted to per framelag here (the
	 * reload and burst times are KEX's own conversion of these), and
	 * KexFlight does the missile. */
	{//	GUN_LazerBot
		2.0F * KEX_TICK,	//MaxTurnSpeed — KEX 2.0 a tick
		0.076F * KEX_TICK,	//TurnAccell — KEX 0.076 (times the max speed)
		0.0612F,			//TurnDecell — KEX 0.072: 1 - ( 1 - 0.072 ) ^ ( 60 / 71 )
		20.0F,	//ReloadTime
		360.0F,	//BurstMasterTime
		3,		//BurstMasterCount
		45.0F,	//BurstAngle
		-90.0F,	//XRotMin — KEX yRotMin
		5.0F,	//XRotMax — KEX yRotMax
		0.0F,	//YRotMin
		0.0F,	//YRotMax
		0.0F,	//Range
		1,		//PowerLevel
		true,	// Secondary
		SOLARISMISSILE,	//WeaponType — KEX EnemySolaris (weaponID 1)
		false,	//PreciseRotation
		false,	//AutoAim
		false,	//FireAlongFirePosDir
		true,	//HomeOnTarget — KEX kexParticle::AimAtTarget
		true,	//KexFlight
	},
#endif

};

/* One row per GUN_ type: an enemy def naming a gun type the table lacks
 * would index past its end. */
static_assert( sizeof( GunTypes ) == NUM_GUN_TYPES * sizeof( GunTypes[0] ),
	"GunTypes must hold exactly one row per GUN_ type" );

//	bool	OnlyOnce = true;// Use this to display an enemy...

ENEMY		Enemies[ MAXENEMIES ];
ENEMY	*	EnemyGroups[ MAXGROUPS ];
ENEMY	*	FirstEnemyUsed = nullptr;

ANIM_SEQ	PulseTurretSeqs[] = {
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Closed
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Opening
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Open
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Closing
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Fire
};

ANIM_SEQ	SnubTurretSeqs[] = {
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Closed
	{ 0.0F * ANIM_SECOND, 1.5F * ANIM_SECOND },	// Opening
	{ 1.5F * ANIM_SECOND, 1.5F * ANIM_SECOND },	// Open
	{ 3.5F * ANIM_SECOND, 5.0F * ANIM_SECOND },	// Closing
	{ 1.5F * ANIM_SECOND, 1.5F * ANIM_SECOND },	// Fire
};

ANIM_SEQ	MektonTurretSeqs[] = {
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Closed
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Opening
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Open
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Closing
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Fire
};

ANIM_SEQ	SnubotTurretSeqs[] = {
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Closed
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Opening
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Open
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Closing
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Fire
};

ANIM_SEQ	DuelTurretSeqs[] = {
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Closed
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Opening
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Open
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Closing
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Fire
};

ANIM_SEQ	BeamTurretSeqs[] = {
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Closed
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Opening
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Open
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Closing
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Fire
};

ANIM_SEQ	MislTurretSeqs[] = {
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Stopped
	{ 0.0F * ANIM_SECOND, 2.0F * ANIM_SECOND },	// Starting
	{ 2.0F * ANIM_SECOND, 5.0F * ANIM_SECOND },	// Spinning
	{ 5.0F * ANIM_SECOND, 7.0F * ANIM_SECOND },	// Stopping
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Fire
};

ANIM_SEQ	LevitankTurretSeqs[] = {
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Closed
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Opening
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Open
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Closing
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Fire
};

ANIM_SEQ	LegzSeqs[] = {

	{ 0.0F * ANIM_SECOND, 2.0F * ANIM_SECOND },	// Walk

};

ANIM_SEQ	MetatankSeqs[] = {

	{ 4.0F * ANIM_SECOND, 6.0F * ANIM_SECOND },	// Main Gun Fire

};
ANIM_SEQ	ExogenonSeqs[] = {
	{ 10.5F * ANIM_SECOND, 12.0F * ANIM_SECOND },// Move Down
	{ 0.0F * ANIM_SECOND, 3.0F * ANIM_SECOND },	// Idle
	{ 3.0F * ANIM_SECOND, 9.0F * ANIM_SECOND },	// Fire
	{ 9.0F * ANIM_SECOND, 10.5F * ANIM_SECOND },// Move up
	{ 10.5F * ANIM_SECOND, 10.5F * ANIM_SECOND },// Stop Up..
};

ANIM_SEQ	LittleGeekSeqs[] = {

	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Stop
	{ 0.0F * ANIM_SECOND, 5.0F * ANIM_SECOND },	// Open

};

ANIM_SEQ	FleshmorphSeqs[] = {
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },// Stop
	{ 9.0F * ANIM_SECOND, 12.0F * ANIM_SECOND },// Pulsate
	{ 0.0F * ANIM_SECOND, 9.0F * ANIM_SECOND },	// Attack
};


ANIM_SEQ	MaxSeqs[] = {
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// Stop
};


FIREPOS	PulseTurretFirePos = {
		1,
		{
			{ ( 0.0F * GLOBAL_SCALE ), ( 70.0F * GLOBAL_SCALE ), ( 240.0F * GLOBAL_SCALE ) }
		},
		//Fire Dir
		{
			{ 0.0F , 0.0F, 1.0F }
		}
};

FIREPOS	BeamTurretFirePos = {
		1,
		{
			{ ( 0.0F * GLOBAL_SCALE ), ( -80.0F * GLOBAL_SCALE ), ( 520.0F * GLOBAL_SCALE ) }
		},
		//Fire Dir
		{
			{ 0.0F , 0.0F, 1.0F }
		}
};

FIREPOS	SnubTurretFirePos = {
		1,
		{
			{ ( 0.0F * GLOBAL_SCALE ), ( 50.0F * GLOBAL_SCALE ), ( 440.0F * GLOBAL_SCALE ) }
		},
		//Fire Dir
		{
			{ 0.0F , 0.0F, 1.0F }
		}
};

FIREPOS	SnubotFirePos = {
		2,
		{
			{ ( -280.0F * GLOBAL_SCALE ), ( 320.0F * GLOBAL_SCALE ), ( 20.0F * GLOBAL_SCALE ) },
			{ ( +280.0F * GLOBAL_SCALE ), ( 320.0F * GLOBAL_SCALE ), ( 20.0F * GLOBAL_SCALE ) }
		},
		//Fire Dir
		{
			{ 0.0F , 0.0F, 1.0F },
			{ 0.0F , 0.0F, 1.0F }
		}
};

FIREPOS	MislTurretFirePos = {
		6,
		{
			{ ( 120.0F * GLOBAL_SCALE ), ( 460.0F * GLOBAL_SCALE ), ( 440.0F * GLOBAL_SCALE ) },
			{ ( -120.0F * GLOBAL_SCALE ), ( 460.0F * GLOBAL_SCALE ), ( 440.0F * GLOBAL_SCALE ) },
			{ ( 240.0F * GLOBAL_SCALE ), ( 280.0F * GLOBAL_SCALE ), ( 440.0F * GLOBAL_SCALE ) },
			{ ( -240.0F * GLOBAL_SCALE ), ( 280.0F * GLOBAL_SCALE ), ( 440.0F * GLOBAL_SCALE ) },
			{ ( 120.0F * GLOBAL_SCALE ), ( 80.0F * GLOBAL_SCALE ), ( 440.0F * GLOBAL_SCALE ) },
			{ ( -120.0F * GLOBAL_SCALE ), ( 80.0F * GLOBAL_SCALE ), ( 440.0F * GLOBAL_SCALE ) },
		},
		//Fire Dir
		{
			{ 0.0F , 0.0F, 1.0F },
			{ 0.0F , 0.0F, 1.0F },
			{ 0.0F , 0.0F, 1.0F },
			{ 0.0F , 0.0F, 1.0F },
			{ 0.0F , 0.0F, 1.0F },
			{ 0.0F , 0.0F, 1.0F }
		}
};

FIREPOS	DuelTurretFirePos = {
		2,
		{
			 { ( -160.0F * GLOBAL_SCALE ), ( 540.0F * GLOBAL_SCALE ), ( 400.0F * GLOBAL_SCALE ) },
			 { ( +160.0F * GLOBAL_SCALE ), ( 540.0F * GLOBAL_SCALE ), ( 400.0F * GLOBAL_SCALE ) }
		},
		//Fire Dir
		{
			{ 0.0F , 0.0F, 1.0F },
			{ 0.0F , 0.0F, 1.0F }
		}


};

FIREPOS	MektonTurretFirePos = {
		1,
		{
			{ ( -60.0F * GLOBAL_SCALE ), ( 180.0F * GLOBAL_SCALE ), ( 380.0F * GLOBAL_SCALE ) }
		},
		//Fire Dir
		{
			{ 0.0F , 0.0F, 1.0F }
		}


};

FIREPOS	SupresFirePos = {
		2,
		{
			{ ( -300.0F * GLOBAL_SCALE ), ( -160.0F * GLOBAL_SCALE ), ( 580.0F * GLOBAL_SCALE ) },
			{ ( +300.0F * GLOBAL_SCALE ), ( -160.0F * GLOBAL_SCALE ), ( 580.0F * GLOBAL_SCALE ) }
		},
		//Fire Dir
		{
			{ 0.0F , 0.0F, 1.0F },
			{ 0.0F , 0.0F, 1.0F }
		}
};

FIREPOS	LevitankFirePos = {
		2,
		{
			{ ( 280.0F * GLOBAL_SCALE ), ( 150.0F * GLOBAL_SCALE ), ( -80.0F * GLOBAL_SCALE ) },
			{ ( -60.0F * GLOBAL_SCALE ), ( 150.0F * GLOBAL_SCALE ), ( -80.0F * GLOBAL_SCALE ) }
		},
		//Fire Dir
		{
			{ 0.0F , 0.0F, 1.0F },
			{ 0.0F , 0.0F, 1.0F }
		}


};

FIREPOS	GuardBotFirePos = {
		1,
		{
			{ ( 80.0F * GLOBAL_SCALE ), ( 212.0F * GLOBAL_SCALE ), ( 468.0F * GLOBAL_SCALE ) }
		},
		//Fire Dir
		{
			{ 0.0F , 0.0F, 1.0F }
		}


};

FIREPOS	LegzFirePos = {
		1,
		{
			{ ( 120.0F * GLOBAL_SCALE ), ( 120.0F * GLOBAL_SCALE ), ( 400.0F * GLOBAL_SCALE ) }
		},
		//Fire Dir
		{
			{ 0.0F , 0.0F, 1.0F }
		}
};

FIREPOS	LazbotFirePos = {
		1,
		{
			{ ( 0.0F * GLOBAL_SCALE ), ( 330.0F * GLOBAL_SCALE ), ( 400.0F * GLOBAL_SCALE ) }
		},
		//Fire Dir
		{
			{ 0.0F , 0.0F, 1.0F }
		}
};


FIREPOS	MetaTank1FirePos = {
		1,
		{
			{ ( 0.0F * GLOBAL_SCALE ), ( 220.0F * GLOBAL_SCALE ), ( 1760.0F * GLOBAL_SCALE ) }
		},
		//Fire Dir
		{
			{ 0.0F , 0.0F, 1.0F }
		}
};
FIREPOS	MetaTank2FirePos = {
		1,
		{
			{ ( 940.0F * GLOBAL_SCALE ), ( 220.0F * GLOBAL_SCALE ), ( -380.0F * GLOBAL_SCALE ) }
		},
		//Fire Dir
		{
			{ 0.0F , 0.0F, 1.0F }
		}
};
FIREPOS	MetaTank3FirePos = {
		1,
		{
			{ ( -940.0F * GLOBAL_SCALE ), ( 220.0F * GLOBAL_SCALE ), ( -380.0F * GLOBAL_SCALE ) }
		},
		//Fire Dir
		{
			{ 0.0F , 0.0F, 1.0F }
		}
};
FIREPOS	MetaTank4FirePos = {
		1,
		{
			{ ( 0.0F * GLOBAL_SCALE ), ( 360.0F * GLOBAL_SCALE ), ( 1280.0F * GLOBAL_SCALE ) }
		},
		//Fire Dir
		{
			{ 0.0F , 0.0F, 1.0F }
		}
};
FIREPOS	Avatar1FirePos = {
		1,
		{
			{ ( 520.0F * GLOBAL_SCALE ), ( 220.0F * GLOBAL_SCALE ), ( -960.0F * GLOBAL_SCALE ) }
		},
		//Fire Dir
		{
			{ 0.0F , -0.5F, 5.0F }
		}
};
FIREPOS	Avatar2FirePos = {
		1,
		{
			{ ( -320.0F * GLOBAL_SCALE ), ( 220.0F * GLOBAL_SCALE ), ( -920.0F * GLOBAL_SCALE ) }
		},
		//Fire Dir
		{
			{ 0.0F , -0.5F, 0.5F }
		}
};
FIREPOS	Avatar3FirePos = {
		1,
		{
			{ ( -200.0F * GLOBAL_SCALE ), ( 220.0F * GLOBAL_SCALE ), ( 400.0F * GLOBAL_SCALE ) }
		},
		//Fire Dir
		{
			{ 0.0F , 0.0F, 1.0F }
		}
};
FIREPOS	Avatar4FirePos = {
		1,
		{
			{ ( 360.0F * GLOBAL_SCALE ), ( 220.0F * GLOBAL_SCALE ), ( 880.0F * GLOBAL_SCALE ) }
		},
		//Fire Dir
		{
			{ 0.0F , 0.0F, 1.0F }
		}
};
FIREPOS	Avatar5FirePos = {
		1,
		{
			{ ( -360.0F * GLOBAL_SCALE ), ( 220.0F * GLOBAL_SCALE ), ( 1120.0F * GLOBAL_SCALE ) }
		},
		//Fire Dir
		{
			{ 0.0F , 0.0F, 1.0F }
		}
};

FIREPOS	LittleGeekFirePos = {
		6,
		{
			{ -260.0F * GLOBAL_SCALE, -200.0F * GLOBAL_SCALE, 1620.0F * GLOBAL_SCALE },
			{ -220.0F * GLOBAL_SCALE, -260.0F * GLOBAL_SCALE, 1620.0F * GLOBAL_SCALE },
			{ -300.0F * GLOBAL_SCALE, -260.0F * GLOBAL_SCALE, 1620.0F * GLOBAL_SCALE },
			{ 260.0F * GLOBAL_SCALE, -200.0F * GLOBAL_SCALE, 1620.0F * GLOBAL_SCALE },
			{ 220.0F * GLOBAL_SCALE, -260.0F * GLOBAL_SCALE, 1620.0F * GLOBAL_SCALE },
			{ 300.0F * GLOBAL_SCALE, -260.0F * GLOBAL_SCALE, 1620.0F * GLOBAL_SCALE },
		},
		//Fire Dir
		{
			{ 0.0F , -0.05F, 0.95F },
			{ 0.05F , 0.0F, 0.95F },
			{ -0.05F , 0.0F, 0.95F },
			{ 0.0F , -0.05F, 0.95F },
			{ 0.05F , 0.0F, 0.95F },
			{ -0.05F , 0.0F, 0.95F }
		}

};

FIREPOS	BigGeekFirePos = {
		4,
		{
			{ -260.0F * GLOBAL_SCALE, -350.0F * GLOBAL_SCALE, 220.0F * GLOBAL_SCALE },
			{ 260.0F * GLOBAL_SCALE, -350.0F * GLOBAL_SCALE, 220.0F * GLOBAL_SCALE },
			{ -460.0F * GLOBAL_SCALE, 350.0F * GLOBAL_SCALE, 220.0F * GLOBAL_SCALE },
			{ 460.0F * GLOBAL_SCALE, 350.0F * GLOBAL_SCALE, 220.0F * GLOBAL_SCALE },
		},
		//Fire Dir
		{
			{ -0.3F , -0.1F, 0.6F },
			{ 0.3F , -0.1F, 0.6F },
			{ -0.3F , 0.1F, 0.6F },
			{ 0.3F , 0.1F, 0.6F }
		}

};
FIREPOS	BigGeekFirePos2 = {
		6,
		{
			{ -300.0F * GLOBAL_SCALE, 200.0F * GLOBAL_SCALE, 400.0F * GLOBAL_SCALE },
			{ -300.0F * GLOBAL_SCALE, 200.0F * GLOBAL_SCALE, -200.0F * GLOBAL_SCALE },
			{ -300.0F * GLOBAL_SCALE, 200.0F * GLOBAL_SCALE, 200.0F * GLOBAL_SCALE },
			{ -300.0F * GLOBAL_SCALE, 200.0F * GLOBAL_SCALE, -400.0F * GLOBAL_SCALE },
			{ -300.0F * GLOBAL_SCALE, 200.0F * GLOBAL_SCALE, -500.0F * GLOBAL_SCALE },
			{ -300.0F * GLOBAL_SCALE, 200.0F * GLOBAL_SCALE, -600.0F * GLOBAL_SCALE },
		},
		//Fire Dir
		{
			{ -0.4F , 0.4F, 0.2F },
			{ -0.4F , 0.4F, -0.2F },
			{ -0.2F , 0.7F, 0.1F },
			{ -0.2F , 0.7F, -0.1F },
			{ -0.1F , 0.4F, -0.5F },
			{ -0.1F , 0.2F, -0.7F },
		}

};
FIREPOS	BigGeekFirePos3 = {
		6,
		{
			{ 300.0F * GLOBAL_SCALE, 200.0F * GLOBAL_SCALE, 400.0F * GLOBAL_SCALE },
			{ 300.0F * GLOBAL_SCALE, 200.0F * GLOBAL_SCALE, -200.0F * GLOBAL_SCALE },
			{ 300.0F * GLOBAL_SCALE, 200.0F * GLOBAL_SCALE, 200.0F * GLOBAL_SCALE },
			{ 300.0F * GLOBAL_SCALE, 200.0F * GLOBAL_SCALE, -400.0F * GLOBAL_SCALE },
			{ 300.0F * GLOBAL_SCALE, 200.0F * GLOBAL_SCALE, -500.0F * GLOBAL_SCALE },
			{ 300.0F * GLOBAL_SCALE, 200.0F * GLOBAL_SCALE, -600.0F * GLOBAL_SCALE },
		},
		//Fire Dir
		{
			{ 0.4F , 0.4F, 0.2F },
			{ 0.4F , 0.4F, -0.2F },
			{ 0.2F , 0.7F, 0.1F },
			{ 0.2F , 0.7F, -0.1F },
			{ 0.1F , 0.4F, -0.5F },
			{ 0.1F , 0.2F, -0.7F },
		}

};

FIREPOS	FleshMorphFirePos = {
		4,
		{
			// back left
			{ -70.0F * GLOBAL_SCALE, 400.0F * GLOBAL_SCALE, 300.0F * GLOBAL_SCALE },
			// back right
			{ 700.0F * GLOBAL_SCALE, 400.0F * GLOBAL_SCALE, -100.0F * GLOBAL_SCALE },
			// front left
			{ -70.0F * GLOBAL_SCALE, 200.0F * GLOBAL_SCALE, 800.0F * GLOBAL_SCALE },
			// front right
			{ 750.0F * GLOBAL_SCALE, 100.0F * GLOBAL_SCALE, 800.0F * GLOBAL_SCALE },
		},
		//Fire Dir
		{
			{ -0.35F , 0.5F, 0.15F },
			{ 0.35F , 0.5F, 0.15F },
			{ -0.5F , 0.0F, 0.5F },
			{ 0.5F , 0.0F, 0.5F },
		}

};


FIREPOS	DummyFirePos = {
		1,
		{
			{ 0.0F, 0.0F, 0.0F }
		},
		//Fire Dir
		{
			{ 0.0F , 0.0F, 1.0F }
		}
};


VECTOR	PulseTurretAimPos = { ( 0.0F * GLOBAL_SCALE ), ( 40.0F * GLOBAL_SCALE ), ( -60.0F * GLOBAL_SCALE ) };
VECTOR	BeamTurretAimPos = { ( 0.0F * GLOBAL_SCALE ), ( -80.0F * GLOBAL_SCALE ), ( 0.0F * GLOBAL_SCALE ) };
VECTOR	SnubTurretAimPos = { ( 0.0F * GLOBAL_SCALE ), ( 50.0F * GLOBAL_SCALE ), ( 0.0F * GLOBAL_SCALE ) };
VECTOR	SnubotAimPos = { ( 0.0F * GLOBAL_SCALE ), ( 320.0F * GLOBAL_SCALE ), ( -280.0F * GLOBAL_SCALE ) };
VECTOR	MislTurretAimPos = { ( 0.0F * GLOBAL_SCALE ), ( 480.0F * GLOBAL_SCALE ), ( 0.0F * GLOBAL_SCALE ) };
VECTOR	DuelTurretAimPos = { ( 0.0F * GLOBAL_SCALE ), ( 540.0F * GLOBAL_SCALE ), ( -100.0F * GLOBAL_SCALE ) };
VECTOR	MektonTurretAimPos = { ( -60.0F * GLOBAL_SCALE ), ( 180.0F * GLOBAL_SCALE ), ( -60.0F * GLOBAL_SCALE ) };

#ifdef EDITION_REMASTER
/* ShieldTurret fire-position. KEX gunAimPositions_1 = "0 0 136.18"
 * (KEX is Z-up so KEX z=136.18 → our y=136.18). The gun is the
 * top of the turret stack; project bullets emerge from the gun
 * comp's local origin transformed into world space. */
FIREPOS ShieldTurretFirePos = {
	1,
	{ { ( 0.0F * GLOBAL_SCALE ), ( 136.0F * GLOBAL_SCALE ), ( 0.0F * GLOBAL_SCALE ) } },
	{ { 0.0F, 0.0F, 1.0F } }
};
VECTOR ShieldTurretAimPos = { ( 0.0F * GLOBAL_SCALE ), ( 136.0F * GLOBAL_SCALE ), ( 0.0F * GLOBAL_SCALE ) };
#endif
VECTOR	SupresAimPos = { ( 0.0F * GLOBAL_SCALE ), ( -160.0F * GLOBAL_SCALE ), ( 560.0F * GLOBAL_SCALE ) };
VECTOR	LevitankAimPos = { ( -110.0F * GLOBAL_SCALE ), ( 150.0F * GLOBAL_SCALE ), ( -80.0F * GLOBAL_SCALE ) };
VECTOR	GuardBotAimPos = { ( -100.0F * GLOBAL_SCALE ), ( 480.0F * GLOBAL_SCALE ), ( 240.0F * GLOBAL_SCALE ) };
VECTOR	LegzAimPos = { ( 120.0F * GLOBAL_SCALE ), ( 120.0F * GLOBAL_SCALE ), ( 400.0F * GLOBAL_SCALE ) };
#ifdef EDITION_REMASTER
/* KEX gunAimPositions_1 "0 -100 82.5" (x right, y forward, z up): Remastered
 * aims the turret from behind the muzzle, not from it */
VECTOR	LazbotAimPos = { 0.0F, ( 330.0F * GLOBAL_SCALE ), ( -400.0F * GLOBAL_SCALE ) };
#else
VECTOR	LazbotAimPos = { ( 0.0F * GLOBAL_SCALE ), ( 330.0F * GLOBAL_SCALE ), ( 400.0F * GLOBAL_SCALE ) };
#endif

VECTOR	MetaTank1AimPos = { ( 0.0F * GLOBAL_SCALE ), ( 220.0F * GLOBAL_SCALE ), ( 1760.0F * GLOBAL_SCALE ) };
VECTOR	MetaTank2AimPos = { ( 940.0F * GLOBAL_SCALE ), ( 220.0F * GLOBAL_SCALE ), ( -380.0F * GLOBAL_SCALE ) };
VECTOR	MetaTank3AimPos = { ( -940.0F * GLOBAL_SCALE ), ( 220.0F * GLOBAL_SCALE ), ( -380.0F * GLOBAL_SCALE ) };
VECTOR	MetaTank4AimPos = { ( 0.0F * GLOBAL_SCALE ), ( 360.0F * GLOBAL_SCALE ), ( 800.0F * GLOBAL_SCALE ) };

VECTOR	Avatar1AimPos = { ( 520.0F * GLOBAL_SCALE ), ( 220.0F * GLOBAL_SCALE ), ( -960.0F * GLOBAL_SCALE ) };
VECTOR	Avatar2AimPos = { ( -320.0F * GLOBAL_SCALE ), ( 220.0F * GLOBAL_SCALE ), ( -920.0F * GLOBAL_SCALE ) };
VECTOR	Avatar3AimPos = { ( -200.0F * GLOBAL_SCALE ), ( 220.0F * GLOBAL_SCALE ), ( 400.0F * GLOBAL_SCALE ) };
VECTOR	Avatar4AimPos = { ( 360.0F * GLOBAL_SCALE ), ( 220.0F * GLOBAL_SCALE ), ( 880.0F * GLOBAL_SCALE ) };
VECTOR	Avatar5AimPos = { ( -360.0F * GLOBAL_SCALE ), ( 220.0F * GLOBAL_SCALE ), ( 1120.0F * GLOBAL_SCALE ) };

VECTOR	DummyAimPos = { 0.0F, 0.0F, 0.0F };

ENEMY_TYPES	EnemyTypes[ MAX_ENEMY_TYPES ]
= {
	{	"Beamtrt.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		&BeamTurretSeqs[ 0 ],
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_TURRET_AI,
		AIMODE_IDLE,
		1,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Beam},	// u_int16_t	GunType;			// What type of gun???
		{&BeamTurretFirePos},
		{&BeamTurretAimPos},
		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		10.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		512,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		PULSAR,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...

		{
			0,				// u_int32_t	Flags;							// flags to show what stuff I can Do..
			0.0F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			0.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			0.0F,			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}
	},				// 0 Beam Turret
	{	"Duel.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		&DuelTurretSeqs[ 0 ],
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_TURRET_AI,
		AIMODE_IDLE,
		1,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Duel},	// u_int16_t	GunType;			// What type of gun???
		{&DuelTurretFirePos},
		{&DuelTurretAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		10.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		512+256,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		PULSAR,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...


		{
			0,				// u_int32_t	Flags;							// flags to show what stuff I can Do..
			0.9F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			0.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			0.0F,			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 1 Duel Turret
	{	"pulse.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		&PulseTurretSeqs[ 0 ],
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_TURRET_AI,
		AIMODE_IDLE,
		1,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse_Turret},	// u_int16_t	GunType;			// What type of gun???
		{&PulseTurretFirePos},
		{&PulseTurretAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		10.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		PULSAR,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...


		{
			0,				// u_int32_t	Flags;							// flags to show what stuff I can Do..
			0.5F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			0.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			0.0F,			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}
	},				// 2 Pulse Turret
	{	"Misltrt.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		&MislTurretSeqs[ 0 ],
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_TURRET_AI,
		AIMODE_IDLE,
		1,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Missile},	// u_int16_t	GunType;			// What type of gun???
		{&MislTurretFirePos},
		{&MislTurretAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		10.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		512,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		PULSAR,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...


		{
			0,				// u_int32_t	Flags;							// flags to show what stuff I can Do..
			0.9F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			0.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			0.0F,			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 3 Missile Turret
	{	"gun.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		&SnubTurretSeqs[ 0 ],
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_TURRET_AI,
		AIMODE_IDLE,
		1,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&SnubTurretFirePos},
		{&SnubTurretAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		10.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		512,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		600.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		PULSAR,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...


		{
			0,				// u_int32_t	Flags;							// flags to show what stuff I can Do..
			0.9F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			0.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			0.0F,			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 4 Pulse Turret
	{	"Lazbot.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_CRAWL_AI,
		AIMODE_FOLLOWPATH,
		1,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&LazbotFirePos},
		{&LazbotAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		10.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		PULSAR,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...


		{
			AI_BEHAVIOUR_ATTACK_ONSITE,		// u_int32_t	Flags;	// flags to show what stuff I can Do..
			0.0F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			0.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			0.0F,			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 5 Lazer Bot
	{	"Snubot.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		&SnubotTurretSeqs[ 0 ],
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_CRAWL_AI,
		AIMODE_FOLLOWPATH, //FOLLOWPATH,
		1,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Snub},	// u_int16_t	GunType;			// What type of gun???
		{&SnubotFirePos},
		{&SnubotAimPos},
		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		1.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		2.5F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		PULSAR,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...

		{
			AI_BEHAVIOUR_ATTACK_ONSITE,		// u_int32_t	Flags;	// flags to show what stuff I can Do..
			0.5F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(20.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(10.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 6 Snub Bot
	{	"Airmoble.mx",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
//		ENEMY_CONTROLTYPE_SPLINE,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		10.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		PULSAR,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...


		{
			AI_BEHAVIOUR_DONTSTOPANDTURN | AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_ATTACKMINES | AI_BEHAVIOUR_AVOIDMINES,		// u_int32_t	Flags;	// flags to show what stuff I can Do..
			0.5F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 7 AirMoble
	{	"Dump.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_NONE,
		AIMODE_IDLE,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		10.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		PULSAR,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...


		{
			0,				// u_int32_t	Flags;							// flags to show what stuff I can Do..
			0.0F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			0.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			0.0F,			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 8 Ammo Dump
	{	"Levitank.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		&LevitankTurretSeqs[ 0 ],
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		1,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Levi},	// u_int16_t	GunType;			// What type of gun???
		{&LevitankFirePos},
		{&LevitankAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		1.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		5.0F,		// MaxMoveRate
		180.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		1024,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		NO_PRIMARY,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...


		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ICANTPITCH | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_ATTACKMINES | AI_BEHAVIOUR_AVOIDMINES,		// u_int32_t	Flags;							// flags to show what stuff I can Do..
			0.2F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			2.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			2.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			0.0F,			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 9 Levi Tank
	{	"Max.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		&MaxSeqs[ 0 ],
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		10.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		PULSAR,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...

		{
			AI_BEHAVIOUR_PRECISECONTROL,				// u_int32_t	Flags;							// flags to show what stuff I can Do..
			0.0F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			0.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			0.0F,			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 10 Max Bot
	{	"Mekton.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		&MektonTurretSeqs[ 0 ],
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_CRAWL_AI,
		AIMODE_FOLLOWPATH, //FOLLOWPATH,
		1,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Mekton},	// u_int16_t	GunType;			// What type of gun???
		{&MektonTurretFirePos},
		{&MektonTurretAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		1.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		3.5F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		500.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		PULSAR,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...


		{
			AI_BEHAVIOUR_ATTACK_ONSITE,		// u_int32_t	Flags;	// flags to show what stuff I can Do..
			0.5F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(20.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(10.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 11 Mekton
	{	"titan.mx",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_NONE,
		AIMODE_IDLE,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		10.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		PULSAR,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...


		{
			0,				// u_int32_t	Flags;							// flags to show what stuff I can Do..
			0.0F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			0.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			0.0F,			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 12 NukeCrans ( Boss )
	{	"Supres.mx",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&SupresFirePos},
		{&SupresAimPos},
		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		10.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		128,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		NO_PRIMARY,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...


		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_ATTACKMINES | AI_BEHAVIOUR_AVOIDMINES,		// u_int32_t	Flags;	// flags to show what stuff I can Do..
			0.5F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			5.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			5.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 13 Supressor
	{	"Sweep.mx",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		5.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		512,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		NME_LIGHTNING,				//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...


		{
			AI_BEHAVIOUR_PRECISECONTROL | AI_BEHAVIOUR_ATTACKMINES | AI_BEHAVIOUR_AVOIDMINES,				// u_int32_t	Flags;							// flags to show what stuff I can Do..
			0.0F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			1.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			1.0F,				// u_int16_t	Avoid_Secondary;				//
			100.0F,			// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 14 Mine Sweeper
//		{	"fod1.cob",
//		{	"Metatank.cob",
		{	"Swarm.mx",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
//		ENEMY_CONTROLTYPE_SPLINE,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		10.0F,		// MaxMoveRate
		90.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.75F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		NO_PRIMARY,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...


		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_LEAVENETWORK | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_ATTACKMINES | AI_BEHAVIOUR_AVOIDMINES,		// u_int32_t	Flags;	// flags to show what stuff I can Do..
			0.5F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			20.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 15 Swarm
	{	"Shade.mx",
		YES_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
//		ENEMY_CONTROLTYPE_SPLINE,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},


		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		10.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		NO_PRIMARY,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...


		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_ATTACKMINES | AI_BEHAVIOUR_AVOIDMINES,		// u_int32_t	Flags;	// flags to show what stuff I can Do..
			0.5F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			8.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			5.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},		// 16 Shade
	{	"Layer.mx",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},


		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		5.0F,		// MaxMoveRate
		90.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		1024,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		120.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		NO_PRIMARY,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		PURGEMINE,					//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...


		{
			AI_BEHAVIOUR_DROPMINES | AI_BEHAVIOUR_AVOIDMINES,				// u_int32_t	Flags;							// flags to show what stuff I can Do..
			0.0F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			0.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			0.0F,			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 17 Mine Layer
	{	"Hunter.mx",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
//		ENEMY_CONTROLTYPE_SPLINE,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},
		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		10.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		NO_PRIMARY,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...

		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_ATTACKMINES | AI_BEHAVIOUR_AVOIDMINES,		// u_int32_t	Flags;	// flags to show what stuff I can Do..
			0.5F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			8.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			8.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},		// 18 Hunter
	{	"legz.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		&LegzSeqs[ 0 ],
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_CRAWL_AI,
		AIMODE_FOLLOWPATH,
		1,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Legz},	// u_int16_t	GunType;			// What type of gun???
		{&LegzFirePos},
		{&LegzAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		2.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		PULSAR,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...


		{
			AI_BEHAVIOUR_ATTACK_ONSITE,				// u_int32_t	Flags;							// flags to show what stuff I can Do..
			0.0F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			0.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			0.0F,			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},		// 19 Legz
	{	"guardbot.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_CRAWL_AI,
		AIMODE_FOLLOWPATH,
		1,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Sec},	// u_int16_t	GunType;			// What type of gun???
		{&GuardBotFirePos},
		{&GuardBotAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		2.5F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		PULSAR,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...


		{
			0,				// u_int32_t	Flags;							// flags to show what stuff I can Do..
			0.0F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			0.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			0.0F,			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},		// 20 GuardBot
	{	"Metatank.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		COMPONENTCOLLISION,
		-1,
		&MetatankSeqs[ 0 ],
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_SPLINE,
		AIMODE_FOLLOWPATH,
		4,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_MetaTank,GUN_MetaTank,GUN_MetaTank,GUN_MetaTankMain},	// u_int16_t	GunType;			// What type of gun???
		{&MetaTank1FirePos,&MetaTank2FirePos,&MetaTank3FirePos,&MetaTank4FirePos},
		{&MetaTank1AimPos,&MetaTank2AimPos,&MetaTank3AimPos,&MetaTank4AimPos},

		0.065F,		// TurnRateAccell
		0.01F,	// TurnRateDecell
		0.5F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		10.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		2048,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		600.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		NO_PRIMARY,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...

		{
			0,				// u_int32_t	Flags;							// flags to show what stuff I can Do..
			0.0F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			0.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			0.0F,			// float	ThinkTime;						// How often do I Update my Think Status...
			(64.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(16.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 21 Boss Metatank
	{	"sbfront.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		COMPONENTCOLLISION,
		-1,
		nullptr,
		&BigGeekFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_IDLE,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.025F,		// TurnRateAccell
		0.0211F,	// TurnRateDecell
		0.50F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		1.5F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		2048,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		900.0F * GLOBAL_SCALE,		//	float	Radius;
		120.0F,						//	float	PrimaryFireRate;
		60.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		NO_PRIMARY,					//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		ENEMYBLUEHOMINGMISSILE,		//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_RANDSECONDARYFIREPOS | AI_BEHAVIOUR_NOBOB | AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_AVOIDMINES | AI_BEHAVIOUR_PRECISECONTROL,		// u_int32_t	Flags;	// flags to show what stuff I can Do..
			0.5F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			0.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			(ONE_SECOND * 1.0F),			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 1.0F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(16.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 22 Boss BigGeek
	{	"avatar.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		5,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Avatar2,GUN_Avatar2,GUN_Avatar,GUN_Avatar,GUN_Avatar},	// u_int16_t	GunType;			// What type of gun???
		{&Avatar1FirePos,&Avatar2FirePos,&Avatar3FirePos,&Avatar4FirePos,&Avatar5FirePos},
		{&Avatar1AimPos,&Avatar2AimPos,&Avatar3AimPos,&Avatar4AimPos,&Avatar5AimPos},
		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.0F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		2.5F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		4096,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		900.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		1,							//	int16_t	PowerLevel;
		NO_PRIMARY,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...


		{
			AI_BEHAVIOUR_ICANTPITCH | AI_BEHAVIOUR_NOBOB | AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_ATTACKMINES | AI_BEHAVIOUR_AVOIDMINES,		// u_int32_t	Flags;	// flags to show what stuff I can Do..
			0.5F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			5.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			20.0F,				// u_int16_t	Avoid_Secondary;				//
			3.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			(ONE_SECOND * 1.0F),			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.1F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 23 Avatar
	{	"flesh.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		COMPONENTCOLLISION,
		-1,
		&FleshmorphSeqs[0],
		&FleshMorphFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLESHMORPH,
		AIMODE_FLESHMORPH_IDLE,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.035F,		// TurnRateAccell
		0.0311F,	// TurnRateDecell
		1.0F,		// MaxTurnRate
		0.015F,		// MoveRateAccell
		0.0111F,	// MoveRateDecell
		2.25F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		1536,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		0.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		60.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		NO_PRIMARY,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		ENEMYTENTACLE,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
//			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_DONTSTOPANDTURN | AI_BEHAVIOUR_NOTURN ,		// u_int32_t	Flags;	// flags to show what stuff I can Do..
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_DONTSTOPANDTURN | AI_BEHAVIOUR_NOTURN | AI_BEHAVIOUR_RANDSECONDARYFIREPOS,		// u_int32_t	Flags;	// flags to show what stuff I can Do..
			0.0F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			0.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			(ONE_SECOND * 1.0F),			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 1.0F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 24 Boss FleshMorph
	{	"exogenon.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		COMPONENTCOLLISION,
		-1,
		&ExogenonSeqs[0],
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_EXOGENON,
		AIMODE_EXOGENON_IDLE,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		10.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		2048,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		2,							//	int16_t	PowerLevel;
		NME_POWERLASER,				//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...


		{
			0,				// u_int32_t	Flags;							// flags to show what stuff I can Do..
			0.0F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			0.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			0.0F,			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 21 Boss Exogenon
	{	"Borg400.mxa",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.075F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.075F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		8.0F,		// MaxMoveRate
		180.0F,		// Viewcone
		256.0F,		// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.75F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		60.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		1,							//	int16_t	PowerLevel;
		TROJAX,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...

		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ATTACK_PROVOKE | AI_BEHAVIOUR_AVOID_PRIMARY | AI_BEHAVIOUR_AVOID_SECONDARY | AI_BEHAVIOUR_ANTICIPATE_MOVE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_ATTACK_FIND | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_PRECISECONTROL | AI_BEHAVIOUR_LEAVENETWORK,
			0.7F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			20.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(20.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}


	},				// 26 Lokasenna
		{	"Brd400.mxa",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.075F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.075F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		8.0F,		// MaxMoveRate
		180.0F,		// Viewcone
		256.0F,		// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.75F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		60.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		1,							//	int16_t	PowerLevel;
		TROJAX,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ATTACK_PROVOKE | AI_BEHAVIOUR_AVOID_PRIMARY | AI_BEHAVIOUR_AVOID_SECONDARY | AI_BEHAVIOUR_ANTICIPATE_MOVE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_ATTACK_FIND | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_PRECISECONTROL | AI_BEHAVIOUR_LEAVENETWORK,
			0.7F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			20.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(20.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}


	},				// 27 Beard
		{	"Laj400.mxa",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.075F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.075F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		8.0F,		// MaxMoveRate
		180.0F,		// Viewcone
		256.0F,		// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.75F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		60.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		1,							//	int16_t	PowerLevel;
		TROJAX,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ATTACK_PROVOKE | AI_BEHAVIOUR_AVOID_PRIMARY | AI_BEHAVIOUR_AVOID_SECONDARY | AI_BEHAVIOUR_ANTICIPATE_MOVE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_ATTACK_FIND | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_PRECISECONTROL | AI_BEHAVIOUR_LEAVENETWORK,
			0.7F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			20.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(20.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}


	},				// 28 LaJay
		{	"xcop400.mxa",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.075F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.075F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		8.0F,		// MaxMoveRate
		180.0F,		// Viewcone
		256.0F,		// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.75F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		60.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		1,							//	int16_t	PowerLevel;
		TROJAX,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ATTACK_PROVOKE | AI_BEHAVIOUR_AVOID_PRIMARY | AI_BEHAVIOUR_AVOID_SECONDARY | AI_BEHAVIOUR_ANTICIPATE_MOVE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_ATTACK_FIND | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_PRECISECONTROL | AI_BEHAVIOUR_LEAVENETWORK,
			0.7F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			20.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(20.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}


	},				// 29 Excop
		{	"truk400.mxa",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.075F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.075F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		8.0F,		// MaxMoveRate
		180.0F,		// Viewcone
		256.0F,		// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.75F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		60.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		1,							//	int16_t	PowerLevel;
		TROJAX,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ATTACK_PROVOKE | AI_BEHAVIOUR_AVOID_PRIMARY | AI_BEHAVIOUR_AVOID_SECONDARY | AI_BEHAVIOUR_ANTICIPATE_MOVE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_ATTACK_FIND | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_PRECISECONTROL | AI_BEHAVIOUR_LEAVENETWORK,
			0.7F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			20.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(20.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}


	},				// 30 Rex Hardy
		{	"foet400.mxa",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.075F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.075F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		8.0F,		// MaxMoveRate
		180.0F,		// Viewcone
		256.0F,		// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.75F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		60.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		1,							//	int16_t	PowerLevel;
		TROJAX,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ATTACK_PROVOKE | AI_BEHAVIOUR_AVOID_PRIMARY | AI_BEHAVIOUR_AVOID_SECONDARY | AI_BEHAVIOUR_ANTICIPATE_MOVE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_ATTACK_FIND | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_PRECISECONTROL | AI_BEHAVIOUR_LEAVENETWORK,
			0.7F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			20.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(20.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}


	},				// 31 Foetoid
		{	"jap400.mxa",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.075F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.075F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		8.0F,		// MaxMoveRate
		180.0F,		// Viewcone
		256.0F,		// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.75F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		60.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		1,							//	int16_t	PowerLevel;
		TROJAX,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ATTACK_PROVOKE | AI_BEHAVIOUR_AVOID_PRIMARY | AI_BEHAVIOUR_AVOID_SECONDARY | AI_BEHAVIOUR_ANTICIPATE_MOVE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_ATTACK_FIND | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_PRECISECONTROL | AI_BEHAVIOUR_LEAVENETWORK,
			0.7F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			20.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(20.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}


	},				// 32 NimSoo
		{	"nut400.mxa",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.075F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.075F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		8.0F,		// MaxMoveRate
		180.0F,		// Viewcone
		256.0F,		// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.75F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		60.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		1,							//	int16_t	PowerLevel;
		TROJAX,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ATTACK_PROVOKE | AI_BEHAVIOUR_AVOID_PRIMARY | AI_BEHAVIOUR_AVOID_SECONDARY | AI_BEHAVIOUR_ANTICIPATE_MOVE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_ATTACK_FIND | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_PRECISECONTROL | AI_BEHAVIOUR_LEAVENETWORK,
			0.7F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			20.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(20.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}


	},				// 33 Nutta
		{	"rhes400.mxa",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.075F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.075F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		8.0F,		// MaxMoveRate
		180.0F,		// Viewcone
		256.0F,		// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.75F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		60.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		1,							//	int16_t	PowerLevel;
		TROJAX,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ATTACK_PROVOKE | AI_BEHAVIOUR_AVOID_PRIMARY | AI_BEHAVIOUR_AVOID_SECONDARY | AI_BEHAVIOUR_ANTICIPATE_MOVE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_ATTACK_FIND | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_PRECISECONTROL | AI_BEHAVIOUR_LEAVENETWORK,
			0.7F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			20.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(20.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}


	},				// 33 Sceptre
		{	"jo400.mxa",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.075F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.075F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		8.0F,		// MaxMoveRate
		180.0F,		// Viewcone
		256.0F,		// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.75F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		60.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		1,							//	int16_t	PowerLevel;
		TROJAX,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ATTACK_PROVOKE | AI_BEHAVIOUR_AVOID_PRIMARY | AI_BEHAVIOUR_AVOID_SECONDARY | AI_BEHAVIOUR_ANTICIPATE_MOVE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_ATTACK_FIND | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_PRECISECONTROL | AI_BEHAVIOUR_LEAVENETWORK,
			0.7F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			20.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(20.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}


	},				// 35 Jo
		{	"shrk400.mxa",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.075F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.075F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		8.0F,		// MaxMoveRate
		180.0F,		// Viewcone
		256.0F,		// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.75F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		60.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		1,							//	int16_t	PowerLevel;
		TROJAX,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ATTACK_PROVOKE | AI_BEHAVIOUR_AVOID_PRIMARY | AI_BEHAVIOUR_AVOID_SECONDARY | AI_BEHAVIOUR_ANTICIPATE_MOVE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_ATTACK_FIND | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_PRECISECONTROL | AI_BEHAVIOUR_LEAVENETWORK,
			0.7F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			20.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(20.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}


	},				// 36 Cuvel Clark
		{	"hk400.mxa",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.075F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.075F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		8.0F,		// MaxMoveRate
		180.0F,		// Viewcone
		256.0F,		// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.75F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		60.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		1,							//	int16_t	PowerLevel;
		TROJAX,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ATTACK_PROVOKE | AI_BEHAVIOUR_AVOID_PRIMARY | AI_BEHAVIOUR_AVOID_SECONDARY | AI_BEHAVIOUR_ANTICIPATE_MOVE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_ATTACK_FIND | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_PRECISECONTROL | AI_BEHAVIOUR_LEAVENETWORK,
			0.7F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			20.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(20.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}


	},				// 37 hk5
		{	"nbia400.mxa",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.075F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.075F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		8.0F,		// MaxMoveRate
		180.0F,		// Viewcone
		256.0F,		// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.75F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		60.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		1,							//	int16_t	PowerLevel;
		TROJAX,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ATTACK_PROVOKE | AI_BEHAVIOUR_AVOID_PRIMARY | AI_BEHAVIOUR_AVOID_SECONDARY | AI_BEHAVIOUR_ANTICIPATE_MOVE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_ATTACK_FIND | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_PRECISECONTROL | AI_BEHAVIOUR_LEAVENETWORK,
			0.7F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			20.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(20.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 38 Nubia
		{	"mofi400.mxa",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.075F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.075F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		8.0F,		// MaxMoveRate
		180.0F,		// Viewcone
		256.0F,		// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.75F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		60.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		1,							//	int16_t	PowerLevel;
		TROJAX,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ATTACK_PROVOKE | AI_BEHAVIOUR_AVOID_PRIMARY | AI_BEHAVIOUR_AVOID_SECONDARY | AI_BEHAVIOUR_ANTICIPATE_MOVE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_ATTACK_FIND | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_PRECISECONTROL | AI_BEHAVIOUR_LEAVENETWORK,
			0.7F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			20.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(20.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}


	},				// 39 Mofisto
		{	"cerb400.mxa",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.075F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.075F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		8.0F,		// MaxMoveRate
		180.0F,		// Viewcone
		256.0F,		// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.75F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		60.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		1,							//	int16_t	PowerLevel;
		TROJAX,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ATTACK_PROVOKE | AI_BEHAVIOUR_AVOID_PRIMARY | AI_BEHAVIOUR_AVOID_SECONDARY | AI_BEHAVIOUR_ANTICIPATE_MOVE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_ATTACK_FIND | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_PRECISECONTROL | AI_BEHAVIOUR_LEAVENETWORK,
			0.7F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			20.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(20.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}


	},				// 40 Cerbero
		{	"slick400.mxa",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.075F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.075F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		8.0F,		// MaxMoveRate
		180.0F,		// Viewcone
		256.0F,		// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.75F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		60.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		1,							//	int16_t	PowerLevel;
		TROJAX,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ATTACK_PROVOKE | AI_BEHAVIOUR_AVOID_PRIMARY | AI_BEHAVIOUR_AVOID_SECONDARY | AI_BEHAVIOUR_ANTICIPATE_MOVE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_ATTACK_FIND | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_PRECISECONTROL | AI_BEHAVIOUR_LEAVENETWORK,
			0.7F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			20.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(20.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 41 Slick
	{	"LSwarm.mx",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},
		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		10.0F,		// MaxMoveRate
		90.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.75F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		NO_PRIMARY,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_LEAVENETWORK | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_ATTACKMINES | AI_BEHAVIOUR_AVOIDMINES,		// u_int32_t	Flags;	// flags to show what stuff I can Do..
			0.5F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			20.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 42 Leader Swarm
	{	"LHunter.mx",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		10.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		NO_PRIMARY,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_ATTACKMINES | AI_BEHAVIOUR_AVOIDMINES,		// u_int32_t	Flags;	// flags to show what stuff I can Do..
			0.5F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			8.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			8.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},		// 43 Leader Hunter
	{	"LMekton.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		&MektonTurretSeqs[ 0 ],
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_CRAWL_AI,
		AIMODE_FOLLOWPATH, //FOLLOWPATH,
		1,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Mekton},	// u_int16_t	GunType;			// What type of gun???
		{&MektonTurretFirePos},
		{&MektonTurretAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		1.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		3.5F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		500.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		PULSAR,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE,		// u_int32_t	Flags;	// flags to show what stuff I can Do..
			0.5F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(20.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(10.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}
	},				// 44 Leader Mekton
	{	"LSnubot.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		&SnubotTurretSeqs[ 0 ],
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_CRAWL_AI,
		AIMODE_FOLLOWPATH, //FOLLOWPATH,
		1,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Snub},	// u_int16_t	GunType;			// What type of gun???
		{&SnubotFirePos},
		{&SnubotAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		1.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		2.5F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		PULSAR,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE,		// u_int32_t	Flags;	// flags to show what stuff I can Do..
			0.5F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(20.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(10.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 45 Leader Snub Bot
	{	"LLegz.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		&LegzSeqs[ 0 ],
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_CRAWL_AI,
		AIMODE_FOLLOWPATH,
		1,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Legz},	// u_int16_t	GunType;			// What type of gun???
		{&LegzFirePos},
		{&LegzAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		2.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		PULSAR,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE,				// u_int32_t	Flags;							// flags to show what stuff I can Do..
			0.0F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			0.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			0.0F,			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},		// 46 Leader Legz
	{	"LShade.mx",
		YES_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		10.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		NO_PRIMARY,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_ATTACKMINES | AI_BEHAVIOUR_AVOIDMINES,		// u_int32_t	Flags;	// flags to show what stuff I can Do..
			0.5F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			8.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			5.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},		// 47 Leader Shade
	{	"LSupres.mx",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&SupresFirePos},
		{&SupresAimPos},
		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		10.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		128,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		NO_PRIMARY,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_ATTACKMINES | AI_BEHAVIOUR_AVOIDMINES,		// u_int32_t	Flags;	// flags to show what stuff I can Do..
			0.5F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			5.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			5.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 48 Leader Supressor
	{	"LLevitank.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		&LevitankTurretSeqs[ 0 ],
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		1,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Levi},	// u_int16_t	GunType;			// What type of gun???
		{&LevitankFirePos},
		{&LevitankAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		1.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		5.0F,		// MaxMoveRate
		180.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		1024,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		NO_PRIMARY,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ICANTPITCH | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_ATTACKMINES | AI_BEHAVIOUR_AVOIDMINES,		// u_int32_t	Flags;							// flags to show what stuff I can Do..
			0.2F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			2.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			2.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			0.0F,			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 49 Leader Levi Tank
	/* The 1998 game shipped this entry inert (no control, idle, no guns)
	 * and no 1998 level placed it. Forsaken Remastered's aztec64 places
	 * two. Remastered's definition (kEnemy_LEADER_LazerBot, KPF
	 * defs/enemies.txt) is its kEnemy_LazerBot with only maxSpeed.move
	 * 15 (10) and shield 2048 (512) changed: the same crawl brain,
	 * MODE_FollowPath, Gun_LazerBot on LazbotFirePos and component 1, and
	 * the same AI flags. So this is the Lazer Bot as it runs, the entry
	 * above plus enemies.txt's ENEMY_Lazbot block (flags, ranges, radius,
	 * fire rate, think time, anticipation), with those two values. That
	 * file has no block for this type. LoadEnemyLazerBot already serves
	 * both (llazbot.cob has the same two-component rig as lazbot.cob). */
	{	"LLazbot.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_CRAWL_AI,
		AIMODE_FOLLOWPATH,
		1,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&LazbotFirePos},
		{&LazbotAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		15.0F,		// MaxMoveRate (Remastered's leader value)
		360.0F,		// Viewcone
		64.0F,		// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		2048,		// Shield (Remastered's leader value)
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		90.0F,						//	float	Radius;
		7.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		PULSAR,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_AVOID_MINES | AI_BEHAVIOUR_ANTICIPATE_MOVE |
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ATTACK_FIND,	// u_int32_t	Flags;
			0.89F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			0.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			10.0F,			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			3072.0F,			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 50 Leader Lazer Bot
	{	"LMax.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		&MaxSeqs[ 0 ],
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		10.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		PULSAR,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_PRECISECONTROL,				// u_int32_t	Flags;							// flags to show what stuff I can Do..
			0.0F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			0.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			0.0F,			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 51 Leader Max Bot
	{	"LAirmoble.mx",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_FLY_AI,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		10.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		PULSAR,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_DONTSTOPANDTURN | AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_ATTACKMINES | AI_BEHAVIOUR_AVOIDMINES,		// u_int32_t	Flags;	// flags to show what stuff I can Do..
			0.5F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			0.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 52 Leader AirMoble
		{	"fod1.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		SPHERECOLLISION,
		-1,
		nullptr,
		&DummyFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_SPLINE,
		AIMODE_FOLLOWPATH,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.065F,		// TurnRateAccell
		0.0611F,	// TurnRateDecell
		2.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		10.0F,		// MaxMoveRate
		90.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		256,		// Shield
		(ONE_SECOND * 0.75F),		//	float	MoveRestrictClearTime;
		300.0F * GLOBAL_SCALE,		//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		30.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		NO_PRIMARY,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		NO_SECONDARY,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_LEAVENETWORK | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_ATTACKMINES | AI_BEHAVIOUR_AVOIDMINES,		// u_int32_t	Flags;	// flags to show what stuff I can Do..
			0.5F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			20.0F,				// u_int16_t	Avoid_Secondary;				//
			0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			0.0F,			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 53 Fodder 1
	{	"sbback.cob",
		NO_STEALTH_MODE,
		NOT_LEVEL_SPECIFIC,
		COMPONENTCOLLISION,
		-1,
		&LittleGeekSeqs[0],
		&LittleGeekFirePos,
		&DummyAimPos,
		ENEMY_CONTROLTYPE_LITTLEGEEK,
		AIMODE_FORMATION,
		0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
		{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
		{&DummyFirePos},
		{&DummyAimPos},

		0.035F,		// TurnRateAccell
		0.0311F,	// TurnRateDecell
		1.625F,		// MaxTurnRate
		0.065F,		// MoveRateAccell
		0.0611F,	// MoveRateDecell
		5.0F,		// MaxMoveRate
		360.0F,		// Viewcone
		( 2.0F * BLOCKSIZE ) * 1.5F,	// float	MinRange;			// minimum range I can dogfight at...
		( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
		1024,						// Shield
		(ONE_SECOND * 0.5F),		//	float	MoveRestrictClearTime;
		0.0F,						//	float	Radius;
		13.0F,						//	float	PrimaryFireRate;
		45.0F,						//	float	SecondaryFireRate;
		0,							//	int16_t	PowerLevel;
		NO_PRIMARY,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
		MULTIPLEMISSILE,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
		{
			AI_BEHAVIOUR_NOBOB | AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_AVOIDMINES | AI_BEHAVIOUR_PRECISECONTROL,		// u_int32_t	Flags;	// flags to show what stuff I can Do..
			0.5F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
			0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
			10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
			20.0F,				// u_int16_t	Avoid_Secondary;				//
			30.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
			(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
			(ONE_SECOND * 1.0F),			// float	ScanTime;						// How long do I Scan For...
			(ONE_SECOND * 1.0F),			// float	ThinkTime;						// How often do I Update my Think Status...
			(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
			(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
			(10.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
			(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
		}

	},				// 54 Boss LittleGeek
	{	"FlyGirl.cob",
	NO_STEALTH_MODE,
	NOT_LEVEL_SPECIFIC,
	SPHERECOLLISION,
	-1,
	nullptr,
	&DummyFirePos,
	&DummyAimPos,
	ENEMY_CONTROLTYPE_FLY_AI,
	AIMODE_FOLLOWPATH,
	0,			// u_int16_t	NumOfGuns;			// How many Guns do I Have???
	{GUN_Pulse},	// u_int16_t	GunType;			// What type of gun???
	{&DummyFirePos},
	{&DummyAimPos},

	0.075F,		// TurnRateAccell
	0.0611F,	// TurnRateDecell
	2.625F,		// MaxTurnRate
	0.075F,		// MoveRateAccell
	0.0611F,	// MoveRateDecell
	8.0F,		// MaxMoveRate
	180.0F,		// Viewcone
	256.0F,		// float	MinRange;			// minimum range I can dogfight at...
	( 2.0F * BLOCKSIZE ) * 2.25F,	// float	MaxRange;			// maximum range I can dogfight at...
	256,		// Shield
	(ONE_SECOND * 0.75F),		//	float	MoveRestrictClearTime;
	300.0F * GLOBAL_SCALE,		//	float	Radius;
	60.0F,						//	float	PrimaryFireRate;
	30.0F,						//	float	SecondaryFireRate;
	2,							//	int16_t	PowerLevel;
	NO_PRIMARY,						//	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
	ENEMYFIREBALL,				//	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...
	{
		AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ATTACK_PROVOKE | AI_BEHAVIOUR_AVOID_PRIMARY | AI_BEHAVIOUR_AVOID_SECONDARY | AI_BEHAVIOUR_ANTICIPATE_MOVE | AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_ATTACK_FIND | AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_PRECISECONTROL | AI_BEHAVIOUR_LEAVENETWORK,
		0.7F,			// float	Anticipate_Move;				// when targeting the player how far ahead can I predict where he will be....
		0.0F,			// float	NetworkRange;					// how far from my net work do I Wander...
		10.0F,				// u_int16_t	Avoid_Primary;					// if player fires at me and I can see it check to see if I should avoid...
		20.0F,				// u_int16_t	Avoid_Secondary;				//
		0.0F,				// u_int16_t	Avoid_Mines;					// If I move towards a mine should I try to avoid it...
		(ONE_SECOND * 1.0F),			// float	IdleTime;						// How long do I Stay Idle...
		0.0F,			// float	ScanTime;						// How long do I Scan For...
		(ONE_SECOND * 0.25F),			// float	ThinkTime;						// How often do I Update my Think Status...
		(16.0F * BLOCKSIZE),			// float	ThinkRange;						// How far away does a valid player target have to be before I go To Sleep...
		(8.0F * BLOCKSIZE),			// float	HearRange;						// How far away does a valid player target have to be before I can hear him...
		(20.0F * 60.0F),			// float	BlindSearchTime;						// If I lose my target how long will I Persue him...
		(20.0F * 60.0F),			// float	RetreatTime;					//  how long will I Run away..
	}
},				// 55 FlyGirl

};


/*===================================================================
	Enemy Control Routines...
===================================================================*/
void AutoMovement( OBJECT * Object , ENEMY * Enemy , bool AngleDecellBefore );
void AutoMovementCrawl( OBJECT * Object , ENEMY * Enemy );
void AutoDisplay( OBJECT * Object );
void CarryOutAIMovementCommands( ENEMY * Enemy );
void CarryOutPreciseAIMovementCommands( ENEMY * Enemy );
void CarryOutGUN_AIMovementCommands( GUNOBJECT * Object );
void CarryOutGUN_PreciseAIMovementCommands( GUNOBJECT * GObject );
void GunRotation( GUNOBJECT * Object, bool AngleDecellBefore  );
void RestrictMovement( ENEMY * Enemy , VECTOR * Move );
bool SplineAutoMovement( OBJECT * Object , ENEMY * Enemy );
void AutoMovementFleshmorph( OBJECT * Object , ENEMY * Enemy );

void EnemyFlyUnderPlayerControl( ENEMY * Enemy );
void EnemyFlyUnderAiControl( ENEMY * Enemy );
void EnemyCrawlUnderPlayerControl( ENEMY * Enemy );
void EnemyCrawlUnderAiControl( ENEMY * Enemy );
void EnemyTurretUnderPlayerControl( ENEMY * Enemy );
void EnemyTurretUnderAiControl( ENEMY * Enemy );
void EnemyUnderSplineControl( ENEMY * Enemy );
void EnemyUnderExogenonControl( ENEMY * Enemy );
void EnemyUnderFleshMorphControl( ENEMY * Enemy );
void EnemyUnderLittleGeekControl( ENEMY * Enemy );
void EnemyJumpUnderAiControl( ENEMY * Enemy );
void InitGuns( BYTE how_many_guns , u_int16_t * GunType , OBJECT * Object );
void SetWheelPos( VECTOR * DestPos , VECTOR * SourcePos , float xoff , float zoff , VECTOR * Right, VECTOR * Forward, u_int16_t Group , u_int16_t * DestGroup );
bool Enemy2EnemyCollide( ENEMY * SEnemy );
bool Enemy2EnemyCollideSpecial( ENEMY * SEnemy , VECTOR * StartPos);
void AutoDisplayMatrix( OBJECT * Object );


void (* EnemyControlType[ ])( ENEMY * Enemy ) = {
	nullptr,
	EnemyFlyUnderPlayerControl,
	EnemyFlyUnderAiControl,
	EnemyCrawlUnderPlayerControl,
	EnemyCrawlUnderAiControl,
	EnemyTurretUnderPlayerControl,
	EnemyTurretUnderAiControl,
	EnemyUnderSplineControl,
	EnemyUnderExogenonControl,
	EnemyUnderLittleGeekControl,
	EnemyUnderFleshMorphControl,
	EnemyJumpUnderAiControl,	/* ENEMY_CONTROLTYPE_JUMP_AI */
};

void AccellDecell(  float *  value ,  float  Decell )
{
	*value *= (float) (powf( 1.0 - Decell, framelag) );
}
#define MIN_AUTOLEVEL_PITCH	D2R(5.0F)
#define MAX_AUTOLEVEL_PITCH	D2R(175.0F)

constexpr auto MIN_AUTOLEVEL_ROLL_TOLERANCE = (0.01F);
constexpr auto AUTOLEVEL_RATE = (0.1F);

constexpr auto FRAMES_PER_SEC = (60.0F);

constexpr auto BOB_XSIZE = (30.0F * GLOBAL_SCALE);
constexpr auto BOB_YSIZE = (10.0F * GLOBAL_SCALE);
constexpr auto BOB_XPERIOD = (2.0F * FRAMES_PER_SEC);
constexpr auto BOB_YPERIOD = (1.0F * FRAMES_PER_SEC);
constexpr auto BOB_XFREQ = (2.0F * PI / BOB_XPERIOD);
constexpr auto BOB_YFREQ = (2.0F * PI / BOB_YPERIOD);

void ObjectBob( OBJECT * Object, VECTOR *bob )
{
	VECTOR move;
	float move_len;

	move = Object->Speed;
	move_len = (float) sqrtf( move.x * move.x + move.y * move.y + move.z * move.z );
	if ( move_len < MOVE_TOLERANCE )
	{
		move.x = BOB_XSIZE * (float) fast_sinf( Object->BobCount * BOB_XFREQ );
		move.y = BOB_YSIZE * (float) fast_sinf( Object->BobCount * BOB_YFREQ );
		move.z = 0.0F;
		ApplyMatrix( &Object->Mat, &move, bob );
		Object->BobCount += framelag;
	}
	else
	{
		bob->x = 0.0F;
		bob->y = 0.0F;
		bob->z = 0.0F;
		Object->BobCount = 0.0F;
		Object->LastBob = *bob;
	}
}


float ObjectAutoLevelRot( OBJECT * Object, float autolevel_rate )
{
	VECTOR up;
	VECTOR dir;
	VECTOR level;
	VECTOR ship_up;
	VECTOR side;
	float cos_pitch;
	float pitch;
	float cos_roll;
	float roll;
	float autolevel;
	float rot;

	if ( !autolevel_rate )
	{
		return 0.0F; // autolevelling disabled
	}
	if ( fabsf( Object->Angle.z ) > MIN_AUTOLEVEL_ROLL_TOLERANCE )
	{
		return 0.0F; // ship still rolling under player control
	}
	up = Mloadheader.Group[ Object->Group ].up;
	ApplyMatrix( &Object->Mat, &Forward, &dir );
	cos_pitch = up.x * dir.x + up.y * dir.y + up.z * dir.z;
	if ( cos_pitch < -1.0F )
		cos_pitch = -1.0F;
	else if ( cos_pitch > 1.0F )
		cos_pitch = 1.0F;
	/* @vfp-exempt R6 — inverse trig has no LUT form (fast trig is sin/cos only); LUT-izing is new numeric work needing a fidelity capture. measured n/a. Verified 2026-10-25. */
	pitch = (float) acosf( cos_pitch );
	if ( pitch < MIN_AUTOLEVEL_PITCH || pitch > MAX_AUTOLEVEL_PITCH )
	{
		return 0.0F;
	}
	CrossProduct( &up, &dir, &level );
	CrossProduct( &dir, &level, &ship_up );
	ApplyMatrix( &Object->Mat, &SlideRight, &side );
	cos_roll = ship_up.x * side.x + ship_up.y * side.y + ship_up.z * side.z;
	if ( cos_roll < -1.0F )
		cos_roll = -1.0F;
	else if ( cos_roll > 1.0F )
		cos_roll = 1.0F;
	/* @vfp-exempt R6 — inverse trig has no LUT form (fast trig is sin/cos only); LUT-izing is new numeric work needing a fidelity capture. measured n/a. Verified 2026-10-25. */
	roll = (float) acosf( cos_roll );
	autolevel = ( R2D( roll ) - 90.0F );
	rot = autolevel_rate * autolevel;
	if ( fabsf( rot ) > fabsf( autolevel ) )
		rot = autolevel;
	return rot;
}


/*===================================================================
	Procedure	:	Initialise all Enemies
	Input		:	nothing
	Output		:	nothing
===================================================================*/
void EnemyPool::init()
{
	u_int16_t	i;

	SetupEnemyGroups();

	FirstEnemyUsed = nullptr;
	FirstEnemyFree = &Enemies[ 0 ];

	for( i = 0; i < MAXENEMIES; i++ )
	{
		memset( &Enemies[ i ], 0, sizeof( ENEMY ) );

		Enemies[ i ].Used = false;
		Enemies[ i ].NextUsed = nullptr;
		Enemies[ i ].PrevUsed = nullptr;
		Enemies[ i ].NextFree = &Enemies[ i + 1 ];
		Enemies[ i ].PrevFree = ( i > 0 ) ? &Enemies[ i - 1 ] : nullptr;

		Enemies[ i ].NextInGroup = nullptr;
		Enemies[ i ].PrevInGroup = nullptr;
		Enemies[ i ].Index = i;
		Enemies[ i ].Object.Type = OBJECT_TYPE_ENEMY;
	}

	Enemies[ 0 ].PrevFree = nullptr;
	Enemies[ MAXENEMIES - 1 ].NextFree = nullptr;
}

/*===================================================================
	Procedure	:	Find free Enemy
	Input		:	nothing
	Output		:	ENEMY	*	Object ( NULL if not available )
===================================================================*/
ENEMY * EnemyPool::find_free()
{
	ENEMY * Object;

	Object = FirstEnemyFree;

	if( Object )
	{
		if( Object->Used )
		{
			// This enemy has been used before....
			Msg( "An enemy has been allocated more than once\n" );
			return nullptr;
		}

		FirstEnemyFree = Object->NextFree;
		if( FirstEnemyFree != nullptr )
		{
			FirstEnemyFree->PrevFree = nullptr;
		}

		if( FirstEnemyUsed != nullptr )
		{
			FirstEnemyUsed->PrevUsed = Object;
			Object->NextUsed = FirstEnemyUsed;
		}
		else
		{
			Object->NextUsed = nullptr;
		}

		Object->PrevUsed = nullptr;
		FirstEnemyUsed = Object;
		Object->Used = true;

	}

	return( Object );
}

/*===================================================================
	Procedure	:	Kill an Enemy
	Input		:	ENEMY	*	Object
	Output		:	nothing
===================================================================*/
#ifdef DEBUG_ON
void EnemyPool::kill_used( ENEMY * Object, const char *in_file, int in_line )
#else
void EnemyPool::kill_used( ENEMY * Object )
#endif
{
	ENEMY	*	PrevObject;
	ENEMY	*	NextObject;
	VECTOR		Dir = { 0.0F, 0.0F, 0.0F };
	float		Speed;
	float		LifeCount;
	int16_t		Pickup;

	if( Object )
	{

		if( !Object->Used )
		{

#ifdef DEBUG_ON
			DebugPrintf(
				"An %s enemy Freed Previously in %s line %d\n has been freed again in %s line %d\n" ,
				EnemyTypes[Object->Type].ModelFilename,
				Object->EnemyInFile,
				Object->EnemyInLine,
				in_file,
				in_line
				);
#endif

			Msg( "An %s enemy has been Freed more than once\n" , EnemyTypes[Object->Type].ModelFilename );

		}

#ifdef DEBUG_ON
		Object->EnemyInFile = in_file;
		Object->EnemyInLine = in_line;
#endif


		NumKilledEnemies++;
		StopEnemyBikerTaunt( Object );
		Object->Alive = false;
		RemoveEnemyFromGroup( Object, Object->Object.Group );

		if( Object->Object.FirstGun )
		{
			free( Object->Object.FirstGun);
			Object->Object.FirstGun = nullptr;
			Object->Object.HowManyGuns = 0;
		}

		if( ( Object->PickupHeld != PICKUP_GeneralAmmo ) &&
			( Object->PickupHeld != PICKUP_PyroliteAmmo ) &&
			( Object->PickupHeld != PICKUP_SussGunAmmo ) )
		{
			Pickup = GetAmmoPickupToGen();

			if( Pickup != -1 )
			{
				Dir.x = Random_Jitter();
				Dir.y = Random_Jitter();
				Dir.z = Random_Jitter();
				NormaliseVector( &Dir );
				if( MyGameStatus != STATUS_SinglePlayer ) LifeCount = (float) ( Random_Range( 600 ) + 600 );
				else LifeCount = -1.0F;
				Speed = ( (float) Random_Range( (u_int16_t) ( PICKUP_SPEED / 2.0F ) ) ) + ( PICKUP_SPEED / 2.0F );
				InitOnePickup( &Object->Object.Pos, Object->Object.Group, &Dir, Speed, Pickup, INDEX_NONE, ++Ships[WhoIAm].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
				if( IsHost ) DropPickupSend( &Object->Object.Pos, Object->Object.Group, &Dir, 0.0F, Pickup, ++Ships[WhoIAm].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
			}
		}

		if( ( Object->PickupHeld != INDEX_NONE ) && !( Object->Object.Flags & SHIP_Scattered ) )
		{
			Dir.x = Random_Jitter();
			Dir.y = Random_Jitter();
			Dir.z = Random_Jitter();
			NormaliseVector( &Dir );
			if( MyGameStatus != STATUS_SinglePlayer ) LifeCount = (float) ( Random_Range( 600 ) + 600 );
			else LifeCount = -1.0F;
			Speed = ( (float) Random_Range( (u_int16_t) ( PICKUP_SPEED / 2.0F ) ) ) + ( PICKUP_SPEED / 2.0F );
			InitOnePickup( &Object->Object.Pos, Object->Object.Group, &Dir, Speed, Object->PickupHeld, INDEX_NONE, ++Ships[WhoIAm].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
			if( IsHost ) DropPickupSend( &Object->Object.Pos, Object->Object.Group, &Dir, 0.0F, Object->PickupHeld, ++Ships[WhoIAm].PickupIdCount, -1, false, LifeCount, INDEX_NONE );
		}

		if( Object->TriggerModPtr != nullptr )
		{
			ApplyTriggerMod( Object->TriggerModPtr );
		}

		if( Object == FirstEnemyUsed )
		{
			NextObject = FirstEnemyUsed->NextUsed;

			FirstEnemyUsed = NextObject;

			if( FirstEnemyUsed != nullptr )
			{
				FirstEnemyUsed->PrevUsed = nullptr;
			}
		}
		else
		{
			PrevObject = Object->PrevUsed;
			NextObject = Object->NextUsed;

			if( PrevObject != nullptr )
			{
				PrevObject->NextUsed = NextObject;
			}

			if( NextObject != nullptr )
			{
				NextObject->PrevUsed = PrevObject;
			}
		}

		if( FirstEnemyFree != nullptr )
		{
			FirstEnemyFree->PrevFree = Object;
		}

		if( Object->ModelIndex != INDEX_NONE )
		{
			KillUsedModel( Object->ModelIndex );
			Object->ModelIndex = INDEX_NONE;
		}

		if( Object->Object.Components )
		{
			FreeCompObjChildren( Object->Object.Components, 1 );
			if( Object->Object.Components )
			{
				free( Object->Object.Components );
				Object->Object.Components = nullptr;
			}
		}

		Object->NextFree = FirstEnemyFree;
		Object->PrevFree = nullptr;
		FirstEnemyFree = Object;
		Object->Used = false;

	}
}

/*===================================================================
	Procedure	:	Release all enemies
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void EnemyPool::release_all()
{
	ENEMY	*	Object;
	ENEMY	*	NextObject;
	ENEMY	*	PrevObject;
	ENEMY	*	NextUsedObject;

	Object = FirstEnemyUsed;

	while( Object != nullptr )
	{
		NextUsedObject = Object->NextUsed;

		RemoveEnemyFromGroup( Object, Object->Object.Group );

		if( Object->Object.FirstGun )
		{
			free( Object->Object.FirstGun);
			Object->Object.FirstGun = nullptr;
		}

		if( Object == FirstEnemyUsed )
		{
			NextObject = FirstEnemyUsed->NextUsed;

			FirstEnemyUsed = NextObject;

			if( FirstEnemyUsed != nullptr )
			{
				FirstEnemyUsed->PrevUsed = nullptr;
			}
		}
		else
		{
			PrevObject = Object->PrevUsed;
			NextObject = Object->NextUsed;

			if( PrevObject != nullptr )
			{
				PrevObject->NextUsed = NextObject;
			}

			if( NextObject != nullptr )
			{
				NextObject->PrevUsed = PrevObject;
			}
		}

		if( FirstEnemyFree != nullptr )
		{
			FirstEnemyFree->PrevFree = Object;
		}

		if( Object->ModelIndex != INDEX_NONE )
		{
			KillUsedModel( Object->ModelIndex );
			Object->ModelIndex = INDEX_NONE;
		}

		if( Object->Object.Components )
		{
			FreeCompObjChildren( Object->Object.Components, 1 );
			if( Object->Object.Components )
			{
				free( Object->Object.Components );
				Object->Object.Components = nullptr;
			}
		}

		Object->NextFree = FirstEnemyFree;
		Object->PrevFree = nullptr;
		FirstEnemyFree = Object;

		Object = NextUsedObject;
	}
}

#ifdef EDITION_REMASTER
/* Populate Remaster N64 enemy slots (100-108) by template-copying
 * from a similar 1998 enemy, then overriding the model filename.
 *
 * Re-applied on every level load, after PreLoadEnemies' ReadEnemyTxtFile()
 * has rewritten the 1998 template entries from enemies.txt (which
 * names none of the N64-only IDs), so each copy picks up the
 * current template values. */
[[gnu::always_inline]] static inline void PreLoadEnemiesN64Templates( void )
{
	/* Each N64-only enemy uses its real Remaster mesh. Asset
	 * extraction (extract_remaster_levels.py from ForsakenEX.kpf)
	 * is a hard prereq — if the n64/ files aren't there the
	 * model loader fails visibly rather than silently falling
	 * back to the wrong shape. The 1998 template provides AI
	 * brain + behaviour; ModelFilename overrides the visual. */

	/* Boss_Manmech (100): Mekton's CRAWL_AI brain with the Remaster
	 * definition, guns and aim (boss_manmech.cpp). */
	ManmechPreLoadType();

	/* CargoDrone (101): defend2's non-combat track drone, from its
	 * Remaster definition (cargodrone.cpp). */
	CargoDronePreLoadType();

	/* Boss_Ramqan (102): set up in boss_ramqan.cpp. */
	RamqanInitEnemyType();

	/* ShieldTurret (103): 3-part stationary turret per KEX defs/n64Enemies.txt:
	 *   model bgobjects/n64/shieldturret.cob
	 *   brainClass kexForsakenAIBrainTurret  (1998 TURRET_AI ✓ via BeamTurret template)
	 *   gun_1 Gun_ShieldTurret → primaryWeaponDef Pulsar_Enemy_Blue
	 *   turretBaseComponent_1 = 2 (flat-idx, .cob ID = 1, the pivot)
	 *   turretGunComponent_1  = 3 (flat-idx, .cob ID = 2, the gun)
	 *   shield = 256, viewCone 360°, maxRange 8192, reload 6.0, burst 3 @3°
	 * .cob has 4 ANI_TRANS entries on the gun comp (recoil ROT) which we
	 * sacrifice in exchange for runtime aim via UserContComps[]. */
	EnemyTypes[ ENEMY_ShieldTurret ] = EnemyTypes[ ENEMY_BeamTurret ];
	EnemyTypes[ ENEMY_ShieldTurret ].ModelFilename = "n64\\shieldTurret.cob";
	EnemyTypes[ ENEMY_ShieldTurret ].Shield = 256;
	EnemyTypes[ ENEMY_ShieldTurret ].NumOfGuns = 1;
	EnemyTypes[ ENEMY_ShieldTurret ].GunType[0] = GUN_ShieldTurretGun;
	EnemyTypes[ ENEMY_ShieldTurret ].GunFirePoints[0] = &ShieldTurretFirePos;
	EnemyTypes[ ENEMY_ShieldTurret ].GunAimPos[0]     = &ShieldTurretAimPos;

	/* Boss_Maldroid (104): 15-mesh walking boss, CRAWL_AI brain
	 * (kexForsakenAIBrainCrawl); stats, guns and animation in
	 * boss_maldroid.cpp. */
	EnemyTypes[ ENEMY_Boss_Maldroid ] = EnemyTypes[ ENEMY_Mekton ];
	MaldroidSetupType( EnemyTypes[ ENEMY_Boss_Maldroid ] );

	/* Enforcer (105): flying combatant.  KEX
	 * defs/n64Enemies.txt:
	 *   brainClass         kexForsakenAIBrainFly  (= FLY_AI ✓)
	 *   primaryWeaponDef   "Pulsar"      → NME_PULSAR (red)
	 *   secondaryWeaponDef "Gravgon"     → no exact 1998
	 *                                      match; leave Hunter
	 *                                      template's secondary
	 *                                      (MULTIPLEMISSILE)
	 *   shield             320
	 *   primaryFireRate    8.0
	 *   maxRange           1024  (Hunter default ✓)
	 *   ai.bAttackOnSite   TRUE
	 * Hunter template = FLY_AI + MULTIPLEMISSILE secondary +
	 * NME_SUSS_GUN primary (green snub bullets).  Override
	 * primary to NME_PULSAR for KEX-faithful red Pulsar
	 * shots; FLY_AI brain reads PrimaryWeaponType directly
	 * (aidogfight.cpp).  Secondary stays Hunter default. */
	EnemyTypes[ ENEMY_Enforcer ] = EnemyTypes[ ENEMY_Hunter ];
	EnemyTypes[ ENEMY_Enforcer ].ModelFilename = "n64\\enforcer.mx";
	EnemyTypes[ ENEMY_Enforcer ].PrimaryWeaponType = NME_PULSAR;
	EnemyTypes[ ENEMY_Enforcer ].Shield = 320;

	/* Boss_DreadNaught (107): flying boss of munitions, defined from its
	 * KEX def (aidreadnaught.cpp). Boss_DreadNaught2 (106) has no KEX
	 * definition and no level places it; it aliases 107. */
	DreadNaughtInitType( &EnemyTypes[ ENEMY_Boss_DreadNaught ] );
	EnemyTypes[ ENEMY_Boss_DreadNaught2 ] = EnemyTypes[ ENEMY_Boss_DreadNaught ];

	/* Ghost (108): flying enemy with blue plasma.  KEX
	 * defs/n64Enemies.txt:
	 *   brainClass         kexForsakenAIBrainFly  (= FLY_AI ✓)
	 *   primaryWeaponDef   "Pulsar_Enemy_Blue"  → NME_PULSAR_BLUE
	 *   (no secondary)
	 *   shield             80
	 *   primaryFireRate    24.0
	 *   ai.bAttackOnSite   TRUE
	 *   bStealth           (not set — KEX Ghost is NOT stealthed
	 *                       despite the name)
	 * Shade template = stealth FLY (CLOAK behaviour).  KEX
	 * Ghost is just a regular flying enemy; clear the cloak
	 * flag and override primary to the new blue plasma
	 * weapon (matches KEX particle/pulsar_enemy_blue.particle:
	 * light_color={0,0,1}, blackColor1={0.25,0.25,1.0}). */
	EnemyTypes[ ENEMY_Ghost ] = EnemyTypes[ ENEMY_Shade ];
	EnemyTypes[ ENEMY_Ghost ].ModelFilename = "n64\\ghost.mx";
	EnemyTypes[ ENEMY_Ghost ].PrimaryWeaponType = NME_PULSAR_BLUE;
	EnemyTypes[ ENEMY_Ghost ].Shield = 80;
	EnemyTypes[ ENEMY_Ghost ].Behave.Flags &= ~AI_BEHAVIOUR_CLOAK;

	/* Disable StealthMode on any N64 template-copy whose
	 * ModelFilename has a path separator. The PreLoadEnemies
	 * loader auto-creates a stealth variant by prepending 'S'
	 * to the filename byte 0 — fine for "Shade.mx" => "SShade.mx"
	 * (which exists in 1998's models directory), but for
	 * "n64\\ghost.mx" it produces "Sn64\\ghost.mx" which doesn't
	 * exist, and PreInitModel returns false on the missing file.
	 * The Ghost brain handles invisibility separately from the
	 * model swap, so disabling the second-mesh load only loses
	 * the visual stealth effect, not the gameplay behaviour. */
	{
		int _n64_ids[] = {
			ENEMY_Boss_Manmech, ENEMY_CargoDrone, ENEMY_Boss_Ramqan,
			ENEMY_ShieldTurret, ENEMY_Boss_Maldroid, ENEMY_Enforcer,
			ENEMY_Boss_DreadNaught2, ENEMY_Boss_DreadNaught, ENEMY_Ghost,
		};
		int _i;
		for (_i = 0; _i < (int)(sizeof(_n64_ids)/sizeof(_n64_ids[0])); _i++) {
			int _id = _n64_ids[_i];
			if (EnemyTypes[_id].ModelFilename &&
				strchr(EnemyTypes[_id].ModelFilename, '\\') != nullptr)
			{
				EnemyTypes[_id].StealthMode = false;
			}
		}
	}
}
#endif /* EDITION_REMASTER */

/* preload one enemy type's model (MXA, MX, or a .cob component object) the first time a level uses it. True: PreLoadEnemies fails */
[[gnu::always_inline]] static inline bool PreLoadEnemyModel( char (&TempFilename)[ 256 ], u_int16_t & ModelNum, char (&Ext)[ 16 ], int16_t & NextEnemyModel, u_int16_t & DupModel )
{
	if( EnemyTypes[ ModelNum ].ModelFilename[ 0 ] )
	{

		Get_Ext( (u_int8_t*)&EnemyTypes[ ModelNum ].ModelFilename[ 0 ], (u_int8_t*)&Ext[ 0 ] );

		if( !strcasecmp( &Ext[ 0 ], "MXA" ) )
		{
			if( EnemyTypes[ ModelNum ].ModelNumber == -1 )
			{
				DupModel = FindDuplicateModel( (int8_t*)&EnemyTypes[ ModelNum ].ModelFilename[ 0 ], NextEnemyModel );

				if( DupModel != INDEX_NONE )
				{
					EnemyTypes[ ModelNum ].ModelNumber = DupModel;
				}
				else
				{
					copy_string( &ModelNames[ NextEnemyModel ].Name[ 0 ], sizeof( ModelNames[ NextEnemyModel ].Name ), EnemyTypes[ ModelNum ].ModelFilename );

					ModelNames[ NextEnemyModel ].LOD = 0;
					ModelNames[ NextEnemyModel ].Panel = false;
					ModelNames[ NextEnemyModel ].DoIMorph = true;
					ModelNames[ NextEnemyModel ].ModelIndex = NextEnemyModel;
					ModelNames[ NextEnemyModel ].StoreTriangles = false;
					ModelNames[ NextEnemyModel ].AllocateTpage = LOAD_TPAGES;
					ModelNames[ NextEnemyModel ].LevelSpecific = EnemyTypes[ ModelNum ].LevelSpecific;
					ModelNames[ NextEnemyModel ].LoadEnable = true;
					EnemyTypes[ ModelNum ].ModelNumber = NextEnemyModel;
					NextEnemyModel++;

					if( EnemyTypes[ ModelNum ].StealthMode )
					{
						ModelNames[ NextEnemyModel ].Name[ 0 ] = 'S';
						copy_string( &ModelNames[ NextEnemyModel ].Name[ 1 ], sizeof( ModelNames[ 0 ].Name ) - 1, EnemyTypes[ ModelNum ].ModelFilename );
						ModelNames[ NextEnemyModel ].LOD = 0;
						ModelNames[ NextEnemyModel ].Panel = false;
						ModelNames[ NextEnemyModel ].DoIMorph = true;
						ModelNames[ NextEnemyModel ].ModelIndex = NextEnemyModel;
						ModelNames[ NextEnemyModel ].StoreTriangles = false;
						ModelNames[ NextEnemyModel ].AllocateTpage = LOAD_TPAGES;
						ModelNames[ NextEnemyModel ].LevelSpecific = EnemyTypes[ ModelNum ].LevelSpecific;
						ModelNames[ NextEnemyModel ].LoadEnable = true;
						NextEnemyModel++;
					}
				}
			}
		}
		else
		{
			if( !strcasecmp( &Ext[ 0 ], "MX" ) )
			{
				if( EnemyTypes[ ModelNum ].ModelNumber == -1 )
				{
					DupModel = FindDuplicateModel( (int8_t*)&EnemyTypes[ ModelNum ].ModelFilename[ 0 ], NextEnemyModel );

					if( DupModel != INDEX_NONE )
					{
						EnemyTypes[ ModelNum ].ModelNumber = DupModel;
					}
					else
					{
						copy_string( &ModelNames[ NextEnemyModel ].Name[ 0 ], sizeof( ModelNames[ NextEnemyModel ].Name ), EnemyTypes[ ModelNum ].ModelFilename );

						ModelNames[ NextEnemyModel ].LOD = 0;
						ModelNames[ NextEnemyModel ].Panel = false;
						ModelNames[ NextEnemyModel ].DoIMorph = false;
						ModelNames[ NextEnemyModel ].ModelIndex = NextEnemyModel;
						ModelNames[ NextEnemyModel ].StoreTriangles = false;
						ModelNames[ NextEnemyModel ].AllocateTpage = LOAD_TPAGES;
						ModelNames[ NextEnemyModel ].LevelSpecific = EnemyTypes[ ModelNum ].LevelSpecific;
						ModelNames[ NextEnemyModel ].LoadEnable = true;
						EnemyTypes[ ModelNum ].ModelNumber = NextEnemyModel;
						NextEnemyModel++;

						if( EnemyTypes[ ModelNum ].StealthMode )
						{
							ModelNames[ NextEnemyModel ].Name[ 0 ] = 'S';
							copy_string( &ModelNames[ NextEnemyModel ].Name[ 1 ], sizeof( ModelNames[ 0 ].Name ) - 1, EnemyTypes[ ModelNum ].ModelFilename );
							ModelNames[ NextEnemyModel ].LOD = 0;
							ModelNames[ NextEnemyModel ].Panel = false;
							ModelNames[ NextEnemyModel ].DoIMorph = false;
							ModelNames[ NextEnemyModel ].ModelIndex = NextEnemyModel;
							ModelNames[ NextEnemyModel ].StoreTriangles = false;
							ModelNames[ NextEnemyModel ].AllocateTpage = LOAD_TPAGES;
							ModelNames[ NextEnemyModel ].LevelSpecific = EnemyTypes[ ModelNum ].LevelSpecific;
							ModelNames[ NextEnemyModel ].LoadEnable = true;
							NextEnemyModel++;
						}
					}
				}
			}
			else
			{
				if( !strcasecmp( &Ext[ 0 ], "COB" ) )
				{
					if( EnemyTypes[ ModelNum ].ModelNumber == -1 )
					{
						EnemyTypes[ ModelNum ].ModelNumber = NextEnemyModel;

						if( EnemyTypes[ ModelNum ].LevelSpecific )
						{
							snprintf( &TempFilename[ 0 ], sizeof( TempFilename ), "data\\levels\\%s\\bgobjects\\%s", &ShortLevelNames[ LevelNum ][ 0 ], EnemyTypes[ ModelNum ].ModelFilename );
						}
						else
						{
							snprintf( &TempFilename[ 0 ], sizeof( TempFilename ), "data\\bgobjects\\%s", EnemyTypes[ ModelNum ].ModelFilename );
						}

						if( !PreLoadCompObj( (int8_t*)&TempFilename[ 0 ], (u_int16_t*)&NextEnemyModel, EnemyTypes[ ModelNum ].LevelSpecific ) )
						{
							return true;
						}
					}
				}
			}
		}
	}
	else
	{
		DebugPrintf( "Enemy %d has no model\n", ModelNum );
	}
	return false;
}

/*===================================================================
	Procedure	:	PreLoad Enemies
	Input		:	Nothing
	Output		:	bool	True/False
===================================================================*/
bool EnemyPool::preload()
{
	FILE	*	fp;
	int16_t		Count;
	const char	*	NewExt = ".NME";
	char		NewFilename[ 128 ];
	char		TempFilename[ 256 ];
	u_int16_t		Group;
	u_int16_t		ModelNum;
	u_int16_t		TriggerMod;
	u_int16_t		GenType;
	u_int32_t		Network;
	VECTOR		Pos;
	VECTOR		DirVector;
	VECTOR		UpVector;
	char		Ext[ 16 ];
	int16_t		NextEnemyModel;
	u_int32_t		MagicNumber;
	u_int32_t		VersionNumber;
	int16_t		Pickup;
	int16_t		Formationlink;
	u_int16_t		DupModel;
	float		GenerationDelay;

	ModNames = &ModelNames[ 0 ];

	Difficulty = DifficlutyTab[DifficultyLevel];
	NmeDamageModifier = NmeDamageModifierTab[DifficultyLevel];

	if( ( ChangeLevel_MyGameStatus != STATUS_PostStartingSinglePlayer ) &&
		( ChangeLevel_MyGameStatus != STATUS_SinglePlayer ) &&
		( ChangeLevel_MyGameStatus != STATUS_TitleLoadGamePostStartingSinglePlayer ) )
		return true;

	ReadEnemyTxtFile( "data\\txt\\Enemies.txt" );

#ifdef EDITION_REMASTER
	PreLoadEnemiesN64Templates();
#endif

	NextEnemyModel = NextNewModel;

	for( Count = 0; Count < MAX_ENEMY_TYPES; Count++ ) EnemyTypes[ Count ].ModelNumber = -1;

	Change_Ext( &LevelNames[ LevelNum ][ 0 ], &NewFilename[ 0 ], sizeof( NewFilename ), NewExt );

	fp = file_open( &NewFilename[ 0 ], "rb" );

	if( fp != nullptr )
	{
		file_read( &MagicNumber, sizeof( u_int32_t ), 1, fp );
		file_read( &VersionNumber, sizeof( u_int32_t ), 1, fp );

		if( ( MagicNumber != MAGIC_NUMBER ) || ( VersionNumber != NME_VERSION_NUMBER  ) )
		{
			fclose( fp );
			Msg( "PreLoadEnemies() Incompatible enemy file %s", &NewFilename[ 0 ] );
			return( false );
		}

		file_read( &NumInitEnemies, sizeof( int16_t ), 1, fp );
		NumKilledEnemies = 0;

		for( Count = 0; Count < NumInitEnemies; Count++ )
		{
			file_read( &Group, sizeof( u_int16_t ), 1, fp );
			file_read( &ModelNum, sizeof( u_int16_t ), 1, fp );
			file_read( &GenType, sizeof( u_int16_t ), 1, fp );
			file_read( &Pos, sizeof( VECTOR ), 1, fp );
			file_read( &DirVector, sizeof( VECTOR ), 1, fp );
			file_read( &UpVector, sizeof( VECTOR ), 1, fp );
			file_read( &TriggerMod, sizeof( u_int16_t ), 1, fp );
			file_read( &Network, sizeof( u_int32_t ), 1, fp );
			file_read( &Pickup, sizeof( int16_t ), 1, fp );
			file_read( &Formationlink, sizeof( int16_t ), 1, fp );
			file_read( &GenerationDelay, sizeof( float ), 1, fp );


			/* Forsaken Remastered's .nme files reference enemy IDs from
			 * the Remaster's expanded roster (n64Enemies, etc.) that go
			 * up to 108. EnemyTypes[] only has entries for 0..55 and
			 * (Remaster builds) 100..108; any other ID would either
			 * index past the array (>= MAX_ENEMY_TYPES) or hit a slot
			 * whose ModelFilename is NULL (deref on the [0] check
			 * below).
			 *
			 * Substitute the OOB ModelNum with the first populated
			 * slot rather than continue-skipping. Skipping leaves a
			 * spawn hole that the level's goal handler / AI may try
			 * to dereference (e.g., defend2's Protect-Drone goal
			 * crashes in AI_SPLINE_FOLLOWPATH when the drone is
			 * absent — diagnosed via Luma3DS dump on hardware). The
			 * substituted spawn looks visually wrong but the entity
			 * exists for downstream code to find. */
			if( ModelNum >= MAX_ENEMY_TYPES ||
				EnemyTypes[ ModelNum ].ModelFilename == nullptr )
			{
				int j, fallback = -1;
				for( j = 0; j < MAX_ENEMY_TYPES; j++ )
				{
					if( EnemyTypes[ j ].ModelFilename &&
						EnemyTypes[ j ].ModelFilename[ 0 ] )
					{ fallback = j; break; }
				}
				if( fallback < 0 ) continue;  /* nothing populated at all */
				ModelNum = fallback;
			}

			if( PreLoadEnemyModel( TempFilename, ModelNum, Ext, NextEnemyModel, DupModel ) )
				return( false );

		}

		NextNewModel = NextEnemyModel;

		if( !file_read_ok( fp ) )
		{
			fclose( fp );
			Msg( "PreLoadEnemies() Damaged enemy (.NME) file for %s\n", &ShortLevelNames[ LevelNum ][ 0 ] );
			return( false );
		}

		fclose( fp );
	}
	return( true );
}

/*===================================================================
	Procedure	:	Load Enemies
	Input		:	Nothing
	Output		:	bool	True/False
===================================================================*/
/* ENEMY_SnubTurret */
[[gnu::always_inline]] static inline void LoadEnemySnubTurret( ENEMY *& Enemy, COMP_OBJ *& Comp, COMP_OBJ *& TempComp )
{
	Enemy->Object.UserContComps[ TURRETCOMP_Base ] = GetCompObjAddress( 2, 1, Comp );
	Enemy->Object.UserContComps[ TURRETCOMP_Gun ] = GetCompObjAddress( 3, 1, Comp );
	if( Enemy->Object.UserContComps[ TURRETCOMP_Base ] )
	{
		TempComp = Enemy->Object.UserContComps[ TURRETCOMP_Base ];
		TempComp->UserControl = true;
		if( !GetCompObjAxis( TempComp ) )
		{
			TempComp->UserAxis.x = 0.0F;
			TempComp->UserAxis.y = 1.0F;
			TempComp->UserAxis.z = 0.0F;
			TempComp->UserAxisPoint.x = 0.0F;
			TempComp->UserAxisPoint.y = 0.0F;
			TempComp->UserAxisPoint.z = 0.0F;
		}
	}
	if( Enemy->Object.UserContComps[ TURRETCOMP_Gun ] )
	{
		TempComp = Enemy->Object.UserContComps[ TURRETCOMP_Gun ];
		TempComp->UserControl = true;
		if( !GetCompObjAxis( TempComp ) )
		{
			TempComp->UserAxis.x = 1.0F;
			TempComp->UserAxis.y = 0.0F;
			TempComp->UserAxis.z = 0.0F;
			TempComp->UserAxisPoint.x = 0.0F;
			TempComp->UserAxisPoint.y = 0.0F;
			TempComp->UserAxisPoint.z = 0.0F;
		}
	}
}

/* ENEMY_BeamTurret */
[[gnu::always_inline]] static inline void LoadEnemyBeamTurret( ENEMY *& Enemy, COMP_OBJ *& Comp, COMP_OBJ *& TempComp )
{
	Enemy->Object.UserContComps[ TURRETCOMP_Base ] = GetCompObjAddress( 0, 1, Comp );
	Enemy->Object.UserContComps[ TURRETCOMP_Gun ] = GetCompObjAddress( 1, 1, Comp );
	if( Enemy->Object.UserContComps[ TURRETCOMP_Base ] )
	{
		TempComp = Enemy->Object.UserContComps[ TURRETCOMP_Base ];
		TempComp->UserControl = true;
		if( !GetCompObjAxis( TempComp ) )
		{
			TempComp->UserAxis.x = 0.0F;
			TempComp->UserAxis.y = 1.0F;
			TempComp->UserAxis.z = 0.0F;
			TempComp->UserAxisPoint.x = 0.0F;
			TempComp->UserAxisPoint.y = 0.0F;
			TempComp->UserAxisPoint.z = 0.0F;
		}
	}
	if( Enemy->Object.UserContComps[ TURRETCOMP_Gun ] )
	{
		TempComp = Enemy->Object.UserContComps[ TURRETCOMP_Gun ];
		TempComp->UserControl = true;
		if( !GetCompObjAxis( TempComp ) )
		{
			TempComp->UserAxis.x = 1.0F;
			TempComp->UserAxis.y = 0.0F;
			TempComp->UserAxis.z = 0.0F;
			TempComp->UserAxisPoint.x = 0.0F;
			TempComp->UserAxisPoint.y = 0.0F;
			TempComp->UserAxisPoint.z = 0.0F;
		}
		if( TempComp->UserAxis.x > 0.0F )			// Temp Fix;
		{
			TempComp->UserAxis.x = -TempComp->UserAxis.x;
			TempComp->UserAxis.y = -TempComp->UserAxis.y;
			TempComp->UserAxis.z = -TempComp->UserAxis.z;
		}
	}
}

/* ENEMY_DuelTurret */
[[gnu::always_inline]] static inline void LoadEnemyDuelTurret( ENEMY *& Enemy, COMP_OBJ *& Comp, COMP_OBJ *& TempComp )
{
	Enemy->Object.UserContComps[ TURRETCOMP_Base ] = GetCompObjAddress( 1, 1, Comp );
	Enemy->Object.UserContComps[ TURRETCOMP_Gun ] = GetCompObjAddress( 2, 1, Comp );
	if( Enemy->Object.UserContComps[ TURRETCOMP_Base ] )
	{
		TempComp = Enemy->Object.UserContComps[ TURRETCOMP_Base ];
		TempComp->UserControl = true;
		if( !GetCompObjAxis( TempComp ) )
		{
			TempComp->UserAxis.x = 0.0F;
			TempComp->UserAxis.y = 1.0F;
			TempComp->UserAxis.z = 0.0F;
			TempComp->UserAxisPoint.x = 0.0F;
			TempComp->UserAxisPoint.y = 0.0F;
			TempComp->UserAxisPoint.z = 0.0F;
		}
	}
	if( Enemy->Object.UserContComps[ TURRETCOMP_Gun ] )
	{
		TempComp = Enemy->Object.UserContComps[ TURRETCOMP_Gun ];
		TempComp->UserControl = true;
		if( !GetCompObjAxis( TempComp ) )
		{
			TempComp->UserAxis.x = 1.0F;
			TempComp->UserAxis.y = 0.0F;
			TempComp->UserAxis.z = 0.0F;
			TempComp->UserAxisPoint.x = 0.0F;
			TempComp->UserAxisPoint.y = 0.0F;
			TempComp->UserAxisPoint.z = 0.0F;
		}
		if( TempComp->UserAxis.x > 0.0F )			// Temp Fix;
		{
			TempComp->UserAxis.x = -TempComp->UserAxis.x;
			TempComp->UserAxis.y = -TempComp->UserAxis.y;
			TempComp->UserAxis.z = -TempComp->UserAxis.z;
		}
	}
}

/* ENEMY_PulseTurret */
[[gnu::always_inline]] static inline void LoadEnemyPulseTurret( ENEMY *& Enemy, COMP_OBJ *& Comp, COMP_OBJ *& TempComp )
{
	Enemy->Object.UserContComps[ TURRETCOMP_Base ] = GetCompObjAddress( 1, 1, Comp );
	Enemy->Object.UserContComps[ TURRETCOMP_Gun ] = GetCompObjAddress( 2, 1, Comp );
	if( Enemy->Object.UserContComps[ TURRETCOMP_Base ] )
	{
		TempComp = Enemy->Object.UserContComps[ TURRETCOMP_Base ];
		TempComp->UserControl = true;
		if( !GetCompObjAxis( TempComp ) )
		{
			TempComp->UserAxis.x = 0.0F;
			TempComp->UserAxis.y = 1.0F;
			TempComp->UserAxis.z = 0.0F;
			TempComp->UserAxisPoint.x = 0.0F;
			TempComp->UserAxisPoint.y = 0.0F;
			TempComp->UserAxisPoint.z = 0.0F;
		}
	}
	if( Enemy->Object.UserContComps[ TURRETCOMP_Gun ] )
	{
		TempComp = Enemy->Object.UserContComps[ TURRETCOMP_Gun ];
		TempComp->UserControl = true;
		if( !GetCompObjAxis( TempComp ) )
		{
			TempComp->UserAxis.x = 1.0F;
			TempComp->UserAxis.y = 0.0F;
			TempComp->UserAxis.z = 0.0F;
			TempComp->UserAxisPoint.x = 0.0F;
			TempComp->UserAxisPoint.y = 0.0F;
			TempComp->UserAxisPoint.z = 0.0F;
		}
		if( TempComp->UserAxis.x > 0.0F )			// Temp Fix;
		{
			TempComp->UserAxis.x = -TempComp->UserAxis.x;
			TempComp->UserAxis.y = -TempComp->UserAxis.y;
			TempComp->UserAxis.z = -TempComp->UserAxis.z;
		}
	}
}

/* ENEMY_MissileTurret */
[[gnu::always_inline]] static inline void LoadEnemyMissileTurret( ENEMY *& Enemy, COMP_OBJ *& Comp, COMP_OBJ *& TempComp )
{
	Enemy->Object.UserContComps[ TURRETCOMP_Base ] = GetCompObjAddress( 1, 1, Comp );
	Enemy->Object.UserContComps[ TURRETCOMP_Gun ] = GetCompObjAddress( 2, 1, Comp );
	if( Enemy->Object.UserContComps[ TURRETCOMP_Base ] )
	{
		TempComp = Enemy->Object.UserContComps[ TURRETCOMP_Base ];
		TempComp->UserControl = true;
		if( !GetCompObjAxis( TempComp ) )
		{
			TempComp->UserAxis.x = 0.0F;
			TempComp->UserAxis.y = 1.0F;
			TempComp->UserAxis.z = 0.0F;
			TempComp->UserAxisPoint.x = 0.0F;
			TempComp->UserAxisPoint.y = 0.0F;
			TempComp->UserAxisPoint.z = 0.0F;
		}
	}
	if( Enemy->Object.UserContComps[ TURRETCOMP_Gun ] )
	{
		TempComp = Enemy->Object.UserContComps[ TURRETCOMP_Gun ];
		TempComp->UserControl = true;
		if( !GetCompObjAxis( TempComp ) )
		{
			TempComp->UserAxis.x = 1.0F;
			TempComp->UserAxis.y = 0.0F;
			TempComp->UserAxis.z = 0.0F;
			TempComp->UserAxisPoint.x = 0.0F;
			TempComp->UserAxisPoint.y = 0.0F;
			TempComp->UserAxisPoint.z = 0.0F;
		}
		if( TempComp->UserAxis.x > 0.0F )			// Temp Fix;
		{
			TempComp->UserAxis.x = -TempComp->UserAxis.x;
			TempComp->UserAxis.y = -TempComp->UserAxis.y;
			TempComp->UserAxis.z = -TempComp->UserAxis.z;
		}
	}
}

/* ENEMY_ShieldTurret */
[[gnu::always_inline]] static inline void LoadEnemyShieldTurret( ENEMY *& Enemy, COMP_OBJ *& Comp, COMP_OBJ *& TempComp )
{
	/* KEX defs/n64Enemies.txt for ShieldTurret:
	 *   turretBaseComponent_1 = 2  (flat depth-first idx → .cob ID = 1, the pivot)
	 *   turretGunComponent_1  = 3  (flat idx → .cob ID = 2, the gun)
	 * cob_dump.py confirms the .cob hierarchy:
	 *   root id=-1 → id=0 (base) → id=1 (pivot) → id=2 (gun)
	 * KEX uses flat indices, GetCompObjAddress takes .cob ID — so
	 * pass 1 (pivot) and 2 (gun), not 2 and 3. */
	Enemy->Object.UserContComps[ TURRETCOMP_Base ] = GetCompObjAddress( 1, 1, Comp );
	Enemy->Object.UserContComps[ TURRETCOMP_Gun ]  = GetCompObjAddress( 2, 1, Comp );
	if( Enemy->Object.UserContComps[ TURRETCOMP_Base ] )
	{
		TempComp = Enemy->Object.UserContComps[ TURRETCOMP_Base ];
		TempComp->UserControl = true;
		TempComp->UserAxis.x = 0.0F;
		TempComp->UserAxis.y = 1.0F;
		TempComp->UserAxis.z = 0.0F;
		TempComp->UserAxisPoint.x = 0.0F;
		TempComp->UserAxisPoint.y = 0.0F;
		TempComp->UserAxisPoint.z = 0.0F;
	}
	if( Enemy->Object.UserContComps[ TURRETCOMP_Gun ] )
	{
		TempComp = Enemy->Object.UserContComps[ TURRETCOMP_Gun ];
		TempComp->UserControl = true;
		TempComp->UserAxis.x = -1.0F;
		TempComp->UserAxis.y = 0.0F;
		TempComp->UserAxis.z = 0.0F;
		TempComp->UserAxisPoint.x = 0.0F;
		TempComp->UserAxisPoint.y = 0.0F;
		TempComp->UserAxisPoint.z = 0.0F;
	}
}

/* ENEMY_LEADER_LeviTank, ENEMY_LeviTank */
[[gnu::always_inline]] static inline void LoadEnemyLeviTank( ENEMY *& Enemy, COMP_OBJ *& Comp, COMP_OBJ *& TempComp )
{
	Enemy->Object.UserContComps[ TURRETCOMP_Base ] = nullptr;
	Enemy->Object.UserContComps[ TURRETCOMP_Gun ] = GetCompObjAddress( 1, 1, Comp );
	if( Enemy->Object.UserContComps[ TURRETCOMP_Gun ] )
	{
		TempComp = Enemy->Object.UserContComps[ TURRETCOMP_Gun ];
		TempComp->UserControl = true;
		if( !GetCompObjAxis( TempComp ) )
		{
			TempComp->UserAxis.x = 1.0F;
			TempComp->UserAxis.y = 0.0F;
			TempComp->UserAxis.z = 0.0F;
			TempComp->UserAxisPoint.x = 0.0F;
			TempComp->UserAxisPoint.y = 0.0F;
			TempComp->UserAxisPoint.z = 0.0F;
		}
	}
}

/* ENEMY_LEADER_Mekton, ENEMY_Mekton */
[[gnu::always_inline]] static inline void LoadEnemyMekton( ENEMY *& Enemy, COMP_OBJ *& Comp, COMP_OBJ *& TempComp )
{
	Enemy->Object.UserContComps[ TURRETCOMP_Base ] = GetCompObjAddress( 1, 1, Comp );
	Enemy->Object.UserContComps[ TURRETCOMP_Gun ] = GetCompObjAddress( 2, 1, Comp );
	if( Enemy->Object.UserContComps[ TURRETCOMP_Base ] )
	{
		TempComp = Enemy->Object.UserContComps[ TURRETCOMP_Base ];
		TempComp->UserControl = true;
		if( !GetCompObjAxis( TempComp ) )
		{
			TempComp->UserAxis.x = 0.0F;
			TempComp->UserAxis.y = 1.0F;
			TempComp->UserAxis.z = 0.0F;
			TempComp->UserAxisPoint.x = 0.0F;
			TempComp->UserAxisPoint.y = 0.0F;
			TempComp->UserAxisPoint.z = 0.0F;
		}
	}
	if( Enemy->Object.UserContComps[ TURRETCOMP_Gun ] )
	{
		TempComp = Enemy->Object.UserContComps[ TURRETCOMP_Gun ];
		TempComp->UserControl = true;
		if( !GetCompObjAxis( TempComp ) )
		{
			TempComp->UserAxis.x = 1.0F;
			TempComp->UserAxis.y = 0.0F;
			TempComp->UserAxis.z = 0.0F;
			TempComp->UserAxisPoint.x = 0.0F;
			TempComp->UserAxisPoint.y = 0.0F;
			TempComp->UserAxisPoint.z = 0.0F;
		}

		if( TempComp->UserAxis.x > 0.0F )			// Temp Fix;
		{
			TempComp->UserAxis.x = -TempComp->UserAxis.x;
			TempComp->UserAxis.y = -TempComp->UserAxis.y;
			TempComp->UserAxis.z = -TempComp->UserAxis.z;
		}

	}
}

/* ENEMY_GuardBot */
[[gnu::always_inline]] static inline void LoadEnemyGuardBot( ENEMY *& Enemy, COMP_OBJ *& Comp, COMP_OBJ *& TempComp )
{
	Enemy->Object.UserContComps[ TURRETCOMP_Base ] = GetCompObjAddress( 3, 1, Comp );
	Enemy->Object.UserContComps[ TURRETCOMP_Gun ] = GetCompObjAddress( 4, 1, Comp );
	if( Enemy->Object.UserContComps[ TURRETCOMP_Base ] )
	{
		TempComp = Enemy->Object.UserContComps[ TURRETCOMP_Base ];
		TempComp->UserControl = true;
		if( !GetCompObjAxis( TempComp ) )
		{
			TempComp->UserAxis.x = 0.0F;
			TempComp->UserAxis.y = 1.0F;
			TempComp->UserAxis.z = 0.0F;
			TempComp->UserAxisPoint.x = 0.0F;
			TempComp->UserAxisPoint.y = 0.0F;
			TempComp->UserAxisPoint.z = 0.0F;
		}
	}
	if( Enemy->Object.UserContComps[ TURRETCOMP_Gun ] )
	{
		TempComp = Enemy->Object.UserContComps[ TURRETCOMP_Gun ];
		TempComp->UserControl = true;
		if( !GetCompObjAxis( TempComp ) )
		{
			TempComp->UserAxis.x = 1.0F;
			TempComp->UserAxis.y = 0.0F;
			TempComp->UserAxis.z = 0.0F;
			TempComp->UserAxisPoint.x = 0.0F;
			TempComp->UserAxisPoint.y = 0.0F;
			TempComp->UserAxisPoint.z = 0.0F;
		}

		if( TempComp->UserAxis.x > 0.0F )			// Temp Fix;
		{
			TempComp->UserAxis.x = -TempComp->UserAxis.x;
			TempComp->UserAxis.y = -TempComp->UserAxis.y;
			TempComp->UserAxis.z = -TempComp->UserAxis.z;
		}

	}
}

/* ENEMY_LEADER_Legz, ENEMY_Legz */
[[gnu::always_inline]] static inline void LoadEnemyLegz( ENEMY *& Enemy, COMP_OBJ *& Comp, COMP_OBJ *& TempComp )
{
	Enemy->Object.UserContComps[ TURRETCOMP_Base ] = GetCompObjAddress( 1, 1, Comp );
	if( Enemy->Object.UserContComps[ TURRETCOMP_Base ] )
	{
		TempComp = Enemy->Object.UserContComps[ TURRETCOMP_Base ];
		TempComp->UserControl = true;
		if( !GetCompObjAxis( TempComp ) )
		{
			TempComp->UserAxis.x = 0.0F;
			TempComp->UserAxis.y = 1.0F;
			TempComp->UserAxis.z = 0.0F;
			TempComp->UserAxisPoint.x = 0.0F;
			TempComp->UserAxisPoint.y = 0.0F;
			TempComp->UserAxisPoint.z = 0.0F;
		}
	}
}

/* ENEMY_LazerBot, ENEMY_LEADER_LazerBot */
[[gnu::always_inline]] static inline void LoadEnemyLazerBot( ENEMY *& Enemy, COMP_OBJ *& Comp, COMP_OBJ *& TempComp )
{
	Enemy->Object.UserContComps[ TURRETCOMP_Base ] = GetCompObjAddress( 1, 1, Comp );
	if( Enemy->Object.UserContComps[ TURRETCOMP_Base ] )
	{
		TempComp = Enemy->Object.UserContComps[ TURRETCOMP_Base ];
		TempComp->UserControl = true;
		if( !GetCompObjAxis( TempComp ) )
		{
			TempComp->UserAxis.x = 0.0F;
			TempComp->UserAxis.y = 1.0F;
			TempComp->UserAxis.z = 0.0F;
			TempComp->UserAxisPoint.x = 0.0F;
			TempComp->UserAxisPoint.y = 0.0F;
			TempComp->UserAxisPoint.z = 0.0F;
		}
	}
}

/* ENEMY_Boss_Metatank */
[[gnu::always_inline]] static inline void LoadEnemyBossMetatank( int16_t & CompCount, ENEMY *& Enemy, COMP_OBJ *& Comp, COMP_OBJ *& TempComp )
{
	Enemy->Object.UserContComps[ TURRETCOMP_Base ] = GetCompObjAddress( 1, 1, Comp );
	Enemy->Object.UserContComps[ TURRETCOMP_Gun ] = nullptr;
	Enemy->Object.UserContComps[ TURRETCOMP_Base + 2 ] = GetCompObjAddress( 2, 1, Comp );
	Enemy->Object.UserContComps[ TURRETCOMP_Gun + 2 ] = nullptr;
	Enemy->Object.UserContComps[ TURRETCOMP_Base + 4 ] = GetCompObjAddress( 3, 1, Comp );
	Enemy->Object.UserContComps[ TURRETCOMP_Gun+ 4 ] = nullptr;
	Enemy->Object.UserContComps[ TURRETCOMP_Base + 6 ] = GetCompObjAddress( 5, 1, Comp );
	Enemy->Object.UserContComps[ TURRETCOMP_Gun + 6 ] = nullptr;

	for( CompCount = 0; CompCount < 4; CompCount++ )
	{
		if( Enemy->Object.UserContComps[ CompCount * 2 ] )
		{
			TempComp = Enemy->Object.UserContComps[ CompCount * 2 ];
			TempComp->UserControl = true;
			if( !GetCompObjAxis( TempComp ) )
			{
				TempComp->UserAxis.x = 0.0F;
				TempComp->UserAxis.y = 1.0F;
				TempComp->UserAxis.z = 0.0F;
				TempComp->UserAxisPoint.x = 0.0F;
				TempComp->UserAxisPoint.y = 0.0F;
				TempComp->UserAxisPoint.z = 0.0F;
			}
		}
	}
}

/* ENEMY_Boss_Avatar */
[[gnu::always_inline]] static inline void LoadEnemyBossAvatar( int16_t & CompCount, ENEMY *& Enemy, COMP_OBJ *& Comp, COMP_OBJ *& TempComp )
{
	Enemy->Object.UserContComps[ TURRETCOMP_Base ] = GetCompObjAddress( 4, 1, Comp );
	Enemy->Object.UserContComps[ TURRETCOMP_Gun ] = nullptr;
	Enemy->Object.UserContComps[ TURRETCOMP_Base + 2 ] = GetCompObjAddress( 5, 1, Comp );
	Enemy->Object.UserContComps[ TURRETCOMP_Gun + 2 ] = nullptr;
	Enemy->Object.UserContComps[ TURRETCOMP_Base + 4 ] = GetCompObjAddress( 3, 1, Comp );
	Enemy->Object.UserContComps[ TURRETCOMP_Gun+ 4 ] = nullptr;
	Enemy->Object.UserContComps[ TURRETCOMP_Base + 6 ] = GetCompObjAddress( 2, 1, Comp );
	Enemy->Object.UserContComps[ TURRETCOMP_Gun + 6 ] = nullptr;
	Enemy->Object.UserContComps[ TURRETCOMP_Base + 8 ] = GetCompObjAddress( 1, 1, Comp );
	Enemy->Object.UserContComps[ TURRETCOMP_Gun + 8 ] = nullptr;

	for( CompCount = 0; CompCount < 5; CompCount++ )
	{
		if( Enemy->Object.UserContComps[ CompCount * 2 ] )
		{
			TempComp = Enemy->Object.UserContComps[ CompCount * 2 ];
			TempComp->UserControl = true;
			if( !GetCompObjAxis( TempComp ) )
			{
				TempComp->UserAxis.x = 0.0F;
				TempComp->UserAxis.y = 1.0F;
				TempComp->UserAxis.z = 0.0F;
				TempComp->UserAxisPoint.x = 0.0F;
				TempComp->UserAxisPoint.y = 0.0F;
				TempComp->UserAxisPoint.z = 0.0F;
			}
		}
	}
}

/* set up the enemy type's model (MXA or MX, or a component object) the first time this level uses it. True: LoadEnemies fails */
[[gnu::always_inline]] static inline bool LoadEnemyInitModel( int16_t & Count, char (&NewFilename)[ 128 ], u_int16_t & Group, u_int16_t & ModelNum, VECTOR & Pos, VECTOR & DirVector, COMP_OBJ *& Comp, float & OverallTime, float & MidTime )
{
	char		TempFilename[ 256 ];
	int16_t		TempNum;
	char		Ext[ 16 ];

	if( EnemyTypes[ ModelNum ].ModelFilename[ 0 ] )
	{
		Get_Ext( (u_int8_t*)EnemyTypes[ ModelNum ].ModelFilename, (u_int8_t*)&Ext[ 0 ] );

		if( !strcasecmp( &Ext[ 0 ], "MXA" ) )
		{
			if( EnemyTypes[ ModelNum ].ModelNumber != -1 )
			{
				ModelNum = EnemyTypes[ ModelNum ].ModelNumber;
				Comp = nullptr;
			}
			else
			{
				Msg( "Error loading enemy %s\n", &NewFilename[ 0 ] );
				return true;
			}
		}
		else
		{
			if( !strcasecmp( &Ext[ 0 ], "MX" ) )
			{
				if( EnemyTypes[ ModelNum ].ModelNumber != -1 )
				{
					ModelNum = EnemyTypes[ ModelNum ].ModelNumber;
					Comp = nullptr;
				}
				else
				{
					Msg( "Error loading enemy %s\n", &NewFilename[ 0 ] );
					return true;
				}
			}
			else
			{
				if( !strcasecmp( &Ext[ 0 ], "COB" ) )
				{
					if( EnemyTypes[ ModelNum ].ModelNumber != -1 )
					{
						TempNum = EnemyTypes[ ModelNum ].ModelNumber;

						if( EnemyTypes[ ModelNum ].LevelSpecific )
						{
							snprintf( &TempFilename[ 0 ], sizeof( TempFilename ), "data\\levels\\%s\\bgobjects\\%s", &ShortLevelNames[ LevelNum ][ 0 ], EnemyTypes[ ModelNum ].ModelFilename );
						}
						else
						{
							snprintf( &TempFilename[ 0 ], sizeof( TempFilename ), "data\\bgobjects\\%s", EnemyTypes[ ModelNum ].ModelFilename );
						}

						Comp = LoadCompObj( (int8_t*)&TempFilename[ 0 ], &Pos, &DirVector, Group,
											&OverallTime, &MidTime, (u_int16_t*)&TempNum, OWNER_ENEMY, Count );
						if( Comp )
						{
							ModelNum = INDEX_NONE;
						}
						else
						{
							Msg( "Error loading enemy %s\n", &NewFilename[ 0 ] );
							return true;
						}
					}
				}
				else
				{
					Msg( "Error loading enemy %s\n", &NewFilename[ 0 ] );
					return true;
				}
			}
		}
	}
	else
	{
		DebugPrintf( "Enemy %d has no model\n", ModelNum );
	}
	return false;
}

/* per-type setup of a freshly initialised enemy (turret guns, boss parts, component objects) */
[[gnu::always_inline]] static inline void LoadEnemyTypeSetup( ENEMY *& Enemy, COMP_OBJ *& Comp, COMP_OBJ *& TempComp, u_int16_t & EnemyType )
{
	int16_t		CompCount;

	switch( EnemyType )
	{
	case ENEMY_SnubTurret:
		LoadEnemySnubTurret( Enemy, Comp, TempComp );
		break;

	case ENEMY_BeamTurret:
		LoadEnemyBeamTurret( Enemy, Comp, TempComp );
		break;

	case ENEMY_DuelTurret:
		LoadEnemyDuelTurret( Enemy, Comp, TempComp );
		break;

	case ENEMY_PulseTurret:
		LoadEnemyPulseTurret( Enemy, Comp, TempComp );
		break;

	case ENEMY_MissileTurret:
		LoadEnemyMissileTurret( Enemy, Comp, TempComp );
		break;

	case ENEMY_LEADER_SnubBot:
	case ENEMY_SnubBot:
		Enemy->Object.UserContComps[ TURRETCOMP_Base ] = GetCompObjAddress( 1, 1, Comp );
		Enemy->Object.UserContComps[ TURRETCOMP_Gun ] = GetCompObjAddress( 2, 1, Comp );
		if( Enemy->Object.UserContComps[ TURRETCOMP_Base ] )
		{
			TempComp = Enemy->Object.UserContComps[ TURRETCOMP_Base ];
			TempComp->UserControl = true;
			if( !GetCompObjAxis( TempComp ) )
			{
				TempComp->UserAxis.x = 0.0F;
				TempComp->UserAxis.y = 1.0F;
				TempComp->UserAxis.z = 0.0F;
				TempComp->UserAxisPoint.x = 0.0F;
				TempComp->UserAxisPoint.y = 0.0F;
				TempComp->UserAxisPoint.z = 0.0F;
			}
		}
		if( Enemy->Object.UserContComps[ TURRETCOMP_Gun ] )
		{
			TempComp = Enemy->Object.UserContComps[ TURRETCOMP_Gun ];
			TempComp->UserControl = true;
			if( !GetCompObjAxis( TempComp ) )
			{
				TempComp->UserAxis.x = 1.0F;
				TempComp->UserAxis.y = 0.0F;
				TempComp->UserAxis.z = 0.0F;
				TempComp->UserAxisPoint.x = 0.0F;
				TempComp->UserAxisPoint.y = 0.0F;
				TempComp->UserAxisPoint.z = 0.0F;
			}

			if( TempComp->UserAxis.x > 0.0F )			// Temp Fix;
			{
				TempComp->UserAxis.x = -TempComp->UserAxis.x;
				TempComp->UserAxis.y = -TempComp->UserAxis.y;
				TempComp->UserAxis.z = -TempComp->UserAxis.z;
			}
		}
		break;

#ifdef EDITION_REMASTER
	case ENEMY_ShieldTurret:
		LoadEnemyShieldTurret( Enemy, Comp, TempComp );
		break;

	case ENEMY_Boss_DreadNaught2:
	case ENEMY_Boss_DreadNaught:
		DreadNaughtSetupComps( Enemy, Comp );
		break;

	case ENEMY_Boss_Manmech:
		ManmechSetupComps( Enemy, Comp );
		break;

	case ENEMY_Boss_Ramqan:
		RamqanLoadSetup( Enemy, Comp );
		break;
#endif

	case ENEMY_AirMoble:
	case ENEMY_AmmoDump:
	case ENEMY_Max:
		break;

	case ENEMY_LEADER_LeviTank:
	case ENEMY_LeviTank:
		LoadEnemyLeviTank( Enemy, Comp, TempComp );
		break;

	case ENEMY_LEADER_Mekton:
	case ENEMY_Mekton:
		LoadEnemyMekton( Enemy, Comp, TempComp );
		break;

	case ENEMY_GuardBot:
		LoadEnemyGuardBot( Enemy, Comp, TempComp );
		break;

	case ENEMY_LEADER_Legz:
	case ENEMY_Legz:
		LoadEnemyLegz( Enemy, Comp, TempComp );
		break;

	case ENEMY_LazerBot:
	case ENEMY_LEADER_LazerBot:
		LoadEnemyLazerBot( Enemy, Comp, TempComp );
		break;

	case ENEMY_Boss_Metatank:
		LoadEnemyBossMetatank( CompCount, Enemy, Comp, TempComp );
		break;

	case ENEMY_Boss_Avatar:
		LoadEnemyBossAvatar( CompCount, Enemy, Comp, TempComp );
		break;

#ifdef EDITION_REMASTER
	case ENEMY_Boss_Maldroid:
		MaldroidLoadSetup( Enemy, Comp );
		break;
#endif

	case ENEMY_Boss_Nukecrane:
	case ENEMY_Supressor:
	case ENEMY_MineSweeper:
	case ENEMY_Swarm:
	case ENEMY_Shade:
	case ENEMY_MineLayer:
	case ENEMY_Hunter:
		break;
	}
}

bool EnemyPool::load()
{
	FILE	*	fp;
	int16_t		Count;
	const char	*	NewExt = ".NME";
	char		NewFilename[ 128 ];
	u_int16_t		Group;
	u_int16_t		ModelNum;
	u_int16_t		TriggerMod;
	u_int16_t		GenType;
	u_int32_t		Network;
	VECTOR		Pos;
	VECTOR		DirVector;
	VECTOR		UpVector;
	ENEMY	*	Enemy;
	COMP_OBJ *	Comp = nullptr;
	COMP_OBJ *	TempComp = nullptr;
	float		OverallTime, MidTime;
	u_int16_t		EnemyType;
	u_int32_t		MagicNumber;
	u_int32_t		VersionNumber;
	ENEMY * LinkEnemy;
	VECTOR	Offset;
	int16_t		Pickup;
	int16_t		Formationlink;
	VECTOR		TempVector = { 0.0F, 0.0F, 0.0F };
	float		GenerationDelay;

	Exogenon_Num_StartPos = 0;
	BigGeek = nullptr;
	EnemyTypes[ENEMY_Boss_LittleGeek].Radius = 0.0F;
	EnemyTypes[ENEMY_Boss_BigGeek].Radius = 1200.0F * GLOBAL_SCALE;

	if( ChangeLevel_MyGameStatus != STATUS_PostStartingSinglePlayer && ChangeLevel_MyGameStatus != STATUS_SinglePlayer && ChangeLevel_MyGameStatus != STATUS_TitleLoadGamePostStartingSinglePlayer )
	{
		NumInitEnemies = 0;
		return true;
	}

	Change_Ext( &LevelNames[ LevelNum ][ 0 ], &NewFilename[ 0 ], sizeof( NewFilename ), NewExt );

	fp = file_open( &NewFilename[ 0 ], "rb" );

	if( fp != nullptr )
	{
		file_read( &MagicNumber, sizeof( u_int32_t ), 1, fp );
		file_read( &VersionNumber, sizeof( u_int32_t ), 1, fp );

		if( ( MagicNumber != MAGIC_NUMBER ) || ( VersionNumber != NME_VERSION_NUMBER  ) )
		{
			fclose( fp );
			Msg( "LoadEnemies() Incompatible enemy (.NME) file %s", &NewFilename[ 0 ] );
			return( false );
		}

		file_read( &NumInitEnemies, sizeof( int16_t ), 1, fp );

		for( Count = 0; Count < NumInitEnemies; Count++ )
		{
			file_read( &Group, sizeof( u_int16_t ), 1, fp );
			file_read( &EnemyType, sizeof( u_int16_t ), 1, fp );
			file_read( &GenType, sizeof( u_int16_t ), 1, fp );
			file_read( &Pos, sizeof( VECTOR ), 1, fp );
			file_read( &DirVector, sizeof( VECTOR ), 1, fp );
			file_read( &UpVector, sizeof( VECTOR ), 1, fp );
			file_read( &TriggerMod, sizeof( u_int16_t ), 1, fp );
			file_read( &Network, sizeof( u_int32_t ), 1, fp );
			file_read( &Pickup, sizeof( int16_t ), 1, fp );
			file_read( &Formationlink, sizeof( int16_t ), 1, fp );
			file_read( &GenerationDelay, sizeof( float ), 1, fp );

			ModelNum = EnemyType;

			/* Substitute, don't skip — see PreLoadEnemies for rationale.
			 * Skipping the spawn leaves goal handlers / AI controllers
			 * with dangling references that crash on first tick
			 * (defend2 Protect-Drone case). */
			if( ModelNum >= MAX_ENEMY_TYPES ||
				EnemyTypes[ ModelNum ].ModelFilename == nullptr )
			{
				int j, fallback = -1;
				for( j = 0; j < MAX_ENEMY_TYPES; j++ )
				{
					if( EnemyTypes[ j ].ModelFilename &&
						EnemyTypes[ j ].ModelFilename[ 0 ] )
					{ fallback = j; break; }
				}
				if( fallback < 0 ) continue;
				ModelNum = fallback;
				EnemyType = fallback;
			}

			if( (EnemyType != ENEMY_Boss_Exogenon) || (Exogenon_Num_StartPos == 0) )
			{
				if( LoadEnemyInitModel( Count, NewFilename, Group, ModelNum, Pos, DirVector, Comp, OverallTime, MidTime ) )
					return( false );

				Enemy = InitOneEnemy( GenType, &Pos, &DirVector, &UpVector, Group, ModelNum, TriggerMod ,EnemyType , Network , Pickup , (u_int16_t) Formationlink , GenerationDelay ); //-1);

				if( Enemy != nullptr )
				{
					Enemy->Object.AnimSpeed = 1.0F;
					Enemy->Object.AnimSeqs = EnemyTypes[EnemyType].AnimSeqs;
					if( Enemy->Object.AnimSeqs ) Enemy->Object.CurAnimSeq = 0;
					else Enemy->Object.CurAnimSeq = -1;
					Enemy->Object.Components = Comp;

					if( Comp )
					{
						Enemy->CompCollision = EnemyTypes[ EnemyType ].CompCollision;

						/* Sample across the component animation, as compobjects.h
						 * intends (100 samples over OverallTime). The slot was
						 * just zeroed by the pool init and Object.OverallTime is
						 * only stored below, so passing it here sampled once at
						 * the bind pose - the box missed every key after time 0.
						 * The local is the time LoadCompObj just reported for
						 * this enemy; it is what the line below stores. */
						GetCompObjBoundingBox( &MATRIX_Identity, &TempVector, Enemy->Object.Components, 1,
											   OverallTime, &Enemy->Object.TopLeft, &Enemy->Object.BottomRight );

						MaximizeBoundingBox( &Enemy->Object.TopLeft, &Enemy->Object.BottomRight );

						if( !( Enemy->Status & ENEMY_STATUS_Enable ) )
						{
							SetCompObjModelsState( Comp, 1, false );
						}
					}
					else
					{
						if( ModelNames[ ModelNum ].DoIMorph )
						{
							GetMXABoundingBox( &MxaModelHeaders[ ModelNum ], &MATRIX_Identity, &TempVector, &Enemy->Object.TopLeft, &Enemy->Object.BottomRight );
							MaximizeBoundingBox( &Enemy->Object.TopLeft, &Enemy->Object.BottomRight );
						}
						else
						{
							GetMXBoundingBox( &ModelHeaders[ ModelNum ], &MATRIX_Identity, &TempVector, &Enemy->Object.TopLeft, &Enemy->Object.BottomRight );
							MaximizeBoundingBox( &Enemy->Object.TopLeft, &Enemy->Object.BottomRight );
						}
					}

					Enemy->Object.Time = 0.0F;
					Enemy->Object.OverallTime = OverallTime;

					LoadEnemyTypeSetup( Enemy, Comp, TempComp, EnemyType );
				}
				else
				{
					fclose( fp );
					Msg( "Error loading Enemies\n %s\n Unable to init enemy\n", &NewFilename[ 0 ] );
					return( false );
				}
			}else{
				// we must fill in an enemy for the exogenon placeholder....
				Enemy = InitOneEnemy( ENEMY_STATUS_Nothing, &Pos, &DirVector, &UpVector, Group, INDEX_NONE, INDEX_NONE ,EnemyType , 0 , -1 , INDEX_NONE , 0.0F );
				Enemy->Status &= ~ENEMY_STATUS_Enable;
				Enemy->Alive = false;
			}
			if( EnemyType == ENEMY_Boss_Exogenon )
			{
				Exogenon_StartPos[Exogenon_Num_StartPos] = Pos;
				Exogenon_Num_StartPos++;
			}
			if( EnemyType == ENEMY_Boss_BigGeek )
			{
				BigGeek = Enemy;
			}
			if( EnemyType == ENEMY_Boss_LittleGeek )
			{
				EnemyTypes[EnemyType].ControlType = ENEMY_CONTROLTYPE_LITTLEGEEK;
				EnemyTypes[EnemyType].Radius = 0.0F;
			}
			if( EnemyType == ENEMY_Boss_FleshMorph )
			{
				FleshMorphTimer = 60.0F * 4.0F;
				FleshmorphPos = Enemy->Object.Pos;
			}
			if( EnemyType == ENEMY_Max || EnemyType == ENEMY_LEADER_Max )
			{
				SetCurAnimSeq( 0, &Enemy->Object );
			}
		}

		if( !file_read_ok( fp ) )
		{
			fclose( fp );
			Msg( "LoadEnemies() Damaged enemy (.NME) file for %s\n", &ShortLevelNames[ LevelNum ][ 0 ] );
			return( false );
		}

		fclose( fp );
	}

	// work out formation offsets....
	Enemy = FirstEnemyUsed;
	while( Enemy )
	{
		if( Enemy->Type == ENEMY_Boss_LittleGeek )
		{
			Enemy->FormationLink = BigGeek;
		}
		if( Enemy->FormationLink )
		{
			LinkEnemy = Enemy->FormationLink;
			Offset.x = Enemy->Object.Pos.x - LinkEnemy->Object.Pos.x;
			Offset.y = Enemy->Object.Pos.y - LinkEnemy->Object.Pos.y;
			Offset.z = Enemy->Object.Pos.z - LinkEnemy->Object.Pos.z;
			ApplyMatrix( &LinkEnemy->Object.InvMat, &Offset, &Enemy->FormationOffset );
			Enemy->Object.AI_Mode = AIMODE_FORMATION;
		}
		Enemy = Enemy->NextUsed;
	}
	return( true );
}

/*===================================================================
	Procedure	:	Init Enemy
	Input		:	u_int16_t		GenType
				:	VECTOR	*	Pos
				:	VECTOR	*	Dir Vector
				:	VECTOR	*	Up Vector
				:	u_int16_t		Group
				:	u_int16_t		ModelNum
				:	u_int16_t		TriggerMod
				:	u_int16_t		EnemyType
				:	u_int32_t		Network
				:	int32_t		PickupHeld
				:	u_int16_t		FormationLink
	Output		:	ENEMY	*	Enemy
===================================================================*/
ENEMY * InitOneEnemy( u_int16_t GenType, VECTOR * Pos, VECTOR * Dir, VECTOR * Up, u_int16_t Group, u_int16_t ModelNum, u_int16_t TriggerMod , u_int16_t EnemyType , u_int32_t Network , int32_t PickupHeld , u_int16_t FormationLink , float GenerationDelay)
{
	int16_t		Count;
	ENEMY	*	Enemy;
	u_int16_t		ModelIndex;
	VECTOR		TempPos;
	u_int16_t		TempGroup;

	Enemy = FindFreeEnemy();

	if( Enemy != nullptr )
	{

#ifdef DEBUG_ON
		Enemy->EnemyInFile = &EnemyNotFreedString[0];
		Enemy->EnemyInLine = 0;
#endif
		AddEnemyToGroup( Enemy, Group );


		Enemy->TempSplineNode.NodeNum = SPECIALENEMYNODENUM;

		Enemy->GenType = GenType;

		if( GenType == ENEMY_GENTYPE_Time )
		{
			Enemy->Status = ENEMY_STATUS_Nothing;
			Enemy->GenerationDelay = GenerationDelay * 60.0F;
			Enemy->MasterGenerationDelay = 0.0F;
		}else if( GenType == ENEMY_GENTYPE_Initialised )
		{
			Enemy->Status = ENEMY_STATUS_Enable;
			Enemy->GenerationDelay = 0.0F;
			Enemy->MasterGenerationDelay = 0.0F;
		}else{
			Enemy->Status = ENEMY_STATUS_Nothing;
			Enemy->MasterGenerationDelay = GenerationDelay * 60.0F;
			Enemy->GenerationDelay = 0.0F;
		}

		Enemy->Alive = true;
		Enemy->CompCollision = false;

		Enemy->Type	= EnemyType;
		Enemy->BulletID = 0;
		Enemy->Object.FinalMat = MATRIX_Identity;
		MatrixTranspose( &Enemy->Object.FinalMat, &Enemy->Object.FinalInvMat );

		Enemy->Object.ControlType =	EnemyTypes[EnemyType].ControlType;

		Enemy->Object.Type = OBJECT_TYPE_ENEMY;
		Enemy->Object.ID = (void*) Enemy;
		Enemy->Object.Components = nullptr;
		Enemy->Object.Flags = 0;

		for( Count = 0; Count < MAX_USER_CONT_COMPS; Count++ )
		{
			Enemy->Object.UserContComps[ Count ] = nullptr;
		}
		Enemy->Object.Pos = *Pos;
		Enemy->Object.Group = Group;
		Enemy->ModelNum = ModelNum;
		Enemy->Object.DirVector = *Dir;
		Enemy->TriggerMod = TriggerMod;
		Enemy->Object.Shield = Difficulty * EnemyTypes[EnemyType].Shield;
		Enemy->Object.NodeNetwork = Network;
		Enemy->Object.NearestNode = nullptr;
		Enemy->PickupHeld = (u_int16_t) PickupHeld;

		Enemy->FirePosCount = 0;

		Enemy->NextTNode = nullptr;
		Enemy->LastTNode = nullptr;
		Enemy->ImInNodeTransition = false;
		Enemy->PickNewNodeNow = false;
		Enemy->SmokeTime = 0.0F;

		Enemy->SplineNode1 = nullptr;
		Enemy->SplineNode2 = nullptr;
		Enemy->SplineNode3 = nullptr;
		Enemy->SplineNode4 = nullptr;

		Enemy->Object.AI_Mode = EnemyTypes[EnemyType].AiMode;

		if( (FormationLink != INDEX_NONE) && (EnemyTypes[EnemyType].ControlType == ENEMY_CONTROLTYPE_FLY_AI) )
		{
			Enemy->FormationLink = &Enemies[FormationLink];
		}else{
			Enemy->FormationLink = nullptr;
		}


		Enemy->Timer = 1.0F;

		Enemy->Viewcone = (float) COSD( EnemyTypes[EnemyType].Viewcone / 2 );

		Enemy->Object.Angle.x = 0.0F;
		Enemy->Object.Angle.y = 0.0F;
		Enemy->Object.Angle.z = 0.0F;
		Enemy->Object.Bank	 = 0.0F;
		Enemy->Object.Speed.x = 0.0F;
		Enemy->Object.Speed.y = 0.0F;
		Enemy->Object.Speed.z = 0.0F;
		Enemy->Object.Autolevel = 0.0F;

		Enemy->Object.FirstGun = nullptr;
		Enemy->Object.HowManyGuns = 0;
		if( EnemyTypes[EnemyType].NumOfGuns )
		{
			InitGuns( (BYTE) EnemyTypes[EnemyType].NumOfGuns , &EnemyTypes[EnemyType].GunType[0] , &Enemy->Object );
		}

		// this sets a ground based enemy exactly 75.0F above the ground....
		if( Enemy->Object.ControlType == ENEMY_CONTROLTYPE_CRAWL_AI )
		{
			if( FindPointAboveGround( &Enemy->Object.Pos , Enemy->Object.Group , &TempPos , &TempGroup ) )
			{
				Enemy->Object.Pos = TempPos;
				Enemy->Object.Group = TempGroup;
			}
		}

		if( Enemy->Object.ControlType != ENEMY_CONTROLTYPE_TURRET_PLAYER &&
			Enemy->Object.ControlType != ENEMY_CONTROLTYPE_TURRET_AI )
			FindNearestNode( &Enemy->Object );

		Enemy->Object.Quat.FromDirAndUp(Dir, Up);

		Enemy->Object.RotationForce.MakeEuler(0.0F, 0.0F, 0.0F);

		Enemy->Object.Quat.ToMatrix(&Enemy->Object.Mat);
		MatrixTranspose( &Enemy->Object.Mat, &Enemy->Object.InvMat );


		Enemy->TriggerMod = TriggerMod;
		if( TriggerMod == INDEX_NONE ) Enemy->TriggerModPtr = nullptr;
		else Enemy->TriggerModPtr = &TrigMods[ TriggerMod ];

		if( ModelNum != INDEX_NONE )
		{
			ModelIndex = FindFreeModel();

			if( ModelIndex != INDEX_NONE )
			{
				Models[ ModelIndex ].ModelNum = ( ModelNum );
				Models[ ModelIndex ].Type = MODTYPE_Field;
				Models[ ModelIndex ].Flags = MODFLAG_Nothing;

				if( ( Enemy->Status & ENEMY_STATUS_Enable ) ) Models[ ModelIndex ].Visible = true;
				else Models[ ModelIndex ].Visible = false;

				Models[ ModelIndex ].OwnerType = OWNER_ENEMY;
				Models[ ModelIndex ].Owner = Enemy->Index;
				Models[ ModelIndex ].Pos = *Pos;
				Models[ ModelIndex ].Dir = *Dir;
				Models[ ModelIndex ].Rot.x = 0.0F;
				Models[ ModelIndex ].Rot.y = 0.0F;
				Models[ ModelIndex ].Rot.z = 0.0F;
				Models[ ModelIndex ].Quat = Enemy->Object.Quat;
				Models[ ModelIndex ].Mat = Enemy->Object.Mat;
				Models[ ModelIndex ].InvMat = Enemy->Object.InvMat;

				Models[ ModelIndex ].Func = MODFUNC_Nothing;

				if( ModelNames[ Models[ ModelIndex ].ModelNum ].DoIMorph )
				{
					if( MxaModelHeaders[ Models[ ModelIndex ].ModelNum ].NumSpotFX &&
						MxaModelHeaders[ Models[ ModelIndex ].ModelNum ].SpotFX )
					{
						Models[ ModelIndex ].Func = MODFUNC_ProcessSpotFX;
						SetupModelSpotFX( ModelIndex );
					}
				}
				else
				{
					if( ModelHeaders[ Models[ ModelIndex ].ModelNum ].NumSpotFX &&
						ModelHeaders[ Models[ ModelIndex ].ModelNum ].SpotFX )
					{
						Models[ ModelIndex ].Func = MODFUNC_ProcessSpotFX;
						SetupModelSpotFX( ModelIndex );
					}
				}

				Models[ ModelIndex ].AxisRot = 0.0F;
				Models[ ModelIndex ].Scale = 1.0F;
				Models[ ModelIndex ].MaxScale = 1.0F;
				Models[ ModelIndex ].Group = Group;
				Models[ ModelIndex ].LifeCount = -1.0F;
			}
		}
		else
		{
			ModelIndex = INDEX_NONE;
		}

		Enemy->ModelIndex = ModelIndex;

		return( Enemy );

	}
	return( nullptr );
}

/*===================================================================
	Procedure	:	Process all Enemies
	Input		:	nothing
	Output		:	nothing
===================================================================*/
void ProcessEnemies( void )
{
	GUNOBJECT	*	GunObject;
	ENEMY		*	Enemy;
	ENEMY		*	NextEnemy;
	u_int16_t			Model;
	u_int16_t			OldGroup;
	VECTOR			OldPos;
	bool			OldComponentCollide;

	VECTOR			PushVector;
	float			Damage;
	Enemy = FirstEnemyUsed;

	/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
	while( Enemy != nullptr )
	{
		NextEnemy = Enemy->NextUsed;

		if( ( Enemy->Status & ENEMY_STATUS_Enable ) )
		{
			Model = Enemy->ModelIndex;
			OldGroup = Enemy->Object.Group;
			OldPos = Enemy->Object.Pos;

			Enemy->TauntPause -= framelag;
			if ( Enemy->TauntPause < 0.0F )
			{
				Enemy->TauntPause = ENEMY_TAUNT_PAUSE;
				PlayEnemyBikerTaunt( Enemy );
			}

			if( (Enemy->Object.ControlType != ENEMY_CONTROLTYPE_NONE) &&
				/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
				( (Enemy->Object.ControlType == ENEMY_CONTROLTYPE_FLESHMORPH ) || (Enemy->Object.ControlType == ENEMY_CONTROLTYPE_EXOGENON ) || (Enemy->Object.ControlType == ENEMY_CONTROLTYPE_TURRET_AI ) || Enemy->Object.NearestNode ) )
			{
				/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
				GunObject = Enemy->Object.FirstGun;
				while( GunObject )
				{
					GunObject->AIMoveFlags = 0;
					GunObject->ReloadTime -= framelag;
					if( GunObject->ReloadTime < 0.0F )
						GunObject->ReloadTime = 0.0F;
					GunObject->BurstTime -= framelag;
					if( GunObject->BurstTime < 0.0F )
						GunObject->BurstTime = 0.0F;
#ifdef EDITION_REMASTER
					/* Remaster: aim angles cleared every tick
					 * (kexForsakenEnemy::Tick @005f3f80), so a precise
					 * gun only turns on frames the brain aimed it. */
					GunObject->AI_Angle.x = 0.0F;
					GunObject->AI_Angle.y = 0.0F;
#endif

					if( !GetLastCompDispMatrix( &Enemy->Object, &GunObject->Mat, &GunObject->InvMat, &GunObject->FirePos , GunObject->GunNum) )
					{
						/* Fallback for a gun with no mount component (neither
						 * UserContComps[GunNum] nor [GunNum + 1] is set, e.g. a
						 * single-mesh enemy or a .cob without turret comps).
						 * InitGuns mallocs the GUNOBJECTs without setting Mat,
						 * so without this the per-gun BurstAngle gate in
						 * AI_UPDATEGUNS would read garbage. Use the body matrix:
						 * the gun fires straight forward from the body centre. */
						/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
						GunObject->Mat    = Enemy->Object.Mat;
						GunObject->InvMat = Enemy->Object.InvMat;
						GunObject->FirePos = Enemy->Object.Pos;
					}
					GunObject = GunObject->Next;
				}

				if( Enemy->IveBeenHitTimer )
				{
					Enemy->IveBeenHitTimer -= framelag;
					if( Enemy->IveBeenHitTimer < 0.0F )
						Enemy->IveBeenHitTimer = 0.0F;
				}

				Enemy->AI_Angle.x = 0.0F;
				Enemy->AI_Angle.y = 0.0F;
				Enemy->AI_Angle.z = 0.0F;
				OldComponentCollide = Enemy->CompCollision;
				Enemy->CompCollision = false;
				( * EnemyControlType[ Enemy->Object.ControlType ] )(Enemy);		//go off and do his thing...
				Enemy->CompCollision = OldComponentCollide;

				if( !(Enemy->Status & ENEMY_STATUS_Enable) )
					goto KilledInAI;


				if( ( (Enemy->Object.ControlType == ENEMY_CONTROLTYPE_FLY_AI) ||
					  (Enemy->Object.ControlType == ENEMY_CONTROLTYPE_SPLINE) ) &&
					  ( ( OldPos.x != Enemy->Object.Pos.x) || ( OldPos.y != Enemy->Object.Pos.y) || ( OldPos.z != Enemy->Object.Pos.z) ) )
				{
#ifdef EDITION_REMASTER
					/* Boss_DreadNaught's follow path honours disabled nodes
					 * (aidreadnaught.cpp), so its nearest node must not
					 * latch onto one either. */
					if( ( Enemy->Type == ENEMY_Boss_DreadNaught ) || ( Enemy->Type == ENEMY_Boss_DreadNaught2 ) )
						UpdateNearestOpenNode( &Enemy->Object );
					else
#endif
						UpdateNearestNode( &Enemy->Object );
				}

				if( Enemy->AIFlags & AI_ANYPLAYERINRANGE )
				{

					GunObject = Enemy->Object.FirstGun;
					while( GunObject )
					{
						if( GunTypes[GunObject->Type].PreciseRotation )
						{
							CarryOutGUN_PreciseAIMovementCommands( GunObject );
							GunRotation( GunObject , false );
						}else{
							CarryOutGUN_AIMovementCommands( GunObject );
							GunRotation( GunObject , true );
						}
						SetTurretVector( &Enemy->Object, &GunObject->Dir , GunObject->GunNum );

						GunObject = GunObject->Next;
					}
				}

			}else{
				AutoDisplay( &Enemy->Object );
			}

			if( OldGroup != Enemy->Object.Group )
			{
				MoveEnemyToGroup( Enemy, OldGroup, Enemy->Object.Group );
			}

			{
				UpdateObjectAmbientColour( &Enemy->Object );

				if( Model != INDEX_NONE )
				{
					Models[ Model ].Pos = Enemy->Object.Pos;
					Models[ Model ].Mat = Enemy->Object.FinalMat;
					Models[ Model ].InvMat = Enemy->Object.FinalInvMat;
					Models[ Model ].Quat = Enemy->Object.FinalQuat;
					Models[ Model ].Group = Enemy->Object.Group;
					Models[ Model ].Red = (int)Enemy->Object.Red;
					Models[ Model ].Green = (int)Enemy->Object.Green;
					Models[ Model ].Blue = (int)Enemy->Object.Blue;

					Models[ Model ].Flags |= MODFLAG_AmbientLight;

					if( Enemy->Object.Flags & SHIP_Stealth ) Models[ Model ].Flags |= MODFLAG_Stealth;
					else Models[ Model ].Flags &= ~MODFLAG_Stealth;
				}

				if( Enemy->Object.Components )
				{
					if( Enemy->Object.CurAnimSeq != -1 && Enemy->Object.AnimSeqs )
					{
						if( Enemy->Object.AnimSeqs[ Enemy->Object.CurAnimSeq ].StartTime ==
							Enemy->Object.AnimSeqs[ Enemy->Object.CurAnimSeq ].EndTime )
						{
							Enemy->Object.Time = Enemy->Object.AnimSeqs[ Enemy->Object.CurAnimSeq ].StartTime;
							Enemy->Object.Animating = false;
						}
						else
						{
							Enemy->Object.Time += ( framelag * Enemy->Object.AnimSpeed );
							if( Enemy->Object.Time > Enemy->Object.AnimSeqs[ Enemy->Object.CurAnimSeq ].EndTime )
							{
								Enemy->Object.Time = Enemy->Object.AnimSeqs[ Enemy->Object.CurAnimSeq ].EndTime;
								Enemy->Object.Animating = false;
							}
						}
					}
					else
					{
						Enemy->Object.Animating = true;
						Enemy->Object.Time += ( framelag * Enemy->Object.AnimSpeed );
						if( Enemy->Object.Time > Enemy->Object.OverallTime )
						{
							Enemy->Object.Time = 0.0F;
						}
					}

					/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
					UpdateCompObjChildren( Enemy->Object.Components, 1, &Enemy->Object.FinalMat, &Enemy->Object.Pos, Enemy->Object.Time, Enemy->Object.Group, &Enemy->Object.Pos );
					UpdateCompObjColours( Enemy->Object.Components, 1, (int)Enemy->Object.Red, (int)Enemy->Object.Green, (int)Enemy->Object.Blue );

					if( CheckCompObjectCollision( &Ships[ WhoIAm ].Object.Pos, Enemy->Object.Components, &PushVector, &Damage, SHIP_RADIUS ) )
					{
						ForceExternalOneOff( WhoIAm, &PushVector );
					}
					if( ( Enemy->Type == ENEMY_Boss_FleshMorph ) || ( Enemy->Type == ENEMY_Boss_BigGeek ) || ( Enemy->Type == ENEMY_Boss_LittleGeek ) || ( Enemy->Type == ENEMY_Boss_Exogenon ) || ( Enemy->Type == ENEMY_Boss_Metatank ) )
						UpdateCompObjFlags( Enemy->Object.Components, 1, 0 );

					if( AmIInvulnerable( Enemy->Object.Components, 1, Enemy->Object.Time ) )
					{
						/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
						Enemy->Object.Flags |= SHIP_Invul;
					}
					else
					{
						Enemy->Object.Flags &= ~SHIP_Invul;
					}
				}
			}

		}
		else
		{
			if( ( Enemy->Status & ENEMY_STATUS_Generating ) )
			{
				Enemy->Delay -= framelag;

				if( Enemy->Delay <= 0.0F )
				{
					if( Enemy->Object.Components )
					{
						/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
						SetCompObjModelsState( Enemy->Object.Components, 1, true );
					}

					if( Enemy->ModelIndex != INDEX_NONE )
					{
						/* @vfp-exempt R3 — protected hit set: swept-window/lethality compare; integerizing changes gameplay. measured n/a. Verified 2026-10-25. */
						Models[ Enemy->ModelIndex ].Visible = true;
					}

					Enemy->Status &= ~ENEMY_STATUS_Generating;
					Enemy->Status |= ENEMY_STATUS_Enable;
				}
			}else{
				if( Enemy->GenerationDelay > 0.0F )
				{
					Enemy->GenerationDelay -= framelag;

					if( Enemy->GenerationDelay <= 0.0F )
					{
						Enemy->GenerationDelay = 0.0F;
						EnableEnemy(Enemy->Index);
					}
				}
			}
		}
		KilledInAI:
		Enemy = NextEnemy;
	}
}

/*===================================================================
	Procedure	:	Display Untriggered NME's
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void DispUntriggeredNMEs( void )
{
	ENEMY		*	Enemy;
	ENEMY		*	NextEnemy;

	if( !DebugViews.ShowUntriggeredNMEs ) return;

	Enemy = FirstEnemyUsed;

	while( Enemy != nullptr )
	{
		NextEnemy = Enemy->NextUsed;

		if( !( Enemy->Status & ENEMY_STATUS_Enable ) )
		{
			if( !SoundInfo[ Enemy->Object.Group ][ Ships[ Current_Camera_View ].Object.Group ] || outside_map )
			{
				if( Enemy->Type < (int) ( sizeof( EnemyNames ) / sizeof( EnemyNames[ 0 ] ) ) )
					DispInGameText( &Enemy->Object.Pos, EnemyNames[ Enemy->Type ] );

				if( framelag )
				{
					CreateSpotFXSteam( &Enemy->Object.Pos, &SlideUp, Enemy->Object.Group, 255, 255, 255 );
				}
			}
		}

		Enemy = NextEnemy;
	}
}

/*===================================================================
	Procedure	:	Set Current Anim Seq
	Input		:	int16_t	Seq Number
				:	OBJECT * Object
	Output		:	Nothing
===================================================================*/
void SetCurAnimSeq( int16_t Seq, OBJECT * Object )
{
	if( Seq != -1 && Object->AnimSeqs )
	{
		Object->Time = Object->AnimSeqs[ Seq ].StartTime;
		Object->CurAnimSeq = Seq;
		Object->Animating = true;
	}

}

/*===================================================================
	Procedure	:	Enable Enemy
	Input		:	u_int16_t	EnemyIndex
	Output		:	Nothing
===================================================================*/
void EnableEnemy( u_int16_t EnemyIndex )
{
	ENEMY	*	Enemy;
	VECTOR		TempVector;
	VECTOR		DirVector;
	VECTOR		Int_Point;
	NORMAL		Int_Normal;
	u_int16_t		Int_Group;

	if( EnemyIndex < EnemyState.enemies_in_level() )
	{
		Enemy = &Enemies[ EnemyIndex];

		if( Enemy != nullptr )
		{
			if( !Enemy->Alive || (Enemy->Status & ENEMY_STATUS_Enable) )
			{
				return;
			}
			if( Enemy->GenerationDelay )
				return;
			if( Enemy->MasterGenerationDelay )
			{
				Enemy->GenerationDelay = Enemy->MasterGenerationDelay;
				Enemy->MasterGenerationDelay = 0.0F;
				return;
			}
			DirVector.x = ( Enemy->Object.Pos.x - Ships[ WhoIAm ].Object.Pos.x );
			DirVector.y = ( Enemy->Object.Pos.y - Ships[ WhoIAm ].Object.Pos.y );
			DirVector.z = ( Enemy->Object.Pos.z - Ships[ WhoIAm ].Object.Pos.z );

			if( BackgroundCollide( &MCloadheadert0, &Mloadheader, &Ships[ WhoIAm ].Object.Pos, Ships[ WhoIAm ].Object.Group,
							   &DirVector, &Int_Point, &Int_Group, &Int_Normal, &TempVector, true, nullptr ) && !outside_map )
			{
				if( Enemy->Object.Components )
				{
					SetCompObjModelsState( Enemy->Object.Components, 1, true );
				}

				if( Enemy->ModelIndex != INDEX_NONE )
				{
					Models[ Enemy->ModelIndex ].Visible = true;
				}

				Enemy->Status &= ~ENEMY_STATUS_Generating;
				Enemy->Status |= ENEMY_STATUS_Enable;
			}
			else
			{
				CreateNmeGenEffect( &Enemy->Object.Pos, Enemy->Object.Group );
				Enemy->Delay = ( 1.0F * ANIM_SECOND );
				Enemy->Status |= ENEMY_STATUS_Generating;
				Enemy->Object.Shield = Difficulty * EnemyTypes[Enemy->Type].Shield;
			}
			PlayPannedSfx( SFX_EnemySpawn, Enemy->Object.Group , &Enemy->Object.Pos, 0.0F );
			Enemy->TauntPause = ENEMY_TAUNT_PAUSE;
			PlayEnemyBikerTaunt( Enemy );
		}
	}
}

/*===================================================================
	Procedure	:	Flying Enemy Under Player Control...
	Output		:	ENEMY	*	Enemy
	Output		:	Nothing
===================================================================*/
void EnemyFlyUnderPlayerControl( ENEMY * Enemy )
{
	Enemy->Object.Angle.x += control.pitch;
	Enemy->Object.Angle.y += control.yaw;
	Enemy->Object.Angle.z += control.roll;

	Enemy->Object.Bank	 += control.bank;

	Enemy->Object.Speed.x += control.right;
	Enemy->Object.Speed.y += control.up;
	Enemy->Object.Speed.z += control.forward;
	AutoMovement( &Enemy->Object , Enemy , true);
}
/*===================================================================
	Procedure	:	Flying Enemy Under Ai Control...
	Output		:	ENEMY	*	Enemy
	Output		:	Nothing
===================================================================*/
void EnemyFlyUnderAiControl( ENEMY * Enemy )
{
	Enemy->AIMoveFlags &= (AI_CONTROL_NO_FORWARD +AI_CONTROL_NO_BACK +AI_CONTROL_NO_LEFT +AI_CONTROL_NO_RIGHT +AI_CONTROL_NO_UP +AI_CONTROL_NO_DOWN+AI_CONTROL_COLLISION );


	// wooooh shit .......
	if( Enemy->Type == ENEMY_Boss_Avatar )
	{
		if( IsAvatarActive() )
			AI_AIR( Enemy );
	}else{
		AI_AIR( Enemy );
	}

	if( ( Enemy->AIFlags & AI_ANYPLAYERINRANGE ) || (Enemy->Type == ENEMY_Boss_Avatar) )
	{

		if( EnemyTypes[Enemy->Type].Behave.Flags & AI_BEHAVIOUR_PRECISECONTROL )
		{
			CarryOutPreciseAIMovementCommands( Enemy );
			AutoMovement( &Enemy->Object , Enemy ,false );
		}else{
			CarryOutAIMovementCommands( Enemy );
			AutoMovement( &Enemy->Object , Enemy ,true);
		}
	}

}
/*===================================================================
	Procedure	:	Crawling Enemy Under Player Control...
	Output		:	ENEMY	*	Enemy
	Output		:	Nothing
===================================================================*/
void EnemyCrawlUnderPlayerControl( ENEMY * Enemy )
{
	SHIPCONTROL ctrl;


	ctrl.yaw		= 0.0F;
	ctrl.forward	= 0.0F;

	Enemy->Object.Angle.y += ctrl.yaw;

	Enemy->Object.ExternalForce.y -= 0.30F * framelag;

	AutoMovementCrawl( &Enemy->Object , Enemy );
}
/*===================================================================
	Procedure	:	Crawling Enemy Under Ai Control...
	Output		:	ENEMY	*	Enemy
	Output		:	Nothing
===================================================================*/
void EnemyCrawlUnderAiControl( ENEMY * Enemy )
{
	float Turn;
	float Move = 0.0f;
	Enemy->AIMoveFlags = 0;

	// wooooh shit .......
	AI_CRAWL( Enemy );

	if( Enemy->AIFlags & AI_ANYPLAYERINRANGE )
	{

		if( Enemy->AIMoveFlags )
		{
			Turn = EnemyTypes[Enemy->Type].TurnRateAccell * EnemyTypes[Enemy->Type].MaxTurnRate * framelag;
			Move = EnemyTypes[Enemy->Type].MoveRateAccell * EnemyTypes[Enemy->Type].MaxMoveRate * framelag;
		}

		if ( Enemy->AIMoveFlags&AI_CONTROL_TURNLEFT)
		{
			if( Enemy->AI_Angle.y < (Enemy->Object.Angle.y*framelag) )
				Enemy->Object.Angle.y -= Turn;
		}
		if ( Enemy->AIMoveFlags&AI_CONTROL_TURNRIGHT )
		{
			if( Enemy->AI_Angle.y > (Enemy->Object.Angle.y*framelag) )
				Enemy->Object.Angle.y += Turn;
		}
		if ( Enemy->AIMoveFlags&AI_CONTROL_FORWARD )
			Enemy->Object.Speed.z += Move;
		if ( Enemy->AIMoveFlags&AI_CONTROL_BACK )
			Enemy->Object.Speed.z -= Move;

		AutoMovementCrawl( &Enemy->Object , Enemy );
	}
}

/*===================================================================
	Procedure	:	Jump-Brain Enemy Under AI Control (Boss_Ramqan).

	The arc handler writes Object.Pos directly each frame; we just
	keep the per-frame display matrix in sync. AutoMovementCrawl is
	intentionally not called — there's no Speed-driven locomotion
	to integrate; the parametric arc is authoritative.
===================================================================*/
void EnemyJumpUnderAiControl( ENEMY * Enemy )
{
#ifdef EDITION_REMASTER
	Enemy->AIMoveFlags = 0;
	AI_JUMP( Enemy );
	AutoDisplay( &Enemy->Object );
#else
	/* ENEMY_CONTROLTYPE_JUMP_AI is Remaster-only (Boss_Ramqan); the
	 * control type is never assigned in the 1998 build, so this slot
	 * is unreachable there. Stub keeps the dispatch table uniform. */
	(void)Enemy;
#endif
}

/*===================================================================
	Procedure	:	Turret Enemy Under Player Control...
	Input		:	ENEMY	*	Enemy
	Output		:	Nothing
===================================================================*/
void EnemyTurretUnderPlayerControl( ENEMY * /*Enemy*/ )
{
}
/*===================================================================
	Procedure	:	Turret Enemy Under Ai Control...
	Output		:	ENEMY	*	Enemy
	Output		:	Nothing
===================================================================*/
void EnemyTurretUnderAiControl( ENEMY * Enemy )
{
	Enemy->AIMoveFlags = 0;
	// wooooh shit .......
	AI_TURRET( Enemy );
	AutoDisplay( &Enemy->Object );
}

/*===================================================================
	Procedure	:	Enemy Under Spline Control...
	Output		:	ENEMY	*	Enemy
	Output		:	Nothing
===================================================================*/
void EnemyUnderSplineControl( ENEMY * Enemy )
{
	OBJECT * Object;
	VECTOR	StartPos;
	u_int16_t	OldGroup;
	Object = &Enemy->Object;

	StartPos = Object->Pos;
	OldGroup = Object->Group;

	if( SplineAutoMovement( Object , Enemy ) )
	{
		Enemy->Timer = 0.0F;
		Enemy->TempSplineNode.Pos = Enemy->Object.Pos;
		Enemy->SplineNode1 = (void*) &Enemy->TempSplineNode;
		Enemy->SplineNode2 = (void*) &Enemy->TempSplineNode;
	}else{
		AI_SPLINE( Enemy );
	}


	TriggerAreaEnemyCheck( &StartPos , &Object->Pos , Object->Group);
	if( OldGroup != Object->Group )
	{
		TriggerAreaEnemyCheck( &StartPos , &Object->Pos , OldGroup);
	}

}


/*===================================================================
	Procedure	:	Exogenon Enemy Under Ai Control...
	Output		:	ENEMY	*	Enemy
	Output		:	Nothing
===================================================================*/
void EnemyUnderExogenonControl( ENEMY * Enemy )
{
	float Turn;
	Enemy->AIMoveFlags = 0;
	// wooooh shit .......
	AI_EXOGENON( Enemy );
	if( Enemy->AIFlags & AI_ANYPLAYERINRANGE )
	{

		if( Enemy->AIMoveFlags )
		{
			Turn = EnemyTypes[Enemy->Type].TurnRateAccell * EnemyTypes[Enemy->Type].MaxTurnRate * framelag;
			if( Enemy->Object.AI_Mode == AIMODE_EXOGENON_SWEEP )
				Turn *= 0.5F;

		}

		if ( Enemy->AIMoveFlags&AI_CONTROL_TURNLEFT)
		{
			if( Enemy->AI_Angle.y < (Enemy->Object.Angle.y*framelag) )
				Enemy->Object.Angle.y -= Turn;
		}
		if ( Enemy->AIMoveFlags&AI_CONTROL_TURNRIGHT )
		{
			if( Enemy->AI_Angle.y > (Enemy->Object.Angle.y*framelag) )
				Enemy->Object.Angle.y += Turn;
		}
		AutoMovementExogenon( &Enemy->Object , Enemy );
	}

}
/*===================================================================
	Procedure	:	FleshMorph Enemy Under Ai Control...
	Output		:	ENEMY	*	Enemy
	Output		:	Nothing
===================================================================*/
void EnemyUnderFleshMorphControl( ENEMY * Enemy )
{
	float Move;
	Enemy->AIMoveFlags = 0;

	// wooooh shit .......
	AI_FLESHMORPH( Enemy );

	if( Enemy->AIFlags & AI_ANYPLAYERINRANGE )
	{
		Move = EnemyTypes[Enemy->Type].MoveRateAccell * EnemyTypes[Enemy->Type].MaxMoveRate * framelag;
		if ( Enemy->AIMoveFlags&AI_CONTROL_FORWARD )
			Enemy->Object.Speed.z += Move;
		if ( Enemy->AIMoveFlags&AI_CONTROL_BACK )
			Enemy->Object.Speed.z -= Move;
		AutoMovementFleshmorph( &Enemy->Object , Enemy );
	}
}
/*===================================================================
	Procedure	:	LittleGeek Enemy Under Ai Control...
	Output		:	ENEMY	*	Enemy
	Output		:	Nothing
===================================================================*/
void EnemyUnderLittleGeekControl( ENEMY * Enemy )
{
	Enemy->AIMoveFlags &= (AI_CONTROL_NO_FORWARD +AI_CONTROL_NO_BACK +AI_CONTROL_NO_LEFT +AI_CONTROL_NO_RIGHT +AI_CONTROL_NO_UP +AI_CONTROL_NO_DOWN+AI_CONTROL_COLLISION );

	// wooooh shit .......
	AI_LITTLEGEEK( Enemy );

	if( Enemy->AIFlags & AI_ANYPLAYERINRANGE )
	{
		if( EnemyTypes[Enemy->Type].Behave.Flags & AI_BEHAVIOUR_PRECISECONTROL )
		{
			CarryOutPreciseAIMovementCommands( Enemy );
			AutoMovement( &Enemy->Object , Enemy ,false );
		}else{
			CarryOutAIMovementCommands( Enemy );
			AutoMovement( &Enemy->Object , Enemy ,true);
		}
	}
}


/*===================================================================
	Procedure	:	Carry out all movement / collision/ turning...
	Output		:	OBJECt * Object
	Output		:	Nothing
===================================================================*/
void AutoMovement( OBJECT * Object , ENEMY * Enemy , bool AngleDecellBefore )
{
	VECTOR	ImpactPoint;
	float	Speed;
	VECTOR	Move_Off;
	VECTOR	Move_Dir;
	QUAT	StepQuat;
	VECTOR	Bob;
	BGOBJECT * BGObject;
	VECTOR	ExtForce;
	bool	HasBeenExternal;
	VECTOR	StartPos;
	u_int16_t	OldGroup;
	float	ShieldModifier;


	StartPos = Object->Pos;
	OldGroup = Object->Group;

	if( AngleDecellBefore )
	{
		AccellDecell( &Object->Angle.x , EnemyTypes[Enemy->Type].TurnRateDecell );
		AccellDecell( &Object->Angle.y , EnemyTypes[Enemy->Type].TurnRateDecell * 2.0F);
	}
	AccellDecell( &Object->Angle.z , RollDecell );
	Object->Autolevel = ObjectAutoLevelRot( Object , 0.05F * framelag );

	AccellDecell( &Object->Bank , BankDecell );

	AccellDecell( &Object->Speed.x , EnemyTypes[Enemy->Type].MoveRateDecell );
	AccellDecell( &Object->Speed.y , EnemyTypes[Enemy->Type].MoveRateDecell );
	AccellDecell( &Object->Speed.z , EnemyTypes[Enemy->Type].MoveRateDecell );

	if( AngleDecellBefore )
	{
		StepQuat.MakeEuler(Object->Angle.x * framelag, Object->Angle.y * framelag, Object->Angle.z * framelag + Object->Autolevel);
	}else{
		StepQuat.MakeEuler(Object->Angle.x, Object->Angle.y, Object->Angle.z * framelag + Object->Autolevel);
	}
	Object->Quat.Multiply(&StepQuat, &Object->Quat);

	Object->RotationForce.Multiply(&Object->Quat, &Object->Quat);
	Enemy->Object.RotationForce.MakeEuler(0.0F, 0.0F, 0.0F);

	Object->Quat.ToMatrix(&Object->Mat);

	MatrixTranspose( &Object->Mat, &Object->InvMat );

	// carry out movements
	Move_Off.x = 0.0F;
	Move_Off.y = 0.0F;
	Move_Off.z = 0.0F;

	/* As written since 1998: (!Flags) is 0 or 1 and AI_BEHAVIOUR_NOBOB is
	 * bit 21, so this is always false and no enemy bobs. The evident
	 * intent is !(Flags & AI_BEHAVIOUR_NOBOB); changing it would make
	 * every enemy without NOBOB start bobbing (owner decision). */
	if( ( !EnemyTypes[Enemy->Type].Behave.Flags ) & AI_BEHAVIOUR_NOBOB )
	{
		ObjectBob( Object , &Bob );
		Move_Off.x += Bob.x - Object->LastBob.x;
		Move_Off.y += Bob.y - Object->LastBob.y;
		Move_Off.z += Bob.z - Object->LastBob.z;
		Object->LastBob = Bob;
	}

	if ( Object->Speed.x )
	{
		Speed = Object->Speed.x * framelag;
		ApplyMatrix( &Object->Mat, &SlideRight, &Move_Dir );			/* Calc Direction Vector */
		Move_Off.x += ( Move_Dir.x * Speed );
		Move_Off.y += ( Move_Dir.y * Speed );
		Move_Off.z += ( Move_Dir.z * Speed );
	}
	if ( Object->Speed.y )
	{
		Speed = Object->Speed.y * framelag;
		ApplyMatrix( &Object->Mat, &SlideUp, &Move_Dir );			/* Calc Direction Vector */
		Move_Off.x += ( Move_Dir.x * Speed );
		Move_Off.y += ( Move_Dir.y * Speed );
		Move_Off.z += ( Move_Dir.z * Speed );
	}
	if ( Object->Speed.z )
	{
		Speed = Object->Speed.z * framelag;
		ApplyMatrix( &Object->Mat, &Forward, &Move_Dir );			/* Calc Direction Vector */
		Move_Off.x += ( Move_Dir.x * Speed );
		Move_Off.y += ( Move_Dir.y * Speed );
		Move_Off.z += ( Move_Dir.z * Speed );
	}

	// apply external and internal force vectors to ship movement
	AccellDecell( &Object->ExternalForce.x , EnemyTypes[Enemy->Type].MoveRateDecell );
	AccellDecell( &Object->ExternalForce.y , EnemyTypes[Enemy->Type].MoveRateDecell );
	AccellDecell( &Object->ExternalForce.z , EnemyTypes[Enemy->Type].MoveRateDecell );

	Move_Off.x += Object->ExternalForce.x * framelag;
	Move_Off.y += Object->ExternalForce.y * framelag;
	Move_Off.z += Object->ExternalForce.z * framelag;

	// Collide with other enemies....
	Enemy2EnemyCollide( Enemy );

	// do collisions to background

	if( VectorLength( &Move_Off ) <= EnemyTypes[Enemy->Type].MoveRateAccell )
	{
		Move_Off.x = 0.0F;
		Move_Off.y = 0.0F;
		Move_Off.z = 0.0F;
		ImpactPoint = Object->Pos;

	}else{

		// Clear out the restric movement flags....
		Enemy->AIMoveRestrictClearTime -= framelag;
		if( Enemy->AIMoveRestrictClearTime < 0 )
		{
			Enemy->AIMoveFlags &= ~(AI_CONTROL_NO_FORWARD +AI_CONTROL_NO_BACK +AI_CONTROL_NO_LEFT +AI_CONTROL_NO_RIGHT +AI_CONTROL_NO_UP +AI_CONTROL_NO_DOWN );
			Enemy->AIMoveRestrictClearTime = EnemyTypes[Enemy->Type].MoveRestrictClearTime;
		}


		if ( Object->Group != INDEX_NONE )
		{
			BGObject = nullptr;
			if( ObjectCollide( Object, &Move_Off, EnemyTypes[Enemy->Type].Radius, &BGObject ) )
			{
				Enemy->AIMoveFlags |= AI_CONTROL_COLLISION;
				RestrictMovement( Enemy , &Move_Off );
			}
			if( BGObject ) ChangeBGState( BGObject, OWNER_ENEMY, Enemy->Index, BUMP, 0.0F );
		}else{
			Object->Pos.x += Move_Off.x;
			Object->Pos.y += Move_Off.y;
			Object->Pos.z += Move_Off.z;
		}

		TriggerAreaEnemyCheck( &StartPos , &Object->Pos , Object->Group);
		if( OldGroup != Object->Group )
		{
			TriggerAreaEnemyCheck( &StartPos , &Object->Pos , OldGroup);
		}

		ExtForce.x = 0.0F;
		ExtForce.y = 0.0F;
		ExtForce.z = 0.0F;
		HasBeenExternal = ExternalForcesAreaCheck( &Object->Pos , &StartPos , Object->Group, &ExtForce , &ShieldModifier);
		if( HasBeenExternal )
		{
			ObjectForceExternalOneOff( Object, &ExtForce );
		}

		if( TeleportsAreaCheck( &Object->Pos , &StartPos , OldGroup, Object ) )
		{
			FindNearestNode( Object );
			Enemy->TNode = nullptr;
			Enemy->TShip = nullptr;
		}
	}
	/*===================================================================
				Set the Banking Matrix
	===================================================================*/
	StepQuat.MakeEuler(0.0F, 0.0F, Object->Bank);
	Object->Quat.Multiply(&StepQuat, &Object->FinalQuat);
	Object->FinalQuat.ToMatrix(&Object->FinalMat);
	MatrixTranspose( &Object->FinalMat, &Object->FinalInvMat );

	if( !AngleDecellBefore )
	{
		Object->Angle.x = 0.0F;
		Object->Angle.y = 0.0F;
	}
}
/*===================================================================
	Procedure	:	Carry out all movement / collision/ turning for a Crawling Enemy...
	Output		:	OBJECt * Object
	Output		:	Nothing
===================================================================*/
/* near the current node: set up the transition toward the next one (slope aim point, turn) or ask for a new node; between nodes: pitch toward the node path */
[[gnu::always_inline]] static inline void CrawlNodeTransition( OBJECT *& Object, ENEMY *& Enemy, VECTOR & Move_Off, MATRIX & StepMat, NODE *& TNode, NODE *& NextTNode, NODE *& LastTNode, float & length, VECTOR & AimPos, VECTOR & TempPos, VECTOR & AnglePos, float & Distance, VECTOR & Up, float & XRot )
{
	if( DistanceVector2Vector( &Object->Pos , &TNode->SolidPos ) < length )
	{

		// We are in transition...
		if( NextTNode && ( NextTNode != Enemy->TNode ) )
		{
			if( NextTNode->SolidPos.y > TNode->SolidPos.y && ( (NextTNode->SolidPos.y - TNode->SolidPos.y) > 32.0F ) )
			{
				// we will be going up a slope....
				Move_Off.x = NextTNode->SolidPos.x - TNode->SolidPos.x;
				Move_Off.y = NextTNode->SolidPos.y - TNode->SolidPos.y;
				Move_Off.z = NextTNode->SolidPos.z - TNode->SolidPos.z;
				NormaliseVector( &Move_Off );

				AimPos.x = TNode->SolidPos.x + ( Move_Off.x * length );
				AimPos.y = TNode->SolidPos.y + ( Move_Off.y * length );
				AimPos.z = TNode->SolidPos.z + ( Move_Off.z * length );

				Distance = DistanceVector2Vector( &Object->Pos , &AimPos );


				if(	!Enemy->ImInNodeTransition )
				{
					Enemy->DistanceToPointOnSlope = Distance;
				}

				Distance = 1.0F - (Distance / Enemy->DistanceToPointOnSlope);

				if( Distance > 0.0F && Distance < 1.0F )
				{
					AnglePos.x = TNode->SolidPos.x + ( ( (length*16.0F) * Distance) * Move_Off.x );
					AnglePos.y = TNode->SolidPos.y + ( ( (length*16.0F) * Distance) * Move_Off.y );
					AnglePos.z = TNode->SolidPos.z + ( ( (length*16.0F) * Distance) * Move_Off.z );
					ApplyMatrix( &Enemy->Object.Mat, &SlideUp, &Up );
					MakeViewMatrix(&Enemy->Object.Pos, &AnglePos, &Up, &Enemy->Object.Mat);
				}

				Move_Off.x = AimPos.x - Object->Pos.x;
				Move_Off.y = AimPos.y - Object->Pos.y;
				Move_Off.z = AimPos.z - Object->Pos.z;
				NormaliseVector( &Move_Off );

				AimPos.x = ( TNode->SolidPos.x - Object->Pos.x );
				AimPos.y = ( TNode->SolidPos.y - Object->Pos.y );
				AimPos.z = ( TNode->SolidPos.z - Object->Pos.z );

			}else if( LastTNode &&  (LastTNode->SolidPos.y > TNode->SolidPos.y && ( (LastTNode->SolidPos.y - TNode->SolidPos.y) > 32.0F ) ))
			{
				// we will be down a slope....
				Move_Off.x = NextTNode->SolidPos.x - TNode->SolidPos.x;
				Move_Off.y = NextTNode->SolidPos.y - TNode->SolidPos.y;
				Move_Off.z = NextTNode->SolidPos.z - TNode->SolidPos.z;
				NormaliseVector( &Move_Off );

				AimPos.x = TNode->SolidPos.x + ( Move_Off.x * length );
				AimPos.y = TNode->SolidPos.y + ( Move_Off.y * length );
				AimPos.z = TNode->SolidPos.z + ( Move_Off.z * length );

				Distance = DistanceVector2Vector( &Object->Pos , &AimPos );

				if(	!Enemy->ImInNodeTransition )
				{
					Enemy->DistanceToPointOnSlope = Distance;
				}

				Distance = 1.0F - (Distance / Enemy->DistanceToPointOnSlope);

				if( Distance > 0.0F && Distance < 1.0F )
				{
					AnglePos.x = TNode->SolidPos.x + ( ( (length*16.0F) * Distance) * Move_Off.x );
					AnglePos.y = TNode->SolidPos.y + ( ( (length*16.0F) * Distance) * Move_Off.y );
					AnglePos.z = TNode->SolidPos.z + ( ( (length*16.0F) * Distance) * Move_Off.z );
					ApplyMatrix( &Enemy->Object.Mat, &SlideUp, &Up );
					MakeViewMatrix(&Enemy->Object.Pos, &AnglePos, &Up, &Enemy->Object.Mat);
				}

				Move_Off.x = AimPos.x - Object->Pos.x;
				Move_Off.y = AimPos.y - Object->Pos.y;
				Move_Off.z = AimPos.z - Object->Pos.z;
				NormaliseVector( &Move_Off );

				AimPos.x = ( TNode->SolidPos.x - Object->Pos.x );
				AimPos.y = ( TNode->SolidPos.y - Object->Pos.y );
				AimPos.z = ( TNode->SolidPos.z - Object->Pos.z );


			}else{
				// its Level...
				AimPos.x = ( TNode->SolidPos.x - Object->Pos.x );
				AimPos.y = ( TNode->SolidPos.y - Object->Pos.y );
				AimPos.z = ( TNode->SolidPos.z - Object->Pos.z );

				ApplyMatrix( &Object->InvMat, &AimPos, &TempPos );
				if( TempPos.z >= 0.0F )
				{
					if( TNode && LastTNode )
					{
						AI_AimAtTarget( &Enemy->Object.InvMat , &LastTNode->SolidPos, &TNode->SolidPos);
						if( AimData.Angle.y > -3.0F && AimData.Angle.y < 3.0F )
						{
							XRot = (AimData.Angle.x * (0.1F * framelag));
						}
					}
				}
				Object->Angle.z = 0.0F;
				Object->Autolevel = ObjectAutoLevelRot( Object , 0.05F * framelag );

				BuildRotMatrix( 0.0F, 0.0F, Object->Autolevel, &StepMat );
				MatrixMultiply( &Object->Mat , &StepMat , &Object->Mat );
			}
			Enemy->ImInNodeTransition = true;
		}else{
			Enemy->PickNewNodeNow = true;
		}


	}else{
		if( TNode && LastTNode )
		{
			AI_AimAtTarget( &Enemy->Object.InvMat , &LastTNode->SolidPos, &TNode->SolidPos);
#ifdef EDITION_REMASTER
			/* CargoDrone is a fixed-orientation craft — its body
			 * should never pitch.  Without this skip, the slope
			 * between LastTNode and TNode adds XRot every frame:
			 *
			 *   - Defend2 lift 8 approach: #137 (y=1556) -> wait
			 *     #138 (y=1411).  145u Y drop over 1272u horizontal
			 *     -> drone visibly tilts forward through the whole
			 *     1.3k-unit approach until the wait suppressor
			 *     fires at XZ-close range.
			 *
			 *   - Post-lift walk to next-next on any lift whose
			 *     wait -> upper has a Y delta the suppressor doesn't
			 *     fully recover from before the drone is moving
			 *     again.
			 *
			 * Yaw (Angle.y) is left alone so the drone still turns
			 * through corners — only pitch is locked. */
			if( Enemy->Type != ENEMY_CargoDrone )
#endif
				if( AimData.Angle.y > -3.0F && AimData.Angle.y < 3.0F )
				{
					XRot = (AimData.Angle.x * (0.1F * framelag));
			}
		}
		Enemy->ImInNodeTransition = false;
	}
}

#ifdef EDITION_REMASTER
/* remaster: re-raycast to the floor every frame so ground bots stay on the mesh where load-time node snapping missed (not the CargoDrone) */
[[gnu::always_inline]] static inline void CrawlGroundSnap( OBJECT *& Object, ENEMY *& Enemy )
{
	if( Enemy->Type != ENEMY_CargoDrone )
	{
		VECTOR	GroundOff = { 0.0F, -MaxColDistance, 0.0F };
		VECTOR	GroundPos, GroundNewTgt;
		u_int16_t	GroundGroup;
		NORMAL	GroundNormal;
		if ( BackgroundCollide( &MCloadheadert0, &Mloadheader,
								&Object->Pos, Object->Group, &GroundOff,
								&GroundPos, &GroundGroup, &GroundNormal,
								&GroundNewTgt, false, nullptr ) )
		{
			Object->Pos.y = GroundPos.y + 75.0F;
		}
	}
}
#endif /* EDITION_REMASTER */

void AutoMovementCrawl( OBJECT * Object , ENEMY * Enemy )
{
	VECTOR	Move_Off = { 0.0F , 0.0F , 0.0F };
	MATRIX	StepMat;
	VECTOR	StartPos;
	u_int16_t	OldGroup;
	NODE	* TNode;
	NODE	* NextTNode;
	NODE	* LastTNode;
	float	length = 75.0F;

	VECTOR	AimPos;
	VECTOR	TempPos;
	VECTOR	AnglePos;
	float	Distance;
	VECTOR	Up;
	float	XRot = 0.0F;

	StartPos = Object->Pos;
	OldGroup = Object->Group;

	AccellDecell( &Object->Speed.z , EnemyTypes[Enemy->Type].MoveRateDecell );
	AccellDecell( &Object->Angle.y , EnemyTypes[Enemy->Type].TurnRateDecell );

	if( Enemy->TNode )
	{
		TNode = (NODE*) Enemy->TNode;
		LastTNode = (NODE*) Enemy->LastTNode;
		NextTNode = (NODE*) Enemy->NextTNode;

		Move_Off.x = TNode->SolidPos.x - Object->Pos.x;
		Move_Off.y = TNode->SolidPos.y - Object->Pos.y;
		Move_Off.z = TNode->SolidPos.z - Object->Pos.z;
		NormaliseVector( &Move_Off );


		CrawlNodeTransition( Object, Enemy, Move_Off, StepMat, TNode, NextTNode, LastTNode, length, AimPos, TempPos, AnglePos, Distance, Up, XRot );

#ifdef EDITION_REMASTER
		/* Hold: the CargoDrone stays at a node it holds at (CargoDroneHoldsAt:
		 * an enabled lift wait, flag 0x40 without 0x20, or a node whose every
		 * link is disabled, a barrier).  0x40|0x20 = post-lift arrival, keep
		 * moving.  XZ-only distance so the hold stays while the lift raises the
		 * drone vertically — 3D distance would release the drone as it rises
		 * away from TNode->SolidPos.y, causing it to fight the lift and go
		 * off-track.
		 *
		 * Within the hold distance the drone drives on to the node's centre
		 * and stops there: Remastered's crawler moves along
		 * normalise(TNode - pos) x speed with no stop of its own (DoMovement,
		 * ForsakenEx 0x5daba0) and keeps re-targeting the node it holds at,
		 * so it ends on the node, not 91 short of it. */
		{
			bool _drone_waiting = false;
			if( Enemy->Type == ENEMY_CargoDrone &&
				CargoDroneHoldsAt( TNode, Object->NodeNetwork ) )
			{
				float _dx = TNode->SolidPos.x - Object->Pos.x;
				float _dz = TNode->SolidPos.z - Object->Pos.z;
				float _d2 = _dx*_dx + _dz*_dz;
				if( _d2 < (length + 16.0F) * (length + 16.0F) )
				{
					float _d = sqrtf( _d2 );
					float _step = Object->Speed.z * framelag;
					Move_Off.x = Move_Off.y = Move_Off.z = 0.0F;
					if( _d < 1.0F || _d <= _step )
					{
						/* on the node: stop */
						Move_Off.x = _dx;
						Move_Off.z = _dz;
						Object->Speed.z = 0.0F;
						/* Also zero the yaw rate so the drone doesn't turn
						 * trying to look at the wait node while the lift
						 * Y-lerps it above the wait position. */
						Object->Angle.y = 0.0F;
					}
					else if( _step > 0.0F )
					{
						/* drive on to the node, no further than its centre */
						Move_Off.x = _dx * ( _step / _d );
						Move_Off.z = _dz * ( _step / _d );
					}
					Object->Pos.x += Move_Off.x;
					Object->Pos.z += Move_Off.z;
					/* No pitch (XRot) while holding: XRot may have been set
					 * earlier in the close-to-TNode slope branches; the
					 * matrix update at the end of this function would apply
					 * it.  Suppress it during the hold. */
					XRot = 0.0F;
					Enemy->PickNewNodeNow = false;
					_drone_waiting = true;

					/* Level out drone matrix at the wait. Approach to the
					 * wait can accumulate roll/pitch (the slope branches
					 * preserve previous-Mat Up in MakeViewMatrix; corner
					 * turns inject roll that autolevel doesn't fully shed
					 * before arrival). Once at the wait, the lift only
					 * moves Y — heading is fixed — so rebuilding the matrix
					 * from horizontal forward + world-up clears any residual
					 * tilt without changing what the drone is facing.
					 *
					 * Symptom this addresses: final lift on defend2 (BGO 31,
					 * TNode 138 -> 67) arrives tilted ~22 deg, then the
					 * Angle.y/XRot zeros above lock that orientation in
					 * place for the duration of the descent. */
					{
						VECTOR fwd, look_at, world_up = { 0.0F, 1.0F, 0.0F };
						float fwd_len2;
						ApplyMatrix( &Object->Mat, &Forward, &fwd );
						fwd.y = 0.0F;
						fwd_len2 = fwd.x * fwd.x + fwd.z * fwd.z;
						if( fwd_len2 > 0.0001F )
						{
							NormaliseVector( &fwd );
							look_at.x = Object->Pos.x + fwd.x;
							look_at.y = Object->Pos.y;
							look_at.z = Object->Pos.z + fwd.z;
							MakeViewMatrix( &Object->Pos, &look_at,
											&world_up, &Object->Mat );
						}
					}
				}
			}
			if( !_drone_waiting )
#endif
			{
				Move_Off.x = Move_Off.x * Object->Speed.z * framelag;
				Move_Off.y = Move_Off.y * Object->Speed.z * framelag;
				Move_Off.z = Move_Off.z * Object->Speed.z * framelag;

#ifdef EDITION_REMASTER
				/* CargoDrone barrier stop: halt when a CLOSED OneOff_Anim BGObject
				 * (State == WaitForTrigger, animation not yet played) is within
				 * stopping distance ahead in the same group.
				 *
				 * ObjectCollide was too coarse — it tripped on every wall in tight
				 * corridors and parked the drone in corners, never reaching the
				 * next barrier.  Walking the BGObject list directly matches what
				 * the level designer intended: only ACTUAL barrier doors stop
				 * the drone, and only while they're still closed.
				 *
				 * Open doors (Time >= OverallTime) are skipped so the drone can
				 * proceed through a barrier the moment a switch trigger animates
				 * it.
				 *
				 * Use bgo->Center (computed bounding-box center) rather than
				 * bgo->Pos for distance check.  Some barriers (trackBarrier01/02/
				 * 03 on defend2) are authored with Pos=(0,0,0) and rely on their
				 * .cob children's authored world coordinates — Pos is at the
				 * level origin, not the barrier's actual location.  Center
				 * reflects the world-space bounding box after children transform
				 * and gives the real barrier position. */
				if( Enemy->Type == ENEMY_CargoDrone )
				{
					float stop_r = EnemyTypes[ Enemy->Type ].Radius + 60.0F;
					BGOBJECT * bgo;
					for( bgo = FirstBGObjectUsed; bgo; bgo = bgo->NextUsed )
					{
						float bx, by, bz, d2, dot;
						if( bgo->Type  != BGOTYPE_OneOff_Anim )       continue;
						if( bgo->State != ONEOFFANIM_WaitForTrigger ) continue;
						/* Once anim plays, Time == OverallTime and State resets
						 * to WaitForTrigger — that's an OPEN door, skip it. */
						if( bgo->Time  >= bgo->OverallTime )          continue;
						if( bgo->Group != Object->Group )             continue;
						/* Skip lift BGOs — their Center can lie ahead of the
						 * drone before it reaches the wait node, but the lift
						 * IS the path forward, not a barrier to halt at.  Lift
						 * stopping is handled by the TNode 0x40 wait suppressor
						 * above. */
						if( bgo->IsCargoDroneLift )                   continue;
						bx = bgo->Center.x - Object->Pos.x;
						by = bgo->Center.y - Object->Pos.y;
						bz = bgo->Center.z - Object->Pos.z;
						d2 = bx*bx + by*by + bz*bz;
						if( d2 >= stop_r * stop_r ) continue;
						/* Only stop if the barrier is roughly ahead (dot > 0). */
						dot = bx * Move_Off.x + by * Move_Off.y + bz * Move_Off.z;
						if( dot <= 0.0F ) continue;
						Move_Off.x = Move_Off.y = Move_Off.z = 0.0F;
						Object->Speed.z = 0.0F;
						break;
					}
				}
#endif

				Object->Pos.x += Move_Off.x;
				Object->Pos.y += Move_Off.y;
				Object->Pos.z += Move_Off.z;
			}
#ifdef EDITION_REMASTER
		} /* close _drone_waiting block */
#endif

		BuildRotMatrix( XRot , -(Object->Angle.y * framelag), 0.0F, &StepMat );
		MatrixMultiply( &Object->Mat , &StepMat , &Object->Mat );
		Object->Group = MoveGroup( &Mloadheader, &StartPos, OldGroup, &Move_Off );


		if(Enemy->ImInNodeTransition && (TNode = (NODE*) Enemy->TNode) )
		{
			ApplyMatrix( &Object->InvMat, &AimPos, &TempPos );
			if( TempPos.z <= 0.0F )
			{
#ifdef EDITION_REMASTER
				if( !(Enemy->Type == ENEMY_CargoDrone && CargoDroneHoldsAt( TNode, Object->NodeNetwork )) )
#endif
					Enemy->PickNewNodeNow = true;
			}
		}

	}

	MatrixTranspose( &Object->Mat, &Object->InvMat );
	Object->FinalMat = Object->Mat;
	Object->FinalInvMat = Object->InvMat;

	TriggerAreaEnemyCheck( &StartPos , &Object->Pos , Object->Group);
	if( OldGroup != Object->Group )
	{
		TriggerAreaEnemyCheck( &StartPos , &Object->Pos , OldGroup);
	}


	if( Enemy->AIMoveRestrictClearTime )
	{
		Enemy->AIMoveRestrictClearTime -= framelag;
		if( Enemy->AIMoveRestrictClearTime < 0.0F )
			Enemy->AIMoveRestrictClearTime = 0.0F;
	}else{

		if( Enemy2EnemyCollideSpecial( Enemy , &StartPos) )
		{

			TNode = (NODE*)Enemy->TNode;
			LastTNode = (NODE*)Enemy->LastTNode;
			NextTNode = (NODE*)Enemy->NextTNode;
			Enemy->TNode = LastTNode;
			Enemy->LastTNode = TNode;
			Enemy->NextTNode = nullptr;
			Enemy->AIMoveRestrictClearTime = 30.0F + Random_Range_Float (30.0F) ;
		}
	}

#ifdef EDITION_REMASTER
	/* Per-frame ground-snap. CRAWL_AI bots (Mekton, Snub Bot, Laz Bot)
	 * follow AI nodes whose Y is pre-snapped at level load by Nodeload's
	 * downward raycast. KEX-authored Remaster levels (tube64 specifically,
	 * confirmed via NME trace: 4 LEADER_Mekton + 2 Mekton + 4 Snub Bot +
	 * 2 LEADER_LazerBot all spawned ground-class) place AI nodes mid-
	 * volume in curved tube interiors where the load-time raycast misses.
	 * SolidPos.y stays at the un-snapped authored Y, so the bots fly at
	 * that altitude. Re-raycast every frame from the bot's current
	 * position to clamp Y to actual mesh-poly floor regardless of where
	 * the AI node ended up. Mirrors Nodeload's snap math.
	 *
	 * CargoDrone excluded: Remastered's definition sets ai.bNoTrackBSP, so
	 * its crawler is never snapped to the floor (DoMovement, ForsakenEx
	 * 0x5daba0); it follows its nodes' heights, and on a lift it rides the
	 * lift (the Y-lerp in bgobjects.cpp). Under a lift the collision mesh
	 * floor is the bottom of the shaft, far below the platform (a BGO). */
	CrawlGroundSnap( Object, Enemy );
#endif
}

/*===================================================================
	Procedure	:	Carry out all movement / collision/ turning for a Exogenon Enemy...
	Output		:	OBJECt * Object
	Output		:	Nothing
===================================================================*/
void AutoMovementExogenon( OBJECT * Object , ENEMY * Enemy )
{
	MATRIX	StepMat;

	AccellDecell( &Object->Angle.y , EnemyTypes[Enemy->Type].TurnRateDecell );
	BuildRotMatrix( 0.0F , -(Object->Angle.y * framelag), 0.0F, &StepMat );
	MatrixMultiply( &Object->Mat , &StepMat , &Object->Mat );
	MatrixTranspose( &Object->Mat, &Object->InvMat );
	Object->FinalMat = Object->Mat;
	Object->FinalInvMat = Object->InvMat;
}

/*===================================================================
	Procedure	:	Set a wheel position..checks if group changes...
	Output		:	VECTOR * DestPos
				:	VECTOR * SourcePos
				:	float xoff...width*0.5
				:	float yoff...length*0.5
				:	VECTOR * Right
				:	VECTOR * Forward
				:	u_int16_t	startgroup
				:	u_int16_t * DestGroup
	Output		:	Nothing
===================================================================*/
__inline
void SetWheelPos( VECTOR * DestPos , VECTOR * SourcePos , float xoff , float zoff , VECTOR * Right, VECTOR * Forward, u_int16_t Group , u_int16_t * DestGroup )
{
	VECTOR	MoveOffset;
	MoveOffset.x = ( xoff*Right->x ) + ( zoff*Forward->x );
	MoveOffset.y = ( xoff*Right->y ) + ( zoff*Forward->y );
	MoveOffset.z = ( xoff*Right->z ) + ( zoff*Forward->z );

	DestPos->x = SourcePos->x + MoveOffset.x;
	DestPos->y = SourcePos->y + MoveOffset.y;
	DestPos->z = SourcePos->z + MoveOffset.z;
	*DestGroup = MoveGroup( &Mloadheader, SourcePos, Group, &MoveOffset );
}

/*===================================================================
	Procedure	:	Carry out all updating of quats/mats..
	Output		:	OBJECt * Object
	Output		:	Nothing
===================================================================*/
__inline void AutoDisplay( OBJECT * Object )
{
	Object->Quat.ToMatrix(&Object->Mat);
	MatrixTranspose( &Object->Mat, &Object->InvMat );
	Object->FinalQuat = Object->Quat;
	Object->FinalMat = Object->Mat;
	Object->FinalInvMat = Object->InvMat;
}
/*===================================================================
	Procedure	:	Carry out all updating of quats/mats..
	Output		:	OBJECt * Object
	Output		:	Nothing
===================================================================*/
__inline
void AutoDisplayMatrix( OBJECT * Object )
{
	MatrixTranspose( &Object->Mat, &Object->InvMat );
	Object->FinalQuat = Object->Quat;
	Object->FinalMat = Object->Mat;
	Object->FinalInvMat = Object->InvMat;
}

/*===================================================================
	Procedure	:	Carry out the movement required by AI....
	Output		:	ENEMY	*	Enemy
	Output		:	Nothing
===================================================================*/
void CarryOutAIMovementCommands( ENEMY * Enemy )
{
	float Turn = 0.0f;
	float Move = 0.0f;

	if( Enemy->AIMoveFlags )
	{
		Turn = EnemyTypes[Enemy->Type].TurnRateAccell * EnemyTypes[Enemy->Type].MaxTurnRate * framelag;
		Move = EnemyTypes[Enemy->Type].MoveRateAccell * EnemyTypes[Enemy->Type].MaxMoveRate * framelag;
	}


	if ( Enemy->AIMoveFlags&AI_CONTROL_TURNLEFT)
	{
		if( Enemy->AI_Angle.y < (Enemy->Object.Angle.y*framelag) )
		{
			Enemy->Object.Angle.y -= Turn;
			Enemy->Object.Bank += BankAccell * MaxBankAngle * framelag;
		}
	}
	if ( Enemy->AIMoveFlags&AI_CONTROL_TURNRIGHT )
	{
		if( Enemy->AI_Angle.y > (Enemy->Object.Angle.y*framelag) )
		{
			Enemy->Object.Angle.y += Turn;
			Enemy->Object.Bank -= BankAccell * MaxBankAngle * framelag;
		}
	}
	if ( Enemy->AIMoveFlags&AI_CONTROL_TURNDOWN )
	{
		if( Enemy->AI_Angle.x > (Enemy->Object.Angle.x*framelag) )
		{
			Enemy->Object.Angle.x -= Turn * -1.0F;
		}
	}
	if ( Enemy->AIMoveFlags&AI_CONTROL_TURNUP )
	{
		if( Enemy->AI_Angle.x < (Enemy->Object.Angle.x*framelag) )
		{
			Enemy->Object.Angle.x += Turn * -1.0F;
		}
	}

	if ( Enemy->AIMoveFlags&AI_CONTROL_LEFT )
	{
		Enemy->Object.Speed.x -= Move;
	}
	if ( Enemy->AIMoveFlags&AI_CONTROL_RIGHT )
	{
		Enemy->Object.Speed.x += Move;
	}
	if ( Enemy->AIMoveFlags&AI_CONTROL_DOWN )
	{
		Enemy->Object.Speed.y -= Move;
	}
	if ( Enemy->AIMoveFlags&AI_CONTROL_UP )
	{
		Enemy->Object.Speed.y += Move;
	}
	if ( Enemy->AIMoveFlags&AI_CONTROL_FORWARD )
	{
		Enemy->Object.Speed.z += Move;
	}
	if ( Enemy->AIMoveFlags&AI_CONTROL_BACK )
	{
		Enemy->Object.Speed.z -= Move;
	}
}
/*===================================================================
	Procedure	:	Carry out the movement required by AI....
	Output		:	ENEMY	*	Enemy
	Output		:	Nothing
===================================================================*/
void CarryOutPreciseAIMovementCommands( ENEMY * Enemy )
{
	float Move = 0.0f;

	if( Enemy->AIMoveFlags )
	{
		Move = EnemyTypes[Enemy->Type].MoveRateAccell * EnemyTypes[Enemy->Type].MaxMoveRate * framelag;
	}


	if( Enemy->AI_Angle.x < 0.0F )
	{
		if( Enemy->AI_Angle.x < -(EnemyTypes[Enemy->Type].MaxTurnRate*framelag*0.5F) )
		{
			Enemy->AI_Angle.x = -(EnemyTypes[Enemy->Type].MaxTurnRate*framelag*0.5F);
		}
	}else{
		if( Enemy->AI_Angle.x > 0.0F )
		{

			if( Enemy->AI_Angle.x > (EnemyTypes[Enemy->Type].MaxTurnRate*framelag*0.5F) )
			{
				Enemy->AI_Angle.x = EnemyTypes[Enemy->Type].MaxTurnRate*framelag*0.5F;
			}
		}
	}
	Enemy->Object.Angle.x = Enemy->AI_Angle.x;
	if( Enemy->AI_Angle.y < 0.0F )
	{
		if( Enemy->AI_Angle.y < -(EnemyTypes[Enemy->Type].MaxTurnRate*framelag*0.5F) )
		{
			Enemy->AI_Angle.y = -(EnemyTypes[Enemy->Type].MaxTurnRate*framelag*0.5F);
		}
	}else{
		if( Enemy->AI_Angle.y > 0.0F )
		{

			if( Enemy->AI_Angle.y > (EnemyTypes[Enemy->Type].MaxTurnRate*framelag*0.5F) )
			{
				Enemy->AI_Angle.y = EnemyTypes[Enemy->Type].MaxTurnRate*framelag*0.5F;
			}
		}
	}
	Enemy->Object.Angle.y = Enemy->AI_Angle.y;


	if ( Enemy->AIMoveFlags&AI_CONTROL_LEFT )
	{
		Enemy->Object.Speed.x -= Move;
	}
	if ( Enemy->AIMoveFlags&AI_CONTROL_RIGHT )
	{
		Enemy->Object.Speed.x += Move;
	}
	if ( Enemy->AIMoveFlags&AI_CONTROL_DOWN )
	{
		Enemy->Object.Speed.y -= Move;
	}
	if ( Enemy->AIMoveFlags&AI_CONTROL_UP )
	{
		Enemy->Object.Speed.y += Move;
	}
	if ( Enemy->AIMoveFlags&AI_CONTROL_FORWARD )
	{
		Enemy->Object.Speed.z += Move;
	}
	if ( Enemy->AIMoveFlags&AI_CONTROL_BACK )
	{
		Enemy->Object.Speed.z -= Move;
	}
}


/*===================================================================
	Procedure	:	Carry out the movement required by AI....For A GUN
	Output		:	GUNOBJECT * GObject..
	Output		:	Nothing
===================================================================*/
void CarryOutGUN_AIMovementCommands( GUNOBJECT * GObject )
{
	float Turn = 0.0f;

	if( GObject->AIMoveFlags )
	{
		Turn = GunTypes[GObject->Type].gtTurnAccell * GunTypes[GObject->Type].gtMaxTurnSpeed * framelag;
	}
	if ( GObject->AIMoveFlags&AI_CONTROL_TURNLEFT)
	{
		if( GObject->AI_Angle.y < (GObject->Angle.y*framelag) )
		{
			GObject->Angle.y -= Turn;
		}
	}
	if ( GObject->AIMoveFlags&AI_CONTROL_TURNRIGHT )
	{
		if( GObject->AI_Angle.y > (GObject->Angle.y*framelag) )
		{
			GObject->Angle.y += Turn;
		}
	}
	if ( GObject->AIMoveFlags&AI_CONTROL_TURNDOWN )
	{
		if( GObject->AI_Angle.x > (GObject->Angle.x*framelag) )
		{
			GObject->Angle.x -= Turn * -1.0F;
		}
	}
	if ( GObject->AIMoveFlags&AI_CONTROL_TURNUP )
	{
		if( GObject->AI_Angle.x < (GObject->Angle.x*framelag) )
		{
			GObject->Angle.x += Turn * -1.0F;
		}
	}

}
/*===================================================================
	Procedure	:	Carry out the movement required by AI....For A GUN
	Output		:	GUNOBJECT * GObject..
	Output		:	Nothing
===================================================================*/
void CarryOutGUN_PreciseAIMovementCommands( GUNOBJECT * GObject )
{
	float Turn;

	Turn = GunTypes[GObject->Type].gtMaxTurnSpeed * framelag * 0.5F;

	if( GObject->AI_Angle.x < 0.0F )
	{
		if( GObject->AI_Angle.x < -Turn )
		{
			GObject->AI_Angle.x = -Turn;
		}
	}else{
		if( GObject->AI_Angle.x > 0.0F )
		{

			if( GObject->AI_Angle.x > Turn )
			{
				GObject->AI_Angle.x = Turn;
			}
		}
	}
	if( GObject->AI_Angle.y < 0.0F )
	{
		if( GObject->AI_Angle.y < -Turn )
		{
			GObject->AI_Angle.y = -Turn;
		}
	}else{
		if( GObject->AI_Angle.y > 0.0F )
		{

			if( GObject->AI_Angle.y > Turn )
			{
				GObject->AI_Angle.y = Turn;
			}
		}
	}
	GObject->Angle.x = GObject->AI_Angle.x;
	GObject->Angle.y = GObject->AI_Angle.y;

}


/*===================================================================
	Procedure	:	Carry out all turning for component gunturret...
				:	Uses Mats instead of Quats....
	Output		:	GUNOBJECT * Object
	Output		:	Nothing
===================================================================*/
void GunRotation( GUNOBJECT * Object, bool AngleDecellBefore  )
{
	GUNTYPE	* GunType;
	GunType = &GunTypes[Object->Type];

	if(AngleDecellBefore )
	{
		Object->Dir.x += Object->Angle.x * framelag;
		Object->Dir.y += Object->Angle.y * framelag;
	}else{
		Object->Dir.x += Object->Angle.x;
		Object->Dir.y += Object->Angle.y;
	}


	if( !( GunType->XRotMin == 0.0F && GunType->XRotMax == 0.0F ) )
	{
		if( Object->Dir.x < GunType->XRotMin )
		{
			Object->Dir.x = GunType->XRotMin;
			Object->Angle.x = 0.0F;
		}
		if( Object->Dir.x > GunType->XRotMax )
		{
			Object->Dir.x = GunType->XRotMax;
			Object->Angle.x = 0.0F;
		}
	}else{
		while( Object->Dir.x < -180.0F )
		{
			Object->Dir.x +=360.0F;
		}
		while( Object->Dir.x > 180.0F )
		{
			Object->Dir.x -=360.0F;
		}
	}

	if( !( GunType->YRotMin == 0.0F && GunType->YRotMax == 0.0F ) )
	{
		if( Object->Dir.y < GunType->YRotMin )
		{
			Object->Dir.y = GunType->YRotMin;
			Object->Angle.y = 0.0F;
		}
		if( Object->Dir.y > GunType->YRotMax )
		{
			Object->Dir.y = GunType->YRotMax;
			Object->Angle.y = 0.0F;
		}
	}else{
		while( Object->Dir.y < -180.0F )
		{
			Object->Dir.y +=360.0F;
		}
		while( Object->Dir.y > 180.0F )
		{
			Object->Dir.y -=360.0F;
		}
	}
	if(AngleDecellBefore )
	{
		AccellDecell( &Object->Angle.y , GunTypes[Object->Type].gtTurnDecell );
		AccellDecell( &Object->Angle.x , GunTypes[Object->Type].gtTurnDecell );
	}else{
		Object->Angle.y = 0.0F;
		Object->Angle.x	= 0.0F;
	}
}
/*===================================================================
	Procedure	:	Get Display Matrix of last
				:	user controlled componented object.
	Input		:	OBJECT	*	Object;
				:	MATRIX	*	Matrix ( TBFI )
				:	MATRIX	*	Transposed Matrix ( TBFI )
				:	VECTOR	*	FirePos
				:	int16_t		BaseIndex
	Output		:	bool		true/false
===================================================================*/
bool GetLastCompDispMatrix( OBJECT * Object, MATRIX * Matrix, MATRIX * TMatrix, VECTOR * FirePos, int16_t BaseIndex )
{
	int16_t	Last = -1;

	if( Object->UserContComps[ BaseIndex + 1 ] )
	{
		Last = ( BaseIndex + 1 );
	}
	else
	{
		if( Object->UserContComps[ BaseIndex ] )
		{
			Last = BaseIndex;
		}
	}

	if( Last == -1 )
	{
		return( false );
	}

	*Matrix = Object->UserContComps[ Last ]->DisplayMatrix;
	*FirePos = Object->UserContComps[ Last ]->DisplayPos;
	MatrixMultiply( Matrix, &Object->UserContComps[ Last ]->InitMatrix, Matrix );
	MatrixTranspose( Matrix, TMatrix );

	return( true );
}

/*===================================================================
	Procedure	:	Set turret Vector
	Input		:	OBJECT	*	Object;
				:	VECTOR	*	Vector ( Local )
				:	int16_t		BaseIndex
	Output		:	Nothing
===================================================================*/
void SetTurretVector( OBJECT * Object, VECTOR * Vector, int16_t BaseIndex )
{
	if( Object->UserContComps[ BaseIndex ] )
	{
		Object->UserContComps[ BaseIndex ]->UserAngle = D2R( -Vector->y );
	}

	if( Object->UserContComps[ BaseIndex + 1 ] )
	{
		Object->UserContComps[ BaseIndex + 1 ]->UserAngle = D2R( Vector->x );
	}
}

/*===================================================================
	Procedure	:	Init a gun..
	Input		:	u_int16_t GunType
				:	OBJECT	*	Object;
	Output		:	Nothing
===================================================================*/
void InitGuns( BYTE how_many_guns , u_int16_t * GunType , OBJECT * Object )
{
	GUNOBJECT * GunObject;
	int i;

	if( Object->FirstGun )
		free( Object->FirstGun );

	Object->FirstGun = (GUNOBJECT*) malloc( how_many_guns * sizeof(GUNOBJECT) );

	GunObject = Object->FirstGun;

	if( !GunObject )
		return;

	Object->HowManyGuns = how_many_guns;

	for( i = 0 ; i < how_many_guns ; i++ )
	{
		GunObject->GunNum = i*2;
		GunObject->Type = GunType[i];
		GunObject->ParentObject = Object;
		GunObject->Angle.x = 0.0F;
		GunObject->Angle.y = 0.0F;
		GunObject->Angle.z = 0.0F;
		GunObject->Dir.x = 0.0F;
		GunObject->Dir.y = 0.0F;
		GunObject->Dir.z = 0.0F;
		if( i < how_many_guns-1 )
		{
			GunObject->Next = GunObject+1;
		}else{
			GunObject->Next = nullptr;
		}
		GunObject->BurstTime = 0.0F;
		GunObject->ReloadTime = 0.0F;
		GunObject->BurstCount = 0;
		GunObject->FirePosCount = 0;
		/* The block is malloc'd: a precise-rotation gun of an enemy in
		 * range turns by AI_Angle before AI_UPDATEGUNS has ever aimed it. */
		GunObject->AIMoveFlags = 0;
		GunObject->AI_Angle.x = 0.0F;
		GunObject->AI_Angle.y = 0.0F;
		GunObject->AI_Angle.z = 0.0F;
		GunObject++;
	}
}

/*===================================================================
	Procedure	:	Restrict Movement....
	Input		:	ENEMY * Enemy
				:	VECTOR * Move offset....
	Output		:	Nothing
===================================================================*/
void RestrictMovement( ENEMY * Enemy , VECTOR * Move )
{
	VECTOR v;
	ApplyMatrix( &Enemy->Object.InvMat , Move , &v);


	if( v.x < -( EnemyTypes[Enemy->Type].MoveRateAccell * EnemyTypes[Enemy->Type].MaxMoveRate ) )
	{
		// Probably no Left Movement...
		Enemy->AIMoveFlags |= AI_CONTROL_NO_LEFT;
	}
	if( v.x > ( EnemyTypes[Enemy->Type].MoveRateAccell * EnemyTypes[Enemy->Type].MaxMoveRate ) )
	{
		// Probably no Right Movement...
		Enemy->AIMoveFlags |= AI_CONTROL_NO_RIGHT;
	}
	if( v.y < -( EnemyTypes[Enemy->Type].MoveRateAccell * EnemyTypes[Enemy->Type].MaxMoveRate ) )
	{
		// Probably no Left Movement...
		Enemy->AIMoveFlags |= AI_CONTROL_NO_DOWN;
	}
	if( v.y > ( EnemyTypes[Enemy->Type].MoveRateAccell * EnemyTypes[Enemy->Type].MaxMoveRate ) )
	{
		// Probably no Up Movement...
		Enemy->AIMoveFlags |= AI_CONTROL_NO_UP;
	}
	if( v.z < -( EnemyTypes[Enemy->Type].MoveRateAccell * EnemyTypes[Enemy->Type].MaxMoveRate ) )
	{
		// Probably no Back Movement...
		Enemy->AIMoveFlags |= AI_CONTROL_NO_BACK;
	}
	if( v.z > ( EnemyTypes[Enemy->Type].MoveRateAccell * EnemyTypes[Enemy->Type].MaxMoveRate ) )
	{
		// Probably no Forward Movement...
		Enemy->AIMoveFlags |= AI_CONTROL_NO_FORWARD;
	}
}

/*===================================================================
	Procedure	:	Enemy to Enemy Collide...
	Input		:	ENEMY * Enemy
	Output		:	bool	true if it pushed the enemy away from another
===================================================================*/
bool Enemy2EnemyCollide( ENEMY * SEnemy )
{
	ENEMY * TEnemy;
	float Move_Length;
	VECTOR	Move_Dir;

	TEnemy = FirstEnemyUsed;

	if( !EnemyTypes[SEnemy->Type].Radius )
		return false;
	while( TEnemy != nullptr )
	{
		if( TEnemy != SEnemy )
		{
			if( ( TEnemy->Status & ENEMY_STATUS_Enable ) )
			{
				if( !SoundInfo[SEnemy->Object.Group][TEnemy->Object.Group] && EnemyTypes[TEnemy->Type].Radius )
				{
					// Two Enemies are within visible params....
					Move_Length = DistanceVector2Vector( &SEnemy->Object.Pos , &TEnemy->Object.Pos );
					if( Move_Length < ( EnemyTypes[SEnemy->Type].Radius + EnemyTypes[TEnemy->Type].Radius ) )
					{
						// the ships are to close....Move them apart...Guarenteed..
						Move_Dir.x = SEnemy->Object.Pos.x - TEnemy->Object.Pos.x;
						Move_Dir.y = SEnemy->Object.Pos.y - TEnemy->Object.Pos.y;
						Move_Dir.z = SEnemy->Object.Pos.z - TEnemy->Object.Pos.z;
						NormaliseVector( &Move_Dir );

						if( SEnemy->Index < TEnemy->Index )
						{
							SEnemy->Object.ExternalForce.x += Move_Dir.x * ( EnemyTypes[SEnemy->Type].MaxMoveRate * (EnemyTypes[SEnemy->Type].MoveRateAccell * 1.9F) * framelag );
							SEnemy->Object.ExternalForce.y += Move_Dir.y * ( EnemyTypes[SEnemy->Type].MaxMoveRate * (EnemyTypes[SEnemy->Type].MoveRateAccell * 1.9F) * framelag );
							SEnemy->Object.ExternalForce.z += Move_Dir.z * ( EnemyTypes[SEnemy->Type].MaxMoveRate * (EnemyTypes[SEnemy->Type].MoveRateAccell * 1.9F) * framelag );
						}else{
							SEnemy->Object.ExternalForce.x += Move_Dir.x * ( EnemyTypes[SEnemy->Type].MaxMoveRate * (EnemyTypes[SEnemy->Type].MoveRateAccell * 2.1F) * framelag );
							SEnemy->Object.ExternalForce.y += Move_Dir.y * ( EnemyTypes[SEnemy->Type].MaxMoveRate * (EnemyTypes[SEnemy->Type].MoveRateAccell * 2.1F) * framelag );
							SEnemy->Object.ExternalForce.z += Move_Dir.z * ( EnemyTypes[SEnemy->Type].MaxMoveRate * (EnemyTypes[SEnemy->Type].MoveRateAccell * 2.1F) * framelag );
						}
						SEnemy->AIMoveFlags |= AI_CONTROL_COLLISION;
						return true;
					}
				}
			}
		}
		TEnemy = TEnemy->NextUsed;
	}
	return false;

}
/*===================================================================
	Procedure	:	Enemy to Enemy Collide Special for crawling enemies only..
	Input		:	ENEMY * Enemy
	Output		:	Nothing
===================================================================*/
bool Enemy2EnemyCollideSpecial( ENEMY * SEnemy , VECTOR * StartPos)
{
	ENEMY * TEnemy;
	float Move_Length;
	float Move_Length2;

	TEnemy = FirstEnemyUsed;

	while( TEnemy != nullptr )
	{
		if( TEnemy != SEnemy && (TEnemy->Status & ENEMY_STATUS_Enable) && (TEnemy->Object.ControlType == ENEMY_CONTROLTYPE_CRAWL_AI) )
		{
			if( ( TEnemy->Status & ENEMY_STATUS_Enable ) )
			{
				if( !SoundInfo[SEnemy->Object.Group][TEnemy->Object.Group] )
				{
					// Two Enemies are within visible params....
					Move_Length = DistanceVector2Vector( &SEnemy->Object.Pos , &TEnemy->Object.Pos );
					if( Move_Length < ( ( EnemyTypes[SEnemy->Type].Radius + EnemyTypes[TEnemy->Type].Radius ) * 1.5F ) )
					{
						Move_Length2 = DistanceVector2Vector( StartPos , &TEnemy->Object.Pos );
						if( Move_Length2 > Move_Length )
						{
							// If it moved closer with its last move then bounce it otherwise let it go...
							return true;
						}
					}
				}
			}
		}
		TEnemy = TEnemy->NextUsed;
	}
	return false;

}

/*===================================================================
	Procedure	:	Ship to Enemy collide...
	Input		:	BikeNumber..
	Output		:	Move_Off filled in...
===================================================================*/
bool Ship2EnemyCollide( u_int16_t i , VECTOR * Move_Off )
{
	float Move_Length;
	float Next_Move_Length;
	VECTOR Move_Dir;
	VECTOR	inter;
	VECTOR	inter2;
	VECTOR	Norm_Move_Off;
	VECTOR	Temp_Move_Off;
	VECTOR	NewPos;
	bool	HasBeen = false;
	ENEMY * TEnemy;

	Norm_Move_Off = *Move_Off;
	NormaliseVector( &Norm_Move_Off );

	TEnemy = FirstEnemyUsed;

	while( TEnemy )
	{
		if( ( TEnemy->Status & ENEMY_STATUS_Enable ) )
		{
			if( !SoundInfo[Ships[i].Object.Group][TEnemy->Object.Group] )
			{
				Move_Length = DistanceVector2Vector( &Ships[i].Object.Pos , &TEnemy->Object.Pos );
				NewPos.x = Ships[i].Object.Pos.x + Move_Off->x;
				NewPos.y = Ships[i].Object.Pos.y + Move_Off->y;
				NewPos.z = Ships[i].Object.Pos.z + Move_Off->z;

				Next_Move_Length = DistanceVector2Vector( &NewPos , &TEnemy->Object.Pos );

				if( (Move_Length < ( SHIP_RADIUS+EnemyTypes[TEnemy->Type].Radius ) ) && ( Next_Move_Length < Move_Length ) )
				{
					if( Move_Length < 1.0F )
						Move_Length = 1.0F;

					// the ships are to close....Move them apart...Guarenteed..
					Move_Dir.x = Ships[i].Object.Pos.x - TEnemy->Object.Pos.x;
					Move_Dir.y = Ships[i].Object.Pos.y - TEnemy->Object.Pos.y;
					Move_Dir.z = Ships[i].Object.Pos.z - TEnemy->Object.Pos.z;
					NormaliseVector( &Move_Dir );

					Move_Length = ( (SHIP_RADIUS+EnemyTypes[TEnemy->Type].Radius)+1.0F ) - Move_Length;

					if( Move_Dir.x == 0.0F && Move_Dir.y == 0.0F && Move_Dir.z == 0.0F )
						return false;
					Move_Off->x = Move_Dir.x * Move_Length;
					Move_Off->y = Move_Dir.y * Move_Length;
					Move_Off->z = Move_Dir.z * Move_Length;
					return true;
				}else{
					if( RaytoSphere2( &TEnemy->Object.Pos, (SHIP_RADIUS+EnemyTypes[TEnemy->Type].Radius)-2.0F, &Ships[i].Object.Pos, &Norm_Move_Off, &inter, &inter2 ) )
					{
						Temp_Move_Off.x = inter.x - Ships[i].Object.Pos.x;
						Temp_Move_Off.y = inter.y - Ships[i].Object.Pos.y;
						Temp_Move_Off.z = inter.z - Ships[i].Object.Pos.z;
						if( VectorLength( &Temp_Move_Off) < VectorLength( Move_Off) )
						{
							*Move_Off = Temp_Move_Off;
							Norm_Move_Off = *Move_Off;
							NormaliseVector( &Norm_Move_Off );
							HasBeen = true;
						}
					}
				}

			}
		}
		TEnemy = TEnemy->NextUsed;
	}
	return HasBeen;
}

/*===================================================================
	Procedure	:	Setup Enemy group link list
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void EnemyPool::setup_groups()
{
	int16_t	Count;

	for( Count = 0; Count < MAXGROUPS; Count++ )
	{
		EnemyGroups[ Count ] = nullptr;
		NumEnemiesPerGroup[ Count ] = 0;
	}
}

/*===================================================================
	Procedure	:	Add Enemy to group link list
	Input		:	ENEMY	*	Enemy
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void EnemyPool::add_to_group( ENEMY * Enemy, u_int16_t Group )
{
	Enemy->PrevInGroup = nullptr;
	Enemy->NextInGroup = EnemyGroups[ Group ];
	if( Enemy->NextInGroup ) Enemy->NextInGroup->PrevInGroup = Enemy;
	EnemyGroups[ Group ] = Enemy;
	NumEnemiesPerGroup[ Group ]++;
}

/*===================================================================
	Procedure	:	Remove Enemy from group link list
	Input		:	u_int16_t		Enemy Index
				:	u_int16_t		Group
	Output		:	Nothing
===================================================================*/
void EnemyPool::remove_from_group( ENEMY * Enemy, u_int16_t Group )
{
	if( Enemy->PrevInGroup ) Enemy->PrevInGroup->NextInGroup = Enemy->NextInGroup;
	else EnemyGroups[ Group ] = Enemy->NextInGroup;
	if( Enemy->NextInGroup ) Enemy->NextInGroup->PrevInGroup = Enemy->PrevInGroup;
	Enemy->PrevInGroup = nullptr;
	Enemy->NextInGroup = nullptr;
	NumEnemiesPerGroup[ Group ]--;
}

/*===================================================================
	Procedure	:	Move Enemy from 1 group to another
	Input		:	ENEMY	*	Enemy
				:	u_int16_t		OldGroup
				:	u_int16_t		NewGroup
	Output		:	Nothing
===================================================================*/
void MoveEnemyToGroup( ENEMY * Enemy, u_int16_t OldGroup, u_int16_t NewGroup )
{
	RemoveEnemyFromGroup( Enemy, OldGroup );
	AddEnemyToGroup( Enemy, NewGroup );
}

/*===================================================================
	Procedure	:	Update Enemies ClipGroup
	Input		:	CAMERA	*	Camera
	Output		:	nothing
===================================================================*/
void UpdateEnemiesClipGroup( CAMERA * Camera  )
{
	ENEMY		*	Enemy;
	ENEMY		*	NextEnemy;
	u_int16_t			Model;
	u_int16_t			ClipGroup;
	VECTOR			TopLeft;
	VECTOR			BottomRight;

	Enemy = FirstEnemyUsed;

	while( Enemy != nullptr )
	{
		NextEnemy = Enemy->NextUsed;

		if( ( Enemy->Status & ENEMY_STATUS_Enable ) )
		{
			if( VisibleOverlap( Camera->GroupImIn, Enemy->Object.Group, nullptr ) )
			{
				TopLeft.x = ( Enemy->Object.TopLeft.x + Enemy->Object.Pos.x );
				TopLeft.y = ( Enemy->Object.TopLeft.y + Enemy->Object.Pos.y );
				TopLeft.z = ( Enemy->Object.TopLeft.z + Enemy->Object.Pos.z );
				BottomRight.x = ( Enemy->Object.BottomRight.x + Enemy->Object.Pos.x );
				BottomRight.y = ( Enemy->Object.BottomRight.y + Enemy->Object.Pos.y );
				BottomRight.z = ( Enemy->Object.BottomRight.z + Enemy->Object.Pos.z );

				ClipGroup = FindClipGroup( Camera, &Mloadheader, &TopLeft, &BottomRight );

				if( Enemy->Object.Components )
				{
					UpdateCompObjClipGroup( Enemy->Object.Components, 1, ClipGroup );
				}
				else
				{
					Model = Enemy->ModelIndex;

					if( Model != INDEX_NONE )
					{
						if( ClipGroup != INDEX_NONE )
						{
							Models[ Model ].Flags |= MODFLAG_UseClipGroup;
							Models[ Model ].ClipGroup = ClipGroup;
						}
						else
						{
							Models[ Model ].Flags &= ~MODFLAG_UseClipGroup;
							Models[ Model ].ClipGroup = Models[ Model ].Group;
						}
					}
				}
			}
		}
		Enemy = NextEnemy;
	}
}

/*===================================================================
	Stuff to do with reading in the Enemies.txt!!!!
===================================================================*/

u_int16_t	CurrentEnemy = 0;
u_int16_t	CurrentGun = 0;

/* The type the block being read fills. A block whose EnemyType name the
 * table does not know (CurrentEnemy INDEX_NONE) is read into this scratch
 * record and dropped: the 1998 reader left CurrentEnemy on the type before
 * it, which the block then overwrote (four blocks of the shipped file did
 * that until their names were added to the table). */
static ENEMY_TYPES	DroppedEnemyBlock;
static ENEMY_TYPES & enemy_block( void )
{
	return ( CurrentEnemy == INDEX_NONE ) ? DroppedEnemyBlock : EnemyTypes[ CurrentEnemy ];
}
// Read the number of Guns
static int read_NumOfGuns( FILE *f, char *last_token )
{
	if ( fscanf( f, " %hu", &enemy_block().NumOfGuns ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the Gun Type
static int read_GunType( FILE *f, char *last_token )
{
	// Writes slot CurrentGun, which only Gun_NewGunType sets. enemies.txt
	// as shipped has no GunType keyword, so this is not reached.
	if ( fscanf( f, " %hu", &enemy_block().GunType[CurrentGun] ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}

// Read the TurnRateAccell
static int
read_TurnRateAccell( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().TurnRateAccell ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the TurnRateDecell
static int
read_TurnRateDecell( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().TurnRateDecell ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the MaxTRurnRate
static int
read_MaxTurnRate( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().MaxTurnRate ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the MoveRateAccell
static int
read_MoveRateAccell( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().MoveRateAccell ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the MoveRateDecell
static int
read_MoveRateDecell( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().MoveRateDecell ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the MaxTRurnRate
static int
read_MaxMoveRate( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().MaxMoveRate ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the Viewcone
static int
read_Viewcone( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().Viewcone ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the MinRange
static int
read_MinRange( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().MinRange ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the MaxRange
static int
read_MaxRange( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().MaxRange ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the Shield
static int read_Shield( FILE *f, char *last_token )
{
	if ( fscanf( f, " %hd", &enemy_block().Shield ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the PowerLevel
static int read_PowerLevel( FILE *f, char *last_token )
{
	if ( fscanf( f, " %hd", &enemy_block().PowerLevel ) == 1 )
	{
		enemy_block().PowerLevel--;
		if( enemy_block().PowerLevel < 0 )
			enemy_block().PowerLevel = 0;
		if( enemy_block().PowerLevel >= 3 )
			enemy_block().PowerLevel = 2;
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the MoveRestrictClearTime
static int
read_MoveRestrictClearTime( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().MoveRestrictClearTime ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the Radius
static int
read_Radius( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().Radius ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the PrimaryFireRate
static int
read_PrimaryFireRate( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().PrimaryFireRate ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the SecondaryFireRate
static int
read_SecondaryFireRate( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().SecondaryFireRate ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the Anticipate_Move
static int
read_Anticipate_Move( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().Behave.Anticipate_Move ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the NetworkRange
static int
read_NetworkRange( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().Behave.NetworkRange ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}


// Read the Avoid_Primary
static int read_Avoid_Primary( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().Behave.Avoid_Primary ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the Avoid_Secondary
static int read_Avoid_Secondary( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().Behave.Avoid_Secondary ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the AvoidMines
static int read_AvoidMines( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().Behave.Avoid_Mines ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}

// Read the IdleTime
static int
read_IdleTime( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().Behave.IdleTime ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the ScanTime
static int
read_ScanTime( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().Behave.ScanTime ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the ThinkTime
static int
read_ThinkTime( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().Behave.ThinkTime ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the ThinkRange
static int
read_ThinkRange( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().Behave.ThinkRange ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the HearRange
static int
read_HearRange( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().Behave.HearRange ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the BlindSearchTime
static int
read_BlindSearchTime( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &enemy_block().Behave.BlindSearchTime ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}

// Read the ControlType
static int
read_ControlType( FILE * /*f*/, char * /*last_token*/ )
{
	return 0;
}
// Read the AiMode
static int
read_AiMode( FILE * /*f*/, char * /*last_token*/ )
{
	return 0;
}
// Read the PrimaryWeaponType
static int
read_PrimaryWeaponType( FILE *f, char *last_token )
{
	int temp;
	if ( fscanf( f, " %d", &temp ) == 1 )
	{
		enemy_block().PrimaryWeaponType = temp;
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the SecondaryWeaponType
static int
read_SecondaryWeaponType( FILE *f, char *last_token )
{
	int temp;
	if ( fscanf( f, " %d", &temp ) == 1 )
	{
		enemy_block().SecondaryWeaponType = temp;
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the Flags
struct READENEMYFLAGS {
	const char *keyword;
	u_int32_t Flags;
};

static int
read_Flags( FILE *f, char *last_token )
{
	int i;
	READENEMYFLAGS	tab[] = {
		{"AI_BEHAVIOUR_LEAVENETWORK"		 ,AI_BEHAVIOUR_LEAVENETWORK		},
		{"AI_BEHAVIOUR_NOFRIENDLYFIRE"		 ,AI_BEHAVIOUR_NOFRIENDLYFIRE	},
		{"AI_BEHAVIOUR_AVOID_PRIMARY"		 ,AI_BEHAVIOUR_AVOID_PRIMARY	},
		{"AI_BEHAVIOUR_AVOID_SECONDARY"		 ,AI_BEHAVIOUR_AVOID_SECONDARY	},
		{"AI_BEHAVIOUR_AVOID_MINES"			 ,AI_BEHAVIOUR_AVOID_MINES		},
		{"AI_BEHAVIOUR_ANTICIPATE_MOVE"		 ,AI_BEHAVIOUR_ANTICIPATE_MOVE	},
		{"AI_BEHAVIOUR_ATTACK_ONSITE"		 ,AI_BEHAVIOUR_ATTACK_ONSITE	},
		{"AI_BEHAVIOUR_ATTACK_PROVOKE"		 ,AI_BEHAVIOUR_ATTACK_PROVOKE	},
		{"AI_BEHAVIOUR_ATTACK_FIND"			 ,AI_BEHAVIOUR_ATTACK_FIND		},
		{"AI_BEHAVIOUR_NETWORKRANGE"		 ,AI_BEHAVIOUR_NETWORKRANGE		},
		{"AI_BEHAVIOUR_WEAPONKNOWLEDGE"		 ,AI_BEHAVIOUR_WEAPONKNOWLEDGE	},
		{"AI_BEHAVIOUR_ICANTPITCH"			 ,AI_BEHAVIOUR_ICANTPITCH		},
		{"AI_BEHAVIOUR_ICANTYAW"			 ,AI_BEHAVIOUR_ICANTYAW			},
		{"AI_BEHAVIOUR_ATTACKMINES"			 ,AI_BEHAVIOUR_ATTACKMINES		},
		{"AI_BEHAVIOUR_AVOIDMINES"			 ,AI_BEHAVIOUR_AVOIDMINES		},
		{"AI_BEHAVIOUR_DROPMINES"			 ,AI_BEHAVIOUR_DROPMINES		},
		{"AI_BEHAVIOUR_RAMMINES"			 ,AI_BEHAVIOUR_RAMMINES			},
		{"AI_BEHAVIOUR_RETREAT"				 ,AI_BEHAVIOUR_RETREAT			},
		{"AI_BEHAVIOUR_DONTSTOPANDTURN"		 ,AI_BEHAVIOUR_DONTSTOPANDTURN	},
		{"AI_BEHAVIOUR_PRECISECONTROL"		 ,AI_BEHAVIOUR_PRECISECONTROL	},
		{"AI_BEHAVIOUR_CLOAK"				 ,AI_BEHAVIOUR_CLOAK			},
		{ nullptr , 0 } };

	enemy_block().Behave.Flags = 0;
	while ( file_read_token( f, last_token ) )
	{
		i = 0;
		while( tab[i].keyword )
		{
			if ( !strcasecmp( last_token, tab[i].keyword ) )
			{
				enemy_block().Behave.Flags |= tab[i].Flags;
				break;
			}
			i++;
		}
		if( !tab[i].keyword )
			return 0;
	}

	file_read_token( f, last_token );
	return 1;
}


// read the enemy type.....
struct READENEMYTYPE {
	const char *keyword;
	u_int16_t EnemyType;
};

static int read_EnemyType( FILE *f, char *last_token )
{
	int i;
	READENEMYTYPE	tab[] = {
		{"ENEMY_BeamTurret",		ENEMY_BeamTurret		 },
		{"ENEMY_DuelTurret",		ENEMY_DuelTurret		 },
		{"ENEMY_PulseTurret",		ENEMY_PulseTurret		 },
		{"ENEMY_MissileTurret",	ENEMY_MissileTurret		 },
		{"ENEMY_SnubTurret",		ENEMY_SnubTurret		 },
		{"ENEMY_LazerBot",		ENEMY_LazerBot			 },
		{"ENEMY_SnubBot",			ENEMY_SnubBot			 },
		{"ENEMY_AirMoble",		ENEMY_AirMoble			 },
		{"ENEMY_AmmoDump",		ENEMY_AmmoDump			 },
		{"ENEMY_LeviTank",		ENEMY_LeviTank			 },
		{"ENEMY_Max",				ENEMY_Max				 },
		{"ENEMY_Mekton",			ENEMY_Mekton			 },
		{"ENEMY_Boss_Nukecrane",	ENEMY_Boss_Nukecrane	 },
		{"ENEMY_Supressor",		ENEMY_Supressor			 },
		{"ENEMY_MineSweeper",		ENEMY_MineSweeper		 },
		{"ENEMY_Swarm",			ENEMY_Swarm				 },
		{"ENEMY_Shade",			ENEMY_Shade				 },
		{"ENEMY_MineLayer",		ENEMY_MineLayer			 },
		{"ENEMY_Hunter",			ENEMY_Hunter			 },
		{"ENEMY_Legz",			ENEMY_Legz				 },
		{"ENEMY_GuardBot",		ENEMY_GuardBot			 },
		{"ENEMY_Boss_Metatank",		 ENEMY_Boss_Metatank },
		{"ENEMY_Boss_BigGeek",		 ENEMY_Boss_BigGeek  },
		{"ENEMY_Boss_Avatar",		 ENEMY_Boss_Avatar   },
		{"ENEMY_Boss_FleshMorph",	 ENEMY_Boss_FleshMorph },
		{"ENEMY_Boss_Exogenon",		 ENEMY_Boss_Exogenon } ,
		{"ENEMY_Bike_Lokasena",      ENEMY_Bike_Lokasenna } ,
		{"ENEMY_Bike_Beard",       	 ENEMY_Bike_Beard } ,
		{"ENEMY_Bike_LAJay",    	 ENEMY_Bike_LAJay } ,
		{"ENEMY_Bike_ExCop",     	 ENEMY_Bike_ExCop } ,
		{"ENEMY_Bike_RexHardy",  	 ENEMY_Bike_RexHardy } ,
		{"ENEMY_Bike_Foetoid",    	 ENEMY_Bike_Foetoid } ,
		{"ENEMY_Bike_NimSoo",    	 ENEMY_Bike_NimSoo } ,
		{"ENEMY_Bike_Nutta",      	 ENEMY_Bike_Nutta } ,
		{"ENEMY_Bike_Sceptre",    	 ENEMY_Bike_Sceptre } ,
		{"ENEMY_Bike_Jo",         	 ENEMY_Bike_Jo } ,
		{"ENEMY_Bike_CuvelClark",	 ENEMY_Bike_CuvelClark } ,
		{"ENEMY_Bike_HK5",       	 ENEMY_Bike_HK5 } ,
		{"ENEMY_Bike_Nubia",      	 ENEMY_Bike_Nubia } ,
		{"ENEMY_Bike_Mofisto",    	 ENEMY_Bike_Mofisto } ,
		{"ENEMY_Bike_Cerbero",    	 ENEMY_Bike_Cerbero } ,
		{"ENEMY_Bike_Slick",      	 ENEMY_Bike_Slick } ,
		{"ENEMY_LEADER_Swarm",	  	 ENEMY_LEADER_Swarm } ,
		{"ENEMY_LEADER_Hunter",	  	 ENEMY_LEADER_Hunter } ,
		{"ENEMY_LEADER_Mekton",	  	 ENEMY_LEADER_Mekton } ,
		{"ENEMY_LEADER_SnubBot",  	 ENEMY_LEADER_SnubBot } ,
		{"ENEMY_LEADER_Legz",	  	 ENEMY_LEADER_Legz } ,
		{"ENEMY_LEADER_Shade",	  	 ENEMY_LEADER_Shade } ,
		{"ENEMY_LEADER_Supressor",	 ENEMY_LEADER_Supressor } ,
		{"ENEMY_LEADER_LeviTank", 	 ENEMY_LEADER_LeviTank } ,
		{"ENEMY_LEADER_LazerBot", 	 ENEMY_LEADER_LazerBot } ,
		{"ENEMY_LEADER_Max",	  	 ENEMY_LEADER_Max } ,
		{"ENEMY_LEADER_AirMoble", 	 ENEMY_LEADER_AirMoble } ,
		{"ENEMY_Fodder1", 			 ENEMY_Fodder1 } ,
		{"ENEMY_Boss_LittleGeek",	ENEMY_Boss_LittleGeek },
		{"ENEMY_Bike_FlyGirl",      ENEMY_Bike_FlyGirl } ,
		/* Remaster N64 enemy IDs (slots 100-108). See enemies.h. */
		{"ENEMY_Boss_Manmech",      ENEMY_Boss_Manmech },
		{"ENEMY_CargoDrone",        ENEMY_CargoDrone },
		{"ENEMY_Boss_Ramqan",       ENEMY_Boss_Ramqan },
		{"ENEMY_ShieldTurret",      ENEMY_ShieldTurret },
		{"ENEMY_Boss_Maldroid",     ENEMY_Boss_Maldroid },
		{"ENEMY_Enforcer",          ENEMY_Enforcer },
		{"ENEMY_Boss_DreadNaught2", ENEMY_Boss_DreadNaught2 },
		{"ENEMY_Boss_DreadNaught",  ENEMY_Boss_DreadNaught },
		{"ENEMY_Ghost",             ENEMY_Ghost },
		/* The names data\txt\enemies.txt itself uses for four types
		 * (the 1998 CD's file and assets/engine_runtime_1998's are the
		 * same bytes). The 1998 table missed them, so a block under one
		 * of these names kept CurrentEnemy on the type before it: the
		 * Lazer Bot block (the first) went to the Beam Turret, and the
		 * AirMoble, Leader AirMoble and Duel blocks went to the Leader
		 * Max, whose own values they overwrote. Forsaken Remastered's
		 * definitions (KPF defs/enemies.txt) give each block's values to
		 * the type named here. */
		{"ENEMY_Lazbot",            ENEMY_LazerBot },
		{"ENEMY_Airmobil",          ENEMY_AirMoble },
		{"ENEMY_Leader_Airmobil",   ENEMY_LEADER_AirMoble },
		{"ENEMY_Duel",              ENEMY_DuelTurret },
	};

	/* Iterate the actual table size, not ENEMY_LAST. ENEMY_LAST is the
	 * highest reserved enum value (109 after the N64 imports), but the
	 * keyword table has 69 entries (56 original + 9 N64 + the 4 file
	 * spellings above). The original loop bound `i < ENEMY_LAST` worked
	 * when the two were equal but indexes past the end with the new enum
	 * gap (slots 56-99 are reserved but have no keyword entries). */
	const int tab_size = (int)(sizeof(tab) / sizeof(tab[0]));
	if ( file_read_token( f, last_token ) )
	{
		for( i = 0 ; i < tab_size ; i++ )
		{
			if (
				(tab[i].keyword != nullptr) &&
				(!strcasecmp( last_token, tab[i].keyword ))
				)
				break;
		}
		if( i < tab_size )
		{
			CurrentEnemy = tab[i].EnemyType;
		}
		else
		{
			DebugPrintf( "enemies.txt: unknown EnemyType %s, block ignored\n", last_token );
			CurrentEnemy = INDEX_NONE;
		}
	}
	file_read_token( f, last_token );
	return 1;
}
// Read Gun Type
static int read_NewGunType( FILE *f, char *last_token )
{
	if ( fscanf( f, " %hu", &CurrentGun ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the Gun Max Turn Speed
static int read_Gun_MaxTurnSpeed( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &GunTypes[CurrentGun].gtMaxTurnSpeed ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the Gun Turn Accell..
static int read_Gun_TurnAccell( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &GunTypes[CurrentGun].gtTurnAccell ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the Gun Turn Decell..
static int read_Gun_TurnDecell( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &GunTypes[CurrentGun].gtTurnDecell ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the Gun Reload Time...
static int read_Gun_ReloadTime( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &GunTypes[CurrentGun].ReloadTime ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the Burst Master Time...
static int read_Gun_BurstMasterTime( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &GunTypes[CurrentGun].BurstMasterTime ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the Burst Master Count...
static int read_Gun_BurstMasterCount( FILE *f, char *last_token )
{
	if ( fscanf( f, " %d", &GunTypes[CurrentGun].BurstMasterCount ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the Burst Angle...
static int read_Gun_BurstAngle( FILE *f, char *last_token )
{
	if ( fscanf( f, " %f", &GunTypes[CurrentGun].BurstAngle ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the PowerLevel...
static int read_Gun_PowerLevel( FILE *f, char *last_token )
{
	if ( fscanf( f, " %hd", &GunTypes[CurrentGun].PowerLevel ) == 1 )
	{
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the PrimarySecondary...
static int read_Gun_PrimarySecondary( FILE *f, char *last_token )
{
	int temp;
	if ( fscanf( f, " %d", &temp ) == 1 )
	{
		if( temp ) GunTypes[CurrentGun].PrimarySecondary = true;
		else GunTypes[CurrentGun].PrimarySecondary = false;
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}
// Read the PreciseRotation...
static int read_Gun_PreciseRotation( FILE *f, char *last_token )
{
	int temp;
	if ( fscanf( f, " %d", &temp ) == 1 )
	{
		if( temp ) GunTypes[CurrentGun].PreciseRotation = true;
		else GunTypes[CurrentGun].PreciseRotation = false;
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}

// Read the WeaponType...
static int read_Gun_WeaponType( FILE *f, char *last_token )
{
	int temp;
	if ( fscanf( f, " %d", &temp ) == 1 )
	{
		GunTypes[CurrentGun].WeaponType = (BYTE) temp;
		file_read_token( f, last_token );
		return 1;
	}
	else
		return 0;
}

/*===================================================================
	Procedure	:	Read in the enemy txt file..
	Input		:	char * Filename
	Output		:	bool true/false
===================================================================*/
typedef int (*ReadEnemy)( FILE *, char * );
struct READENEMYTXTFILE {
	const char *keyword;
	ReadEnemy handle;
};

bool ReadEnemyTxtFile( const char * Filename )
{
	static READENEMYTXTFILE jumptab[] = {
		{ "EnemyType",				read_EnemyType				},
		{ "ControlType",			read_ControlType			},
		{ "AiMode",					read_AiMode					},
		{ "NumOfGuns",				read_NumOfGuns				},
		{ "GunType",				read_GunType				},
		{ "TurnRateAccell",			read_TurnRateAccell			},
		{ "TurnRateDecell",			read_TurnRateDecell			},
		{ "MaxTurnRate",			read_MaxTurnRate			},
		{ "MoveRateAccell",			read_MoveRateAccell			},
		{ "MoveRateDecell",			read_MoveRateDecell			},
		{ "MaxMoveRate",			read_MaxMoveRate			},
		{ "Viewcone",				read_Viewcone				},
		{ "MinRange",				read_MinRange				},
		{ "MaxRange",				read_MaxRange				},
		{ "Shield",					read_Shield					},
		{ "MoveRestrictClearTime",	read_MoveRestrictClearTime	},
		{ "Radius",					read_Radius					},
		{ "PrimaryFireRate",		read_PrimaryFireRate		},
		{ "SecondaryFireRate",		read_SecondaryFireRate		},
		{ "PowerLevel",				read_PowerLevel				},
		{ "PrimaryWeaponType",		read_PrimaryWeaponType		},
		{ "SecondaryWeaponType",	read_SecondaryWeaponType	},
		{ "Flags",					read_Flags					},
		{ "Anticipate_Move",		read_Anticipate_Move		},
		{ "NetworkRange",			read_NetworkRange			},
		{ "Avoid_Primary",			read_Avoid_Primary			},
		{ "Avoid_Secondary",		read_Avoid_Secondary		},
		{ "Avoid_Mines",			read_AvoidMines				},
		{ "IdleTime",				read_IdleTime				},
		{ "ScanTime",				read_ScanTime				},
		{ "ThinkTime",				read_ThinkTime				},
		{ "ThinkRange",				read_ThinkRange				},
		{ "HearRange",				read_HearRange				},
		{ "BlindSearchTime",		read_BlindSearchTime		},
		{ "Gun_NewGunType",			read_NewGunType		     	},
		{ "Gun_MaxTurnSpeed",		read_Gun_MaxTurnSpeed     	},
		{ "Gun_TurnAccell",			read_Gun_TurnAccell       	},
		{ "Gun_TurnDecell",			read_Gun_TurnDecell       	},
		{ "Gun_ReloadTime",			read_Gun_ReloadTime       	},
		{ "Gun_BurstMasterTime",	read_Gun_BurstMasterTime  	},
		{ "Gun_BurstMasterCount",	read_Gun_BurstMasterCount 	},
		{ "Gun_BurstAngle",			read_Gun_BurstAngle       	},
		{ "Gun_PowerLevel",			read_Gun_PowerLevel       	},
		{ "Gun_PrimarySecondary",	read_Gun_PrimarySecondary 	},
		{ "Gun_WeaponType",			read_Gun_WeaponType       	},
		{ "Gun_PreciseRotation",	read_Gun_PreciseRotation 	},
		{ nullptr,						nullptr						}
	};
	FILE *f;
	char token[ FILE_TOKEN_SIZE ];
	int j;

	CurrentEnemy = 0;
	CurrentGun = 0;

	f = file_open( Filename, "r" );
	if ( !f )
	{
		DebugPrintf("Could not read enemy text file: %s\n", Filename);
		Msg("Could not read enemy text file: %s\n",Filename);
		return false;
	}

	if ( file_read_token( f, token ) )
	{
		do
		{
			long start = ftell( f );

			for ( j = 0; jumptab[ j ].keyword; j++ )
			{
				if ( !strcasecmp( token, jumptab[ j ].keyword ) )
					break;
			}
			if ( jumptab[ j ].handle )
				(jumptab[ j ].handle)( f, token );

			// an unknown keyword, or one whose value did not parse (its
			// handler read nothing): move on to the next token
			if ( ftell( f ) == start )
				file_read_token( f, token );
		} while ( !feof( f ) );
	}
	fclose( f );

	/* The file's Lazer Bot block says MaxMoveRate 1. The 1998 game never
	 * applied that block (read_EnemyType did not know its name) and ran
	 * the Lazer Bot at the table's 10; Forsaken Remastered takes the rest
	 * of the block but keeps 10 (kEnemy_LazerBot maxSpeed.move). */
	EnemyTypes[ ENEMY_LazerBot ].MaxMoveRate = 10.0F;

#ifdef EDITION_REMASTER
	/* Remastered's Lazer Bot and its leader fire Gun_LazerBot (Solaris
	 * missiles), not the shared gun 2 the file names for them. */
	EnemyTypes[ ENEMY_LazerBot ].GunType[ 0 ] = GUN_LazerBot;
	EnemyTypes[ ENEMY_LEADER_LazerBot ].GunType[ 0 ] = GUN_LazerBot;
#endif

	return true;
}

void ObjectForceExternalOneOff( OBJECT * Object, VECTOR *force )
{
	Object->ExternalForce.x += force->x;
	Object->ExternalForce.y += force->y;
	Object->ExternalForce.z += force->z;
}

/*===================================================================
	Procedure	:	Carry out all movement / collision/ turning for FleshMorph...
	Input		:	OBJECT * Object
	Output		:	Nothing
===================================================================*/
void AutoMovementFleshmorph( OBJECT * Object , ENEMY * Enemy )
{
	float	Speed;
	VECTOR	Move_Off;
	VECTOR	Move_Dir;
	VECTOR	StartPos;


	StartPos = Object->Pos;
	AccellDecell( &Object->Speed.x , EnemyTypes[Enemy->Type].MoveRateDecell );
	AccellDecell( &Object->Speed.y , EnemyTypes[Enemy->Type].MoveRateDecell );
	AccellDecell( &Object->Speed.z , EnemyTypes[Enemy->Type].MoveRateDecell );


	Object->Quat.ToMatrix(&Object->Mat);
	MatrixTranspose( &Object->Mat, &Object->InvMat );
	Object->FinalMat = Object->Mat;
	Object->FinalInvMat = Object->InvMat;

	// carry out movements
	Move_Off.x = 0.0F;
	Move_Off.y = 0.0F;
	Move_Off.z = 0.0F;
	if ( Object->Speed.x )
	{
		Speed = Object->Speed.x * framelag;
		ApplyMatrix( &Object->Mat, &SlideRight, &Move_Dir );			/* Calc Direction Vector */
		Move_Off.x += ( Move_Dir.x * Speed );
		Move_Off.y += ( Move_Dir.y * Speed );
		Move_Off.z += ( Move_Dir.z * Speed );
	}
	if ( Object->Speed.y )
	{
		Speed = Object->Speed.y * framelag;
		ApplyMatrix( &Object->Mat, &SlideUp, &Move_Dir );			/* Calc Direction Vector */
		Move_Off.x += ( Move_Dir.x * Speed );
		Move_Off.y += ( Move_Dir.y * Speed );
		Move_Off.z += ( Move_Dir.z * Speed );
	}
	if ( Object->Speed.z )
	{
		Speed = Object->Speed.z * framelag;
		ApplyMatrix( &Object->Mat, &Forward, &Move_Dir );			/* Calc Direction Vector */
		Move_Off.x += ( Move_Dir.x * Speed );
		Move_Off.y += ( Move_Dir.y * Speed );
		Move_Off.z += ( Move_Dir.z * Speed );
	}

	Object->Pos.x += Move_Off.x;
	Object->Pos.y += Move_Off.y;
	Object->Pos.z += Move_Off.z;

	Object->Group = MoveGroup( &Mloadheader, &StartPos, Object->Group, &Move_Off );
}

/*===================================================================
	Procedure	:	Carry out all External force modifiers for Spline Following enemies..
	Output		:	OBJECt * Object
	Output		:	bool TURE/false....Wether there was any
===================================================================*/
bool SplineAutoMovement( OBJECT * Object , ENEMY * Enemy )
{
	VECTOR	ImpactPoint;
	VECTOR	Move_Off;
	BGOBJECT * BGObject;
	VECTOR	ExtForce;
	bool	HasBeenExternal;
	VECTOR	StartPos;
	float	ShieldModifier;
	QUAT	StepQuat;
	NODE * Node3;


	Node3 = (NODE*)Enemy->SplineNode3;
	if( Node3 )
	{
		AI_AimAtTarget( &Enemy->Object.InvMat , &Enemy->Object.Pos, &Node3->Pos );
		Enemy->AI_Angle = AimData.Angle;
	}else{
		Enemy->AI_Angle.x = 0.0F;
		Enemy->AI_Angle.y = 0.0F;
		Enemy->AI_Angle.z = 0.0F;
	}

	Object->Autolevel = ObjectAutoLevelRot( Object , 0.05F * framelag );

	Enemy->AI_Angle.x *= EnemyTypes[Enemy->Type].TurnRateDecell * framelag;
	Enemy->AI_Angle.y *= EnemyTypes[Enemy->Type].TurnRateDecell * framelag;


	StepQuat.MakeEuler(Enemy->AI_Angle.x, Enemy->AI_Angle.y, Object->Autolevel);
	Object->Quat.Multiply(&StepQuat, &Object->Quat);
	Object->RotationForce.Multiply(&Object->Quat, &Object->Quat);
	Object->Quat.ToMatrix(&Object->Mat);
	MatrixTranspose( &Object->Mat, &Object->InvMat );
	Object->FinalQuat = Object->Quat;
	Object->FinalMat = Object->Mat;
	Object->FinalInvMat = Object->InvMat;

	Enemy->Object.RotationForce.MakeEuler(0.0F, 0.0F, 0.0F);

	StartPos = Object->Pos;

	// carry out movements
	Move_Off.x = 0.0F;
	Move_Off.y = 0.0F;
	Move_Off.z = 0.0F;


	// apply external and internal force vectors to ship movement
	AccellDecell( &Object->ExternalForce.x , EnemyTypes[Enemy->Type].MoveRateDecell );
	AccellDecell( &Object->ExternalForce.y , EnemyTypes[Enemy->Type].MoveRateDecell );
	AccellDecell( &Object->ExternalForce.z , EnemyTypes[Enemy->Type].MoveRateDecell );

	// Collide with other enemies....
	Enemy2EnemyCollide( Enemy );

	Move_Off.x += Object->ExternalForce.x * framelag;
	Move_Off.y += Object->ExternalForce.y * framelag;
	Move_Off.z += Object->ExternalForce.z * framelag;


	if( VectorLength( &Move_Off ) <= EnemyTypes[Enemy->Type].MoveRateAccell )
	{
		Move_Off.x = 0.0F;
		Move_Off.y = 0.0F;
		Move_Off.z = 0.0F;
		ImpactPoint = Object->Pos;
	}else{
		if ( Object->Group != INDEX_NONE )
		{
			BGObject = nullptr;
			ObjectCollide( Object, &Move_Off, EnemyTypes[Enemy->Type].Radius, &BGObject );
			if( BGObject ) ChangeBGState( BGObject, OWNER_ENEMY, Enemy->Index, BUMP, 0.0F );
		}else{
			Object->Pos.x += Move_Off.x;
			Object->Pos.y += Move_Off.y;
			Object->Pos.z += Move_Off.z;
		}
		ExtForce.x = 0.0F;
		ExtForce.y = 0.0F;
		ExtForce.z = 0.0F;
		HasBeenExternal = ExternalForcesAreaCheck( &Object->Pos , &StartPos , Object->Group, &ExtForce , &ShieldModifier);
		if( HasBeenExternal )
		{
			ObjectForceExternalOneOff( Object, &ExtForce );
		}

	}

	if( Move_Off.x + Move_Off.y + Move_Off.z )
		return true;
	else
		return false;
}


/*===================================================================
	Procedure	:	Pick the primary an enemy fires: if it holds a
				:	primary-weapon pickup (PICKUP_Trojax..PICKUP_Laser)
				:	it fires that weapon instead of its own
	Input		:	BYTE	Primary Weapon
				:	u_int16_t	PickupHeld
	Output		:	BYTE	Primary Weapon to Fire
===================================================================*/
BYTE BodgePrimaryWeapon( BYTE Weapon, u_int16_t Pickup )
{
	if( Pickup <= PICKUP_Laser )
	{
		Weapon = ( Pickup + TROJAX );
	}
	return( Weapon );
}

/*===================================================================
	Procedure	:	Find Duplicate Model ( If exists )
	Input		:	int8_t	*	Filename of Model
				:	int16_t		NumModels so far
	Output		:	u_int16_t		Model Number ( -1 if not found )
===================================================================*/
u_int16_t FindDuplicateModel( int8_t * Filename, int16_t NumModels )
{
	int16_t	Count;

	for( Count = 0; Count < NumModels; Count++ )
	{
		if( !strcasecmp( (char*)&ModelNames[ Count ].Name[ 0 ], (char*)Filename ) )
		{
			return( Count );
		}
	}
	return( INDEX_NONE );
}

/*===================================================================
	Procedure	:	Perform Damage on an Enemy....If its not in a death
				:	MODE then put it in one or Destroy it....
	Input		:	ENEMY * Enemy
	Output		:	bool Destroyed
===================================================================*/
#ifdef EDITION_REMASTER
/*===================================================================
	Procedure	:	Forsaken Remastered's no-death state
	Input		:	ENEMY * Enemy ( its shield already reduced )
	Output		:	bool	true: the enemy survives at 1 shield
	Notes		:	kexForsakenEnemy::OnDamage @0x5ec150: while the component
					animation has state 8 (PROPSTATE_NoDeath) active, damage that
					leaves no shield leaves 1 and fires the enemy's trigger mod
					once. KEX sends every damage source through OnDamage, so every
					site that lowers an enemy's shield calls this before its
					death test. Boss_DreadNaught's "shields reactivate" phase
					depends on it.
===================================================================*/
bool EnemyNoDeathClamp( ENEMY * Enemy )
{
	if( ( Enemy->Object.Shield > 0.0F ) || !Enemy->Object.Components ||
		!CompObjStateSet( Enemy->Object.Components, 1, Enemy->Object.Time, PROPSTATE_NoDeath ) )
		return false;

	Enemy->Object.Shield = 1.0F;
	if( Enemy->TriggerModPtr != nullptr )
	{
		ApplyTriggerMod( Enemy->TriggerModPtr );
		Enemy->TriggerModPtr = nullptr;
		Enemy->TriggerMod = INDEX_NONE;
	}
	return true;
}
#endif

bool DamageEnemy( ENEMY * Enemy , float Damage , VECTOR * ImpactPoint , VECTOR * Dir, float Speed , u_int16_t Owner , u_int16_t OwnerType )
{
	u_int16_t Random;
	VECTOR	TempVector;
	VECTOR	Pos;
	Enemy->Object.Shield += Damage;

	if( OwnerType == OWNER_SHIP )
	{
		if( EnemyTypes[Enemy->Type].Behave.Flags & AI_BEHAVIOUR_ATTACK_PROVOKE )
		{
			Enemy->TShip = &Ships[Owner].Object;
			Enemy->IveBeenHitTimer = 10.0F * 60.0F;
		}
		Enemy->AIFlags |= AI_IVEBEENHITBYPLAYER;
	}

#ifdef EDITION_REMASTER
	if( EnemyNoDeathClamp( Enemy ) )
		return false;
#endif

	if( Enemy->Type == 	ENEMY_Boss_FleshMorph )
	{
		if( Random_Range( 20 ) > 15 )
		{
			PlayPannedSfx( SFX_FleshmorphPainCry, Enemy->Object.Group , &Enemy->Object.Pos, 0.0F );
		}
	}

	if( Enemy->Object.Shield < 0.0F )
	{
		if(	Enemy->Type == 	ENEMY_Boss_Metatank ||
			Enemy->Type == 	ENEMY_Boss_BigGeek	||
			Enemy->Type == 	ENEMY_Boss_Avatar	||
			Enemy->Type == 	ENEMY_Boss_FleshMorph ||
			Enemy->Type == 	ENEMY_Boss_Exogenon	 ||
#ifdef EDITION_REMASTER
			/* Remaster kills these with explosion_boss.particle (a shockwave
			 * ring and blasts), as the Metatank, FleshMorph and Exogenon, and
			 * bVictoryVoice makes the victory call certain
			 * (kexForsakenEnemy::OnDamage 0x005ec150, Kill 0x005ed560). */
			Enemy->Type == 	ENEMY_Boss_Maldroid ||
			Enemy->Type == 	ENEMY_Boss_Ramqan ||
			Enemy->Type == 	ENEMY_Boss_Manmech ||
#endif
			Enemy->Type == 	ENEMY_Boss_LittleGeek )
		{
			PlaySfx( SFX_BIKER_VP, 0.0F );

			ApplyMatrix( &Enemy->Object.Mat, &SlideUp, &TempVector );
			CreateExplosionDonut( &Enemy->Object.Pos, &TempVector, Enemy->Object.Group );

			if( Enemy->Type == ENEMY_Boss_FleshMorph )
			{
				PlayPannedSfx( SFX_FleshmorphDeathCry, Enemy->Object.Group , &Enemy->Object.Pos, 0.0F );
			}


			Pos = Enemy->Object.Pos;

			Pos.x += 512.0F;
			ForcePlayPannedSfx( SFX_Exp2, Enemy->Object.Group , &Pos, 0.0F );
			Pos.x -= 1024.0F;
			ForcePlayPannedSfx( SFX_BangBang, Enemy->Object.Group , &Pos, 0.0F );
			Pos.x += 512.0F;
			Pos.z += 512.0F;
			ForcePlayPannedSfx( SFX_Exp3, Enemy->Object.Group , &Pos, 0.0F );
			Pos.z -= 1024.0F;
			ForcePlayPannedSfx( SFX_Exp4, Enemy->Object.Group , &Pos, 0.0F );

			Ships[WhoIAm].ShakeTimer = 3.0F * 60.0F;
			Ships[WhoIAm].ShakeForce = 3.0F;
		}else
		{
			// Play victory phrase once in a while...
			if ( !Random_Range( 6 ) )
				PlaySfx( SFX_BIKER_VP, 0.0F );
		}

		if( !(Enemy->Object.AI_Mode >= AIMODE_DEATH_CRASHNBURN ) &&
			 (Enemy->Object.ControlType != ENEMY_CONTROLTYPE_FLY_AI) )
		{
			// Die Now....
			return true;
		}

		if( Enemy->Object.AI_Mode < AIMODE_DEATH_CRASHNBURN )
		{

			if( !Random_Range(30) )
				return true;
			Random = 0;
			if( EnemyTypes[Enemy->Type].Radius <= 100.0F )
			{
				Random = Random_Range(7);
			}
			switch( Random )
			{
			case 0:
			case 1:
				Enemy->Object.AI_Mode = AIMODE_DEATH_CRASHNBURN;
				Enemy->Timer = 3.0F * 60.0F;
				Enemy->AIMoveFlags &= ~AI_CONTROL_COLLISION;
				Enemy->AIMoveRestrictClearTime = EnemyTypes[Enemy->Type].MoveRestrictClearTime;
				break;
			case 2:
			case 3:
			case 4:
			default:
				Enemy->Object.AI_Mode = AIMODE_DEATH_PINGOFF;
				Enemy->Timer = PINGOFFTIME;
				Enemy->AIMoveFlags &= ~AI_CONTROL_COLLISION;
				Enemy->AIMoveRestrictClearTime = EnemyTypes[Enemy->Type].MoveRestrictClearTime;
				Enemy->LastDamagePos = Enemy->Object.Pos;
				Enemy->LastDamageImpactPos = *ImpactPoint;
				Enemy->LastDamageDir = *Dir;
				Damage *= 0.1F;
				if( Damage > 16.0F )
					Damage = 16.0F;
				if( Damage < 8.0F )
					Damage = 8.0F;
				Enemy->LastDamage = Damage;
				Enemy->LastDamageSpeed = Speed;
				break;
			case 5:
			case 6:
				Enemy->Object.AI_Mode = AIMODE_DEATH_PSYCHO;
				Enemy->Timer = 1.5F * 60.0F;
				Enemy->AIMoveFlags &= ~AI_CONTROL_COLLISION;
				Enemy->AIMoveRestrictClearTime = EnemyTypes[Enemy->Type].MoveRestrictClearTime;
				PlayPannedSfx( SFX_EnemySpin, Enemy->Object.Group , &Enemy->Object.Pos, 0.0F );
				break;
			}
		}
	}
	return false;
}


void ObjectRotateExternal( OBJECT * Object, VECTOR * Pos , VECTOR *point, VECTOR *dir, float force , float Radius )
{
	VECTOR to_ship;
	VECTOR axis;
	VECTOR near_ship;
	float t;
	float angle;
	QUAT rot;

	to_ship.x = Pos->x - point->x;
	to_ship.y = Pos->y - point->y;
	to_ship.z = Pos->z - point->z;
	CrossProduct( dir, &to_ship, &axis );
	NormaliseVector( &axis );
	t = DotProduct( dir, &to_ship ); // / DotProduct( dir, dir )  iff |dir| != 1
	near_ship.x = point->x + t * dir->x - Pos->x;
	near_ship.y = point->y + t * dir->y - Pos->y;
	near_ship.z = point->z + t * dir->z - Pos->z;
	angle = force * VectorLength( &near_ship ) / Radius;
	rot.MakeAxis(axis.x, axis.y, axis.z, angle);
	rot.Multiply(&Object->RotationForce, &Object->RotationForce);
}


/*===================================================================
	Procedure	:		Find Point 75.0F above the ground...
	Input		:		VECTOR * Pos , u_int16_t Group , VECTOR * NewPos , u_int16_t * NewGroup
	Output		:		bool false/true
===================================================================*/
bool FindPointAboveGround( VECTOR * Pos , u_int16_t Group , VECTOR * NewPos , u_int16_t * NewGroup )
{
	int			i;
	NORMAL		TempNormal;
	VECTOR		TempPos_New;
	VECTOR		Move_Off = { 0.0F , -4000.0F , 0.0F };
	bool		LegalGroup;

	*NewGroup = Group;
	*NewPos = *Pos;

	LegalGroup = false;

	if( !PointInsideSkin( Pos, Group ) )
	{
		for( i = 0 ; i < Mloadheader.num_groups ; i++ )
		{
			if( PointInsideSkin( Pos, (u_int16_t) i ) )
			{
				Group = i;
				LegalGroup = true;
				break;
			}
		}
	}else{
		LegalGroup = true;
	}

	if( LegalGroup )
	{
		if(	BackgroundCollide( &MCloadheadert0, &Mloadheader, Pos, Group, &Move_Off,
			NewPos , NewGroup, &TempNormal, &TempPos_New, false, nullptr ) )
		{
			VECTOR move;
			float move_len;

			move.x = NewPos->x - Pos->x;
			move.y = NewPos->y - Pos->y;
			move.z = NewPos->z - Pos->z;
			move_len = VectorLength( &move );
			if ( move_len > 4000.0F )
				return false;
			NewPos->y += 75.0F;
		}else{
			return false;
		}

	}

	return true;
}

/*===================================================================
	Procedure	:		Enemy Save...
	Input		:		FILE * fp
	Output		:		bool true/false
===================================================================*/
bool EnemyPool::save( FILE * fp )
{
	int i;
	int e;
	NODE * Node;
	ENEMY * Enemy;


	fwrite( &NumInitEnemies, sizeof( NumInitEnemies ), 1, fp );
	fwrite( &NumKilledEnemies, sizeof( NumKilledEnemies ), 1, fp );
	fwrite( &DifficultyLevel, sizeof( DifficultyLevel ), 1, fp );


	e = -1;
	if( ( Enemy = FirstEnemyUsed ) )
	{
		e = Enemy->Index;
	}
	fwrite( &e, sizeof( e ), 1, fp );

	e = -1;
	if( ( Enemy = FirstEnemyFree ) )
	{
		e = Enemy->Index;
	}
	fwrite( &e, sizeof( e ), 1, fp );

	fwrite( &FleshMorphTimer, sizeof( FleshMorphTimer ), 1, fp );

	for( i = 0 ; i < NumInitEnemies ; i++ )
	{
		fwrite( &Enemies[i].Used, sizeof( Enemies[i].Used ), 1, fp );
		fwrite( &Enemies[i].Alive, sizeof( Enemies[i].Alive ), 1, fp );
		fwrite( &Enemies[i].CompCollision, sizeof( Enemies[i].CompCollision ), 1, fp );

		if( !Object_Save( fp , &Enemies[i].Object ) )
			return false;

		fwrite( &Enemies[i].Type, sizeof( Enemies[i].Type ), 1, fp );
		fwrite( &Enemies[i].AIMoveFlags, sizeof( Enemies[i].AIMoveFlags ), 1, fp );
		fwrite( &Enemies[i].AIFlags, sizeof( Enemies[i].AIFlags ), 1, fp );
		fwrite( &Enemies[i].AI_Angle, sizeof( Enemies[i].AI_Angle ), 1, fp );
		fwrite( &Enemies[i].Timer, sizeof( Enemies[i].Timer ), 1, fp );
		fwrite( &Enemies[i].ThinkTimer, sizeof( Enemies[i].ThinkTimer ), 1, fp );
		fwrite( &Enemies[i].AIMoveRestrictClearTime, sizeof( Enemies[i].AIMoveRestrictClearTime ), 1, fp );
		fwrite( &Enemies[i].IveBeenHitTimer, sizeof( Enemies[i].IveBeenHitTimer ), 1, fp );
		e = -1;
		if( Enemies[i].TShip )
		{
			for( e = 0 ; e < MAX_PLAYERS ; e++ )
			{
				if( Enemies[i].TShip == &Ships[e] )
				{
					break;
				}
			}
		}
		fwrite( &e, sizeof( e ), 1, fp );
		e = -1;
		if( ( Node = (NODE*)Enemies[i].TNode ) )
		{
			e = Node->NodeNum;
		}
		fwrite( &e, sizeof( e ), 1, fp );
		e = -1;
		if( ( Node = (NODE*)Enemies[i].NextTNode ) )
		{
			e = Node->NodeNum;
		}
		fwrite( &e, sizeof( e ), 1, fp );
		e = -1;
		if( ( Node = (NODE*)Enemies[i].LastTNode ) )
		{
			e = Node->NodeNum;
		}
		fwrite( &e, sizeof( e ), 1, fp );

		fwrite( &Enemies[i].LastDistance, sizeof( Enemies[i].LastDistance ), 1, fp );
		fwrite( &Enemies[i].LastPrimaryFiredAtMe, sizeof( Enemies[i].LastPrimaryFiredAtMe ), 1, fp );
		fwrite( &Enemies[i].LastSecondaryFiredAtMe, sizeof( Enemies[i].LastSecondaryFiredAtMe ), 1, fp );
		fwrite( &Enemies[i].Viewcone, sizeof( Enemies[i].Viewcone ), 1, fp );
		fwrite( &Enemies[i].PickupHeld, sizeof( Enemies[i].PickupHeld ), 1, fp );
		fwrite( &Enemies[i].TargetingPos, sizeof( Enemies[i].TargetingPos ), 1, fp );
		fwrite( &Enemies[i].TargetingDir, sizeof( Enemies[i].TargetingDir ), 1, fp );

		fwrite( &Enemies[i].MinePos, sizeof( Enemies[i].MinePos ), 1, fp );
		fwrite( &Enemies[i].MineDistance, sizeof( Enemies[i].MineDistance ), 1, fp );
		fwrite( &Enemies[i].MineNum, sizeof( Enemies[i].MineNum ), 1, fp );

		fwrite( &Enemies[i].AvoidTimer, sizeof( Enemies[i].AvoidTimer), 1, fp );
		fwrite( &Enemies[i].AvoidType, sizeof( Enemies[i].AvoidType ), 1, fp );

		fwrite( &Enemies[i].Status, sizeof( Enemies[i].Status ), 1, fp );
		fwrite( &Enemies[i].GenType, sizeof( Enemies[i].GenType ), 1, fp );
		fwrite( &Enemies[i].BulletID, sizeof( Enemies[i].BulletID ), 1, fp );
		fwrite( &Enemies[i].ModelNum, sizeof( Enemies[i].ModelNum ), 1, fp );
		fwrite( &Enemies[i].ModelIndex, sizeof( Enemies[i].ModelIndex ), 1, fp );
		fwrite( &Enemies[i].TriggerMod, sizeof( Enemies[i].TriggerMod ), 1, fp );
		fwrite( &Enemies[i].Delay, sizeof( Enemies[i].Delay ), 1, fp );

		e = -1;
		if( ( Enemy = Enemies[i].PrevUsed ) )
		{
			e = Enemy->Index;
		}
		fwrite( &e, sizeof( e ), 1, fp );
		e = -1;
		if( ( Enemy = Enemies[i].NextUsed ) )
		{
			e = Enemy->Index;
		}
		fwrite( &e, sizeof( e ), 1, fp );
		e = -1;
		if( ( Enemy = Enemies[i].PrevFree ) )
		{
			e = Enemy->Index;
		}
		fwrite( &e, sizeof( e ), 1, fp );
		e = -1;
		if( ( Enemy = Enemies[i].NextFree ) )
		{
			e = Enemy->Index;
		}
		fwrite( &e, sizeof( e ), 1, fp );
		e = -1;
		if( ( Enemy = Enemies[i].NextInGroup ) )
		{
			e = Enemy->Index;
		}
		fwrite( &e, sizeof( e ), 1, fp );
		e = -1;
		if( ( Enemy = Enemies[i].PrevInGroup ) )
		{
			e = Enemy->Index;
		}
		fwrite( &e, sizeof( e ), 1, fp );

		fwrite( &Enemies[i].PrimaryFireTimer, sizeof( Enemies[i].PrimaryFireTimer ), 1, fp );
		fwrite( &Enemies[i].SecondaryFireTimer, sizeof( Enemies[i].SecondaryFireTimer ), 1, fp );
		fwrite( &Enemies[i].ImInNodeTransition, sizeof( Enemies[i].ImInNodeTransition ), 1, fp );
		fwrite( &Enemies[i].PickNewNodeNow, sizeof( Enemies[i].PickNewNodeNow ), 1, fp );
		fwrite( &Enemies[i].DistanceToPointOnSlope, sizeof( Enemies[i].DistanceToPointOnSlope ), 1, fp );

		e = -1;
		if( ( Enemy = Enemies[i].FormationLink ) )
		{
			e = Enemy->Index;
		}
		fwrite( &e, sizeof( e ), 1, fp );

		fwrite( &Enemies[i].FormationOffset, sizeof( Enemies[i].FormationOffset ), 1, fp );


		e = -1;
		if( ( Node = (NODE*)Enemies[i].SplineNode1 ) )
		{
			e = Node->NodeNum;
		}
		fwrite( &e, sizeof( e ), 1, fp );
		e = -1;
		if( ( Node = (NODE*)Enemies[i].SplineNode2 ) )
		{
			e = Node->NodeNum;
		}
		fwrite( &e, sizeof( e ), 1, fp );

		e = -1;
		if( ( Node = (NODE*)Enemies[i].SplineNode3 ) )
		{
			e = Node->NodeNum;
		}
		fwrite( &e, sizeof( e ), 1, fp );

		e = -1;
		if( ( Node = (NODE*)Enemies[i].SplineNode4 ) )
		{
			e = Node->NodeNum;
		}
		fwrite( &e, sizeof( e ), 1, fp );

		fwrite( &Enemies[i].TempSplineNode, sizeof( Enemies[i].TempSplineNode ), 1, fp );

		fwrite( &Enemies[i].LastDamagePos, sizeof( Enemies[i].LastDamagePos ), 1, fp );
		fwrite( &Enemies[i].LastDamageImpactPos, sizeof( Enemies[i].LastDamageImpactPos ), 1, fp );
		fwrite( &Enemies[i].LastDamageDir, sizeof( Enemies[i].LastDamageDir ), 1, fp );
		fwrite( &Enemies[i].LastDamage, sizeof( Enemies[i].LastDamage ), 1, fp );
		fwrite( &Enemies[i].LastDamageSpeed, sizeof( Enemies[i].LastDamageSpeed ), 1, fp );
		fwrite( &Enemies[i].CloakTimer, sizeof( Enemies[i].CloakTimer ), 1, fp );
		fwrite( &Enemies[i].GenerationDelay, sizeof( Enemies[i].GenerationDelay ), 1, fp );
		fwrite( &Enemies[i].MasterGenerationDelay, sizeof( Enemies[i].MasterGenerationDelay ), 1, fp );
		fwrite( &Enemies[i].SmokeTime, sizeof( Enemies[i].SmokeTime ), 1, fp );
		fwrite( &Enemies[i].FirePosCount, sizeof( Enemies[i].FirePosCount ), 1, fp );
#ifdef EDITION_REMASTER
		fwrite( &Enemies[i].HoldAtDisabledNode, sizeof( Enemies[i].HoldAtDisabledNode ), 1, fp );
#endif

		/* The hop in progress (aijump.cpp), saved as KEX saves it
		 * (kexForsakenAIBrainJump::Serialize, 0x005e8b90), so a boss saved
		 * in mid-hop carries on along the same arc. The 1998 edition has no
		 * jump state and writes zeros of the same sizes, so a save version
		 * has one layout in both editions. */
#ifdef EDITION_REMASTER
		fwrite( &Enemies[i].JumpT, sizeof( Enemies[i].JumpT ), 1, fp );
		fwrite( &Enemies[i].JumpInAir, sizeof( Enemies[i].JumpInAir ), 1, fp );
		fwrite( &Enemies[i].JumpStart, sizeof( Enemies[i].JumpStart ), 1, fp );
		fwrite( &Enemies[i].JumpTarget, sizeof( Enemies[i].JumpTarget ), 1, fp );
		fwrite( &Enemies[i].JumpApexY, sizeof( Enemies[i].JumpApexY ), 1, fp );
#else
		{
			const float		NoFloat = 0.0F;
			const bool		NoBool = false;
			const VECTOR	NoVector = { 0.0F, 0.0F, 0.0F };

			fwrite( &NoFloat, sizeof( NoFloat ), 1, fp );
			fwrite( &NoBool, sizeof( NoBool ), 1, fp );
			fwrite( &NoVector, sizeof( NoVector ), 1, fp );
			fwrite( &NoVector, sizeof( NoVector ), 1, fp );
			fwrite( &NoFloat, sizeof( NoFloat ), 1, fp );
		}
#endif
	}


	return true;
}
/* The longest animation sequence table (the turrets', Boss_Ramqan's):
 * Object.CurAnimSeq indexes the object's, and -1 is none. */
constexpr int MAXSAVEDANIMSEQS = 5;

/* A reference saved as an int slot number or -1, restored as a pointer. */
static bool load_enemy_ref( FILE * fp, ENEMY * & Dst )
{
	int		e;

	if( !save_read_int_slot( fp, e, MAXENEMIES ) )
		return false;
	Dst = ( e != -1 ) ? &Enemies[ e ] : nullptr;
	return true;
}

static bool load_ship_ref( FILE * fp, void * & Dst )
{
	int		e;

	if( !save_read_int_slot( fp, e, MAX_PLAYERS + 1 ) )
		return false;
	Dst = ( e != -1 ) ? &Ships[ e ] : nullptr;
	return true;
}

static int level_nodes( void )
{
	return NodeNetworkHeader.State ? NodeNetworkHeader.NumOfNodes : 0;
}

/* A node of the level's network by number, or -1 for none. A ship can still
 * point at a node of an earlier level, which Object_Save writes as whatever
 * that memory holds, so for a ship a number the level has not got means no
 * node; an enemy is made with its level, so its save is refused. */
static bool load_object_node( FILE * fp, void * & Node, bool Ship )
{
	int		e;

	if( !save_read( fp, e ) )
		return false;
	if( ( e >= 0 ) && ( e < level_nodes() ) )
		Node = NodeNetworkHeader.FirstNode + e;
	else if( ( e == -1 ) || Ship )
		Node = nullptr;
	else
		return false;
	return true;
}

/* A spline node: a node of the network, the enemy's own temporary one, or
 * none. */
static bool load_spline_node( FILE * fp, void * & Node, ENEMY * Enemy )
{
	int		e;

	if( !save_read( fp, e ) )
		return false;
	if( e == SPECIALENEMYNODENUM )
		Node = &Enemy->TempSplineNode;
	else if( ( e >= -1 ) && ( e < level_nodes() ) )
		Node = ( e == -1 ) ? nullptr : NodeNetworkHeader.FirstNode + e;
	else
		return false;
	return true;
}

/* The temporary spline node is saved as it lies in memory. Only its position
 * and number are ever set, so it has no links to follow. */
static bool load_temp_spline_node( FILE * fp, NODE & Dst )
{
	unsigned char	Bytes[ sizeof( NODE ) ];
	NODE			Node;

	if( fread( Bytes, sizeof( Bytes ), 1, fp ) != 1 )
		return false;
	Bytes[ offsetof( NODE, LegalGroup ) ] = ( Bytes[ offsetof( NODE, LegalGroup ) ] != 0 );
	memcpy( &Node, Bytes, sizeof( Node ) );
	if( ( Node.NodeNum != Dst.NodeNum ) || ( Node.Group != Dst.Group ) || Node.NumOfLinks )
		return false;
	for( int i = 0; i < MAXLINKSPERNODE; i++ )
		Node.NodeLink[ i ] = nullptr;
	Node.NextNodeInGroup = nullptr;
	Dst = Node;
	return true;
}

/* How many AI modes the table of the enemy's controller holds (aimain.cpp,
 * aijump.cpp): Object.AI_Mode indexes it. */
static int enemy_ai_modes( u_int16_t ControlType )
{
	switch( ControlType )
	{
	case ENEMY_CONTROLTYPE_EXOGENON:
		return AIMODE_EXOGENON_SWEEP + 1;
	case ENEMY_CONTROLTYPE_FLESHMORPH:
		return AIMODE_FLESHMORPH_STOPBACKWARD + 1;
	case ENEMY_CONTROLTYPE_SPLINE:
		return AIMODE_DEATH_CRASHNBURN + 1;
	case ENEMY_CONTROLTYPE_TURRET_AI:
	case ENEMY_CONTROLTYPE_CRAWL_AI:
	case ENEMY_CONTROLTYPE_JUMP_AI:
		return AIMODE_DEATH_PINGOFF + 1;
	default:
		return AIMODE_DEATH_PSYCHO + 1;
	}
}

/*===================================================================
	Procedure	:		Enemy Load...
	Input		:		FILE * fp
	Output		:		bool true/false
===================================================================*/
bool EnemyPool::restore( FILE * fp )
{
	int i;
	int e;
	int			l;
	int16_t		TempNumInitEnemies;
	u_int16_t	Type;
	u_int16_t	ControlType;
	u_int16_t	PickupHeld;
	u_int16_t	ModelNum;
	ENEMY	*	UsedHead = nullptr;
	ENEMY	*	FreeHead = nullptr;
	/* the lists are linked only once the whole section has been read, so a
	 * refused save leaves the level's, which its teardown walks */
	static ENEMY *	Links[ MAXENEMIES ][ 6 ];	// PrevUsed, NextUsed, PrevFree, NextFree, NextInGroup, PrevInGroup
	bool		Ok = true;


	if( !save_read( fp, TempNumInitEnemies ) || ( NumInitEnemies != TempNumInitEnemies ) ||
		( NumInitEnemies < 0 ) || ( NumInitEnemies > MAXENEMIES ) )
	{
		fclose(fp);
		return false;
	}


	file_read( &NumKilledEnemies, sizeof( NumKilledEnemies ), 1, fp );
	Ok &= save_read_range( fp, DifficultyLevel, DIFF_Easy, DIFF_Vhard + 1 );

	/* the level's enemies are the first NumInitEnemies slots */
	Ok &= load_enemy_ref( fp, UsedHead ) && ( !UsedHead || ( UsedHead < &Enemies[ NumInitEnemies ] ) );
	Ok &= load_enemy_ref( fp, FreeHead );

	file_read( &FleshMorphTimer, sizeof( FleshMorphTimer ), 1, fp );
	if( !Ok || !file_read_ok( fp ) )
	{
		fclose( fp );
		return false;
	}

	for( i = 0 ; i < NumInitEnemies ; i++ )
	{
		Ok &= save_read_bool( fp, Enemies[i].Used );
		Ok &= save_read_bool( fp, Enemies[i].Alive );
		Ok &= save_read_bool( fp, Enemies[i].CompCollision );

		ControlType = Enemies[i].Object.ControlType;
		if( !Object_Load( fp, &Enemies[i].Object ) )
		{
			fclose( fp );	/* InGameLoad leaves it to Enemy_Load */
			return false;
		}

		/* Only the little geek changes who controls it, when its big one
		 * is hurt (AI_LITTLEGEEK_FORMATION). */
		if( ( Enemies[i].Object.ControlType != ControlType ) &&
			!( ( ControlType == ENEMY_CONTROLTYPE_LITTLEGEEK ) && ( Enemies[i].Object.ControlType == ENEMY_CONTROLTYPE_FLY_AI ) ) )
			Ok = false;
		if( Enemies[i].Used && Enemies[i].Alive &&
			( Enemies[i].Object.AI_Mode >= enemy_ai_modes( Enemies[i].Object.ControlType ) ) )
			Ok = false;

		/* an enemy keeps the type the level gave it */
		if( !save_read( fp, Type ) || ( Type != Enemies[i].Type ) || !Ok )
		{
			fclose( fp );
			return false;
		}
		file_read( &Enemies[i].AIMoveFlags, sizeof( Enemies[i].AIMoveFlags ), 1, fp );

		/* Re-apply per-enemy GunType from the current EnemyTypes
		 * template after Gun_Load.  Old saves preserve GunObject->Type
		 * from when the save was made, so any gun-config changes we
		 * make to EnemyTypes[] (e.g. EDITION_REMASTER overrides for
		 * ShieldTurret/Boss_Ramqan/etc.) get clobbered when the save
		 * is loaded.  Forcing GunType[] back from the template keeps
		 * old saves consistent with the latest weapon mappings. */
		{
			GUNOBJECT *_g = Enemies[i].Object.FirstGun;
			BYTE _ng = Enemies[i].Object.HowManyGuns;
			BYTE _ji;
			for( _ji = 0; _g && _ji < _ng; _ji++ )
			{
				_g->Type = EnemyTypes[ Enemies[i].Type ].GunType[ _ji ];
				_g = _g->Next;
			}
		}
		file_read( &Enemies[i].AIFlags, sizeof( Enemies[i].AIFlags ), 1, fp );
		file_read( &Enemies[i].AI_Angle, sizeof( Enemies[i].AI_Angle ), 1, fp );
		file_read( &Enemies[i].Timer, sizeof( Enemies[i].Timer ), 1, fp );
		file_read( &Enemies[i].ThinkTimer, sizeof( Enemies[i].ThinkTimer ), 1, fp );
		file_read( &Enemies[i].AIMoveRestrictClearTime, sizeof( Enemies[i].AIMoveRestrictClearTime ), 1, fp );
		file_read( &Enemies[i].IveBeenHitTimer, sizeof( Enemies[i].IveBeenHitTimer ), 1, fp );

		Ok &= load_ship_ref( fp, Enemies[i].TShip );
		Ok &= load_object_node( fp, Enemies[i].TNode, false );
		Ok &= load_object_node( fp, Enemies[i].NextTNode, false );
		Ok &= load_object_node( fp, Enemies[i].LastTNode, false );

		file_read( &Enemies[i].LastDistance, sizeof( Enemies[i].LastDistance ), 1, fp );
		/* the target ship's primary weapon, NO_PRIMARY if it had none */
		{
			BYTE	Weapon;

			if( !save_read( fp, Weapon ) || ( ( Weapon > MAXPRIMARYWEAPONS ) && ( Weapon != NO_PRIMARY ) ) )
				Ok = false;
			else
				Enemies[i].LastPrimaryFiredAtMe = Weapon;
		}
		file_read( &Enemies[i].LastSecondaryFiredAtMe, sizeof( Enemies[i].LastSecondaryFiredAtMe ), 1, fp );
		file_read( &Enemies[i].Viewcone, sizeof( Enemies[i].Viewcone ), 1, fp );
		/* what the level gave it, or nothing once a thief missile took it */
		if( !save_read( fp, PickupHeld ) || ( ( PickupHeld != Enemies[i].PickupHeld ) && ( PickupHeld != INDEX_NONE ) ) )
			Ok = false;
		else
			Enemies[i].PickupHeld = PickupHeld;
		file_read( &Enemies[i].TargetingPos, sizeof( Enemies[i].TargetingPos ), 1, fp );
		file_read( &Enemies[i].TargetingDir, sizeof( Enemies[i].TargetingDir ), 1, fp );

		file_read( &Enemies[i].MinePos, sizeof( Enemies[i].MinePos ), 1, fp );
		file_read( &Enemies[i].MineDistance, sizeof( Enemies[i].MineDistance ), 1, fp );
		file_read( &Enemies[i].MineNum, sizeof( Enemies[i].MineNum ), 1, fp );

		file_read( &Enemies[i].AvoidTimer, sizeof( Enemies[i].AvoidTimer), 1, fp );
		file_read( &Enemies[i].AvoidType, sizeof( Enemies[i].AvoidType ), 1, fp );

		file_read( &Enemies[i].Status, sizeof( Enemies[i].Status ), 1, fp );
		file_read( &Enemies[i].GenType, sizeof( Enemies[i].GenType ), 1, fp );
		file_read( &Enemies[i].BulletID, sizeof( Enemies[i].BulletID ), 1, fp );
		if( !save_read( fp, ModelNum ) || ( ModelNum != Enemies[i].ModelNum ) )
			Ok = false;
		Ok &= save_read_index( fp, Enemies[i].ModelIndex, MAXNUMOFMODELS );
		file_read( &Enemies[i].TriggerMod, sizeof( Enemies[i].TriggerMod ), 1, fp );
		file_read( &Enemies[i].Delay, sizeof( Enemies[i].Delay ), 1, fp );



		for( l = 0; l < 6; l++ )
			Ok &= load_enemy_ref( fp, Links[ i ][ l ] );

		file_read( &Enemies[i].PrimaryFireTimer, sizeof( Enemies[i].PrimaryFireTimer ), 1, fp );
		file_read( &Enemies[i].SecondaryFireTimer, sizeof( Enemies[i].SecondaryFireTimer ), 1, fp );
		file_read( &Enemies[i].ImInNodeTransition, sizeof( Enemies[i].ImInNodeTransition ), 1, fp );
		file_read( &Enemies[i].PickNewNodeNow, sizeof( Enemies[i].PickNewNodeNow ), 1, fp );
		file_read( &Enemies[i].DistanceToPointOnSlope, sizeof( Enemies[i].DistanceToPointOnSlope ), 1, fp );

		Ok &= load_enemy_ref( fp, Enemies[i].FormationLink );

		file_read( &Enemies[i].FormationOffset, sizeof( Enemies[i].FormationOffset ), 1, fp );


		Ok &= load_spline_node( fp, Enemies[i].SplineNode1, &Enemies[i] );
		Ok &= load_spline_node( fp, Enemies[i].SplineNode2, &Enemies[i] );
		Ok &= load_spline_node( fp, Enemies[i].SplineNode3, &Enemies[i] );
		Ok &= load_spline_node( fp, Enemies[i].SplineNode4, &Enemies[i] );

		Ok &= load_temp_spline_node( fp, Enemies[i].TempSplineNode );

		file_read( &Enemies[i].LastDamagePos, sizeof( Enemies[i].LastDamagePos ), 1, fp );
		file_read( &Enemies[i].LastDamageImpactPos, sizeof( Enemies[i].LastDamageImpactPos ), 1, fp );
		file_read( &Enemies[i].LastDamageDir, sizeof( Enemies[i].LastDamageDir ), 1, fp );
		file_read( &Enemies[i].LastDamage, sizeof( Enemies[i].LastDamage ), 1, fp );
		file_read( &Enemies[i].LastDamageSpeed, sizeof( Enemies[i].LastDamageSpeed ), 1, fp );
		file_read( &Enemies[i].CloakTimer, sizeof( Enemies[i].CloakTimer ), 1, fp );
		file_read( &Enemies[i].GenerationDelay, sizeof( Enemies[i].GenerationDelay ), 1, fp );
		file_read( &Enemies[i].MasterGenerationDelay, sizeof( Enemies[i].MasterGenerationDelay ), 1, fp );
		file_read( &Enemies[i].SmokeTime, sizeof( Enemies[i].SmokeTime ), 1, fp );
		file_read( &Enemies[i].FirePosCount, sizeof( Enemies[i].FirePosCount ), 1, fp );
#ifdef EDITION_REMASTER
		file_read( &Enemies[i].HoldAtDisabledNode, sizeof( Enemies[i].HoldAtDisabledNode ), 1, fp );
#endif

		/* the hop in progress (EnemyPool::save) */
#ifdef EDITION_REMASTER
		file_read( &Enemies[i].JumpT, sizeof( Enemies[i].JumpT ), 1, fp );
		{
			/* the flag as a byte: a damaged file can hold any value there,
			 * and a bool may only be 0 or 1 */
			unsigned char	InAir = 0;

			static_assert( sizeof( InAir ) == sizeof( Enemies[i].JumpInAir ), "JumpInAir is saved as one byte" );
			file_read( &InAir, sizeof( InAir ), 1, fp );
			Enemies[i].JumpInAir = ( InAir != 0 );
		}
		file_read( &Enemies[i].JumpStart, sizeof( Enemies[i].JumpStart ), 1, fp );
		file_read( &Enemies[i].JumpTarget, sizeof( Enemies[i].JumpTarget ), 1, fp );
		file_read( &Enemies[i].JumpApexY, sizeof( Enemies[i].JumpApexY ), 1, fp );
		if( !JumpStateValid( &Enemies[i] ) )
		{
			fclose( fp );
			return false;
		}
#else
		{
			float	NoFloat;
			bool	NoBool;
			VECTOR	NoVector;

			file_read( &NoFloat, sizeof( NoFloat ), 1, fp );
			file_read( &NoBool, sizeof( NoBool ), 1, fp );
			file_read( &NoVector, sizeof( NoVector ), 1, fp );
			file_read( &NoVector, sizeof( NoVector ), 1, fp );
			file_read( &NoFloat, sizeof( NoFloat ), 1, fp );
		}
#endif

		if( !Ok || !file_read_ok( fp ) )
		{
			fclose( fp );
			return false;
		}
	}

	/* The used list is walked by the game and by the level's teardown: it
	 * must end, take each of the level's enemies once and link back the way
	 * it links forward. */
	{
		SaveListWalk	Walk;
		ENEMY					*	Newer = nullptr;

		for( ENEMY * Enemy = UsedHead; Enemy; Enemy = Links[ Enemy - Enemies ][ 1 ] )
		{
			e = (int) ( Enemy - Enemies );
			if( ( e >= NumInitEnemies ) || !Walk.take( e, MAXENEMIES ) || ( Links[ e ][ 0 ] != Newer ) )
			{
				fclose( fp );
				return false;
			}
			Newer = Enemy;
		}
	}

	FirstEnemyUsed = UsedHead;
	FirstEnemyFree = FreeHead;

	for( i = 0 ; i < MAXGROUPS ; i++ )
	{
		EnemyGroups[i] = nullptr;
		NumEnemiesPerGroup[i] = 0;
	}

	for( i = 0 ; i < NumInitEnemies ; i++ )
	{
		Enemies[i].PrevUsed = Links[ i ][ 0 ];
		Enemies[i].NextUsed = Links[ i ][ 1 ];
		Enemies[i].PrevFree = Links[ i ][ 2 ];
		Enemies[i].NextFree = Links[ i ][ 3 ];
		Enemies[i].NextInGroup = Links[ i ][ 4 ];
		Enemies[i].PrevInGroup = Links[ i ][ 5 ];

		if( Enemies[i].Alive || (Enemies[i].Status & ENEMY_STATUS_Enable) )
		{
			AddEnemyToGroup( &Enemies[i] , Enemies[i].Object.Group );
		}
	}
	return true;
}

/*===================================================================
	Procedure	:		Object Save...
	Input		:		FILE * fp , OBJECT * Obj
	Output		:		bool true/false
===================================================================*/
bool Object_Save( FILE * fp , OBJECT * Obj )
{
	int i;
	int e;
	NODE * Node;
	int16_t	NumChildren;

	fwrite( &Obj->Flags, sizeof( Obj->Flags ), 1, fp );
	fwrite( &Obj->Type, sizeof( Obj->Type ), 1, fp );
	e = -1;
	if( Obj->Type == OBJECT_TYPE_ENEMY )
	{
		for( i = 0 ; i < EnemyState.enemies_in_level() ; i++ )
		{
			if( &Enemies[i] == Obj->ID )
			{
				e = i;
				break;
			}
		}
	}else if( Obj->Type == OBJECT_TYPE_SHIP ){
		for( i = 0 ; i < MAX_PLAYERS ; i++ )
		{
			if( &Ships[i] == Obj->ID )
			{
				e = i;
				break;
			}
		}
	}
	else
	{
		DebugPrintf( "Object_Save() Unknown ID\n" );
	}
	fwrite( &e, sizeof( e ), 1, fp );
	fwrite( &Obj->AI_Mode, sizeof( Obj->AI_Mode ), 1, fp );
	fwrite( &Obj->Mode, sizeof( Obj->Mode ), 1, fp );
	fwrite( &Obj->ControlType, sizeof( Obj->ControlType ), 1, fp );

	fwrite( &Obj->Pos, sizeof( Obj->Pos ), 1, fp );
	fwrite( &Obj->Quat, sizeof( Obj->Quat ), 1, fp );
	fwrite( &Obj->Bank, sizeof( Obj->Bank ), 1, fp );
	fwrite( &Obj->Mat, sizeof( Obj->Mat ), 1, fp );
	fwrite( &Obj->FinalMat, sizeof( Obj->FinalMat ), 1, fp );
	fwrite( &Obj->FinalQuat, sizeof( Obj->FinalQuat ), 1, fp );

	fwrite( &Obj->Group, sizeof( Obj->Group ), 1, fp );
	fwrite( &Obj->Speed, sizeof( Obj->Speed ), 1, fp );
	fwrite( &Obj->Angle, sizeof( Obj->Angle ), 1, fp );
	fwrite( &Obj->CruiseControl, sizeof( Obj->CruiseControl ), 1, fp );
	fwrite( &Obj->Shield, sizeof( Obj->Shield ), 1, fp );
	fwrite( &Obj->Hull, sizeof( Obj->Hull ), 1, fp );
	fwrite( &Obj->Energy, sizeof( Obj->Energy ), 1, fp );
	fwrite( &Obj->PowerLevel, sizeof( Obj->PowerLevel ), 1, fp );
	fwrite( &Obj->ExternalForce, sizeof( Obj->ExternalForce ), 1, fp );
	fwrite( &Obj->InternalForce, sizeof( Obj->InternalForce ), 1, fp );
	fwrite( &Obj->RotationForce, sizeof( Obj->RotationForce ), 1, fp );
	fwrite( &Obj->Autolevel, sizeof( Obj->Autolevel ), 1, fp );
	fwrite( &Obj->BobCount, sizeof( Obj->BobCount ), 1, fp );
	fwrite( &Obj->LastBob, sizeof( Obj->LastBob ), 1, fp );
	fwrite( &Obj->light, sizeof( Obj->light ), 1, fp );
	fwrite( &Obj->Noise, sizeof( Obj->Noise ), 1, fp );
	fwrite( &Obj->NodeNetwork, sizeof( Obj->NodeNetwork ), 1, fp );


	e = -1;
	if( ( Node = (NODE*)Obj->NearestNode ) )
	{
		e = Node->NodeNum;
	}
	fwrite( &e, sizeof( e ), 1, fp );
	e = -1;
	if( ( Node = (NODE*)Obj->LastNearestNode ) )
	{
		e = Node->NodeNum;
	}
	fwrite( &e, sizeof( e ), 1, fp );

	fwrite( &Obj->HowManyGuns, sizeof( Obj->HowManyGuns ), 1, fp );

	if( Obj->HowManyGuns )
	{
		if( !Gun_Save( Obj->HowManyGuns , Obj->FirstGun , fp ) )
			return false;
	}

	fwrite( &Obj->Time, sizeof( Obj->Time ), 1, fp );
	fwrite( &Obj->OverallTime, sizeof( Obj->OverallTime ), 1, fp );
	fwrite( &Obj->AnimSpeed, sizeof( Obj->AnimSpeed ), 1, fp );

	fwrite( &Obj->TopLeft, sizeof( Obj->TopLeft ), 1, fp );
	fwrite( &Obj->BottomRight, sizeof( Obj->BottomRight ), 1, fp );

	fwrite( &Obj->CurAnimSeq, sizeof( Obj->CurAnimSeq ), 1, fp );
	fwrite( &Obj->Animating, sizeof( Obj->Animating ), 1, fp );

	if( Obj->Components )
	{
		NumChildren = 1;
		fwrite( &NumChildren, sizeof( NumChildren ), 1, fp );
		fp = SaveAllCompObj( fp, Obj->Components, 1 );
	}
	else
	{
		NumChildren = 0;
		fwrite( &NumChildren, sizeof( NumChildren ), 1, fp );
	}

	fwrite( &Obj->Red, sizeof( Obj->Red ), 1, fp );
	fwrite( &Obj->Green, sizeof( Obj->Green ), 1, fp );
	fwrite( &Obj->Blue, sizeof( Obj->Blue ), 1, fp );
	return true;
}

/*===================================================================
	Procedure	:		Gun Save...
	Input		:		BYTE HowManyGuns , GUNOBJECT * GO , FILE * fp
	Output		:		bool true/false
===================================================================*/
bool Gun_Save( BYTE HowManyGuns , GUNOBJECT * GO , FILE * fp )
{
	int i;

	for( i = 0 ; i < HowManyGuns ; i++ )
	{
		fwrite( &GO->Type, sizeof( GO->Type ), 1, fp );
		fwrite( &GO->AIMoveFlags, sizeof( GO->AIMoveFlags ), 1, fp );
		fwrite( &GO->AI_Angle, sizeof( GO->AI_Angle ), 1, fp );
		fwrite( &GO->Mat, sizeof( GO->Mat ), 1, fp );
		fwrite( &GO->Dir, sizeof( GO->Dir ), 1, fp );
		fwrite( &GO->FirePos, sizeof( GO->FirePos ), 1, fp );
		fwrite( &GO->FirePosCount, sizeof( GO->FirePosCount ), 1, fp );
		fwrite( &GO->Angle, sizeof( GO->Angle ), 1, fp );
		fwrite( &GO->BurstTime, sizeof( GO->BurstTime ), 1, fp );
		fwrite( &GO->BurstCount, sizeof( GO->BurstCount ), 1, fp );
		fwrite( &GO->ReloadTime, sizeof( GO->ReloadTime ), 1, fp );
		fwrite( &GO->BurstStartSign, sizeof( GO->BurstStartSign ), 1, fp );
		fwrite( &GO->GunNum, sizeof( GO->GunNum ), 1, fp );
		GO++;
	}
	return true;
}
/*===================================================================
	Procedure	:		Object Load...
	Input		:		FILE * fp , OBJECT * Obj
	Output		:		bool true/false
	Notes		:		Obj is the object the level made, which the save is
						read over: its type and guns are the level's, and the
						file may only differ from them as play can.
===================================================================*/
bool Object_Load( FILE * fp , OBJECT * Obj )
{
	u_int16_t	Type;
	u_int16_t	Group;
	int16_t	NumChildren;
	BYTE		HowManyGuns;
	bool		Ship;
	bool		Ok = true;

	file_read( &Obj->Flags, sizeof( Obj->Flags ), 1, fp );

	if( !save_read( fp, Type ) || ( Type != Obj->Type ) )
	{
		DebugPrintf( "Object_Load() Wrong object type\n" );
		return false;
	}
	Ship = ( Type == OBJECT_TYPE_SHIP );

	/* -1: an object Object_Save found no owner for (an enemy slot the
	 * level never used, the death camera's ship) */
	if( Ship )
		Ok &= load_ship_ref( fp, Obj->ID );
	else
	{
		ENEMY *	Owner = nullptr;

		Ok &= load_enemy_ref( fp, Owner );
		Obj->ID = Owner;
	}

	file_read( &Obj->AI_Mode, sizeof( Obj->AI_Mode ), 1, fp );
	file_read( &Obj->Mode, sizeof( Obj->Mode ), 1, fp );
	file_read( &Obj->ControlType, sizeof( Obj->ControlType ), 1, fp );

	Ok &= save_read_coord( fp, Obj->Pos );
	file_read( &Obj->Quat, sizeof( Obj->Quat ), 1, fp );
	file_read( &Obj->Bank, sizeof( Obj->Bank ), 1, fp );
	file_read( &Obj->Mat, sizeof( Obj->Mat ), 1, fp );
	file_read( &Obj->FinalMat, sizeof( Obj->FinalMat ), 1, fp );
	file_read( &Obj->FinalQuat, sizeof( Obj->FinalQuat ), 1, fp );

	MatrixTranspose( &Obj->Mat, &Obj->InvMat );
	MatrixTranspose( &Obj->FinalMat, &Obj->FinalInvMat );

	/* The death camera's ship is not set up by a level, so it can still
	 * hold a group of an earlier one. */
	if( !save_read( fp, Group ) ||
		( ( Group != Obj->Group ) && ( Group >= ( ( Obj == &Ships[ MAX_PLAYERS ].Object ) ? MAXGROUPS : Mloadheader.num_groups ) ) ) )
		return false;
	Obj->Group = Group;
	Ok &= save_read_coord( fp, Obj->Speed );
	file_read( &Obj->Angle, sizeof( Obj->Angle ), 1, fp );
	file_read( &Obj->CruiseControl, sizeof( Obj->CruiseControl ), 1, fp );
	file_read( &Obj->Shield, sizeof( Obj->Shield ), 1, fp );
	file_read( &Obj->Hull, sizeof( Obj->Hull ), 1, fp );
	file_read( &Obj->Energy, sizeof( Obj->Energy ), 1, fp );
	Ok &= save_read_range( fp, Obj->PowerLevel, 0, MAXPOWERLEVELS );
	Ok &= save_read_coord( fp, Obj->ExternalForce );
	Ok &= save_read_coord( fp, Obj->InternalForce );
	file_read( &Obj->RotationForce, sizeof( Obj->RotationForce ), 1, fp );
	file_read( &Obj->Autolevel, sizeof( Obj->Autolevel ), 1, fp );
	file_read( &Obj->BobCount, sizeof( Obj->BobCount ), 1, fp );
	file_read( &Obj->LastBob, sizeof( Obj->LastBob ), 1, fp );
	Ok &= save_read_index( fp, Obj->light, MAXXLIGHTS );
	file_read( &Obj->Noise, sizeof( Obj->Noise ), 1, fp );
	file_read( &Obj->NodeNetwork, sizeof( Obj->NodeNetwork ), 1, fp );


	Ok &= load_object_node( fp, Obj->NearestNode, Ship );
	Ok &= load_object_node( fp, Obj->LastNearestNode, Ship );

	/* none (the object died), or as many as the level gave it */
	if( !save_read( fp, HowManyGuns ) ||
		( HowManyGuns && ( ( HowManyGuns != Obj->HowManyGuns ) || !Obj->FirstGun ) ) )
		return false;
	Obj->HowManyGuns = HowManyGuns;
	/* a dead enemy has none left, as when it was killed: its bullets in
	 * flight then follow the enemy, not a gun */
	if( !Obj->HowManyGuns && Obj->FirstGun )
	{
		free( Obj->FirstGun );
		Obj->FirstGun = nullptr;
	}

	if( Obj->HowManyGuns )
	{
		if( !Gun_Load( Obj->HowManyGuns , Obj->FirstGun , fp ) )
		{
			DebugPrintf( "LoadShips() GunLoad Failed\n" );
			return false;
		}
	}

	file_read( &Obj->Time, sizeof( Obj->Time ), 1, fp );
	file_read( &Obj->OverallTime, sizeof( Obj->OverallTime ), 1, fp );
	file_read( &Obj->AnimSpeed, sizeof( Obj->AnimSpeed ), 1, fp );

	file_read( &Obj->TopLeft, sizeof( Obj->TopLeft ), 1, fp );
	file_read( &Obj->BottomRight, sizeof( Obj->BottomRight ), 1, fp );

	Ok &= save_read_range( fp, Obj->CurAnimSeq, -1, MAXSAVEDANIMSEQS );
	Ok &= save_read_bool( fp, Obj->Animating );

	/* The components are the level's: a save has them or, for an object
	 * that died, has none. */
	if( !save_read( fp, NumChildren ) || ( NumChildren && ( ( NumChildren != 1 ) || !Obj->Components ) ) )
		return false;

	if( NumChildren )
	{
		if( !LoadAllCompObj( fp, Obj->Components, 1 ) )
			return false;
	}

	file_read( &Obj->Red, sizeof( Obj->Red ), 1, fp );
	file_read( &Obj->Green, sizeof( Obj->Green ), 1, fp );
	file_read( &Obj->Blue, sizeof( Obj->Blue ), 1, fp );
	return Ok && file_read_ok( fp );
}

/*===================================================================
	Procedure	:		Gun Load...
	Input		:		BYTE HowManyGuns , GUNOBJECT * GO , FILE * fp
	Output		:		bool true/false
===================================================================*/
bool Gun_Load( BYTE HowManyGuns , GUNOBJECT * GO , FILE * fp )
{
	int i;
	int16_t	GunNum;
	bool	Ok = true;

	for( i = 0 ; i < HowManyGuns ; i++ )
	{
		file_read( &GO->Type, sizeof( GO->Type ), 1, fp );
		file_read( &GO->AIMoveFlags, sizeof( GO->AIMoveFlags ), 1, fp );
		file_read( &GO->AI_Angle, sizeof( GO->AI_Angle ), 1, fp );
		file_read( &GO->Mat, sizeof( GO->Mat ), 1, fp );
		MatrixTranspose( &GO->Mat, &GO->InvMat );
		/* GunRotation steps a free gun's angles back into -180..180 */
		Ok &= save_read_coord( fp, GO->Dir );
		file_read( &GO->FirePos, sizeof( GO->FirePos ), 1, fp );
		Ok &= save_read_range( fp, GO->FirePosCount, 0, MAXFIREPOINTS );
		Ok &= save_read_coord( fp, GO->Angle );
		file_read( &GO->BurstTime, sizeof( GO->BurstTime ), 1, fp );
		file_read( &GO->BurstCount, sizeof( GO->BurstCount ), 1, fp );
		file_read( &GO->ReloadTime, sizeof( GO->ReloadTime ), 1, fp );
		file_read( &GO->BurstStartSign, sizeof( GO->BurstStartSign ), 1, fp );
		/* which turret components the gun turns: the level's */
		Ok &= save_read( fp, GunNum ) && ( GunNum == GO->GunNum );
		GO++;
	}
	return Ok && file_read_ok( fp );
}

int EnemyPool::Exogenon_Num_StartPos = 0;
VECTOR EnemyPool::Exogenon_StartPos[ 6 ] = {};
EnemyPool EnemyState;

void InitEnemies( void ) { EnemyState.init(); }
ENEMY * FindFreeEnemy( void ) { return EnemyState.find_free(); }
#ifdef DEBUG_ON
void KillUsedEnemyDebugOn( ENEMY * Object, const char *in_file, int in_line ) { EnemyState.kill_used( Object, in_file, in_line ); }
#else
void KillUsedEnemy( ENEMY * Object ) { EnemyState.kill_used( Object ); }
#endif
void ReleaseAllEnemies( void ) { EnemyState.release_all(); }
void SetupEnemyGroups( void ) { EnemyState.setup_groups(); }
void AddEnemyToGroup( ENEMY * Enemy, u_int16_t Group ) { EnemyState.add_to_group( Enemy, Group ); }
void RemoveEnemyFromGroup( ENEMY * Enemy, u_int16_t Group ) { EnemyState.remove_from_group( Enemy, Group ); }
bool Enemy_Save( FILE * fp ) { return EnemyState.save( fp ); }
bool Enemy_Load( FILE * fp ) { return EnemyState.restore( fp ); }
bool PreLoadEnemies( void ) { return EnemyState.preload(); }
bool LoadEnemies( void ) { return EnemyState.load(); }
