
//
// General Networking
//

#include "game/main.h"
#include <stddef.h>
#include <stdio.h>

#include "math/new3d.h"
#include "math/quat.h"
#include "game/compobjects.h"
#include "game/bgobjects.h"
#include "game/object.h"
#include "net/networking.h"
#include "net/msg_check.h"
#include "net/score_snapshot.h"
#include "audio/sfx.h"
#include "data/config.h"
#include "game/ships.h"
#include "util/util.h"

/* definitions for the globals networking.h declares */
NetConfig NetCfg{};
bool PlayerReady[MAX_PLAYERS];

#include "rendering/2dtextures.h"
#include "data/mload.h"
#include "game/triggers.h"
#include "game/pickups.h"
#include "game/primary.h"
#include "game/secondary.h"
#include "data/mload.h"
#include "rendering/text.h"
#include "game/models.h"
#include "rendering/render.h"
#include "net/net.h"
#include "rendering/lights.h"
#include "ui/title.h"
#include "net/multiplayer.h"
#include "input/controls.h"
#include "rendering/screenpolys.h"
#include "game/goal.h"
#include <stdio.h>
#include "ui/local.h"
#include "game/stats.h"
#include "ui/version.h"
#include "net/net_tracker.h"
#include "util/timer.h"
#include "game/oct2.h"
#include "game/debugview.h"
#include "input/input.h"
#include "util/platform.h"

BYTE WhoIAm = UNASSIGNED_SHIP;

int	PacketGot[256];
int	PacketSize[256];

u_int32_t RecPacketSize				= 0;
u_int32_t MaxRecPacketSize				= 0;
u_int32_t BytesPerSecRec				= 0;
u_int32_t BytesPerSecSent				= 0;
u_int32_t CurrentBytesPerSecRec		= 0;
u_int32_t CurrentBytesPerSecSent		= 0;
u_int32_t MaxCurrentBytesPerSecRec		= 0;
u_int32_t MaxCurrentBytesPerSecSent	= 0;
float BytesPerSecTimer				= 0.0F;

#define YourVersion "YOUR VERSION: " PXVersion

constexpr auto ONEOVER32767 = (1.0F / 32767.0F);
constexpr auto ONEOVER256 = (1.0F / 256.0F);

constexpr auto SHORTBANKMODIFIER = (32767.0F / MAXBANKANGLE );
constexpr auto SHORTANGLEMODIFIERPACK = (32767.0F / 45.0F);
constexpr auto SHORTANGLEMODIFIERUNPACK = (45.0F / 32767.0F);

u_int32_t BuildShipFlags( BYTE Player );
void UnPackShipFlags( BYTE Player , u_int32_t Flags );

float NetUpdateInterval = 4.0F;
int OldPPSValue;
int OldUseShortPackets;
int OldColPerspective;
float PacketDelay = 4.0F;					// How long before I start to Declerate him.....
float HostDutyTimer = 0.0F;
float NetUpdateIntervalHostDuties = 30.0F;
void SetShipBankAndMat( OBJECT * ShipObjPnt );

int16_t	MaxKills = 0;


extern	float	DemoAvgFps;


int16_t	NextworkOldBikeNum = -1;

float PrevHull;
float PrevShield;
float		Interval = 0.0F;
SHIPHEALTHMSG PlayerHealths[ MAX_PLAYERS+1 ];
u_int8_t ShipHealthColour[ MAX_PLAYERS+1 ];
float ShipHealthColourInterval[ MAX_PLAYERS+1 ];


int16_t	BikeModels[ MAXBIKETYPES ] = {

	MODEL_Borg,
	MODEL_Beard,
	MODEL_LaJay,
	MODEL_Excop,
	MODEL_Trucker,
	MODEL_Foetoid,
	MODEL_JapBird,
	MODEL_Nutter,
	MODEL_Rhesus,
	MODEL_Joe,
	MODEL_Shark,
	MODEL_HK5,
	MODEL_Nubia,
	MODEL_Mofisto,
	MODEL_Cerbero,
	MODEL_Slick,
	MODEL_Borg,

};

int16_t					NamesAreLegal = 1;
SHORTNAMETYPE			Names;	// all the players short Names....
BYTE					MyGameStatus = STATUS_Normal;//
BYTE					OverallGameStatus = STATUS_Null;
BYTE					GameStatus[MAX_PLAYERS + 1];	// Game Status for every Ship...
// this tells the drones what status the host thinks hes in..
BYTE					OldGameStatus[MAX_PLAYERS + 1];	// Game Status for every Ship...
int16_t					Lives = 3;

network_player_t * host_network_player = nullptr;

void CreateReGen( u_int16_t ship );

bool	HostDuties = false;
bool					IsHost = true;

BYTE					Current_Camera_View = 0;		// which object is currently using the camera view....

PRIMBULLPOSDIR				TempPrimBullPosDir;
SECBULLPOSDIR				TempSecBullPosDir;
SHORTGLOBALSHIP			ShortGlobalShip;
VERYSHORTGLOBALSHIP	VeryShortGlobalShip;
SHIPDIEDINFO					TempDied;
SETTIME							TempTimeSet;
TITANBITS						TempTitanBits;

FSHORTGLOBALSHIP			FShortGlobalShip;
FVERYSHORTGLOBALSHIP	FVeryShortGlobalShip;
GROUPONLY_FVERYSHORTGLOBALSHIP	GroupOnly_FVeryShortGlobalShip;

PICKUPINFO						TempPickup;
VERYSHORTPICKUPINFO		VeryShortTempPickup;
KILLPICKUPINFO				TempKillPickup;
TEAMGOALSINFO				TempTeamGoals;
SHOCKWAVEINFO				TempShockwave;
BGOUPDATEINFO				TempBGOUpdate;
SHIPHIT							TempShipHit;
SHORTSHIPHIT					ShortTempShipHit;

MISSEDPICKUPMSG			MissedPickups[ MAXMISSEDPICKUPS ];
SHORTPICKUP					MissedInitPickups[ MAXMISSEDPICKUPS ];
SHORTKILLPICKUP				MissedKillPickups[ MAXMISSEDPICKUPS ];
int16_t								NumMissedPickups = 0;
int16_t								NumMissedInitPickups = 0;
int16_t								NumMissedKillPickups = 0;

MISSEDMINEMSG				MissedMines[ MAXMISSEDMINES ];
SHORTMINE						MissedInitMines[ MAXMISSEDMINES ];
int16_t								NumMissedMines = 0;
int16_t								NumMissedInitMines = 0;

GLOBALSHIP              Ships[MAX_PLAYERS+1];

px_timer_t	LastPacketTime[MAX_PLAYERS+1];

/* The send buffer every message is composed in, field by field through a
 * record pointer: aligned for the widest field (the 3DS faults on a VFP or
 * multiple load/store at an unaligned address), and zeroed before each
 * message so padding and unset fields go out as zeros, never stale bytes. */
alignas( 8 ) BYTE	CommBuff[MAX_BUFFER_SIZE];

/* Received messages are copied here before anything reads them, for the
 * same alignment reason and so no handler reads beyond what arrived. */
alignas( 8 ) static BYTE	EvalBuff[MAX_BUFFER_SIZE];

/* The wire format. Every message is sent as raw memory, so these sizes and
 * offsets are the protocol: the values are the desktop build's at f267f915
 * (tests/net_wire_manifest.golden, which pins every field; make -C tests
 * test_net_wire checks it for the host and the 3DS compiler). Asserting the
 * sizes here makes any build that drifts -- including the 3DS build -- fail
 * to compile rather than fail to interoperate. */
static_assert( sizeof( UPDATEMSG ) == 68, "wire size" );
static_assert( sizeof( HEREIAMMSG ) == 3, "wire size" );
static_assert( sizeof( INITMSG ) == 408, "wire size" );
static_assert( sizeof( SHIPHITMSG ) == 56, "wire size" );
static_assert( sizeof( PRIMBULLPOSDIRMSG ) == 72, "wire size" );
static_assert( sizeof( SECBULLPOSDIRMSG ) == 76, "wire size" );
static_assert( sizeof( SHIPDIEDMSG ) == 20, "wire size" );
static_assert( sizeof( DROPPICKUPMSG ) == 56, "wire size" );
static_assert( sizeof( KILLPICKUPMSG ) == 8, "wire size" );
static_assert( sizeof( STATUSMSG ) == 24, "wire size" );
static_assert( sizeof( NETSETTINGSMSG ) == 20, "wire size" );
static_assert( sizeof( SHORTPICKUPMSG ) == 264, "wire size" );
static_assert( sizeof( SHOCKWAVEMSG ) == 28, "wire size" );
static_assert( sizeof( FUPDATEMSG ) == 68, "wire size" );
static_assert( sizeof( SHORTMINEMSG ) == 232, "wire size" );
static_assert( sizeof( TEXTMSG ) == 515, "wire size" );
static_assert( sizeof( SHORTREGENSLOTMSG ) == 244, "wire size" );
static_assert( sizeof( SHORTTRIGGERMSG ) == 244, "wire size" );
static_assert( sizeof( SHORTTRIGVARMSG ) == 244, "wire size" );
static_assert( sizeof( BGOUPDATEMSG ) == 12, "wire size" );
static_assert( sizeof( LONGSTATUSMSG ) == 64, "wire size" );
static_assert( sizeof( SETTIMEMSG ) == 8, "wire size" );
static_assert( sizeof( REQTIMEMSG ) == 2, "wire size" );
static_assert( sizeof( BIKENUMMSG ) == 3, "wire size" );
static_assert( sizeof( VERYSHORTUPDATEMSG ) == 40, "wire size" );
static_assert( sizeof( VERYSHORTFUPDATEMSG ) == 44, "wire size" );
static_assert( sizeof( TEAMGOALSMSG ) == 10, "wire size" );
static_assert( sizeof( YOUQUITMSG ) == 3, "wire size" );
static_assert( sizeof( SHORTSHIPHITMSG ) == 36, "wire size" );
static_assert( sizeof( TITANBITSMSG ) == 184, "wire size" );
static_assert( sizeof( GROUPONLY_VERYSHORTFUPDATEMSG ) == 28, "wire size" );
static_assert( sizeof( VERYSHORTDROPPICKUPMSG ) == 36, "wire size" );
static_assert( sizeof( SHIPHEALTHMSG ) == 4, "wire size" );
static_assert( sizeof( SCORESNAPSHOTMSG ) == 8 + SCORE_SNAPSHOT_ROWS * ( MAX_PLAYERS + 1 + 2 ) * 4, "wire size" );
/* INITMSG's sender is not byte 1 (that is PlayerReady[0]) */
static_assert( offsetof( INITMSG, PlayerReady ) == 1 && offsetof( INITMSG, WhoIAm ) == 24
	&& offsetof( INITMSG, YouAre ) == 25 && offsetof( INITMSG, LevelName ) == 376, "INITMSG layout" );
static_assert( sizeof( INITMSG ) <= MAX_BUFFER_SIZE && sizeof( TEXTMSG ) <= MAX_BUFFER_SIZE, "largest messages fit the buffers" );
static_assert( MAX_BUFFER_SIZE <= NETWORK_MAX_PACKET && sizeof( SCORESNAPSHOTMSG ) <= NETWORK_MAX_PACKET, "the transport takes every message" );

int		RealPacketSize[256];

MATRIX	TempMatrix = {
				1.0F, 0.0F, 0.0F, 0.0F,
				0.0F, 1.0F, 0.0F, 0.0F,
				0.0F, 0.0F, 1.0F, 0.0F,
				0.0F, 0.0F, 0.0F, 1.0F };

bool	UseShortPackets;
bool	MyUseShortPackets;

float FlagVolume;

bool msg_is_valid( int msg_type )
{
	switch( msg_type )
	{
	case MSG_YOUQUIT:
	case MSG_BIKENUM:
	case MSG_HEREIAM:
	case MSG_INIT:
	case MSG_VERYSHORTUPDATE:
	case MSG_UPDATE:
	case MSG_FUPDATE:
	case MSG_VERYSHORTFUPDATE:
	case MSG_GROUPONLY_VERYSHORTFUPDATE:
	case MSG_DROPPICKUP:
	case MSG_VERYSHORTDROPPICKUP:
	case MSG_KILLPICKUP:
	case MSG_TEAMGOALS:
	case MSG_SHOCKWAVE:
	case MSG_BGOUPDATE:
	case MSG_PRIMBULLPOSDIR:
	case MSG_SECBULLPOSDIR:
	case MSG_TITANBITS:
	case MSG_SHIPHIT:
	case MSG_SHORTSHIPHIT:
	case MSG_SHIPDIED:
	case MSG_REQTIME:
	case MSG_SETTIME:
	case MSG_STATUS:
	case MSG_NETSETTINGS:
	case MSG_LONGSTATUS:
	case MSG_SHORTPICKUP:
	case MSG_SHORTREGENSLOT:
	case MSG_SHORTTRIGGER:
	case MSG_SHORTTRIGVAR:
	case MSG_SHORTMINE:
	case MSG_TEXTMSG:
	case MSG_VERYSHORTINTERPOLATE:
	case MSG_INTERPOLATE:
	case MSG_SHIPHEALTH:
	case MSG_SCORESNAPSHOT:
		return true;
	}
	return false;
}

const char* msg_to_str( int msg_type )
{
	switch( msg_type )
	{
	case MSG_YOUQUIT:                        return "MSG_YOUQUIT";                      break;
	case MSG_BIKENUM:                        return "MSG_BIKENUM";                      break;
	case MSG_HEREIAM:                        return "MSG_HEREIAM";                      break;
	case MSG_INIT:                           return "MSG_INIT";                         break;
	case MSG_VERYSHORTUPDATE:                return "MSG_VERYSHORTUPDATE";              break;
	case MSG_UPDATE:                         return "MSG_UPDATE";                       break;
	case MSG_FUPDATE:                        return "MSG_FUPDATE";                      break;
	case MSG_VERYSHORTFUPDATE:               return "MSG_VERYSHORTFUPDATE";             break;
	case MSG_GROUPONLY_VERYSHORTFUPDATE:     return "MSG_GROUPONLY_VERYSHORTFUPDATE";   break;
	case MSG_DROPPICKUP:                     return "MSG_DROPPICKUP";                   break;
	case MSG_VERYSHORTDROPPICKUP:            return "MSG_VERYSHORTDROPPICKUP";          break;
	case MSG_KILLPICKUP:                     return "MSG_KILLPICKUP";                   break;
	case MSG_TEAMGOALS:                      return "MSG_TEAMGOALS";                    break;
	case MSG_SHOCKWAVE:                      return "MSG_SHOCKWAVE";                    break;
	case MSG_BGOUPDATE:                      return "MSG_BGOUPDATE";                    break;
	case MSG_PRIMBULLPOSDIR:                 return "MSG_PRIMBULLPOSDIR";               break;
	case MSG_SECBULLPOSDIR:                  return "MSG_SECBULLPOSDIR";                break;
	case MSG_TITANBITS:                      return "MSG_TITANBITS";                    break;
	case MSG_SHIPHIT:                        return "MSG_SHIPHIT";                      break;
	case MSG_SHORTSHIPHIT:                   return "MSG_SHORTSHIPHIT";                 break;
	case MSG_SHIPDIED:                       return "MSG_SHIPDIED";                     break;
	case MSG_REQTIME:                        return "MSG_REQTIME";                      break;
	case MSG_SETTIME:                        return "MSG_SETTIME";                      break;
	case MSG_STATUS:                         return "MSG_STATUS";                       break;
	case MSG_NETSETTINGS:                    return "MSG_NETSETTINGS";                  break;
	case MSG_LONGSTATUS:                     return "MSG_LONGSTATUS";                   break;
	case MSG_SHORTPICKUP:                    return "MSG_SHORTPICKUP";                  break;
	case MSG_SHORTREGENSLOT:                 return "MSG_SHORTREGENSLOT";               break;
	case MSG_SHORTTRIGGER:                   return "MSG_SHORTTRIGGER";                 break;
	case MSG_SHORTTRIGVAR:                   return "MSG_SHORTTRIGVAR";                 break;
	case MSG_SHORTMINE:                      return "MSG_SHORTMINE";                    break;
	case MSG_TEXTMSG:                        return "MSG_TEXTMSG";                      break;
	case MSG_VERYSHORTINTERPOLATE:           return "MSG_VERYSHORTINTERPOLATE";         break;
	case MSG_INTERPOLATE:                    return "MSG_INTERPOLATE";                  break;
	case MSG_SHIPHEALTH:                     return "MSG_SHIPHEALTH";                   break;
	case MSG_SCORESNAPSHOT:                  return "MSG_SCORESNAPSHOT";                break;
	}
	return "UNKNOWN";
}

void set_player_name( int BikeNum, char* name )
{
	if( !name || BikeNum < 0 || BikeNum >= MAX_PLAYERS ) return;
	copy_string( Names[BikeNum], sizeof( Names[BikeNum] ), name );
	Names[BikeNum][MAXSHORTNAME-1] = 0;
}

void set_my_player_name( void )
{
	set_player_name( WhoIAm, &biker_name[0] );
}

/* A length as the short messages carry it: 256 x the length in a u_int16_t
 * (the receiver multiplies by ONEOVER256). A ship blasted faster than the
 * field holds (several hits in one frame) gets the largest value instead
 * of an out-of-range float conversion. */
static u_int16_t Scalar256( float length )
{
	float scaled = 256.0F * length;
	if( !( scaled < 65535.0F ) )	// also NaN
		return 65535;
	if( scaled < 0.0F )
		return 0;
	return (u_int16_t) scaled;
}

void SendANormalUpdate( void )
{
	VECTOR	Move_Off;

	if( !UseShortPackets )
	{
		ShortGlobalShip.Flags = BuildShipFlags(WhoIAm);

		ShortGlobalShip.GroupImIn	= (BYTE) Ships[WhoIAm].Object.Group;    //
		ShortGlobalShip.Pos			= Ships[WhoIAm].Object.Pos		;	  // x , y , z position
		ShortGlobalShip.Move_Off	= Ships[WhoIAm].Move_Off;	  // Last Movement..x , y , z
		ShortGlobalShip.Quat		= Ships[WhoIAm].Object.Quat;	  // Final inverse view Quat.......after banking..
		ShortGlobalShip.Status		= MyGameStatus;
		ShortGlobalShip.Angle		= Ships[WhoIAm].Object.Angle;
		ShortGlobalShip.Bank			= (int16_t) (Ships[ WhoIAm ].Object.Bank * SHORTBANKMODIFIER);
		SendGameMessage(MSG_UPDATE, 0, 0, 0, 0);
	}
	else
	{
		VeryShortGlobalShip.Flags = BuildShipFlags(WhoIAm);
		VeryShortGlobalShip.GroupImIn			= (BYTE) Ships[WhoIAm].Object.Group;    //
		VeryShortGlobalShip.Pos.x					= (int16_t) Ships[WhoIAm].Object.Pos.x;
		VeryShortGlobalShip.Pos.y					= (int16_t) Ships[WhoIAm].Object.Pos.y;
		VeryShortGlobalShip.Pos.z					= (int16_t) Ships[WhoIAm].Object.Pos.z;
		Move_Off = Ships[WhoIAm].Move_Off;
		NormaliseVector( &Move_Off );
		VeryShortGlobalShip.Move_Off_Scalar	= Scalar256( VectorLength( &Ships[WhoIAm].Move_Off ) );
		VeryShortGlobalShip.Move_Off.x			= (int16_t) (Move_Off.x * 32767.0F);
		VeryShortGlobalShip.Move_Off.y			= (int16_t) (Move_Off.y * 32767.0F);
		VeryShortGlobalShip.Move_Off.z			= (int16_t) (Move_Off.z * 32767.0F);
		VeryShortGlobalShip.Quat.w				= (int16_t) (Ships[WhoIAm].Object.Quat.w * 32767.0F);
		VeryShortGlobalShip.Quat.x				= (int16_t) (Ships[WhoIAm].Object.Quat.x * 32767.0F);
		VeryShortGlobalShip.Quat.y				= (int16_t) (Ships[WhoIAm].Object.Quat.y * 32767.0F);
		VeryShortGlobalShip.Quat.z				= (int16_t) (Ships[WhoIAm].Object.Quat.z * 32767.0F);
		VeryShortGlobalShip.Status				= MyGameStatus;
		VeryShortGlobalShip.Angle.x				= (int16_t) (Ships[WhoIAm].Object.Angle.x * SHORTANGLEMODIFIERPACK );
		VeryShortGlobalShip.Angle.y				= (int16_t) (Ships[WhoIAm].Object.Angle.y * SHORTANGLEMODIFIERPACK );
		VeryShortGlobalShip.Angle.z				= (int16_t) (Ships[WhoIAm].Object.Angle.z * SHORTANGLEMODIFIERPACK );
		VeryShortGlobalShip.Bank					= (int16_t) (Ships[ WhoIAm ].Object.Bank * SHORTBANKMODIFIER);
		SendGameMessage(MSG_VERYSHORTUPDATE, 0, 0, 0, 0);
	}
}


void NetworkGameUpdate()
{
	int i;
	VECTOR	Move_Off;

	if( ( Ships[WhoIAm].Object.Flags & ( SHIP_PrimFire | SHIP_SecFire | SHIP_MulFire ) ) )
		Ships[WhoIAm].Object.Noise = 1.0F;

	if( network_state != NETWORK_CONNECTED )
	{
		// Has to be done to stop missiles getting stuck in walls....!!!!!!!!!!!!!
		Ships[ WhoIAm ].Object.Flags &=  ~( SHIP_PrimFire | SHIP_SecFire | SHIP_MulFire );
	}
	else
	{
		ReceiveGameMessages();

		// if health changed, notify other players
		if( Ships[WhoIAm].Object.Hull != PrevHull || Ships[WhoIAm].Object.Shield != PrevShield )
		{
			SendGameMessage(MSG_SHIPHEALTH, 0, 0, 0, 0);
			PrevHull = Ships[WhoIAm].Object.Hull;
			PrevShield = Ships[WhoIAm].Object.Shield;
		}

		// Update each bike's health colour timer
		for(i = 0; i < MAX_PLAYERS+1; i++)
		{
			ShipHealthColourInterval[i] -= framelag;
			if( ShipHealthColourInterval[i] <= 0.0F )
				ShipHealthColour[i] = YELLOW; // default
		}

		if( ( Ships[WhoIAm].Object.Flags & ( SHIP_PrimFire | SHIP_SecFire | SHIP_MulFire ) ) )
		{
			if( !UseShortPackets )
			{
				FShortGlobalShip.Flags					= BuildShipFlags(WhoIAm);
				FShortGlobalShip.GroupImIn				= (BYTE) Ships[WhoIAm].Object.Group;    //
				FShortGlobalShip.Primary				= PrimaryToFireLookup[ Ships[WhoIAm].Primary ];
				FShortGlobalShip.Secondary				= SecondaryToFireLookup[ Ships[WhoIAm].Secondary ];
				FShortGlobalShip.Pos					= Ships[WhoIAm].Object.Pos		;	  // x , y , z position
				FShortGlobalShip.Move_Off				= Ships[WhoIAm].Move_Off;	  // Last Movement..x , y , z
				FShortGlobalShip.Quat					= Ships[WhoIAm].Object.Quat;// Final inverse view Quat.......after banking..
				FShortGlobalShip.PrimPowerLevel			= (BYTE) Ships[ WhoIAm ].PrimPowerLevel;
				FShortGlobalShip.Angle					= Ships[ WhoIAm ].Object.Angle;
				FShortGlobalShip.Bank					= (int16_t) (Ships[ WhoIAm ].Object.Bank * SHORTBANKMODIFIER);
				/* As written since 1998, SHIP_MulFire is always set here; the
				 * evident intent is Flags & (SHIP_SecFire | SHIP_MulFire). It is
				 * on the wire, so changing it is a protocol decision (owner). */
				SendGameMessage(MSG_FUPDATE, 0, 0, 0, (BYTE)((Ships[WhoIAm].Object.Flags & SHIP_SecFire) | SHIP_MulFire));
			}
			else
			{
				FVeryShortGlobalShip.Flags				= BuildShipFlags(WhoIAm);
				FVeryShortGlobalShip.GroupImIn			= (BYTE) Ships[WhoIAm].Object.Group;    //
				FVeryShortGlobalShip.Pos.x				= (int16_t) Ships[WhoIAm].Object.Pos.x;
				FVeryShortGlobalShip.Pos.y				= (int16_t) Ships[WhoIAm].Object.Pos.y;
				FVeryShortGlobalShip.Pos.z				= (int16_t) Ships[WhoIAm].Object.Pos.z;
				Move_Off = Ships[WhoIAm].Move_Off;
				NormaliseVector( &Move_Off );
				FVeryShortGlobalShip.Move_Off_Scalar	= Scalar256( VectorLength( &Ships[WhoIAm].Move_Off ) );
				FVeryShortGlobalShip.Move_Off.x			= (int16_t) (Move_Off.x * 32767.0F);
				FVeryShortGlobalShip.Move_Off.y			= (int16_t) (Move_Off.y * 32767.0F);
				FVeryShortGlobalShip.Move_Off.z			= (int16_t) (Move_Off.z * 32767.0F);
				FVeryShortGlobalShip.Quat.w				= (int16_t) (Ships[WhoIAm].Object.Quat.w * 32767.0F);
				FVeryShortGlobalShip.Quat.x				= (int16_t) (Ships[WhoIAm].Object.Quat.x * 32767.0F);
				FVeryShortGlobalShip.Quat.y				= (int16_t) (Ships[WhoIAm].Object.Quat.y * 32767.0F);
				FVeryShortGlobalShip.Quat.z				= (int16_t) (Ships[WhoIAm].Object.Quat.z * 32767.0F);
				FVeryShortGlobalShip.Angle.x			= (int16_t) (Ships[WhoIAm].Object.Angle.x * SHORTANGLEMODIFIERPACK );
				FVeryShortGlobalShip.Angle.y			= (int16_t) (Ships[WhoIAm].Object.Angle.y * SHORTANGLEMODIFIERPACK );
				FVeryShortGlobalShip.Angle.z			= (int16_t) (Ships[WhoIAm].Object.Angle.z * SHORTANGLEMODIFIERPACK );
				FVeryShortGlobalShip.Bank				= (int16_t) (Ships[ WhoIAm ].Object.Bank * SHORTBANKMODIFIER);
				FVeryShortGlobalShip.Primary			= PrimaryToFireLookup[ Ships[WhoIAm].Primary ];
				FVeryShortGlobalShip.Secondary			= SecondaryToFireLookup[ Ships[WhoIAm].Secondary ];
				FVeryShortGlobalShip.PrimPowerLevel		= (BYTE) Ships[ WhoIAm ].PrimPowerLevel;

				/* As written since 1998, SHIP_MulFire is always set here; the
				 * evident intent is Flags & (SHIP_SecFire | SHIP_MulFire). It is
				 * on the wire, so changing it is a protocol decision (owner). */
				SendGameMessage(MSG_VERYSHORTFUPDATE, 0, 0, 0, (BYTE)((Ships[WhoIAm].Object.Flags & SHIP_SecFire) | SHIP_MulFire));
			}
			Ships[ WhoIAm ].Object.Flags &=  ~( SHIP_PrimFire | SHIP_SecFire | SHIP_MulFire );
			Interval = NetUpdateInterval;

		}
		else
		{
			Interval -= framelag;
			if( Interval <= 0.0F )
			{
				Interval = NetUpdateInterval;
				SendANormalUpdate();
			}
		}

		HostDutyTimer -= framelag;

		if( HostDutyTimer <= 0.0F )
		{
			HostDutyTimer = NetUpdateIntervalHostDuties;
			HostDuties = false;
			// If someone has joined or somebody requests it then send everyone a stats update
			if( IsHost == true )
			{
				for( i = 0 ; i < MAX_PLAYERS ; i++ )
				{
					if( ( i != WhoIAm ) && (GameStatus[i] == STATUS_Joining ) )
					{
						if( Ships[i].RegenSlots != 0 )
						{
							SendGameMessage( MSG_SHORTREGENSLOT, 0, (BYTE) i, 0, 0 );
							HostDuties = true;
							Ships[i].RegenSlots = 0;
						}
						else if( Ships[i].Triggers != 0 )
						{
							SendGameMessage( MSG_SHORTTRIGGER, 0, (BYTE) i, 0, 0 );
							HostDuties = true;
							Ships[i].Triggers = 0;
						}
						else if( Ships[i].TrigVars != 0 )
						{
							SendGameMessage( MSG_SHORTTRIGVAR, 0, (BYTE) i, 0, 0 );
							HostDuties = true;
							Ships[i].TrigVars = 0;
						}
						else if( Ships[i].Mines != 0 )
						{
							SendGameMessage( MSG_SHORTMINE, 0, (BYTE) i, 0, 0 );
							HostDuties = true;
							Ships[i].Mines = 0;
						}
						else if(	Ships[i].Pickups != 0 )
						{
							SendGameMessage( MSG_SHORTPICKUP, 0, (BYTE) i, 0, 0 );
							HostDuties = true;
							Ships[i].Pickups = 0;
						}
						// reset them untill we get another request.....
					}
				}
			}
		}
	}

	// The Host can Dynamicaly change settings
	if( IsHost && !CurrentMenu )
	{
		// changed packet rate
		if ( OldPPSValue != PacketsSlider.value )
		{
			OldPPSValue = PacketsSlider.value;
			NetUpdateInterval	= (60.0F / PacketsSlider.value);
			SendGameMessage(MSG_NETSETTINGS, 0, 0, 0, 0);
			AddColourMessageToQue(MsgColours.SystemMessageColour, "%d %s" , PacketsSlider.value , PACKETS_PER_SECOND_SET );
		}
		// changed collision perspective
		if ( OldColPerspective != ColPerspective )
		{
			OldColPerspective = ColPerspective;
			SendGameMessage(MSG_NETSETTINGS, 0, 0, 0, 0);
			if(ColPerspective == COLPERS_Forsaken)
				AddColourMessageToQue( MsgColours.SystemMessageColour, "SHOOTER NOW DECIDES COLLISIONS" );
			else if(ColPerspective == COLPERS_Descent)
				AddColourMessageToQue( MsgColours.SystemMessageColour, "TARGET NOW DECIDES COLLISIONS" );

		}
		// changed short packets
		if ( OldUseShortPackets != UseShortPackets )
		{
			OldUseShortPackets = UseShortPackets;
			SendGameMessage(MSG_NETSETTINGS, 0, 0, 0, 0);
			if(UseShortPackets)
				AddColourMessageToQue( MsgColours.SystemMessageColour, "SHORT PACKETS ENABLED" );
			else
				AddColourMessageToQue( MsgColours.SystemMessageColour, "SHORT PACKETS DISABLED" );

		}
	}
}


void PrimBullPosDirSend( u_int16_t OwnerType, u_int16_t OwnerID, u_int16_t BulletID, int8_t Weapon,
						u_int16_t Group, VECTOR * Pos, VECTOR * Offset, VECTOR * Dir, VECTOR * Up,
						int16_t PowerLevel, float PLevel )
{
	TempPrimBullPosDir.OwnerType = OwnerType;
	TempPrimBullPosDir.OwnerID = OwnerID;
	TempPrimBullPosDir.BulletID = BulletID;
	TempPrimBullPosDir.Weapon = Weapon;
	TempPrimBullPosDir.Group = Group;
	TempPrimBullPosDir.Pos = *Pos;
	TempPrimBullPosDir.Offset = *Offset;
	TempPrimBullPosDir.Dir = *Dir;
	TempPrimBullPosDir.Up = *Up;
	TempPrimBullPosDir.PowerLevel = PowerLevel;
	TempPrimBullPosDir.PLevel = PLevel;
	SendGameMessage(MSG_PRIMBULLPOSDIR, 0, 0, 0, 0);
}

void SecBullPosDirSend( u_int16_t OwnerType, u_int16_t Owner, u_int16_t BulletID, u_int16_t Group,
						VECTOR * Pos, VECTOR * Offset, VECTOR * Dir, VECTOR * UpVector,
						VECTOR * DropDir, int8_t Weapon )
{
	TempSecBullPosDir.OwnerType = OwnerType;
	TempSecBullPosDir.Owner = Owner;
	TempSecBullPosDir.BulletID = BulletID;
	TempSecBullPosDir.Group = Group;
	TempSecBullPosDir.Pos = *Pos;
	TempSecBullPosDir.Offset = *Offset;
	TempSecBullPosDir.Dir = *Dir;
	TempSecBullPosDir.UpVector = *UpVector;
	TempSecBullPosDir.DropDir = *DropDir;
	TempSecBullPosDir.Weapon = Weapon;
	SendGameMessage(MSG_SECBULLPOSDIR, 0, 0, 0, 0);
}

void TitanBitsSend( u_int16_t OwnerType, u_int16_t Owner, u_int16_t BulletID, u_int16_t Group,
						VECTOR * Pos, VECTOR * Offset, VECTOR * UpVector,
						VECTOR * DropDir, int8_t Weapon, VECTOR * Directions )
{
	int16_t	Count;

	TempTitanBits.OwnerType = OwnerType;
	TempTitanBits.Owner		= Owner;
	TempTitanBits.BulletID		= BulletID;
	TempTitanBits.Group			= Group;
	TempTitanBits.Pos			= *Pos;
	TempTitanBits.Offset		= *Offset;
	TempTitanBits.UpVector	= *UpVector;
	TempTitanBits.DropDir		= *DropDir;
	TempTitanBits.Weapon		= Weapon;
	for( Count = 0; Count < NUMTITANBITS; Count++ )
		TempTitanBits.Directions[ Count ] = Directions[ Count ];

	SendGameMessage(MSG_TITANBITS, 0, 0, 0, 0);
}

void	IHitYou( BYTE you, float Damage, VECTOR * Recoil, VECTOR * Point, VECTOR * Dir, float Force, BYTE WeaponType, BYTE Weapon, bool FramelagRecoil )
{
	VECTOR	Recoil_Off;
	if( Ships[ you ].Object.Mode != LIMBO_MODE )
	{
		if( !UseShortPackets )
		{
			if( FramelagRecoil ) TempShipHit.OneOffExternalForce = true;
			else TempShipHit.OneOffExternalForce = false;
			TempShipHit.Damage = Damage;
			TempShipHit.Recoil = *Recoil;
			TempShipHit.Point = *Point;
			TempShipHit.Point.x -= Ships[ you ].Object.Pos.x;
			TempShipHit.Point.y -= Ships[ you ].Object.Pos.y;
			TempShipHit.Point.z -= Ships[ you ].Object.Pos.z;
			TempShipHit.Dir = *Dir;
			TempShipHit.Force = Force;
			TempShipHit.WeaponType = WeaponType;
			TempShipHit.Weapon = Weapon;
			SendGameMessage( MSG_SHIPHIT, Ships[you].network_player, you, 0, 0 );
		}
		else
		{
			if( FramelagRecoil ) ShortTempShipHit.OneOffExternalForce = 1;
			else ShortTempShipHit.OneOffExternalForce = 0;
			ShortTempShipHit.Damage = Damage;

			Recoil_Off = *Recoil;
			NormaliseVector( &Recoil_Off );
			ShortTempShipHit.Recoil_Scalar = Scalar256( VectorLength( Recoil ) );
			ShortTempShipHit.Recoil.x = (int16_t) (Recoil_Off.x * 32767.0F);
			ShortTempShipHit.Recoil.y = (int16_t) (Recoil_Off.y * 32767.0F);
			ShortTempShipHit.Recoil.z = (int16_t) (Recoil_Off.z * 32767.0F);
			ShortTempShipHit.Point.x = (int16_t)(Point->x - Ships[ you ].Object.Pos.x);
			ShortTempShipHit.Point.y = (int16_t)(Point->y - Ships[ you ].Object.Pos.y);
			ShortTempShipHit.Point.z = (int16_t)(Point->z - Ships[ you ].Object.Pos.z);
			ShortTempShipHit.Dir.x = (int16_t) (Dir->x * 32767.0F);
			ShortTempShipHit.Dir.y = (int16_t) (Dir->y * 32767.0F);
			ShortTempShipHit.Dir.z = (int16_t) (Dir->z * 32767.0F);
			ShortTempShipHit.Force = Force;
			ShortTempShipHit.WeaponType = WeaponType;
			ShortTempShipHit.Weapon = Weapon;
			SendGameMessage( MSG_SHORTSHIPHIT, Ships[you].network_player, you, 0, 0 );

		}
	}
}


void	DropPickupSend( VECTOR * Pos, u_int16_t Group, VECTOR * Dir, float Speed, int16_t Type, u_int16_t IDCount, int16_t RegenSlot, bool Sparkle, float LifeCount, u_int16_t TriggerMod )
{
	if( !UseShortPackets )
	{
		TempPickup.IDCount = IDCount;
		TempPickup.Type = Type;
		TempPickup.Group = Group;
		TempPickup.Pos = *Pos;
		TempPickup.Dir = *Dir;
		TempPickup.Speed = Speed;
		TempPickup.RegenSlot = RegenSlot;
		TempPickup.Sparkle = Sparkle;
		TempPickup.LifeCount = LifeCount;
		TempPickup.TriggerMod = TriggerMod;
		SendGameMessage( MSG_DROPPICKUP, 0, 0, 0, 0 );
	}else{
		VeryShortTempPickup.IDCount = IDCount;
		VeryShortTempPickup.Type = (BYTE)Type;
		VeryShortTempPickup.Group = (BYTE) Group;
		VeryShortTempPickup.Pos.x = (int16_t) Pos->x;
		VeryShortTempPickup.Pos.y = (int16_t) Pos->y;
		VeryShortTempPickup.Pos.z = (int16_t) Pos->z;
		VeryShortTempPickup.Dir.x = (int16_t) (Dir->x * 32767.0F);
		VeryShortTempPickup.Dir.y = (int16_t) (Dir->y * 32767.0F);
		VeryShortTempPickup.Dir.z = (int16_t) (Dir->z * 32767.0F);
		VeryShortTempPickup.Speed = Speed;
		VeryShortTempPickup.RegenSlot = (BYTE) RegenSlot;
		VeryShortTempPickup.Sparkle = Sparkle;
		VeryShortTempPickup.LifeCount = LifeCount;
		VeryShortTempPickup.TriggerMod = TriggerMod;
		SendGameMessage( MSG_VERYSHORTDROPPICKUP, 0, 0, 0, 0 );
	}
}

void	KillPickupSend( u_int16_t Owner, u_int16_t IDCount, int16_t Style )
{
	TempKillPickup.Owner = Owner;
	TempKillPickup.IDCount = IDCount;
	TempKillPickup.Style = Style;
	SendGameMessage( MSG_KILLPICKUP, 0, 0, 0, 0 );
}

void	TeamGoalsSend( u_int16_t * TeamGoals )
{
	int i;
	for( i = 0; i < MAX_TEAMS; i++ ) TempTeamGoals.TeamGoals[ i ] = TeamGoals[ i ];
	SendGameMessage( MSG_TEAMGOALS, 0, 0, 0, 0 );
}

void	CreateShockwaveSend( u_int16_t /*OwnerShip*/, u_int16_t Owner, VECTOR * Pos, u_int16_t Group, float ShockwaveSize, BYTE Weapon )
{
	float dist;
	int i;

	TempShockwave.Owner = Owner;
	TempShockwave.Pos = *Pos;
	TempShockwave.Group = Group;
	TempShockwave.Weapon = Weapon;
	TempShockwave.ShockwaveSize = ShockwaveSize;


	// for every player in the game
	for(i = 0; i < MAX_PLAYERS; i++)
	{
		// excluding myself and those who aren't in normal mode
		if((GameStatus[ i ] ==  STATUS_Normal) && (i != WhoIAm))
		{
			// if they are close to me
			dist = ReturnDistanceVolumeVector( &Ships[ i ].Object.Pos, Ships[ i ].Object.Group, &Ships[ Current_Camera_View ].Object.Pos, Ships[ Current_Camera_View ].Object.Group, nullptr, nullptr );
			if( (dist >= 0.0F) && ( dist <= 500.0F ))
			{
				// send them shockwave
				SendGameMessage(MSG_SHOCKWAVE, Ships[i].network_player, 0, 0, 0 );
			}
		}
	}
}

void	UpdateBGObjectSend( u_int16_t BGObject, int16_t State, float Time )
{
	TempBGOUpdate.BGObject = BGObject;
	TempBGOUpdate.State = State;
	TempBGOUpdate.Time = Time;
	SendGameMessage( MSG_BGOUPDATE, 0, 0, 0, 0 );
}

void	ShipDiedSend( BYTE WeaponType, BYTE Weapon )
{
	TempDied.WeaponType = WeaponType;
	TempDied.Weapon = Weapon;
	SendGameMessage( MSG_SHIPDIED, 0, 0, 0, 0 );
}

void	RequestTime( void  )
{
	SendGameMessage( MSG_REQTIME, 0, 0, 0, 0 );
}

void	SetTime( float Time )
{
	TempTimeSet.Time = Time;
	SendGameMessage( MSG_SETTIME, 0, 0, 0, 0 );
}

/* NetworkCheckSession -- once per main-loop pass, outside any frame and any
 * network pump (main.cpp), so a lost session is released at a safe point.
 *
 * A pass that took long (HOME menu, sleep, a stalled machine) shows up as a
 * wall-clock gap. If it reached ENet's longest peer timeout the other
 * players have certainly dropped this machine; the transport may also
 * report the loss itself (its socket keeps failing, or a joiner saw every
 * other player time out). Then the session ends here once: the reason goes
 * to the title screen with how to rejoin, and SpecialDestroyGame leaves the
 * match and calls network_cleanup, which releases the socket service and
 * its memory. A shorter gap keeps the session (ENet decides whether the
 * peers still answer) but the frame timer is rebased so the world does not
 * jump by the time spent away. Single player is never touched: nothing
 * here runs without an active network session, and the title screen
 * (where the Join screen shows its own failures) is left alone. */
constexpr u_int32_t NET_AWAY_EXPIRED_MS = 30000;	// ENet's default peer timeoutMaximum
constexpr u_int32_t NET_AWAY_REBASE_MS = 1000;

static u_int64_t net_wall_ms( void )
{
#ifdef __3DS__
	return platform_wall_ms();
#else
	return SDL_GetTicks();
#endif
}

void NetworkCheckSession( void )
{
	static u_int64_t last_ms = 0;
	u_int64_t now = net_wall_ms();
	u_int64_t gap = last_ms ? now - last_ms : 0;
	char why[ 128 ];
	char notice[ 200 ];
	network_loss_t loss;

	last_ms = now;
	if( !network_active() || MyGameStatus == STATUS_Title )
		return;

	loss = network_session_loss();
	if( gap >= NET_AWAY_EXPIRED_MS )
		snprintf( why, sizeof( why ), "You were away for %u seconds and the game went on.", (unsigned)( gap / 1000 ) );
	else if( loss == NETWORK_LOSS_SOCKET )
		copy_string( why, sizeof( why ), "The network connection was lost." );
	else if( loss == NETWORK_LOSS_ALL_PEERS )
		copy_string( why, sizeof( why ), "Lost contact with every other player." );
	else
	{
		if( gap >= NET_AWAY_REBASE_MS )
		{
			DebugPrintf( "network: away %u ms; frame timer rebased\n", (unsigned) gap );
			RebaseFramelag();
		}
		return;
	}

	DebugPrintf( "network: session ended (%s) host=%d status=%d\n", why, IsHost ? 1 : 0, MyGameStatus );
	snprintf( notice, sizeof( notice ), "%s Rejoin from Death Match, Join Game.", why );
	SetTitleNotify( notice );
	input_buffer_reset();		// nothing held from before goes to the next screen
	SpecialDestroyGame();		// leaves the match; network_cleanup releases the session once
	RebaseFramelag();
}

static float tracker_timer = 0;
void reset_tracker()
{
	tracker_timer = 0;
}
void update_tracker()
{
	if(!IsHost || !NetCfg.tracker_enabled)
		return;
	if( tracker_timer <= 0 )
	{
		send_tracker_update( NetCfg.tracker_server, NetCfg.tracker_port );
		tracker_timer = 20; // 3 times a minute, timeout is 1 minute
	}
	tracker_timer -= real_framelag; // minus elapsed time
}

void SetupNetworkGame()
{
	int16_t i,Count;

	host_network_player = nullptr;

	for( i = 0 ; i < 256 ; i++ )
	{
		RealPacketSize[i] = 0;
	}

	RealPacketSize[MSG_UPDATE]                         = sizeof(UPDATEMSG);
	RealPacketSize[MSG_HEREIAM]                        = sizeof(HEREIAMMSG);
	RealPacketSize[MSG_INIT]                           = sizeof(INITMSG);
	RealPacketSize[MSG_SHIPHIT]                        = sizeof(SHIPHITMSG);
	RealPacketSize[MSG_PRIMBULLPOSDIR]                 = sizeof(PRIMBULLPOSDIRMSG);
	RealPacketSize[MSG_SECBULLPOSDIR]                  = sizeof(SECBULLPOSDIRMSG);
	RealPacketSize[MSG_SHIPDIED]                       = sizeof(SHIPDIEDMSG);
	RealPacketSize[MSG_DROPPICKUP]                     = sizeof(DROPPICKUPMSG);
	RealPacketSize[MSG_KILLPICKUP]                     = sizeof(KILLPICKUPMSG);
	RealPacketSize[MSG_STATUS]                         = sizeof(STATUSMSG);
	RealPacketSize[MSG_NETSETTINGS]                    = sizeof(NETSETTINGSMSG);
	RealPacketSize[MSG_SHORTPICKUP]                    = sizeof(SHORTPICKUPMSG);
	RealPacketSize[MSG_SHOCKWAVE]                      = sizeof(SHOCKWAVEMSG);
	RealPacketSize[MSG_FUPDATE]                        = sizeof(FUPDATEMSG);
	RealPacketSize[MSG_SHORTMINE]                      = sizeof(SHORTMINEMSG);
	RealPacketSize[MSG_TEXTMSG]                        = sizeof(TEXTMSG);
	RealPacketSize[MSG_SHORTREGENSLOT]                 = sizeof(SHORTREGENSLOTMSG);
	RealPacketSize[MSG_SHORTTRIGGER]                   = sizeof(SHORTTRIGGERMSG);
	RealPacketSize[MSG_SHORTTRIGVAR]                   = sizeof(SHORTTRIGVARMSG);
	RealPacketSize[MSG_BGOUPDATE]                      = sizeof(BGOUPDATEMSG);
	RealPacketSize[MSG_LONGSTATUS]                     = sizeof(LONGSTATUSMSG);
	RealPacketSize[MSG_SETTIME]                        = sizeof(SETTIMEMSG);
	RealPacketSize[MSG_REQTIME]                        = sizeof(REQTIMEMSG);
	RealPacketSize[MSG_BIKENUM]                        = sizeof(BIKENUMMSG);
	RealPacketSize[MSG_VERYSHORTUPDATE]                = sizeof(VERYSHORTUPDATEMSG);
	RealPacketSize[MSG_VERYSHORTFUPDATE]               = sizeof(VERYSHORTFUPDATEMSG);
	RealPacketSize[MSG_TEAMGOALS]                      = sizeof(TEAMGOALSMSG);
	RealPacketSize[MSG_YOUQUIT]                        = sizeof(YOUQUITMSG);
	RealPacketSize[MSG_SHORTSHIPHIT]                   = sizeof(SHORTSHIPHITMSG);
	RealPacketSize[MSG_TITANBITS]                      = sizeof(TITANBITSMSG);
	RealPacketSize[MSG_GROUPONLY_VERYSHORTFUPDATE]     = sizeof(GROUPONLY_VERYSHORTFUPDATEMSG);
	RealPacketSize[MSG_VERYSHORTDROPPICKUP]            = sizeof(VERYSHORTDROPPICKUPMSG);
	RealPacketSize[MSG_SHIPHEALTH]                     = sizeof(SHIPHEALTHMSG);
	RealPacketSize[MSG_SCORESNAPSHOT]                  = sizeof(SCORESNAPSHOTMSG);

	for( i = 0; i < 256; i++ )
	{
		if( RealPacketSize[i] < 1 ) continue;
		DebugPrintf("Packet Size: %s \t\t= %d\n",msg_to_str(i),RealPacketSize[i]);
	}

	if ( DebugViews.Debug )
		for( i = 0 ; i < 256 ; i++ )
		{
			PacketGot[i] = 0;
		PacketSize[i] = 0;

	}

	memset(&Ships,			0,				sizeof(Ships) );
	memset(&Names,			0,				sizeof(SHORTNAMETYPE) );
	memset(&GameStatus,		STATUS_Null,	sizeof(GameStatus) );
	memset(&PlayerHealths,  0,              sizeof(PlayerHealths));
	memset(&ShipHealthColourInterval, 0.0F, sizeof(ShipHealthColourInterval));


	for(i=0; i<(MAX_PLAYERS+1); i++)
	{
		// everyone starts off normal....
		GameStatus[i] = STATUS_Null;
		Ships[i].BikeNum = ( i % MAXBIKETYPES );
		Ships[i].ModelNum = INDEX_NONE;
		Ships[i].Object.Type = OBJECT_TYPE_SHIP;
		Ships[i].Object.Mode = NORMAL_MODE;
		Ships[i].Object.Bank = 0.0F;
		Ships[i].Object.Shield	= Start_Shield;
		Ships[i].Object.Hull	= Start_Hull;
		Ships[i].JustRecievedPacket = true;
		Ships[i].Object.light = INDEX_NONE;
		for( Count = 0; Count < MAXMULTIPLES; Count++ ) Ships[i].OrbModels[ Count ] = INDEX_NONE;
		Ships[i].NumMultiples = 0;
		Ships[i].Object.Quat.MakeEuler(0.0F, 0.0F, 0.0F);
		Ships[i].Object.Pos.x = 0.0F;;
		Ships[i].Object.Pos.y = 0.0F;;
		Ships[i].Object.Pos.z = 0.0F;;
		Ships[i].Object.Group = 0;
		Ships[i].enable = 0;
		Ships[i].Object.Mat = TempMatrix;
		Ships[i].Object.FinalMat = TempMatrix;
		Ships[i].Object.FinalInvMat = TempMatrix;
		// reset external and internal force vectors to ship movement
		Ships[i].Object.ExternalForce.x = 0.0F;
		Ships[i].Object.ExternalForce.y = 0.0F;
		Ships[i].Object.ExternalForce.z = 0.0F;
		Ships[i].Object.InternalForce.x = 0.0F;
		Ships[i].Object.InternalForce.y = 0.0F;
		Ships[i].Object.InternalForce.z = 0.0F;
		Ships[i].Object.Autolevel = 0.0F;
		Ships[i].Object.BobCount = 0.0F;

		for( Count = 0; Count < 12; Count++ ) Ships[i].TempLines[ Count ] = INDEX_NONE;

		InitScoreSortTab((int) i);

		PlayerHealths[i].WhoIAm = i;
		PlayerHealths[i].Hull = 0;
		PlayerHealths[i].Shield = 0;
	}

	reset_tracker();
}

void InitShipStructure( int i , bool ResetScore )
{
	int16_t Count;


	Ships[i].BikeNum = ( i % MAXBIKETYPES );
	Ships[i].ShieldHullCount = 0;

	Ships[i].Object.Type = OBJECT_TYPE_SHIP;
	Ships[i].Object.Mode = NORMAL_MODE;
	Ships[i].Object.Bank = 0.0F;
	Ships[i].Object.Shield	= Start_Shield;
	Ships[i].Object.Hull	= Start_Hull;
	Ships[i].JustRecievedPacket = true;
	Ships[i].Object.light = INDEX_NONE;
	for( Count = 0; Count < MAXMULTIPLES; Count++ ) Ships[i].OrbModels[ Count ] = INDEX_NONE;
	Ships[i].NumMultiples = 0;
	Ships[i].Object.Quat.MakeEuler(0.0F, 0.0F, 0.0F);

	Ships[i].Object.Pos.x = 0.0F;;
	Ships[i].Object.Pos.y = 0.0F;;
	Ships[i].Object.Pos.z = 0.0F;;
	Ships[i].Object.Group = 0;

	Ships[i].enable = 0;

	Ships[i].Object.Mat = TempMatrix;
	Ships[i].Object.FinalMat = TempMatrix;
	Ships[i].Object.FinalInvMat = TempMatrix;

	// reset external and internal force vectors to ship movement
	Ships[i].Object.ExternalForce.x = 0.0F;
	Ships[i].Object.ExternalForce.y = 0.0F;
	Ships[i].Object.ExternalForce.z = 0.0F;
	Ships[i].Object.InternalForce.x = 0.0F;
	Ships[i].Object.InternalForce.y = 0.0F;
	Ships[i].Object.InternalForce.z = 0.0F;
	Ships[i].Object.Autolevel = 0.0F;
	Ships[i].Object.BobCount = 0.0F;

	PrevHull = 0;
	PrevShield = 0;

	if( ResetScore )
		ResetIndividualStats(i); // (stats.cpp)

	for( Count = 0; Count < 12; Count++ ) Ships[i].TempLines[ Count ] = INDEX_NONE;

	Ships[i].network_player = nullptr;
}

void DestroyGame( void )
{
	int	i;
	VECTOR	DirVector = { 0.0F, 0.0F, 0.0F };

	DebugPrintf("DestroyGame()\n");

	MyGameStatus = STATUS_Left;
	IsHost = false;

	if ( WhoIAm < MAX_PLAYERS )
	{
		DebugPrintf("Destroy game pos 1\n");

		Ships[WhoIAm].enable = 0;

		KillOwnersSecBulls( WhoIAm );

		if( CheatFlags.GodMode ) LoseAllWeapons();

		ScatterWeapons( &DirVector, MAXPICKUPS );
		RegeneratePickups();

		ResetAllStats(); // stats.cpp
	}

	network_cleanup();

	if( DebugViews.Debug )
		for( i = 0 ; i < 256 ; i++ )
			if( PacketGot[i] )
				DebugPrintf("num %3d quantity %12d size %12d\n", i, PacketGot[i] , PacketSize[i] );

}

void initShip( u_int16_t i )
{
	u_int16_t	spos;
	int16_t	Count;

	Ships[i].Object.NodeNetwork = 0;
	Ships[i].Object.NearestNode = nullptr;
	Ships[i].Object.Type = OBJECT_TYPE_SHIP;

	Ships[i].enable = 1;
	Ships[i].Pickups = ( ( MAXPICKUPS + ( MAXGENPICKUPCOUNT - 1 ) ) / MAXGENPICKUPCOUNT	);
	Ships[i].RegenSlots = ( ( NumRegenPoints + ( MAXGENREGENSLOTCOUNT - 1 ) ) / MAXGENREGENSLOTCOUNT );
	Ships[i].Mines = ( ( MAXSECONDARYWEAPONBULLETS + ( MAXGENMINECOUNT - 1 ) ) / MAXGENMINECOUNT );
	Ships[i].Triggers = ( ( NumOfTriggers + ( MAXGENTRIGGERCOUNT - 1 ) ) / MAXGENTRIGGERCOUNT );
	Ships[i].TrigVars = ( ( NumOfTrigVars + ( MAXGENTRIGVARCOUNT - 1 ) ) / MAXGENTRIGVARCOUNT );

	Ships[i].NumMultiples = 0;
	for( Count = 0; Count < MAXMULTIPLES; Count++ ) Ships[i].OrbModels[ Count ] = INDEX_NONE;

	if ( Mloadheader.state == true)
	{
		/* @vfp-exempt R11 — cold path: level-load/spawn selection, never per-frame. measured n/a. Verified 2026-10-25. */
		spos = (i+RandomStartPosModify) % num_start_positions;
		InitShipStartPos( i, spos );
	}
	else
	{
		InitShipStartPos( i, 0 );
	}

	PrevHull = 0;
	PrevShield = 0;
	KillAllPickups();
}
void smallinitShip( u_int16_t i )
{
	u_int16_t	spos;
	int16_t	Count;

	Ships[i].Object.NodeNetwork = 0;
	Ships[i].Object.NearestNode = nullptr;
	Ships[i].Object.Type = OBJECT_TYPE_SHIP;

	Ships[i].enable = 1;
	Ships[i].Pickups = 0;
	Ships[i].RegenSlots = 0;
	Ships[i].Mines = 0;
	Ships[i].Triggers = 0;
	Ships[i].TrigVars = 0;
	Ships[i].NumMultiples = 0;
	for( Count = 0; Count < MAXMULTIPLES; Count++ ) Ships[i].OrbModels[ Count ] = INDEX_NONE;

	NumMissedPickups = 0;
	NumMissedInitPickups = 0;
	NumMissedKillPickups = 0;

	NumMissedMines = 0;
	NumMissedInitMines = 0;

	if ( Mloadheader.state == true)
	{
		/* @vfp-exempt R11 — cold path: level-load/spawn selection, never per-frame. measured n/a. Verified 2026-10-25. */
		spos = (i+RandomStartPosModify) % num_start_positions;
		InitShipStartPos( i, spos );
	}
	else
	{
		InitShipStartPos( i, 0 );
	}
	PrevHull = 0;
	PrevShield = 0;
}

void UpdatePlayer( network_player_t * from, BYTE ShipNum )
{
	if( ! Ships[ShipNum].network_player )
		Ships[ShipNum].network_player = from;
	if( Names[ShipNum][0] == 0 )
		set_player_name( ShipNum, from->name );
}

void network_event_player_name( network_player_t * player )
{
	int i;
	DebugPrintf("network_event_player_name\n");
	for( i = 0 ; i < MAX_PLAYERS ; i++ )
	{
		if( ( i != WhoIAm ) && (player == Ships[i].network_player) )
		{
			DebugPrintf("Recieved name %s from player %d\n", player->name, i);
			set_player_name( i, player->name );
			NextworkOldBikeNum = -1;
			return;
		}
	}
	return;
}

void network_event_player_left( network_player_t * player )
{
	int i;

	// we have left the game
	if( player == nullptr )
	{
		if( MyGameStatus == STATUS_Normal )
			AddColourMessageToQue(MsgColours.SystemMessageColour, "You have left the game!" );
	}

	// someone left the game
	else
	{
		for( i = 0 ; i < MAX_PLAYERS ; i++ )
		{
			if( ( i != WhoIAm ) && (player == Ships[i].network_player) )
			{
				if( MyGameStatus == STATUS_Normal )
					AddColourMessageToQue(MsgColours.SystemMessageColour, "%s %s", &Names[i][0] , HAS_LEFT_THE_GAME );

				if( Ships[i].Object.light != INDEX_NONE  )
				{
					KillUsedXLight(Ships[i].Object.light);
					Ships[i].Object.light = INDEX_NONE;
				}

				Ships[i].enable = 0;

				if ( GameStatus[i] == STATUS_StartingMultiplayer )
					GameStatus[i] = STATUS_Null;	// ensure slot is freed up if player has quit from titles

				else if( GameStatus[i] != STATUS_Left )
					GameStatus[i] = STATUS_LeftCrashed;

				InitShipStructure(i , false );

			}
		}
		reset_tracker();
	}
}

void network_event_new_host( network_player_t * player )
{
	int i;
	DebugPrintf("network_event_new_host\n");

	// if we need to send to host later
	host_network_player = player;

	// we have become the host
	if( player == nullptr)
	{
		switch ( MyGameStatus )
		{
		case STATUS_StartingMultiplayer:
			if ( TeamGame )	PrintErrorMessage ( YOU_HAVE_BECOME_THE_HOST , 0, nullptr, ERROR_DONTUSE_MENUFUNCS );
			else			PrintErrorMessage ( YOU_HAVE_BECOME_THE_HOST , 1, &MENU_NEW_HostWaitingToStart, ERROR_DONTUSE_MENUFUNCS );
			break;
		default:
			AddColourMessageToQue( MsgColours.SystemMessageColour, YOU_HAVE_BECOME_THE_HOST );
		}

		IsHost = true;					// I have Become the host

		PacketsSlider.value = (int) (60.0F / NetUpdateInterval);
		for( i = 0 ; i < MAX_PLAYERS ; i++ )
		{
			if( ( i != WhoIAm ) && ( Ships[i].Object.Flags & SHIP_IsHost ) )
			{
				Ships[i].enable = 0;
				GameStatus[i] = STATUS_Left;
			}
		}

		reset_tracker();
	}

	// someone else has become the host
	else
	{
		for( i = 0 ; i < MAX_PLAYERS ; i++ )
			if( player == Ships[i].network_player )
			{
				AddColourMessageToQue(MsgColours.SystemMessageColour, "%s %s", &Names[i][0] , "has become the host." );
			break;
		}
	}
}

void network_event_player_joined( network_player_t * player )
{
	DebugPrintf("network_event_player_joined\n");

	// we have joined the game
	if( player == nullptr )
	{
		DebugPrintf("We have joined the game...\n");

		MyGameStatus = STATUS_GetPlayerNum;
		GetPlayerNumCount1 = 0.0F;
		GetPlayerNumCount2 = 60.0F * 30.0F;	// 30 Seconds...
		GetPlayerNumCount = 0;

		// Stops us going straight in to the game....
		OverallGameStatus = STATUS_Null;
	}

	// someone else joined the game
	else
	{
		DebugPrintf("network_event_player_joined: player '%s' joined the game.\n", player->name);
		if( MyGameStatus == STATUS_Normal && !TeamGame )
		{
			AddColourMessageToQue(MsgColours.SystemMessageColour, "%s %s", player->name, IS_JOINING_THE_GAME );
		}
	}
}

void network_event_new_message( network_player_t * from, BYTE * data, int size )
{
	RecPacketSize = size;
	if ( RecPacketSize > MaxRecPacketSize )
		MaxRecPacketSize = RecPacketSize;
	BytesPerSecRec += size;
	EvaluateMessage( from, size, data );
}

void network_event( network_event_type_t type, void* data )
{
	network_player_t * player = (network_player_t *) data;  // used by most events
	switch( type )
	{
	case NETWORK_JOIN:
		network_event_player_joined( player );
		break;
	case NETWORK_LEFT:
		network_event_player_left( player );
		break;
	case NETWORK_HOST:
		network_event_new_host( player );
		break;
	case NETWORK_NAME:
		network_event_player_name( player );
		break;
	case NETWORK_DATA:
		{
			network_packet_t * packet = (network_packet_t*) data;
			network_event_new_message( packet->from, (BYTE*)packet->data, packet->size );
		}
		break;
	default:
		DebugPrintf("network_event: unknown network event type %d\n", type);
	}
}

void ReceiveGameMessages( void )
{
	int i;

	for( i = 0 ; i < MAX_PLAYERS ; i++ )
		OldGameStatus[i] = GameStatus[i];

	if( MyGameStatus == STATUS_Normal )
	{
		BytesPerSecTimer -= framelag;
		if( BytesPerSecTimer < 0.0F )
		{
			BytesPerSecTimer = 71.0F;
			CurrentBytesPerSecRec = BytesPerSecRec;
			CurrentBytesPerSecSent = BytesPerSecSent;

			if( CurrentBytesPerSecRec > MaxCurrentBytesPerSecRec )
				MaxCurrentBytesPerSecRec = CurrentBytesPerSecRec;
			if( CurrentBytesPerSecSent > MaxCurrentBytesPerSecSent )
				MaxCurrentBytesPerSecSent = CurrentBytesPerSecSent;
			BytesPerSecRec = 0;
			BytesPerSecSent = 0;
		}

		// Stuff to handle Kills And deaths....
		if( NextworkOldBikeNum != Ships[WhoIAm].BikeNum )
		{
			NextworkOldBikeNum = Ships[WhoIAm].BikeNum;
			SendGameMessage( MSG_BIKENUM, 0, 0, 0, 0 );
		}
	}
	else
	{
		BytesPerSecRec					= 0;
		BytesPerSecSent					= 0;
		CurrentBytesPerSecRec			= 0;
		CurrentBytesPerSecSent		= 0;
		MaxCurrentBytesPerSecRec	= 0;
		MaxCurrentBytesPerSecSent	= 0;
		RecPacketSize = MaxRecPacketSize = 0;
		BytesPerSecTimer = 71.0F;
	}

	update_tracker();

	network_pump();

	for( i = 0 ; i < MAX_PLAYERS ; i++ )
	{
		if( OldGameStatus[i] == STATUS_Joining && GameStatus[i] != STATUS_Joining )
		{
			// $$$
			NextworkOldBikeNum = -1;
		}
	}
}

/* MSG_YOUQUIT */
[[gnu::always_inline]] static inline void EvaluateYouQuitMsg( BYTE * MsgPnt )
{
	YOUQUITMSG						*YouQuitMsg;

	// I have been asked by the host to quit......
	YouQuitMsg = (YOUQUITMSG *)MsgPnt;
	if( YouQuitMsg->You == WhoIAm )
	{
		IMustQuit = true;
		SetTitleNotify( KICKED_HOST );
	}
}

/* MSG_VERYSHORTFUPDATE */
[[gnu::always_inline]] static inline void EvaluateVeryShortFUpdateMsg( BYTE * MsgPnt )
{
	VERYSHORTFUPDATEMSG		*VeryShortFUpdateMsg;
	BYTE				OldMode;
	int16_t				Count;

	VeryShortFUpdateMsg = (VERYSHORTFUPDATEMSG *)MsgPnt;
	if( VeryShortFUpdateMsg->WhoIAm != WhoIAm )
	{
		OldMode = Ships[VeryShortFUpdateMsg->WhoIAm].Object.Mode;
		Ships[VeryShortFUpdateMsg->WhoIAm].PacketDelay = PacketDelay;
		CheckCharging( VeryShortFUpdateMsg->WhoIAm, Ships[ VeryShortFUpdateMsg->WhoIAm ].Object.Flags, VeryShortFUpdateMsg->ShortGlobalShip.Flags );
		if( !( Ships[VeryShortFUpdateMsg->WhoIAm].Object.Flags & SHIP_Multiple ) && ( VeryShortFUpdateMsg->ShortGlobalShip.Flags & SHIP_Multiple ) )
		{
			for( Count = 0; Count < MAXMULTIPLES; Count++ ) Ships[ VeryShortFUpdateMsg->WhoIAm ].OrbModels[ Count ] = INDEX_NONE;
			Ships[VeryShortFUpdateMsg->WhoIAm].NumMultiples = (BYTE)((VeryShortFUpdateMsg->ShortGlobalShip.Flags >> SHIP_NumMultiples_Bit1 ) & 15);
			CreateOrbitPulsar( VeryShortFUpdateMsg->WhoIAm );
		}
		else
		{
			if( ( Ships[ VeryShortFUpdateMsg->WhoIAm ].Object.Flags & SHIP_Multiple ) &&
				( ((BYTE)((VeryShortFUpdateMsg->ShortGlobalShip.Flags >> SHIP_NumMultiples_Bit1 ) & 15)) != Ships[VeryShortFUpdateMsg->WhoIAm].NumMultiples ) )
			{
				Ships[VeryShortFUpdateMsg->WhoIAm].NumMultiples = (BYTE)((VeryShortFUpdateMsg->ShortGlobalShip.Flags >> SHIP_NumMultiples_Bit1 ) & 15);
				CreateOrbitPulsar( VeryShortFUpdateMsg->WhoIAm );
			}
		}
		UnPackShipFlags( VeryShortFUpdateMsg->WhoIAm , VeryShortFUpdateMsg->ShortGlobalShip.Flags );
		Ships[VeryShortFUpdateMsg->WhoIAm].Object.Pos.x		= (float) VeryShortFUpdateMsg->ShortGlobalShip.Pos.x;
		Ships[VeryShortFUpdateMsg->WhoIAm].Object.Pos.y		= (float) VeryShortFUpdateMsg->ShortGlobalShip.Pos.y;
		Ships[VeryShortFUpdateMsg->WhoIAm].Object.Pos.z		= (float) VeryShortFUpdateMsg->ShortGlobalShip.Pos.z;
		Ships[VeryShortFUpdateMsg->WhoIAm].Move_Off.x		= (VeryShortFUpdateMsg->ShortGlobalShip.Move_Off.x * ONEOVER32767) * (VeryShortFUpdateMsg->ShortGlobalShip.Move_Off_Scalar * ONEOVER256 );
		Ships[VeryShortFUpdateMsg->WhoIAm].Move_Off.y		= (VeryShortFUpdateMsg->ShortGlobalShip.Move_Off.y * ONEOVER32767) * (VeryShortFUpdateMsg->ShortGlobalShip.Move_Off_Scalar * ONEOVER256 );
		Ships[VeryShortFUpdateMsg->WhoIAm].Move_Off.z		= (VeryShortFUpdateMsg->ShortGlobalShip.Move_Off.z * ONEOVER32767) * (VeryShortFUpdateMsg->ShortGlobalShip.Move_Off_Scalar * ONEOVER256 );
		Ships[VeryShortFUpdateMsg->WhoIAm].Object.Group	= (int16_t) VeryShortFUpdateMsg->ShortGlobalShip.GroupImIn;
		Ships[VeryShortFUpdateMsg->WhoIAm].Object.Quat.w	= (float)(VeryShortFUpdateMsg->ShortGlobalShip.Quat.w * ONEOVER32767 );
		Ships[VeryShortFUpdateMsg->WhoIAm].Object.Quat.x	= (float)(VeryShortFUpdateMsg->ShortGlobalShip.Quat.x * ONEOVER32767 );
		Ships[VeryShortFUpdateMsg->WhoIAm].Object.Quat.y	= (float)(VeryShortFUpdateMsg->ShortGlobalShip.Quat.y * ONEOVER32767 );
		Ships[VeryShortFUpdateMsg->WhoIAm].Object.Quat.z	= (float)(VeryShortFUpdateMsg->ShortGlobalShip.Quat.z * ONEOVER32767 );
		Ships[VeryShortFUpdateMsg->WhoIAm].LastAngle.x		= (float)(VeryShortFUpdateMsg->ShortGlobalShip.Angle.x * SHORTANGLEMODIFIERUNPACK );
		Ships[VeryShortFUpdateMsg->WhoIAm].LastAngle.y		= (float)(VeryShortFUpdateMsg->ShortGlobalShip.Angle.y * SHORTANGLEMODIFIERUNPACK );
		Ships[VeryShortFUpdateMsg->WhoIAm].LastAngle.z		= (float)(VeryShortFUpdateMsg->ShortGlobalShip.Angle.z * SHORTANGLEMODIFIERUNPACK );
		Ships[VeryShortFUpdateMsg->WhoIAm].Object.Bank		= (float) (VeryShortFUpdateMsg->ShortGlobalShip.Bank / SHORTBANKMODIFIER);
		Ships[VeryShortFUpdateMsg->WhoIAm].Primary			= VeryShortFUpdateMsg->ShortGlobalShip.Primary;
		Ships[VeryShortFUpdateMsg->WhoIAm].Secondary		= VeryShortFUpdateMsg->ShortGlobalShip.Secondary;
		Ships[VeryShortFUpdateMsg->WhoIAm].PrimPowerLevel = (float) VeryShortFUpdateMsg->ShortGlobalShip.PrimPowerLevel;
		Ships[VeryShortFUpdateMsg->WhoIAm].JustRecievedPacket = true;
		Ships[VeryShortFUpdateMsg->WhoIAm].Object.Noise		= 1.0F;


		// Need This for missiles to work....
		SetShipBankAndMat( &Ships[VeryShortFUpdateMsg->WhoIAm].Object );

		if( ( Ships[ VeryShortFUpdateMsg->WhoIAm ].Object.Flags & SHIP_PrimFire ) || ( Ships[ VeryShortFUpdateMsg->WhoIAm ].Object.Flags & SHIP_MulFire ) )
			FirePrimaryWeapons( VeryShortFUpdateMsg->WhoIAm );					// Fire Primary Weapons
		if( ( Ships[ VeryShortFUpdateMsg->WhoIAm ].Object.Flags & SHIP_SecFire ) )
			FireSecondaryWeapons( VeryShortFUpdateMsg->WhoIAm );					// Fire Secondary Weapons

		Ships[ VeryShortFUpdateMsg->WhoIAm ].Primary		= ConvPrimToNormWeapon( Ships[ VeryShortFUpdateMsg->WhoIAm ].Primary );
		Ships[ VeryShortFUpdateMsg->WhoIAm ].Secondary = ConvSecToNormWeapon( Ships[ VeryShortFUpdateMsg->WhoIAm ].Secondary );

		/* Added by DC 30/6/98 */
		if( ( ( OldMode == DEATH_MODE ) && ( Ships[VeryShortFUpdateMsg->WhoIAm].Object.Mode == LIMBO_MODE ) ) ||
			( ( OldMode == NORMAL_MODE ) && ( Ships[VeryShortFUpdateMsg->WhoIAm].Object.Mode == LIMBO_MODE ) ) )
		{
			ThrowOutRider( VeryShortFUpdateMsg->WhoIAm );
			PlayPannedSfx( SFX_BikeExplode, Ships[ VeryShortFUpdateMsg->WhoIAm ].Object.Group , &Ships[VeryShortFUpdateMsg->WhoIAm].Object.Pos, 0.0F );
			StopTaunt();
		}
		/* ------------------- */

		return;
	}
	else
	{
		DebugPrintf("someone else is in your slot..%d\n", VeryShortFUpdateMsg->WhoIAm);
		return;
	}
}

/* MSG_GROUPONLY_VERYSHORTFUPDATE */
[[gnu::always_inline]] static inline void EvaluateGroupOnlyVeryShortFUpdateMsg( BYTE * MsgPnt )
{
	GROUPONLY_VERYSHORTFUPDATEMSG		*GroupOnly_VeryShortFUpdateMsg;
	BYTE				OldMode;
	int16_t				Count;

	GroupOnly_VeryShortFUpdateMsg = (GROUPONLY_VERYSHORTFUPDATEMSG *)MsgPnt;
	if( GroupOnly_VeryShortFUpdateMsg->WhoIAm != WhoIAm )
	{
		OldMode = Ships[GroupOnly_VeryShortFUpdateMsg->WhoIAm].Object.Mode;
		CheckCharging( GroupOnly_VeryShortFUpdateMsg->WhoIAm, Ships[ GroupOnly_VeryShortFUpdateMsg->WhoIAm ].Object.Flags, GroupOnly_VeryShortFUpdateMsg->ShortGlobalShip.Flags );

		if( !( Ships[GroupOnly_VeryShortFUpdateMsg->WhoIAm].Object.Flags & SHIP_Multiple ) && ( GroupOnly_VeryShortFUpdateMsg->ShortGlobalShip.Flags & SHIP_Multiple ) )
		{
			for( Count = 0; Count < MAXMULTIPLES; Count++ ) Ships[ GroupOnly_VeryShortFUpdateMsg->WhoIAm ].OrbModels[ Count ] = INDEX_NONE;
			Ships[GroupOnly_VeryShortFUpdateMsg->WhoIAm].NumMultiples = (BYTE)((GroupOnly_VeryShortFUpdateMsg->ShortGlobalShip.Flags >> SHIP_NumMultiples_Bit1 ) & 15);
			CreateOrbitPulsar( GroupOnly_VeryShortFUpdateMsg->WhoIAm );
		}
		else
		{
			if( ( Ships[ GroupOnly_VeryShortFUpdateMsg->WhoIAm ].Object.Flags & SHIP_Multiple ) &&
				( ((BYTE)((GroupOnly_VeryShortFUpdateMsg->ShortGlobalShip.Flags >> SHIP_NumMultiples_Bit1 ) & 15)) != Ships[GroupOnly_VeryShortFUpdateMsg->WhoIAm].NumMultiples ) )
			{
				Ships[GroupOnly_VeryShortFUpdateMsg->WhoIAm].NumMultiples = (BYTE)((GroupOnly_VeryShortFUpdateMsg->ShortGlobalShip.Flags >> SHIP_NumMultiples_Bit1 ) & 15);
				CreateOrbitPulsar( GroupOnly_VeryShortFUpdateMsg->WhoIAm );
			}
		}
		UnPackShipFlags( GroupOnly_VeryShortFUpdateMsg->WhoIAm , GroupOnly_VeryShortFUpdateMsg->ShortGlobalShip.Flags );
		Ships[GroupOnly_VeryShortFUpdateMsg->WhoIAm].Object.Pos.x		= (float) GroupOnly_VeryShortFUpdateMsg->ShortGlobalShip.Pos.x;
		Ships[GroupOnly_VeryShortFUpdateMsg->WhoIAm].Object.Pos.y		= (float) GroupOnly_VeryShortFUpdateMsg->ShortGlobalShip.Pos.y;
		Ships[GroupOnly_VeryShortFUpdateMsg->WhoIAm].Object.Pos.z		= (float) GroupOnly_VeryShortFUpdateMsg->ShortGlobalShip.Pos.z;
		Ships[GroupOnly_VeryShortFUpdateMsg->WhoIAm].Object.Group		= (int16_t) GroupOnly_VeryShortFUpdateMsg->ShortGlobalShip.GroupImIn;
		Ships[GroupOnly_VeryShortFUpdateMsg->WhoIAm].Object.Quat.w	= (float)(GroupOnly_VeryShortFUpdateMsg->ShortGlobalShip.Quat.w * ONEOVER32767 );
		Ships[GroupOnly_VeryShortFUpdateMsg->WhoIAm].Object.Quat.x	= (float)(GroupOnly_VeryShortFUpdateMsg->ShortGlobalShip.Quat.x * ONEOVER32767 );
		Ships[GroupOnly_VeryShortFUpdateMsg->WhoIAm].Object.Quat.y	= (float)(GroupOnly_VeryShortFUpdateMsg->ShortGlobalShip.Quat.y * ONEOVER32767 );
		Ships[GroupOnly_VeryShortFUpdateMsg->WhoIAm].Object.Quat.z	= (float)(GroupOnly_VeryShortFUpdateMsg->ShortGlobalShip.Quat.z * ONEOVER32767 );
		Ships[GroupOnly_VeryShortFUpdateMsg->WhoIAm].Object.Bank		= (float) (GroupOnly_VeryShortFUpdateMsg->ShortGlobalShip.Bank / SHORTBANKMODIFIER);
		Ships[GroupOnly_VeryShortFUpdateMsg->WhoIAm].Primary				= GroupOnly_VeryShortFUpdateMsg->ShortGlobalShip.Primary;
		Ships[GroupOnly_VeryShortFUpdateMsg->WhoIAm].Secondary			= GroupOnly_VeryShortFUpdateMsg->ShortGlobalShip.Secondary;
		Ships[GroupOnly_VeryShortFUpdateMsg->WhoIAm].PrimPowerLevel	= (float) GroupOnly_VeryShortFUpdateMsg->ShortGlobalShip.PrimPowerLevel;
		Ships[GroupOnly_VeryShortFUpdateMsg->WhoIAm].Object.Noise		= 1.0F;

		// Need This for missiles to work....
		SetShipBankAndMat( &Ships[GroupOnly_VeryShortFUpdateMsg->WhoIAm].Object );

		if( ( Ships[ GroupOnly_VeryShortFUpdateMsg->WhoIAm ].Object.Flags & SHIP_PrimFire ) || ( Ships[ GroupOnly_VeryShortFUpdateMsg->WhoIAm ].Object.Flags & SHIP_MulFire ) )
			FirePrimaryWeapons( GroupOnly_VeryShortFUpdateMsg->WhoIAm );					// Fire Primary Weapons
		if( ( Ships[ GroupOnly_VeryShortFUpdateMsg->WhoIAm ].Object.Flags & SHIP_SecFire ) )
			FireSecondaryWeapons( GroupOnly_VeryShortFUpdateMsg->WhoIAm );					// Fire Secondary Weapons

		Ships[ GroupOnly_VeryShortFUpdateMsg->WhoIAm ].Primary = ConvPrimToNormWeapon( Ships[ GroupOnly_VeryShortFUpdateMsg->WhoIAm ].Primary );
		Ships[ GroupOnly_VeryShortFUpdateMsg->WhoIAm ].Secondary = ConvSecToNormWeapon( Ships[ GroupOnly_VeryShortFUpdateMsg->WhoIAm ].Secondary );

		if( ( ( OldMode == DEATH_MODE ) && ( Ships[GroupOnly_VeryShortFUpdateMsg->WhoIAm].Object.Mode == LIMBO_MODE ) ) ||
			( ( OldMode == NORMAL_MODE ) && ( Ships[GroupOnly_VeryShortFUpdateMsg->WhoIAm].Object.Mode == LIMBO_MODE ) ) )
		{
			ThrowOutRider( GroupOnly_VeryShortFUpdateMsg->WhoIAm );
			PlayPannedSfx( SFX_BikeExplode, Ships[ GroupOnly_VeryShortFUpdateMsg->WhoIAm ].Object.Group , &Ships[GroupOnly_VeryShortFUpdateMsg->WhoIAm].Object.Pos, 0.0F );
			StopTaunt();
		}

		return;
	}
	else
	{
		DebugPrintf("someone else is in your slot..%d\n", GroupOnly_VeryShortFUpdateMsg->WhoIAm);
		return;
	}
}

/* MSG_VERYSHORTUPDATE */
[[gnu::always_inline]] static inline void EvaluateVeryShortUpdateMsg( network_player_t * from, BYTE * MsgPnt )
{
	VERYSHORTUPDATEMSG			*VeryShortUpdateMsg;
	BYTE				OldMode;
	BYTE				OldStatus;
	int16_t				Count;

	VeryShortUpdateMsg = (VERYSHORTUPDATEMSG *) MsgPnt;

	UpdatePlayer( from, VeryShortUpdateMsg->WhoIAm );

	if (MyGameStatus == STATUS_StartingMultiplayer)
	{
		//  need to get host game status... (from the host's connection only)
		if( ( VeryShortUpdateMsg->ShortGlobalShip.Flags & SHIP_IsHost ) && from != nullptr && from == host_network_player )
			OverallGameStatus = VeryShortUpdateMsg->ShortGlobalShip.Status;
		// and fill out GameStatus
		GameStatus[VeryShortUpdateMsg->WhoIAm] = VeryShortUpdateMsg->ShortGlobalShip.Status;
		return;
	}
	else
	{
		if( VeryShortUpdateMsg->WhoIAm != WhoIAm )
		{
			Ships[VeryShortUpdateMsg->WhoIAm].PacketDelay = PacketDelay;
			CheckCharging( VeryShortUpdateMsg->WhoIAm, Ships[ VeryShortUpdateMsg->WhoIAm ].Object.Flags, VeryShortUpdateMsg->ShortGlobalShip.Flags );
			OldMode = Ships[VeryShortUpdateMsg->WhoIAm].Object.Mode;
			OldStatus = GameStatus[VeryShortUpdateMsg->WhoIAm];
			Ships[VeryShortUpdateMsg->WhoIAm].headlights = !!( VeryShortUpdateMsg->ShortGlobalShip.Flags & SHIP_Light );
			if( !( Ships[VeryShortUpdateMsg->WhoIAm].Object.Flags & SHIP_Multiple ) && ( VeryShortUpdateMsg->ShortGlobalShip.Flags & SHIP_Multiple ) )
			{
				for( Count = 0; Count < MAXMULTIPLES; Count++ ) Ships[ VeryShortUpdateMsg->WhoIAm ].OrbModels[ Count ] = INDEX_NONE;
				Ships[VeryShortUpdateMsg->WhoIAm].NumMultiples = (BYTE)((VeryShortUpdateMsg->ShortGlobalShip.Flags >> SHIP_NumMultiples_Bit1 ) & 15);
				CreateOrbitPulsar( VeryShortUpdateMsg->WhoIAm );
			}
			else
			{
				if( ( Ships[ VeryShortUpdateMsg->WhoIAm ].Object.Flags & SHIP_Multiple ) &&
					( ((BYTE)((VeryShortUpdateMsg->ShortGlobalShip.Flags >> SHIP_NumMultiples_Bit1 ) & 15)) != Ships[VeryShortUpdateMsg->WhoIAm].NumMultiples ) )
				{
					Ships[VeryShortUpdateMsg->WhoIAm].NumMultiples = (BYTE)((VeryShortUpdateMsg->ShortGlobalShip.Flags >> SHIP_NumMultiples_Bit1 ) & 15);
					CreateOrbitPulsar( VeryShortUpdateMsg->WhoIAm );
				}
			}
			UnPackShipFlags( VeryShortUpdateMsg->WhoIAm , VeryShortUpdateMsg->ShortGlobalShip.Flags );
			Ships[VeryShortUpdateMsg->WhoIAm].Object.Pos.x		= (float) VeryShortUpdateMsg->ShortGlobalShip.Pos.x;
			Ships[VeryShortUpdateMsg->WhoIAm].Object.Pos.y		= (float) VeryShortUpdateMsg->ShortGlobalShip.Pos.y;
			Ships[VeryShortUpdateMsg->WhoIAm].Object.Pos.z		= (float) VeryShortUpdateMsg->ShortGlobalShip.Pos.z;
			Ships[VeryShortUpdateMsg->WhoIAm].Move_Off.x		= (VeryShortUpdateMsg->ShortGlobalShip.Move_Off.x * ONEOVER32767) * (VeryShortUpdateMsg->ShortGlobalShip.Move_Off_Scalar * ONEOVER256 );
			Ships[VeryShortUpdateMsg->WhoIAm].Move_Off.y		= (VeryShortUpdateMsg->ShortGlobalShip.Move_Off.y * ONEOVER32767) * (VeryShortUpdateMsg->ShortGlobalShip.Move_Off_Scalar * ONEOVER256 );
			Ships[VeryShortUpdateMsg->WhoIAm].Move_Off.z		= (VeryShortUpdateMsg->ShortGlobalShip.Move_Off.z * ONEOVER32767) * (VeryShortUpdateMsg->ShortGlobalShip.Move_Off_Scalar * ONEOVER256 );
			Ships[VeryShortUpdateMsg->WhoIAm].Object.Group		= (int16_t) VeryShortUpdateMsg->ShortGlobalShip.GroupImIn;
			Ships[VeryShortUpdateMsg->WhoIAm].Object.Quat.w	= (float)(VeryShortUpdateMsg->ShortGlobalShip.Quat.w * ONEOVER32767 );
			Ships[VeryShortUpdateMsg->WhoIAm].Object.Quat.x		= (float)(VeryShortUpdateMsg->ShortGlobalShip.Quat.x * ONEOVER32767 );
			Ships[VeryShortUpdateMsg->WhoIAm].Object.Quat.y	= (float)(VeryShortUpdateMsg->ShortGlobalShip.Quat.y * ONEOVER32767 );
			Ships[VeryShortUpdateMsg->WhoIAm].Object.Quat.z		= (float)(VeryShortUpdateMsg->ShortGlobalShip.Quat.z * ONEOVER32767 );
			Ships[VeryShortUpdateMsg->WhoIAm].LastAngle.x		= (float)(VeryShortUpdateMsg->ShortGlobalShip.Angle.x * SHORTANGLEMODIFIERUNPACK );
			Ships[VeryShortUpdateMsg->WhoIAm].LastAngle.y		= (float)(VeryShortUpdateMsg->ShortGlobalShip.Angle.y * SHORTANGLEMODIFIERUNPACK );
			Ships[VeryShortUpdateMsg->WhoIAm].LastAngle.z		= (float)(VeryShortUpdateMsg->ShortGlobalShip.Angle.z * SHORTANGLEMODIFIERUNPACK );
			Ships[VeryShortUpdateMsg->WhoIAm].Object.Bank		= (float) (VeryShortUpdateMsg->ShortGlobalShip.Bank / SHORTBANKMODIFIER);
			Ships[VeryShortUpdateMsg->WhoIAm].JustRecievedPacket = true;
			GameStatus[VeryShortUpdateMsg->WhoIAm]				= VeryShortUpdateMsg->ShortGlobalShip.Status;

			if( ( VeryShortUpdateMsg->ShortGlobalShip.Flags & SHIP_IsHost ) && from != nullptr && from == host_network_player )
				OverallGameStatus = VeryShortUpdateMsg->ShortGlobalShip.Status;


			if( ( ( OldMode == DEATH_MODE ) && ( Ships[VeryShortUpdateMsg->WhoIAm].Object.Mode == LIMBO_MODE ) ) ||
				( ( OldMode == NORMAL_MODE ) && ( Ships[VeryShortUpdateMsg->WhoIAm].Object.Mode == LIMBO_MODE ) ) )
			{
				ThrowOutRider( VeryShortUpdateMsg->WhoIAm );
				PlayPannedSfx( SFX_BikeExplode, Ships[ VeryShortUpdateMsg->WhoIAm ].Object.Group , &Ships[VeryShortUpdateMsg->WhoIAm].Object.Pos, 0.0F );
				StopTaunt();
			}

			if( ( ( OldMode == LIMBO_MODE ) && ( Ships[VeryShortUpdateMsg->WhoIAm].Object.Mode == NORMAL_MODE ) )
				|| ( ( OldStatus != STATUS_Normal) && (GameStatus[VeryShortUpdateMsg->WhoIAm] == STATUS_Normal ) ) )
			{
				CreateReGen( VeryShortUpdateMsg->WhoIAm );
			}

			return;
		}
		else
		{
			DebugPrintf("someone else is in your slot..%d\n", VeryShortUpdateMsg->WhoIAm);
			return;
		}
	}
}

/* MSG_UPDATE */
[[gnu::always_inline]] static inline void EvaluateUpdateMsg( network_player_t * from, BYTE * MsgPnt )
{
	UPDATEMSG							*UpdateMsg;
	BYTE				OldMode;
	BYTE				OldStatus;
	int16_t				Count;

	UpdateMsg = (UPDATEMSG *) MsgPnt;

	UpdatePlayer( from, UpdateMsg->WhoIAm );

	if (MyGameStatus == STATUS_StartingMultiplayer)
	{
		// ...and need to get host game status... (from the host's connection only)
		if( ( UpdateMsg->ShortGlobalShip.Flags & SHIP_IsHost ) && from != nullptr && from == host_network_player )
			OverallGameStatus = UpdateMsg->ShortGlobalShip.Status;
		return;
	}
	else
	{
		if( UpdateMsg->WhoIAm != WhoIAm )
		{
			Ships[UpdateMsg->WhoIAm].PacketDelay = PacketDelay;
			CheckCharging( UpdateMsg->WhoIAm, Ships[ UpdateMsg->WhoIAm ].Object.Flags, UpdateMsg->ShortGlobalShip.Flags );
			OldMode = Ships[UpdateMsg->WhoIAm].Object.Mode;
			OldStatus = GameStatus[UpdateMsg->WhoIAm];
			Ships[UpdateMsg->WhoIAm].headlights = !!( UpdateMsg->ShortGlobalShip.Flags & SHIP_Light );
			if( !( Ships[UpdateMsg->WhoIAm].Object.Flags & SHIP_Multiple ) && ( UpdateMsg->ShortGlobalShip.Flags & SHIP_Multiple ) )
			{
				for( Count = 0; Count < MAXMULTIPLES; Count++ ) Ships[ UpdateMsg->WhoIAm ].OrbModels[ Count ] = INDEX_NONE;
				Ships[UpdateMsg->WhoIAm].NumMultiples = (BYTE)((UpdateMsg->ShortGlobalShip.Flags >> SHIP_NumMultiples_Bit1 ) & 15);
				CreateOrbitPulsar( UpdateMsg->WhoIAm );
			}
			else
			{
				if( ( Ships[ UpdateMsg->WhoIAm ].Object.Flags & SHIP_Multiple ) &&
					( ((BYTE)((UpdateMsg->ShortGlobalShip.Flags >> SHIP_NumMultiples_Bit1 ) & 15)) != Ships[UpdateMsg->WhoIAm].NumMultiples ) )
				{
					Ships[UpdateMsg->WhoIAm].NumMultiples = (BYTE)((UpdateMsg->ShortGlobalShip.Flags >> SHIP_NumMultiples_Bit1 ) & 15);
					CreateOrbitPulsar( UpdateMsg->WhoIAm );
				}
			}

			UnPackShipFlags( UpdateMsg->WhoIAm , UpdateMsg->ShortGlobalShip.Flags );
			Ships[UpdateMsg->WhoIAm].Object.Pos		= UpdateMsg->ShortGlobalShip.Pos;
			Ships[UpdateMsg->WhoIAm].Move_Off		= UpdateMsg->ShortGlobalShip.Move_Off;
			Ships[UpdateMsg->WhoIAm].Object.Group	= (int16_t) UpdateMsg->ShortGlobalShip.GroupImIn;
			Ships[UpdateMsg->WhoIAm].Object.Quat	= UpdateMsg->ShortGlobalShip.Quat;
			Ships[UpdateMsg->WhoIAm].LastAngle		= UpdateMsg->ShortGlobalShip.Angle;
			Ships[UpdateMsg->WhoIAm].Object.Bank	= (float) (UpdateMsg->ShortGlobalShip.Bank / SHORTBANKMODIFIER);
			Ships[UpdateMsg->WhoIAm].JustRecievedPacket = true;
			GameStatus[UpdateMsg->WhoIAm] = UpdateMsg->ShortGlobalShip.Status;

			if( ( UpdateMsg->ShortGlobalShip.Flags & SHIP_IsHost ) && from != nullptr && from == host_network_player )
				OverallGameStatus = UpdateMsg->ShortGlobalShip.Status;


			if( ( ( OldMode == DEATH_MODE ) && ( Ships[UpdateMsg->WhoIAm].Object.Mode == LIMBO_MODE ) ) ||
				( ( OldMode == NORMAL_MODE ) && ( Ships[UpdateMsg->WhoIAm].Object.Mode == LIMBO_MODE ) ) )
			{
				ThrowOutRider( UpdateMsg->WhoIAm );
				PlayPannedSfx( SFX_BikeExplode, Ships[ UpdateMsg->WhoIAm ].Object.Group , &Ships[UpdateMsg->WhoIAm].Object.Pos, 0.0F );
				StopTaunt();
			}

			if( ( ( OldMode == LIMBO_MODE ) && ( Ships[UpdateMsg->WhoIAm].Object.Mode == NORMAL_MODE ) )
				|| ( ( OldStatus != STATUS_Normal) && (GameStatus[UpdateMsg->WhoIAm] == STATUS_Normal ) ) )
			{
				CreateReGen( UpdateMsg->WhoIAm );
			}

			return;
		}
		else
		{
			DebugPrintf("someone else is in your slot..%d\n", UpdateMsg->WhoIAm);
			return;
		}
	}
}

/* MSG_FUPDATE */
[[gnu::always_inline]] static inline void EvaluateFUpdateMsg( BYTE * MsgPnt )
{
	FUPDATEMSG						*FUpdateMsg;
	BYTE				OldMode;
	int16_t				Count;

	FUpdateMsg = (FUPDATEMSG *)MsgPnt;
	if( FUpdateMsg->WhoIAm != WhoIAm )
	{
		OldMode = Ships[FUpdateMsg->WhoIAm].Object.Mode;
		Ships[FUpdateMsg->WhoIAm].PacketDelay = PacketDelay;
		CheckCharging( FUpdateMsg->WhoIAm, Ships[ FUpdateMsg->WhoIAm ].Object.Flags, FUpdateMsg->ShortGlobalShip.Flags );

		if( !( Ships[FUpdateMsg->WhoIAm].Object.Flags & SHIP_Multiple ) && ( FUpdateMsg->ShortGlobalShip.Flags & SHIP_Multiple ) )
		{
			for( Count = 0; Count < MAXMULTIPLES; Count++ ) Ships[ FUpdateMsg->WhoIAm ].OrbModels[ Count ] = INDEX_NONE;
			Ships[FUpdateMsg->WhoIAm].NumMultiples = (BYTE)((FUpdateMsg->ShortGlobalShip.Flags >> SHIP_NumMultiples_Bit1 ) & 15);
			CreateOrbitPulsar( FUpdateMsg->WhoIAm );
		}
		else
		{
			if( ( Ships[ FUpdateMsg->WhoIAm ].Object.Flags & SHIP_Multiple ) &&
				( ((BYTE)((FUpdateMsg->ShortGlobalShip.Flags >> SHIP_NumMultiples_Bit1 ) & 15)) != Ships[FUpdateMsg->WhoIAm].NumMultiples ) )
			{
				Ships[FUpdateMsg->WhoIAm].NumMultiples = (BYTE)((FUpdateMsg->ShortGlobalShip.Flags >> SHIP_NumMultiples_Bit1 ) & 15);
				CreateOrbitPulsar( FUpdateMsg->WhoIAm );
			}
		}
		UnPackShipFlags( FUpdateMsg->WhoIAm , FUpdateMsg->ShortGlobalShip.Flags );
		Ships[FUpdateMsg->WhoIAm].Object.Pos		= FUpdateMsg->ShortGlobalShip.Pos;
		Ships[FUpdateMsg->WhoIAm].Move_Off	= FUpdateMsg->ShortGlobalShip.Move_Off;
		Ships[FUpdateMsg->WhoIAm].Object.Group  = FUpdateMsg->ShortGlobalShip.GroupImIn;
		Ships[FUpdateMsg->WhoIAm].Primary	= FUpdateMsg->ShortGlobalShip.Primary;
		Ships[FUpdateMsg->WhoIAm].Secondary	= FUpdateMsg->ShortGlobalShip.Secondary;
		Ships[FUpdateMsg->WhoIAm].Object.Quat	= FUpdateMsg->ShortGlobalShip.Quat;
		Ships[FUpdateMsg->WhoIAm].PrimPowerLevel = (float) FUpdateMsg->ShortGlobalShip.PrimPowerLevel;
		Ships[FUpdateMsg->WhoIAm].LastAngle	= FUpdateMsg->ShortGlobalShip.Angle;
		Ships[FUpdateMsg->WhoIAm].Object.Bank	= (float) (FUpdateMsg->ShortGlobalShip.Bank / SHORTBANKMODIFIER);
		Ships[FUpdateMsg->WhoIAm].JustRecievedPacket = true;

		// Need This for missiles to work....
		SetShipBankAndMat( &Ships[FUpdateMsg->WhoIAm].Object );
		Ships[FUpdateMsg->WhoIAm].Object.Noise = 1.0F;

		if( ( Ships[ FUpdateMsg->WhoIAm ].Object.Flags & SHIP_PrimFire ) || ( Ships[ FUpdateMsg->WhoIAm ].Object.Flags & SHIP_MulFire ) )
			FirePrimaryWeapons( FUpdateMsg->WhoIAm );					// Fire Primary Weapons
		if( ( Ships[ FUpdateMsg->WhoIAm ].Object.Flags & SHIP_SecFire ) )
			FireSecondaryWeapons( FUpdateMsg->WhoIAm );					// Fire Secondary Weapons

		Ships[ FUpdateMsg->WhoIAm ].Primary = ConvPrimToNormWeapon( Ships[ FUpdateMsg->WhoIAm ].Primary );
		Ships[ FUpdateMsg->WhoIAm ].Secondary = ConvSecToNormWeapon( Ships[ FUpdateMsg->WhoIAm ].Secondary );

		if( ( ( OldMode == DEATH_MODE ) && ( Ships[FUpdateMsg->WhoIAm].Object.Mode == LIMBO_MODE ) ) ||
			( ( OldMode == NORMAL_MODE ) && ( Ships[FUpdateMsg->WhoIAm].Object.Mode == LIMBO_MODE ) ) )
		{
			ThrowOutRider( FUpdateMsg->WhoIAm );
			PlayPannedSfx( SFX_BikeExplode, Ships[ FUpdateMsg->WhoIAm ].Object.Group , &Ships[FUpdateMsg->WhoIAm].Object.Pos, 0.0F );
			StopTaunt();
		}

		return;
	}
	else
	{
		DebugPrintf("someone else is in your slot..%d\n", FUpdateMsg->WhoIAm);
		return;
	}
}

/* MSG_HEREIAM */
[[gnu::always_inline]] static inline void EvaluateHereIAmMsg( network_player_t * from, BYTE * MsgPnt )
{
	if( IsHost )
	{
		HEREIAMMSG *msg = (HEREIAMMSG *) MsgPnt;
		SendGameMessage(MSG_INIT, from, msg->WhoIAm, 0, msg->MPVersion);
		SendGameMessage(MSG_STATUS, from, 0, 0, 0);
	}
}

/* MSG_INIT */
[[gnu::always_inline]] static inline void EvaluateInitMsg( network_player_t * from, BYTE * MsgPnt )
{
	INITMSG								*InitMsg;

	InitMsg = (INITMSG *) MsgPnt;

	// save host network pointer
	host_network_player = from;

	//
	// Check if we are allowed in game
	//

	WhoIAm	= InitMsg->YouAre;
	DebugPrintf("MSG_INIT: Host says my player id is: %d\n",WhoIAm);

	// if it's max players or over then it's a special message
	// tells us we are not allowed in game and reason
	if( WhoIAm >= MAX_PLAYERS )
		return;

	//
	// Check if we have the level
	//

	if (InitMsg->LevelName[sizeof(InitMsg->LevelName)-1] != 0)
	{
		DebugPrintf("EvaluateMessage: from %s (%s:%d) %s (%d) setting last byte of LevelName null\n",
			from->name, from->ip, from->port, msg_to_str(*MsgPnt), *MsgPnt );
		InitMsg->LevelName[sizeof(InitMsg->LevelName)-1] = 0;
		return;
	}

	DebugPrintf("MSG_INIT: host says level is %s\n", InitMsg->LevelName );

	NewLevelNum = FindSameLevel( &InitMsg->LevelName[0] );

	if( NewLevelNum == -1 )
	{
		DebugPrintf("client cannot find level %s\n", InitMsg->LevelName );
		WhoIAm = MAX_PLAYERS+1;
		return;
	}

	//
	//  Coppy everything the host told us
	//

	MaxKills					= InitMsg->MaxKills;
	OverallGameStatus			= InitMsg->OverallGameStatus;
	NetUpdateInterval			= InitMsg->NetUpdateInterval;
	PacketsSlider.value			= (int) (60.0F / NetUpdateInterval);
	ColPerspective				= InitMsg->ColPerspective;
	UseShortPackets				= InitMsg->UseShortPackets;
	RandomStartPosModify		= InitMsg->RandomStartPosModify;
	BountyBonusInterval			= InitMsg->BountyBonusInterval;
	TeamGame					= InitMsg->TeamGame;
	CaptureTheFlag				= InitMsg->CaptureTheFlag;
	CTF							= InitMsg->CTF;
	BountyHunt					= InitMsg->BountyHunt;
	ResetKillsPerLevel			= InitMsg->ResetKillsPerLevel;
	TimeLimit.value				= InitMsg->TimeLimit;
	RandomPickups				= InitMsg->RandomPickups;
	CopyOfSeed1					= InitMsg->Seed1;
	CopyOfSeed2					= InitMsg->Seed2;
	NumPrimaryPickups			= InitMsg->NumPrimaryPickups;

	memmove( PlayerReady,	InitMsg->PlayerReady,	sizeof(PlayerReady));//memcpy
	// the message carries MAX_PLAYERS entries; GameStatus has one more
	// local slot (MAX_PLAYERS), which is not on the wire: it used to take
	// the next byte of the message (ColPerspective)
	static_assert( sizeof( InitMsg->GameStatus ) == MAX_PLAYERS && sizeof( GameStatus ) == MAX_PLAYERS + 1, "GameStatus wire/local sizes" );
	memmove( GameStatus,		InitMsg->GameStatus,		sizeof(InitMsg->GameStatus));//memcpy
	GameStatus[ MAX_PLAYERS ] = STATUS_Null;
	memmove( TeamNumber,		InitMsg->TeamNumber,		sizeof(TeamNumber));//memcpy
	/* FIXME(multiplayer): the packet carries BYTE[16][16] / BYTE[16]
	 * but the stats are int[17][17] / int[17] (GameStats, stats.h), so these
	 * raw copies do not round-trip. Sizes are the packet's, exactly as
	 * the old private u_int8_t declarations made them. Owner decision. */
	Stats.unpack_from_host( InitMsg->KillStats, InitMsg->KillCounter, InitMsg->BonusStats );

	memset( PickupValid, 0, sizeof(PickupValid) );  // turn off all weapons
	UnpackPickupInfo( InitMsg->PickupFlags );	// which weapons are enabled

	//
	//  post processing
	//

	Current_Camera_View = WhoIAm;
	WatchPlayerSelect.value = WhoIAm;

	if ( TeamGame )	GetPlayerNumMenu = &MENU_NEW_WatchTeamSelect;
	else			GetPlayerNumMenu = (MENU*) NewJoinItem.Value;

	if( TimeLimit.value )	Countdown.switch_on();
	else					Countdown.switch_off();

	if ( CaptureTheFlag || CTF )
		GoalScore = InitMsg->GoalScore;

	if ( CTF )
	{
		switch ( InitMsg->CTF_Type )
		{
		case CTF_STANDARD:
			NeedFlagAtHome			= true;
			OwnFlagTeleportsHome	= true;
			CanCarryOwnFlag			= false;
			break;
		case CTF_MUST_CARRY:
			NeedFlagAtHome			= true;
			OwnFlagTeleportsHome	= false;
			CanCarryOwnFlag			= true;
			break;
		case CTF_NO_RETURN:
			NeedFlagAtHome			= false;
			OwnFlagTeleportsHome	= false;
			CanCarryOwnFlag			= false;
			break;
		case CTF_CAN_CARRY:
			NeedFlagAtHome			= false;
			OwnFlagTeleportsHome	= false;
			CanCarryOwnFlag			= true;
			break;
		case CTF_ONE_TOUCH:
			NeedFlagAtHome			= false;
			OwnFlagTeleportsHome	= true;
			CanCarryOwnFlag			= false;
			break;
		}
	}

	Ships[ WhoIAm ].BikeNum = ( SelectedBike % MAXBIKETYPES );

	// now that i know my ship number i can set my name
	set_my_player_name();

	// update status
	MyGameStatus = STATUS_StartingMultiplayer;

	// tell everyone my status (includes my ship number and from->name)
	// they can now use this message to relate my name to my ship number
	SendGameMessage(MSG_STATUS, 0, 0, 0, 0);
}

/* MSG_DROPPICKUP */
[[gnu::always_inline]] static inline void EvaluateDropPickupMsg( BYTE * MsgPnt )
{
	DROPPICKUPMSG					*DropPickupMsg;

	DropPickupMsg = (DROPPICKUPMSG *)MsgPnt;
#if DEBUG_PICKUPS
	if( DropPickupMsg->WhoIAm != INDEX_NONE ) DebugPrintf( "PACKET OWNER '%s' : Init '%s', Owner '%s', ID %d\n", &Names[ DropPickupMsg->WhoIAm ][ 0 ], PickupMessage( DropPickupMsg->PickupInfo.Type ), &Names[ DropPickupMsg->WhoIAm ][ 0 ], DropPickupMsg->PickupInfo.IDCount );
	else DebugPrintf( "PACKET OWNER '%s' : Init '%s', No Owner, ID %d\n", &Names[ DropPickupMsg->WhoIAm ][ 0 ], PickupMessage( DropPickupMsg->PickupInfo.Type ), DropPickupMsg->PickupInfo.IDCount );
#endif
	InitOnePickup( &DropPickupMsg->PickupInfo.Pos, DropPickupMsg->PickupInfo.Group,
					   &DropPickupMsg->PickupInfo.Dir, DropPickupMsg->PickupInfo.Speed,
					   DropPickupMsg->PickupInfo.Type, DropPickupMsg->WhoIAm,
					   DropPickupMsg->PickupInfo.IDCount, DropPickupMsg->PickupInfo.RegenSlot,
					   DropPickupMsg->PickupInfo.Sparkle, DropPickupMsg->PickupInfo.LifeCount,
					   DropPickupMsg->PickupInfo.TriggerMod );
}

/* MSG_VERYSHORTDROPPICKUP */
[[gnu::always_inline]] static inline void EvaluateVeryShortDropPickupMsg( BYTE * MsgPnt )
{
	VERYSHORTDROPPICKUPMSG   *VeryShortDropPickupMsg;

	VeryShortDropPickupMsg = (VERYSHORTDROPPICKUPMSG *)MsgPnt;
	TempPickup.Pos.x = (float) VeryShortDropPickupMsg->PickupInfo.Pos.x;
	TempPickup.Pos.y = (float) VeryShortDropPickupMsg->PickupInfo.Pos.y;
	TempPickup.Pos.z = (float) VeryShortDropPickupMsg->PickupInfo.Pos.z;
	TempPickup.Dir.x = VeryShortDropPickupMsg->PickupInfo.Dir.x * ONEOVER32767;
	TempPickup.Dir.y = VeryShortDropPickupMsg->PickupInfo.Dir.y * ONEOVER32767;
	TempPickup.Dir.z = VeryShortDropPickupMsg->PickupInfo.Dir.z * ONEOVER32767;
	TempPickup.IDCount = VeryShortDropPickupMsg->PickupInfo.IDCount;
	TempPickup.Type = VeryShortDropPickupMsg->PickupInfo.Type;
	TempPickup.Group = VeryShortDropPickupMsg->PickupInfo.Group;
	TempPickup.Speed = VeryShortDropPickupMsg->PickupInfo.Speed;
	TempPickup.RegenSlot = VeryShortDropPickupMsg->PickupInfo.RegenSlot;
	TempPickup.Sparkle = VeryShortDropPickupMsg->PickupInfo.Sparkle;
	TempPickup.LifeCount = VeryShortDropPickupMsg->PickupInfo.LifeCount;
	TempPickup.TriggerMod = VeryShortDropPickupMsg->PickupInfo.TriggerMod;
#if DEBUG_PICKUPS
	if( VeryShortDropPickupMsg->WhoIAm != INDEX_NONE ) DebugPrintf( "PACKET OWNER '%s' : Init '%s', Owner '%s', ID %d\n", &Names[ VeryShortDropPickupMsg->WhoIAm ][ 0 ], PickupMessage( TempPickup.Type ), &Names[ VeryShortDropPickupMsg->WhoIAm ][ 0 ], TempPickup.IDCount );
	else DebugPrintf( "PACKET OWNER '%s' : Init '%s', No Owner, ID %d\n", &Names[ VeryShortDropPickupMsg->WhoIAm ][ 0 ], PickupMessage( TempPickup.Type ), TempPickup.IDCount );
#endif
	InitOnePickup( &TempPickup.Pos, TempPickup.Group,
					   &TempPickup.Dir, TempPickup.Speed,
					   TempPickup.Type, VeryShortDropPickupMsg->WhoIAm,
					   TempPickup.IDCount, TempPickup.RegenSlot,
					   TempPickup.Sparkle, TempPickup.LifeCount,
					   TempPickup.TriggerMod );
}

/* MSG_KILLPICKUP */
[[gnu::always_inline]] static inline void EvaluateKillPickupMsg( BYTE * MsgPnt )
{
	KILLPICKUPMSG						*KillPickupMsg;

	KillPickupMsg = (KILLPICKUPMSG *)MsgPnt;
#if DEBUG_PICKUPS
	if( KillPickupMsg->KillPickupInfo.Owner != INDEX_NONE ) DebugPrintf( "PACKET OWNER '%s' : Kill Pickup Owner '%s', ID %d\n", &Names[ KillPickupMsg->WhoIAm ][ 0 ], &Names[ KillPickupMsg->KillPickupInfo.Owner ][ 0 ], KillPickupMsg->KillPickupInfo.IDCount );
	else DebugPrintf( "PACKET OWNER '%s' : Kill Pickup No Owner, ID %d\n", &Names[ KillPickupMsg->WhoIAm ][ 0 ], KillPickupMsg->KillPickupInfo.IDCount );
#endif
	KillPickup( KillPickupMsg->KillPickupInfo.Owner, KillPickupMsg->KillPickupInfo.IDCount, KillPickupMsg->KillPickupInfo.Style );
}

/* MSG_TEAMGOALS */
[[gnu::always_inline]] static inline void EvaluateTeamGoalsMsg( BYTE * MsgPnt )
{
	TEAMGOALSMSG					*TeamGoalsMsg;

	TeamGoalsMsg = (TEAMGOALSMSG *)MsgPnt;
	SetTeamGoals( &TeamGoalsMsg->TeamGoalsInfo.TeamGoals[ 0 ] );
}

/* MSG_SHOCKWAVE */
[[gnu::always_inline]] static inline void EvaluateShockwaveMsg( BYTE * MsgPnt )
{
	SHOCKWAVEMSG					*ShockwaveMsg;

	ShockwaveMsg = (SHOCKWAVEMSG *)MsgPnt;
	CreateShockwave( OWNER_SHIP,
					 ShockwaveMsg->ShockwaveInfo.Owner,
					 &ShockwaveMsg->ShockwaveInfo.Pos,
					 ShockwaveMsg->ShockwaveInfo.Group,
					 ShockwaveMsg->ShockwaveInfo.ShockwaveSize,
					 ShockwaveMsg->ShockwaveInfo.Weapon );
}

/* MSG_BGOUPDATE */
[[gnu::always_inline]] static inline void EvaluateBGOUpdateMsg( BYTE * MsgPnt )
{
	BGOUPDATEMSG					*BGOUpdateMsg;

	BGOUpdateMsg = (BGOUPDATEMSG *)MsgPnt;
	UpdateBGObject( BGOUpdateMsg->BGOUpdateInfo.BGObject,
					BGOUpdateMsg->BGOUpdateInfo.State,
					BGOUpdateMsg->BGOUpdateInfo.Time );
}

/* MSG_PRIMBULLPOSDIR */
[[gnu::always_inline]] static inline void EvaluatePrimBullPosDirMsg( BYTE * MsgPnt )
{
	PRIMBULLPOSDIRMSG				*PrimBullPosDirMsg;

	PrimBullPosDirMsg = (PRIMBULLPOSDIRMSG *)MsgPnt;
	InitOnePrimBull( PrimBullPosDirMsg->PrimBullPosDir.OwnerType,
					PrimBullPosDirMsg->PrimBullPosDir.OwnerID,
					PrimBullPosDirMsg->PrimBullPosDir.BulletID,
					PrimBullPosDirMsg->PrimBullPosDir.Weapon,
					PrimBullPosDirMsg->PrimBullPosDir.Group,
					&PrimBullPosDirMsg->PrimBullPosDir.Pos,
					&PrimBullPosDirMsg->PrimBullPosDir.Offset,
					&PrimBullPosDirMsg->PrimBullPosDir.Dir,
					&PrimBullPosDirMsg->PrimBullPosDir.Up,
					PrimBullPosDirMsg->PrimBullPosDir.PowerLevel,
					PrimBullPosDirMsg->PrimBullPosDir.PLevel, false );
}

/* MSG_SECBULLPOSDIR */
[[gnu::always_inline]] static inline void EvaluateSecBullPosDirMsg( BYTE * MsgPnt )
{
	SECBULLPOSDIRMSG				*SecBullPosDirMsg;

	SecBullPosDirMsg = (SECBULLPOSDIRMSG *)MsgPnt;
	InitOneSecBull( SecBullPosDirMsg->SecBullPosDir.OwnerType,
					SecBullPosDirMsg->SecBullPosDir.Owner,
					SecBullPosDirMsg->SecBullPosDir.BulletID,
					SecBullPosDirMsg->SecBullPosDir.Group,
					&SecBullPosDirMsg->SecBullPosDir.Pos,
					&SecBullPosDirMsg->SecBullPosDir.Offset,
					&SecBullPosDirMsg->SecBullPosDir.Dir,
					&SecBullPosDirMsg->SecBullPosDir.UpVector,
					&SecBullPosDirMsg->SecBullPosDir.DropDir,
					SecBullPosDirMsg->SecBullPosDir.Weapon, false );
}

/* MSG_TITANBITS */
[[gnu::always_inline]] static inline void EvaluateTitanBitsMsg( BYTE * MsgPnt )
{
	TITANBITSMSG						*TitanBitsMsg;
	int					i;
	int16_t				Count;

	TitanBitsMsg = (TITANBITSMSG *)MsgPnt;
	for( Count = 0; Count < NUMTITANBITS; Count++ )
	{
		i = InitOneSecBull( TitanBitsMsg->TitanBits.OwnerType,
						   TitanBitsMsg->TitanBits.Owner,
						   (u_int16_t) ( Count + TitanBitsMsg->TitanBits.BulletID ),
						   TitanBitsMsg->TitanBits.Group,
						   &TitanBitsMsg->TitanBits.Pos,
						   &TitanBitsMsg->TitanBits.Offset,
						   &TitanBitsMsg->TitanBits.Directions[ Count ],
						   &TitanBitsMsg->TitanBits.UpVector,
						   &TitanBitsMsg->TitanBits.DropDir,
						   TitanBitsMsg->TitanBits.Weapon, false );
		if( i != INDEX_NONE )
			SecBulls[i].FramelagAddition = GlobalFramelagAddition;
	}
	return;


	// Someone is claiming to have hit me...
}

/* MSG_SHIPHIT */
[[gnu::always_inline]] static inline void EvaluateShipHitMsg( BYTE * MsgPnt )
{
	SHIPHITMSG							*ShipHitMsg;
	char				methodstr[256];
	char				teamstr[256];

	ShipHitMsg = (SHIPHITMSG *)MsgPnt;

	if( ShipHitMsg->You == WhoIAm )
	{
		ShipHitMsg->ShipHit.Point.x += Ships[ WhoIAm ].Object.Pos.x;
		ShipHitMsg->ShipHit.Point.y += Ships[ WhoIAm ].Object.Pos.y;
		ShipHitMsg->ShipHit.Point.z += Ships[ WhoIAm ].Object.Pos.z;

		if( ( Ships[ WhoIAm ].Object.Mode == NORMAL_MODE ) || ( Ships[ WhoIAm ].Object.Mode == DEATH_MODE ) )
		{
			if( Ships[ WhoIAm ].Object.Mode == DEATH_MODE )
			{
				ShipHitMsg->ShipHit.Recoil.x *= 0.1F;
				ShipHitMsg->ShipHit.Recoil.y *= 0.1F;
				ShipHitMsg->ShipHit.Recoil.z *= 0.1F;
				ShipHitMsg->ShipHit.Force *= 0.1F;
			}
			if( ShipHitMsg->ShipHit.OneOffExternalForce ) ForceExternalOneOff( WhoIAm, &ShipHitMsg->ShipHit.Recoil );
			else ForceExternal( WhoIAm, &ShipHitMsg->ShipHit.Recoil );
			if( ShipHitMsg->ShipHit.Force )
				RotateExternal( WhoIAm, &ShipHitMsg->ShipHit.Point, &ShipHitMsg->ShipHit.Dir, ShipHitMsg->ShipHit.Force );
		}
		if( Ships[ WhoIAm ].Object.Mode == NORMAL_MODE )
		{

			if( Random_Range( 16 ) )
				PlayPannedSfx( SFX_ShipHit, Ships[ WhoIAm ].Object.Group , &ShipHitMsg->ShipHit.Point, 0.0F );
			else
				PlaySfx( SFX_BikerPain , 1.0F );

			Ships[WhoIAm].ShipThatLastHitMe = ShipHitMsg->WhoHitYou;

			// set damage argument for DoDamage() function
			Ships[WhoIAm].Damage = ShipHitMsg->ShipHit.Damage;

			// do the damage...
			if ( DoDamage( DONT_OVERRIDE_INVUL ) == 1 )
			{
				// if I died...
				Ships[WhoIAm].ShipThatLastKilledMe = ShipHitMsg->WhoHitYou;
				Ships[WhoIAm].Object.Mode = DEATH_MODE;
				Ships[WhoIAm].Timer = 0.0F;
				// print up who killed me
				GetDeathString( ShipHitMsg->ShipHit.WeaponType, ShipHitMsg->ShipHit.Weapon, &methodstr[0], sizeof( methodstr ) );

				if (TeamGame && ( TeamNumber[Ships[WhoIAm].ShipThatLastKilledMe] == TeamNumber[WhoIAm]))
					copy_string(&teamstr[0], sizeof( teamstr ), FROM_YOUR_OWN_TEAM );
				else
					copy_string(&teamstr[0], sizeof( teamstr ), "");

				AddColourMessageToQue(MsgColours.KillMessageColour, "%s %s %s %s",
						&Names[Ships[WhoIAm].ShipThatLastKilledMe][0],
						"KILLED YOU WITH ", &methodstr[0], &teamstr[0] );
				ShipDiedSend( ShipHitMsg->ShipHit.WeaponType, ShipHitMsg->ShipHit.Weapon );
			}
		}
	}
	return;


	// Someone is claiming to have hit me...
}

/* MSG_SHORTSHIPHIT */
[[gnu::always_inline]] static inline void EvaluateShortShipHitMsg( BYTE * MsgPnt )
{
	SHORTSHIPHITMSG				*ShortShipHitMsg;
	char				methodstr[256];
	char				teamstr[256];
	VECTOR	Point;
	VECTOR	Recoil;
	VECTOR	Dir;
	float	Force;

	ShortShipHitMsg = (SHORTSHIPHITMSG *)MsgPnt;

	if( ShortShipHitMsg->You == WhoIAm )
	{
		Point.x = ShortShipHitMsg->ShipHit.Point.x + Ships[ WhoIAm ].Object.Pos.x;
		Point.y = ShortShipHitMsg->ShipHit.Point.y + Ships[ WhoIAm ].Object.Pos.y;
		Point.z = ShortShipHitMsg->ShipHit.Point.z + Ships[ WhoIAm ].Object.Pos.z;
		Recoil.x = (ShortShipHitMsg->ShipHit.Recoil.x * ONEOVER32767) * (ShortShipHitMsg->ShipHit.Recoil_Scalar * ONEOVER256 );
		Recoil.y = (ShortShipHitMsg->ShipHit.Recoil.y * ONEOVER32767) * (ShortShipHitMsg->ShipHit.Recoil_Scalar * ONEOVER256 );
		Recoil.z = (ShortShipHitMsg->ShipHit.Recoil.z * ONEOVER32767) * (ShortShipHitMsg->ShipHit.Recoil_Scalar * ONEOVER256 );
		Force = ShortShipHitMsg->ShipHit.Force;
		Dir.x = (float)(ShortShipHitMsg->ShipHit.Dir.x * ONEOVER32767);
		Dir.y = (float)(ShortShipHitMsg->ShipHit.Dir.y * ONEOVER32767);
		Dir.z = (float)(ShortShipHitMsg->ShipHit.Dir.z * ONEOVER32767);

		if( ( Ships[ WhoIAm ].Object.Mode == NORMAL_MODE ) || ( Ships[ WhoIAm ].Object.Mode == DEATH_MODE ) )
		{
			if( Ships[ WhoIAm ].Object.Mode == DEATH_MODE )
			{
				Recoil.x *= 0.1F;
				Recoil.y *= 0.1F;
				Recoil.z *= 0.1F;
				Force *= 0.1F;
			}
			if( ShortShipHitMsg->ShipHit.OneOffExternalForce != 0 ) ForceExternalOneOff( WhoIAm, &Recoil );
			else ForceExternal( WhoIAm, &Recoil );
			if( Force ) RotateExternal( WhoIAm, &Point, &Dir, Force );
		}
		if( Ships[ WhoIAm ].Object.Mode == NORMAL_MODE )
		{
			if( ( ShortShipHitMsg->ShipHit.WeaponType == WEPTYPE_Secondary ) &&
				( ShortShipHitMsg->ShipHit.Weapon == SCATTERMISSILE ) )
			{
				switch( ColPerspective )
				{
				case COLPERS_Forsaken:
					if( !CheatFlags.GodMode )
					{
						ScatterWeapons( &NullVector, MAXSCATTERED );
						PlayPannedSfx( SFX_Scattered, Ships[ WhoIAm ].Object.Group , &Ships[ WhoIAm ].Object.Pos, 0.0F );
					}
					break;

				case COLPERS_Descent:
					break;
				}
			}

			if( Random_Range( 16 ) )
				PlayPannedSfx( SFX_ShipHit, Ships[ WhoIAm ].Object.Group , &Point, 0.0F );
			else
				PlaySfx( SFX_BikerPain , 1.0F );

			Ships[WhoIAm].ShipThatLastHitMe	= ShortShipHitMsg->WhoHitYou;
			Ships[WhoIAm].Damage					= ShortShipHitMsg->ShipHit.Damage;

			// do the damage...
			if ( DoDamage( DONT_OVERRIDE_INVUL ) == 1 )
			{
				// if I died...
				Ships[WhoIAm].ShipThatLastKilledMe	= ShortShipHitMsg->WhoHitYou;
				Ships[WhoIAm].Object.Mode				= DEATH_MODE;
				Ships[WhoIAm].Timer						= 0.0F;
				// print up who killed me
				GetDeathString( ShortShipHitMsg->ShipHit.WeaponType, ShortShipHitMsg->ShipHit.Weapon, &methodstr[0], sizeof( methodstr ) );

				if (TeamGame && ( TeamNumber[Ships[WhoIAm].ShipThatLastKilledMe] == TeamNumber[WhoIAm]))
					copy_string(&teamstr[0], sizeof( teamstr ), FROM_YOUR_OWN_TEAM );
				else
					copy_string(&teamstr[0], sizeof( teamstr ), "");

				// called in TOL OFF multiplayer!!
				AddColourMessageToQue( MsgColours.KillMessageColour, "%s %s %s %s",
						&Names[Ships[WhoIAm].ShipThatLastKilledMe][0],
						"KILLED YOU WITH", &methodstr[0]  ,&teamstr[0] );
				// update stats 1 (stats.cpp) -- somebody killed me
				UpdateKillStats(ShortShipHitMsg->WhoHitYou,WhoIAm,ShortShipHitMsg->ShipHit.WeaponType, ShortShipHitMsg->ShipHit.Weapon);
				// kill me :(
				ShipDiedSend( ShortShipHitMsg->ShipHit.WeaponType, ShortShipHitMsg->ShipHit.Weapon );
			}
		}
	}
	return;


	// Someone has Died....Did I kill Them ??
	// this is called in multiplayer
}

/* MSG_SHIPDIED */
[[gnu::always_inline]] static inline void EvaluateShipDiedMsg( BYTE * MsgPnt )
{
	SHIPDIEDMSG						*ShipDiedMsg;
	char				methodstr[256];
	char				teamstr[256];

	ShipDiedMsg = (SHIPDIEDMSG *)MsgPnt;

	// print a message reflecting the weapon
	GetDeathString( ShipDiedMsg->WeaponType, ShipDiedMsg->Weapon, &methodstr[0], sizeof( methodstr ) );

	// if you killed them
	if( WhoIAm == ShipDiedMsg->WhoKilledMe )
	{
		if( TeamGame )
		{
			if( TeamNumber[ShipDiedMsg->WhoIAm] == TeamNumber[WhoIAm] )
			{
				if( !CheatFlags.GodMode )
				{
					// you killed someone on your own team
					AddColourMessageToQue( MsgColours.KillMessageColour, "%s %s %s %s" " %s",
						"YOU KILLED", &Names[ShipDiedMsg->WhoIAm][0], "WITH", &methodstr[0], ON_YOUR_OWN_TEAM );
					// update stats 7 (stats.cpp) -- you killed someone on your own team
					UpdateKillStats(WhoIAm, ShipDiedMsg->WhoIAm, ShipDiedMsg->WeaponType, ShipDiedMsg->Weapon);
				}
			}
			// if they weren't on your team
			else
			{
				// bounty team game
				if ( BountyHunt )
				{
					if ( ( Ships[ WhoIAm ].Object.Flags | Ships[ ShipDiedMsg->WhoIAm ].Object.Flags ) & SHIP_CarryingBounty )
					{
						// you killed the person who was carrying the bounty
						if ( Ships[ ShipDiedMsg->WhoIAm ].Object.Flags & SHIP_CarryingBounty )
							AddColourMessageToQue( MsgColours.KillMessageColour, "%s %s %s %s" "%s",
								"YOU KILLED", &Names[ShipDiedMsg->WhoIAm][0], WITH_THE_BOUNTY, "WITH ", &methodstr[0] );
						// you had the bounty and killed someone
						else
							AddColourMessageToQue( MsgColours.KillMessageColour, "%s %s %s" "%s",
								"YOU KILLED", &Names[ShipDiedMsg->WhoIAm][0], "WITH ", &methodstr[0] );

						PlaySfx( SFX_BIKER_VP, 1.0F );
						AddKill();
						// update stats 8 (stats.cpp) -- you killed someone in a team bounty game
						UpdateKillStats(WhoIAm, ShipDiedMsg->WhoIAm, ShipDiedMsg->WeaponType, ShipDiedMsg->Weapon);
					}
					else
					{
						// you killed someone who wasnt carrying the bounty (team bounty) (no points for you!!)
						AddColourMessageToQue( MsgColours.KillMessageColour, NO_POINTS_FOR_KILLING_PLAYER_WITHOUT_THE_BOUNTY,
							Names[ ShipDiedMsg->WhoIAm ] );
					}
				}
				else if( !CheatFlags.GodMode )
					// any other team game
				{
					// you killed someone in a team game
					AddColourMessageToQue( MsgColours.KillMessageColour, "%s %s %s" "%s", "YOU KILLED", &Names[ShipDiedMsg->WhoIAm][0], "WITH ", &methodstr[0] );
					AddKill();
					// update stats 9 (stats.cpp) -- you killed someone in a team game
					UpdateKillStats(WhoIAm, ShipDiedMsg->WhoIAm, ShipDiedMsg->WeaponType, ShipDiedMsg->Weapon);

					if ( !Random_Range( 4 ) )
						PlaySfx( SFX_BIKER_VP, 1.0F );
				}
			}
		}
		// if not  team game
		else
		{
			// standard bounty hunt
			if ( BountyHunt )
			{
				if ( ( Ships[ WhoIAm ].Object.Flags | Ships[ ShipDiedMsg->WhoIAm ].Object.Flags ) & SHIP_CarryingBounty )
				{
					// you killed the person who was carrying the bounty
					if ( Ships[ ShipDiedMsg->WhoIAm ].Object.Flags & SHIP_CarryingBounty )
						AddColourMessageToQue( MsgColours.KillMessageColour, "%s %s %s %s" "%s", "YOU KILLED", &Names[ShipDiedMsg->WhoIAm][0], WITH_THE_BOUNTY, "WITH ", &methodstr[0] );
					// you had the bounty and killed someone
					else
						AddColourMessageToQue( MsgColours.KillMessageColour, "%s %s %s" "%s", "YOU KILLED", &Names[ShipDiedMsg->WhoIAm][0], "WITH ", &methodstr[0] );

					PlaySfx( SFX_BIKER_VP, 1.0F );
					AddKill();
					// update stats 10 (stats.cpp) -- you killed someone in a bounty game
					UpdateKillStats(WhoIAm, ShipDiedMsg->WhoIAm, ShipDiedMsg->WeaponType, ShipDiedMsg->Weapon);
				}
				else
				{
					// you killed someone who wasnt carrying the bounty (no points for you!!)
					AddColourMessageToQue( MsgColours.KillMessageColour, NO_POINTS_FOR_KILLING_PLAYER_WITHOUT_THE_BOUNTY,
						Names[ ShipDiedMsg->WhoIAm ] );
				}
			}
			// not a team game or bounty hunt
			else if( !CheatFlags.GodMode )
			{
				// you killed someone
				AddColourMessageToQue( MsgColours.KillMessageColour, "%s %s %s" "%s", "YOU KILLED", &Names[ShipDiedMsg->WhoIAm][0], "WITH ", &methodstr[0] );
				AddKill();
				// update stats 2 (stats.cpp) -- you killed someone
				UpdateKillStats(WhoIAm,ShipDiedMsg->WhoIAm,ShipDiedMsg->WeaponType,ShipDiedMsg->Weapon);
				if ( !Random_Range( 4 ) )
					PlaySfx( SFX_BIKER_VP, 1.0F );
			}
		}
	}
	// if you were not who killed them
	else
	{
		if( ShipDiedMsg->WhoIAm == ShipDiedMsg->WhoKilledMe )
		{
			// gee someone killed themselves...
			AddColourMessageToQue(MsgColours.KillMessageColour, "%s %s %s", &Names[ShipDiedMsg->WhoIAm][0], "KILLED HIMSELF WITH", &methodstr[0] );
		}
		// WhoKilledMe MAX_PLAYERS: no ship did it (Names and TeamNumber have no such slot)
		else if( ShipDiedMsg->WhoKilledMe >= MAX_PLAYERS )
		{
			AddColourMessageToQue( MsgColours.KillMessageColour, "%s %s %s", &Names[ShipDiedMsg->WhoIAm][0], "WAS KILLED BY", &methodstr[0] );
		}
		else
		{
			if (TeamGame && (TeamNumber[ShipDiedMsg->WhoIAm] == TeamNumber[ShipDiedMsg->WhoKilledMe]))
				copy_string (&teamstr[0], sizeof( teamstr ), ON_HIS_OWN_TEAM);
			else
				copy_string (&teamstr[0], sizeof( teamstr ), "");

			// gee someone killed somebody...who cares...
			AddColourMessageToQue( MsgColours.KillMessageColour, "%s %s %s %s %s" " %s", &Names[ShipDiedMsg->WhoKilledMe][0], "KILLED", &Names[ShipDiedMsg->WhoIAm][0], "WITH", &methodstr[0], &teamstr[0] );
		}

		// update stats 3 (stats.cpp) -- somebody killed someone
		UpdateKillStats(ShipDiedMsg->WhoKilledMe,ShipDiedMsg->WhoIAm,ShipDiedMsg->WeaponType,ShipDiedMsg->Weapon);
	}
	return;


	/*===================================================================
		This is where the host gets told what state he thinks we are in
	===================================================================*/
}

enum channel_t {
	CHANNEL_RESERVED,			// cannot use channel 0 !!!
	CHANNEL_MAIN,				// default channel send pkts reliable or unreliabe, sequenced or unsequenced
	CHANNEL_BIKE_POSITIONS,		// position updates are unreliable|sequenced... late pkts will get dropped...
};

/* The host's whole score tables to one player, in SCORE_SNAPSHOT_PIECES
 * reliable messages with one id (net/score_snapshot.h). */
static void SendScoreSnapshot( network_player_t * to )
{
	static BYTE next_id = 0;
	ScoreTables tables;
	SCORESNAPSHOTMSG msg;
	BYTE id = next_id++;

	Stats.export_scores( tables.kills, tables.bonus, tables.counter );
	for( int piece = 0; piece < SCORE_SNAPSHOT_PIECES; piece++ )
	{
		ScoreSnapshotPack( msg, WhoIAm, id, piece, tables );
		network_send( to, &msg, sizeof( msg ), NETWORK_RELIABLE, CHANNEL_MAIN );
		BytesPerSecSent += sizeof( msg );
	}
	DebugPrintf( "net_msg: MSG_SCORESNAPSHOT %d sent to %s\n", id, to->name );
}

/* MSG_STATUS */
[[gnu::always_inline]] static inline void EvaluateStatusMsg( network_player_t * from, BYTE * MsgPnt )
{
	STATUSMSG							*StatusMsg;

	StatusMsg = (STATUSMSG *)MsgPnt;

	if ( !STATUS_VALID_PLAYER(GameStatus[StatusMsg->WhoIAm]) && STATUS_VALID_PLAYER(StatusMsg->Status) )
		reset_tracker();

	if( ( GameStatus[StatusMsg->WhoIAm] != STATUS_Normal) && (StatusMsg->Status == STATUS_Normal ) )
	{
		CreateReGen( StatusMsg->WhoIAm );
		// a player reaching play gets the whole score tables, if its build takes them
		if( IsHost && network_player_can_snapshot_scores( from ) )
			SendScoreSnapshot( from );
	}

	GameStatus[StatusMsg->WhoIAm] = StatusMsg->Status;

	if( GameStatus[StatusMsg->WhoIAm] == STATUS_Left )
	{
		// This player has quit...
		Ships[StatusMsg->WhoIAm].enable		= 0;
		Ships[StatusMsg->WhoIAm].Pickups		= 0;
		Ships[StatusMsg->WhoIAm].RegenSlots	= 0;
		Ships[StatusMsg->WhoIAm].Mines			= 0;
		Ships[StatusMsg->WhoIAm].Triggers		= 0;
		Ships[StatusMsg->WhoIAm].TrigVars		= 0;
	}
	else
	{
		Ships[StatusMsg->WhoIAm].Pickups		= StatusMsg->Pickups;
		Ships[StatusMsg->WhoIAm].RegenSlots	= StatusMsg->RegenSlots;
		Ships[StatusMsg->WhoIAm].Mines			= StatusMsg->Mines;
		Ships[StatusMsg->WhoIAm].Triggers		= StatusMsg->Triggers;
		Ships[StatusMsg->WhoIAm].TrigVars		= StatusMsg->TrigVars;

		if( !IsHost )
		{
			// only the host's own connection speaks for the game's status
			// (any player could set IsHost in its MSG_STATUS)
			if( StatusMsg->IsHost && from != nullptr && from == host_network_player )
			{
				BYTE tempstatus;
				Ships[StatusMsg->WhoIAm].Object.Flags |= SHIP_IsHost;

				// its a status change from the Host...
				tempstatus = OverallGameStatus;
				OverallGameStatus = StatusMsg->Status;
				if ( tempstatus != OverallGameStatus )
					DebugPrintf("Setting overall game status to %d\n", StatusMsg->Status );
			}
		}

		TeamNumber[StatusMsg->WhoIAm]	= StatusMsg->TeamNumber;
		PlayerReady[StatusMsg->WhoIAm]		= StatusMsg->IAmReady;

		// update network pointer and name
		UpdatePlayer( from, StatusMsg->WhoIAm );

	}
}

/* MSG_SCORESNAPSHOT (from the host): one piece of its score tables. The
 * tables are replaced when the last piece of a snapshot is in, and only in
 * play: the host sends it when this machine reports STATUS_Normal. */
[[gnu::always_inline]] static inline void EvaluateScoreSnapshotMsg( BYTE * MsgPnt )
{
	static ScoreSnapshotAssembly assembly;
	const SCORESNAPSHOTMSG * msg = (const SCORESNAPSHOTMSG *) MsgPnt;

	if( MyGameStatus != STATUS_Normal )
		return;
	if( assembly.add( *msg ) )
	{
		Stats.import_scores( assembly.tables().kills, assembly.tables().bonus, assembly.tables().counter );
		DebugPrintf( "net_msg: MSG_SCORESNAPSHOT %d applied\n", msg->Snapshot );
	}
}

/* MSG_NETSETTINGS */
[[gnu::always_inline]] static inline void EvaluateNetSettingsMsg( BYTE * MsgPnt )
{
	NETSETTINGSMSG					*NetSettingsMsg;

	NetSettingsMsg = (NETSETTINGSMSG *)MsgPnt;

	// clients must update their settings
	if(!IsHost)
	{
		// only the host can change the settings
		if(NetSettingsMsg->IsHost)
		{
			// if in normal mode display text message of changes
			if( MyGameStatus == STATUS_Normal )
			{
				// collision perspective changed by the host
				if( ColPerspective != NetSettingsMsg->CollisionPerspective)
				{
					// shooter decides
					if( NetSettingsMsg->CollisionPerspective == COLPERS_Forsaken)
						AddColourMessageToQue(MsgColours.SystemMessageColour, "SHOOTER NOW DECIDES COLLISIONS");
					// target decides
					else
						AddColourMessageToQue(MsgColours.SystemMessageColour, "TARGET NOW DECIDES COLLISIONS");
				}
				// packet rate changed by the host
				if( NetUpdateInterval != NetSettingsMsg->PacketsPerSecond )
					AddColourMessageToQue(MsgColours.SystemMessageColour, "%.0f %s" , ( 60.0F / NetSettingsMsg->PacketsPerSecond ) , PACKETS_PER_SECOND_SET );
				// short packets changed by the host
				if( UseShortPackets != NetSettingsMsg->ShortPackets)
				{
					// short packets enabled
					if( NetSettingsMsg->ShortPackets == true)
						AddColourMessageToQue(MsgColours.SystemMessageColour, "SHORT PACKETS ENABLED BY HOST");
					// short packets disabled
					else
						AddColourMessageToQue(MsgColours.SystemMessageColour, "SHORT PACKETS DISABLED BY HOST");
				}
			}
			ColPerspective = NetSettingsMsg->CollisionPerspective;
			UseShortPackets = NetSettingsMsg->ShortPackets;
			NetUpdateInterval = NetSettingsMsg->PacketsPerSecond;
			PacketsSlider.value = (int) (60.0F / NetUpdateInterval);
		}
	}
}

/* MSG_LONGSTATUS */
[[gnu::always_inline]] static inline void EvaluateLongStatusMsg( network_player_t * from, BYTE * MsgPnt )
{
	LONGSTATUSMSG					*LongStatusMsg;

	LongStatusMsg = (LONGSTATUSMSG *)MsgPnt;

	if ( !STATUS_VALID_PLAYER(GameStatus[LongStatusMsg->WhoIAm]) && STATUS_VALID_PLAYER(LongStatusMsg->Status.Status) )
		reset_tracker();

	if( ( GameStatus[LongStatusMsg->WhoIAm] != STATUS_Normal) && (LongStatusMsg->Status.Status == STATUS_Normal ) )
		CreateReGen( LongStatusMsg->WhoIAm );

	GameStatus[LongStatusMsg->WhoIAm]			= LongStatusMsg->Status.Status;
	DebugPrintf("%s LongStatus = %d\n", Names[LongStatusMsg->WhoIAm], GameStatus[LongStatusMsg->WhoIAm] );
	Ships[LongStatusMsg->WhoIAm].Pickups		= LongStatusMsg->Status.Pickups;
	Ships[LongStatusMsg->WhoIAm].RegenSlots	= LongStatusMsg->Status.RegenSlots;
	Ships[LongStatusMsg->WhoIAm].Mines			= LongStatusMsg->Status.Mines;
	Ships[LongStatusMsg->WhoIAm].Triggers		= LongStatusMsg->Status.Triggers;
	Ships[LongStatusMsg->WhoIAm].TrigVars		= LongStatusMsg->Status.TrigVars;

	if( !IsHost )
	{
		if( LongStatusMsg->Status.IsHost )
		{
			RandomStartPosModify = LongStatusMsg->RandomStartPosModify;
			Ships[LongStatusMsg->WhoIAm].Object.Flags |= SHIP_IsHost;
			NewLevelNum = FindSameLevel( &LongStatusMsg->LevelName[0] );
			if( NewLevelNum == -1 )
			{
				char buf[ 128 ];
				snprintf( buf, sizeof( buf ), DID_NOT_HAVE_LEVEL /*"you did not have the level chosen by the host ( %s )"*/,
					LongStatusMsg->LevelName );
				SetTitleNotify( buf );
				SpecialDestroyGame();
				return;
			}
			LevelList.selected_item = NewLevelNum;
			// its a status change from the Host...
			OverallGameStatus = LongStatusMsg->Status.Status;
		}
	}
	TeamNumber[LongStatusMsg->WhoIAm] = LongStatusMsg->Status.TeamNumber;
	PlayerReady[LongStatusMsg->WhoIAm] = LongStatusMsg->Status.IAmReady;

	// update network pointer and name
	UpdatePlayer( from, LongStatusMsg->WhoIAm );
}

/* MSG_SHORTPICKUP */
[[gnu::always_inline]] static inline void EvaluateShortPickupMsg( BYTE * MsgPnt )
{
	SHORTPICKUPMSG					*ShortPickupMsg;

	ShortPickupMsg = (SHORTPICKUPMSG *)MsgPnt;
	if( ShortPickupMsg->Pickups == Ships[WhoIAm].Pickups )
	{
#if DEBUG_PICKUPS
		DebugPrintf( "Message from host to init pickups\n" );
#endif
		if( ShortPickupMsg->HowManyPickups != 0 )
		{
			Ships[WhoIAm].Pickups -= 1;
			RegenPickupList( &ShortPickupMsg->ShortPickup[0] , ShortPickupMsg->HowManyPickups );
		}
		else
			Ships[WhoIAm].Pickups = 0;
	}
}

/* MSG_SHORTREGENSLOT */
[[gnu::always_inline]] static inline void EvaluateShortRegenSlotMsg( BYTE * MsgPnt )
{
	SHORTREGENSLOTMSG			*ShortRegenSlotMsg;

	ShortRegenSlotMsg = (SHORTREGENSLOTMSG *)MsgPnt;
	if( ShortRegenSlotMsg->RegenSlots == Ships[WhoIAm].RegenSlots )
	{
#if DEBUG_PICKUPS
		DebugPrintf( "Message from host to init regenslots\n" );
#endif
		if( ShortRegenSlotMsg->HowManyRegenSlots != 0 )
		{
			Ships[WhoIAm].RegenSlots -= 1;
			RegenRegenSlotList( &ShortRegenSlotMsg->ShortRegenSlot[0] , ShortRegenSlotMsg->HowManyRegenSlots );
		}
		else
			Ships[WhoIAm].RegenSlots = 0;
	}
}

/* MSG_SHORTTRIGGER */
[[gnu::always_inline]] static inline void EvaluateShortTriggerMsg( BYTE * MsgPnt )
{
	SHORTTRIGGERMSG				*ShortTriggerMsg;

	ShortTriggerMsg = (SHORTTRIGGERMSG *)MsgPnt;
	if( ShortTriggerMsg->Triggers == Ships[WhoIAm].Triggers )
	{
		DebugPrintf( "Message from host to init trigger\n" );
		if( ShortTriggerMsg->HowManyTriggers != 0 )
		{
			Ships[WhoIAm].Triggers -= 1;
			RegenTriggerList( &ShortTriggerMsg->ShortTrigger[0] , ShortTriggerMsg->HowManyTriggers );
		}
		else
			Ships[WhoIAm].Triggers -= 1;
	}
}

/* MSG_SHORTTRIGVAR */
[[gnu::always_inline]] static inline void EvaluateShortTrigVarMsg( BYTE * MsgPnt )
{
	SHORTTRIGVARMSG				*ShortTrigVarMsg;

	ShortTrigVarMsg = (SHORTTRIGVARMSG *)MsgPnt;
	if( ShortTrigVarMsg->TrigVars == Ships[WhoIAm].TrigVars )
	{
		DebugPrintf( "Message from host to init trigvar\n" );
		if( ShortTrigVarMsg->HowManyTrigVars != 0 )
		{
			Ships[WhoIAm].TrigVars -= 1;
			RegenTrigVarList( &ShortTrigVarMsg->ShortTrigVar[0] , ShortTrigVarMsg->HowManyTrigVars );
		}
		else
			Ships[WhoIAm].TrigVars -= 1;
	}
}

/* MSG_SHORTMINE */
[[gnu::always_inline]] static inline void EvaluateShortMineMsg( BYTE * MsgPnt )
{
	SHORTMINEMSG					*ShortMineMsg;

	ShortMineMsg = (SHORTMINEMSG *)MsgPnt;
	if( ShortMineMsg->Mines == Ships[WhoIAm].Mines )
	{
		if( Ships[WhoIAm].Mines == ( ( MAXSECONDARYWEAPONBULLETS / MAXGENMINECOUNT	) + 1 ) )
			Secondaries.mark_first_mine_message();

		DebugPrintf( "Message from host to init mines\n" );

		if( ShortMineMsg->HowManyMines != 0 )
		{
			Ships[WhoIAm].Mines -= 1;
			RegenMineList( &ShortMineMsg->ShortMine[0] , ShortMineMsg->HowManyMines );
		}
		else
			Ships[WhoIAm].Mines = 0;
	}
}

/* MSG_TEXTMSG */
[[gnu::always_inline]] static inline void EvaluateTextMsg( network_player_t * from, BYTE * MsgPnt )
{
	TEXTMSG								*TextMsg;

	TextMsg = (TEXTMSG *)MsgPnt;
	if( TextMsg->Text[MAXTEXTMSG-1] != 0 )
	{
		DebugPrintf("EvaluateMessage: from %s (%s:%d) %s (%d) forcing last byte to be null\n",
			from->name, from->ip, from->port, msg_to_str(*MsgPnt), *MsgPnt );
		TextMsg->Text[MAXTEXTMSG-1] = 0;
	}
	switch (TextMsg->TextMsgType)
	{
	case TEXTMSGTYPE_FlagDriftedIn:
	case TEXTMSGTYPE_FlagEscaped:
	case TEXTMSGTYPE_ReturnedFlag:
	case TEXTMSGTYPE_ReturningFlag:
	case TEXTMSGTYPE_ScoredWithFlag:
	case TEXTMSGTYPE_CaptureFlagMessage:
	case TEXTMSGTYPE_JoiningTeamGame:
		if(!TeamGame)
		{
			DebugPrintf("EvaluateMessage: from %s (%s:%d) %s (%d) dropping team message (%d) because not in team game\n",
				from->name, from->ip, from->port, msg_to_str(*MsgPnt), *MsgPnt, TextMsg->TextMsgType );
			return;
		}
		break;
	}
	switch (TextMsg->TextMsgType)
	{
	case TEXTMSGTYPE_QuickTauntWhisper:
		if( TeamNumber[WhoIAm] != TeamNumber[TextMsg->WhoIAm] )
			return;
		AddPlayerMessageToQue(MsgColours.PlayerMessageColour, "%s whispers %s", &Names[TextMsg->WhoIAm][0],  &TextMsg->Text[0] );
		return;
	case TEXTMSGTYPE_Taunt1:
	case TEXTMSGTYPE_Taunt2:
	case TEXTMSGTYPE_Taunt3:
		AddColourMessageToQue(MsgColours.TauntMessageColour, "%s says %s", &Names[TextMsg->WhoIAm][0],  &TextMsg->Text[0] );
		return;
	case TEXTMSGTYPE_QuickTaunt:
		AddPlayerMessageToQue(MsgColours.PlayerMessageColour, "%s says %s", &Names[TextMsg->WhoIAm][0],  &TextMsg->Text[0] );
		// received version request
		if(strcmp(&TextMsg->Text[0], (const char *) "version") == 0)
		{
			// display my version number
			AddColourMessageToQue(MsgColours.SystemMessageColour, "%s", YourVersion );
			// send my version number back
			copy_string( QuickText.text, sizeof( QuickText.text ), PXVersion );
			SendGameMessage(MSG_TEXTMSG, 0, 0, TEXTMSGTYPE_QuickTaunt, 0);
			QuickText.text[0] = 0; // clean message buffer
		}
		return;
	case TEXTMSGTYPE_JoiningTeamGame:
		AddColourMessageToQue(MsgColours.SystemMessageColour, "%s %s", &Names[TextMsg->WhoIAm][0] ,IS_JOINING_THE_GAME);
		return;
	case TEXTMSGTYPE_EnteredWatchMode:
		AddColourMessageToQue(MsgColours.SystemMessageColour, "%s %s", &Names[TextMsg->WhoIAm][0] ,"ENTERED WATCH MODE");
		return;
	case TEXTMSGTYPE_ExitedWatchMode:
		AddColourMessageToQue(MsgColours.SystemMessageColour, "%s %s", &Names[TextMsg->WhoIAm][0] ,"EXITED WATCH MODE");
		return;
	case TEXTMSGTYPE_TitleMessage:
		AddTitleMessage(TextMsg);
		return;
	case TEXTMSGTYPE_CaptureFlagMessage:
		// this message is instead formatted by the sender
		AddColourMessageToQue(MsgColours.FlagMessageColour, "%s", TextMsg->Text );
		if ( TeamNumber[ WhoIAm ] == TeamNumber[ TextMsg->WhoIAm ] )
			PlaySfx( SFX_MyTeamGotFlag, FlagVolume );
		else
			PlaySfx( SFX_OtherTeamGotFlag , FlagVolume );
		return;
	case TEXTMSGTYPE_ScoredWithFlag:
		AddColourMessageToQue(MsgColours.FlagMessageColour, THE_COLOUR_TEAM_HAVE_SCORED, TeamNameOf( TeamNumber[ TextMsg->WhoIAm ] ) );
		if ( TeamNumber[ WhoIAm ] == TeamNumber[ TextMsg->WhoIAm ] )
			PlaySfx( SFX_MyTeamScored, FlagVolume );
		else
			PlaySfx( SFX_OtherTeamScored , FlagVolume );
		// update bonus 6 (stats.cpp) -- someone else scored with flag
		UpdateBonusStats((int) TextMsg->WhoIAm, GoalScoreSlider.value);
		return;
	case TEXTMSGTYPE_ReturningFlag:
		if ( TextMsg->WhoIAm != WhoIAm )
			AddColourMessageToQue(MsgColours.FlagMessageColour, THE_COLOUR_TEAM_ARE_RETURNING_THEIR_FLAG,TeamNameOf( TeamNumber[ TextMsg->WhoIAm ] ));
		return;
	case TEXTMSGTYPE_ReturnedFlag:
		AddColourMessageToQue(MsgColours.FlagMessageColour, THE_COLOUR_TEAM_FLAG_HAS_BEEN_RETURNED,TeamNameOf( TeamNumber[ TextMsg->WhoIAm ] ) );
		return;
	case TEXTMSGTYPE_FlagDriftedIn:
		AddColourMessageToQue(MsgColours.FlagMessageColour, THE_COLOUR_TEAM_FLAG_HAS_DRIFTED_INTO_THEIR_GOAL,TeamNameOf( TeamNumber[ TextMsg->WhoIAm ] ) );
		return;
	case TEXTMSGTYPE_FlagEscaped:
		AddColourMessageToQue(MsgColours.FlagMessageColour, THE_COLOUR_TEAM_FLAG_HAS_ESCAPED_FROM_THEIR_GOAL, TeamNameOf( TeamNumber[ TextMsg->WhoIAm ] ) );
		return;
	case TEXTMSGTYPE_BountyMessage:
		AddColourMessageToQue(MsgColours.FlagMessageColour, "%s %s", Names[ TextMsg->WhoIAm ] , HAS_GOT_THE_BOUNTY);
		PlaySfx( SFX_OtherTeamGotFlag, FlagVolume );
		return;
	case TEXTMSGTYPE_SpeechTaunt:
		PlayRecievedSpeechTaunt( TextMsg->WhoIAm, TextMsg->Text[ 0 ] );
		return;
	default:
		DebugPrintf("EvaluateMessage: Invalid MSG_TEXTMSG of type: %d\n",TextMsg->TextMsgType);
	}
}

/* MSG_SETTIME */
[[gnu::always_inline]] static inline void EvaluateSetTimeMsg( BYTE * MsgPnt )
{
	SETTIMEMSG	*SetTimeMsg;

	SetTimeMsg = (SETTIMEMSG *)MsgPnt;
	Countdown.take_host_time( SetTimeMsg->TimeInfo.Time );
}

/* MSG_REQTIME */
[[gnu::always_inline]] static inline void EvaluateReqTimeMsg( void )
{
	if( IsHost ) SetTime( Countdown.time_left() );
}

/* MSG_BIKENUM */
[[gnu::always_inline]] static inline void EvaluateBikeNumMsg( BYTE * MsgPnt )
{
	BIKENUMMSG						*BikeNumMsg;

	BikeNumMsg = (BIKENUMMSG *)MsgPnt;
	Ships[BikeNumMsg->WhoIAm].BikeNum = (int16_t) BikeNumMsg->BikeNum;
}

/* MSG_SECBULLPOSDIR -- false: EvaluateMessage returns */
[[gnu::always_inline]] static inline bool EvaluatePreGameSecBullPosDir( BYTE *& MsgPnt )
{
	SECBULLPOSDIRMSG				* SecBullPosDirMsg;

	SecBullPosDirMsg = (SECBULLPOSDIRMSG *)MsgPnt;

	if( SecondaryWeaponAttribs[ SecBullPosDirMsg->SecBullPosDir.Weapon ].SecType == SEC_MINE )
	{
		if( NumMissedMines != MAXMISSEDMINES )
		{
			DebugPrintf( "MissedInitMine() %d\n", NumMissedMines );

			MissedInitMines[ NumMissedInitMines ].OwnerType	= SecBullPosDirMsg->SecBullPosDir.OwnerType;
			MissedInitMines[ NumMissedInitMines ].Owner		= SecBullPosDirMsg->SecBullPosDir.Owner;
			MissedInitMines[ NumMissedInitMines ].BulletID		= SecBullPosDirMsg->SecBullPosDir.BulletID;
			MissedInitMines[ NumMissedInitMines ].Group			= SecBullPosDirMsg->SecBullPosDir.Group;
			MissedInitMines[ NumMissedInitMines ].Pos			= SecBullPosDirMsg->SecBullPosDir.Pos;
			MissedInitMines[ NumMissedInitMines ].Offset		= SecBullPosDirMsg->SecBullPosDir.Offset;
			MissedInitMines[ NumMissedInitMines ].Dir				= SecBullPosDirMsg->SecBullPosDir.Dir;
			MissedInitMines[ NumMissedInitMines ].UpVector	= SecBullPosDirMsg->SecBullPosDir.UpVector;
			MissedInitMines[ NumMissedInitMines ].DropDir		= SecBullPosDirMsg->SecBullPosDir.DropDir;
			MissedInitMines[ NumMissedInitMines ].Weapon		= SecBullPosDirMsg->SecBullPosDir.Weapon;
			MissedMines[ NumMissedMines ].Type = MM_TYPE_INIT;
			MissedMines[ NumMissedMines ].Struct = &MissedInitMines[ NumMissedInitMines ];
			NumMissedInitMines++;
			NumMissedMines++;
		}
		else
		{
			DebugPrintf( "Overflowed mine que ( INIT )\n" );
		}
	}
	return false;
	return true;
}

/* MSG_DROPPICKUP -- false: EvaluateMessage returns */
[[gnu::always_inline]] static inline bool EvaluatePreGameDropPickup( BYTE *& MsgPnt )
{
	DROPPICKUPMSG					* DropPickupMsg;

	DropPickupMsg = (DROPPICKUPMSG *)MsgPnt;

	if( NumMissedPickups != MAXMISSEDPICKUPS )
	{
		MissedInitPickups[ NumMissedInitPickups ].Pos				= DropPickupMsg->PickupInfo.Pos;
		MissedInitPickups[ NumMissedInitPickups ].Group			= DropPickupMsg->PickupInfo.Group;
		MissedInitPickups[ NumMissedInitPickups ].Dir				= DropPickupMsg->PickupInfo.Dir;
		MissedInitPickups[ NumMissedInitPickups ].Speed			= DropPickupMsg->PickupInfo.Speed;
		MissedInitPickups[ NumMissedInitPickups ].Type				= DropPickupMsg->PickupInfo.Type;
		MissedInitPickups[ NumMissedInitPickups ].Owner			= DropPickupMsg->WhoIAm;
		MissedInitPickups[ NumMissedInitPickups ].ID					= DropPickupMsg->PickupInfo.IDCount;
		MissedInitPickups[ NumMissedInitPickups ].RegenSlot		= DropPickupMsg->PickupInfo.RegenSlot;
		MissedInitPickups[ NumMissedInitPickups ].Sparkle			= DropPickupMsg->PickupInfo.Sparkle;
		MissedInitPickups[ NumMissedInitPickups ].LifeCount		= DropPickupMsg->PickupInfo.LifeCount;
		MissedInitPickups[ NumMissedInitPickups ].TriggerMod		= DropPickupMsg->PickupInfo.TriggerMod;
		MissedPickups[ NumMissedPickups ].Type		= MPU_TYPE_INIT;
		MissedPickups[ NumMissedPickups ].Struct	= &MissedInitPickups[ NumMissedInitPickups ];
#if DEBUG_PICKUPS
		DebugPrintf( "Added Init '%s' to Que\n", PickupMessage( DropPickupMsg->PickupInfo.Type ) );
#endif
		NumMissedInitPickups++;
		NumMissedPickups++;
	}
	else
	{
#if DEBUG_PICKUPS
		DebugPrintf( "Overflowed pickup que ( INIT )\n" );
#endif
	}
	return false;
	return true;
}

/* MSG_VERYSHORTDROPPICKUP -- false: EvaluateMessage returns */
[[gnu::always_inline]] static inline bool EvaluatePreGameVeryShortDropPickup( BYTE *& MsgPnt )
{
	VERYSHORTDROPPICKUPMSG *VeryShortDropPickupMsg;

	VeryShortDropPickupMsg = (VERYSHORTDROPPICKUPMSG *)MsgPnt;

	if( NumMissedPickups != MAXMISSEDPICKUPS )
	{
		MissedInitPickups[ NumMissedInitPickups ].Pos.x			= (float)VeryShortDropPickupMsg->PickupInfo.Pos.x;
		MissedInitPickups[ NumMissedInitPickups ].Pos.y			= (float)VeryShortDropPickupMsg->PickupInfo.Pos.y;
		MissedInitPickups[ NumMissedInitPickups ].Pos.z			= (float)VeryShortDropPickupMsg->PickupInfo.Pos.z;
		MissedInitPickups[ NumMissedInitPickups ].Dir.x				= VeryShortDropPickupMsg->PickupInfo.Dir.x * ONEOVER32767;
		MissedInitPickups[ NumMissedInitPickups ].Dir.y				= VeryShortDropPickupMsg->PickupInfo.Dir.y * ONEOVER32767;
		MissedInitPickups[ NumMissedInitPickups ].Dir.z				= VeryShortDropPickupMsg->PickupInfo.Dir.z * ONEOVER32767;
		MissedInitPickups[ NumMissedInitPickups ].Group			= VeryShortDropPickupMsg->PickupInfo.Group;
		MissedInitPickups[ NumMissedInitPickups ].Speed			= VeryShortDropPickupMsg->PickupInfo.Speed;
		MissedInitPickups[ NumMissedInitPickups ].Type				= VeryShortDropPickupMsg->PickupInfo.Type;
		MissedInitPickups[ NumMissedInitPickups ].Owner			= VeryShortDropPickupMsg->WhoIAm;
		MissedInitPickups[ NumMissedInitPickups ].ID					= VeryShortDropPickupMsg->PickupInfo.IDCount;
		MissedInitPickups[ NumMissedInitPickups ].RegenSlot		= VeryShortDropPickupMsg->PickupInfo.RegenSlot;
		MissedInitPickups[ NumMissedInitPickups ].Sparkle			= VeryShortDropPickupMsg->PickupInfo.Sparkle;
		MissedInitPickups[ NumMissedInitPickups ].LifeCount		= VeryShortDropPickupMsg->PickupInfo.LifeCount;
		MissedInitPickups[ NumMissedInitPickups ].TriggerMod		= VeryShortDropPickupMsg->PickupInfo.TriggerMod;
		MissedPickups[ NumMissedPickups ].Type		= MPU_TYPE_INIT;
		MissedPickups[ NumMissedPickups ].Struct	= &MissedInitPickups[ NumMissedInitPickups ];
#if DEBUG_PICKUPS
		DebugPrintf( "Added Init '%s' to Que\n", PickupMessage( VeryShortDropPickupMsg->PickupInfo.Type ) );
#endif
		NumMissedInitPickups++;
		NumMissedPickups++;
	}
	else
	{
#if DEBUG_PICKUPS
		DebugPrintf( "Overflowed pickup que ( INIT )\n" );
#endif
	}
	return false;
	return true;
}

/* MSG_KILLPICKUP -- false: EvaluateMessage returns */
[[gnu::always_inline]] static inline bool EvaluatePreGameKillPickup( BYTE *& MsgPnt )
{
	KILLPICKUPMSG						* KillPickupMsg;

	KillPickupMsg = (KILLPICKUPMSG *)MsgPnt;
	if( NumMissedPickups != MAXMISSEDPICKUPS )
	{
		MissedKillPickups[ NumMissedKillPickups ].Owner = KillPickupMsg->KillPickupInfo.Owner;
		MissedKillPickups[ NumMissedKillPickups ].ID		= KillPickupMsg->KillPickupInfo.IDCount;
		MissedKillPickups[ NumMissedKillPickups ].Style	= KillPickupMsg->KillPickupInfo.Style;
		MissedPickups[ NumMissedPickups ].Type			= MPU_TYPE_KILL;
		MissedPickups[ NumMissedPickups ].Struct		= &MissedKillPickups[ NumMissedKillPickups ];
#if DEBUG_PICKUPS
		DebugPrintf( "Added Kill pickup of Owner '%s', ID %d, to que\n",
					KillPickupMsg->KillPickupInfo.Owner < MAX_PLAYERS ? &Names[ KillPickupMsg->KillPickupInfo.Owner ][ 0 ] : "nobody",
					KillPickupMsg->KillPickupInfo.IDCount );
#endif
		NumMissedKillPickups++;
		NumMissedPickups++;
	}
	else
	{
#if DEBUG_PICKUPS
		DebugPrintf( "Overflowed pickup que ( KILL )\n" );
#endif
	}
	return false;
	return true;
}

/* A ship update's SHIP_IsHost is the sender's own claim. Anywhere but from
 * the host's connection (the transport's host, host_network_player; on the
 * host itself nobody else) it is cleared before any handler reads it: the
 * update handlers take the game's overall status from it, and every update
 * stores the flags in Ships[sender].Object.Flags, where host migration
 * (network_event_new_host) looks for the old host's ship. A real host's
 * updates come from its connection, so they keep the bit. */
static void ClearForeignHostClaim( const network_player_t * from, BYTE * MsgPnt )
{
	u_int32_t * flags = nullptr;
	switch( *MsgPnt )
	{
	case MSG_UPDATE:						flags = &( (UPDATEMSG *) MsgPnt )->ShortGlobalShip.Flags; break;
	case MSG_FUPDATE:						flags = &( (FUPDATEMSG *) MsgPnt )->ShortGlobalShip.Flags; break;
	case MSG_VERYSHORTUPDATE:				flags = &( (VERYSHORTUPDATEMSG *) MsgPnt )->ShortGlobalShip.Flags; break;
	case MSG_VERYSHORTFUPDATE:				flags = &( (VERYSHORTFUPDATEMSG *) MsgPnt )->ShortGlobalShip.Flags; break;
	case MSG_GROUPONLY_VERYSHORTFUPDATE:	flags = &( (GROUPONLY_VERYSHORTFUPDATEMSG *) MsgPnt )->ShortGlobalShip.Flags; break;
	default: return;
	}
	if( ( *flags & SHIP_IsHost ) && ( IsHost || from == nullptr || from != host_network_player ) )
	{
		DebugPrintf( "EvaluateMessage: from %s (%s:%d) %s claims to be the host; claim ignored\n",
			from ? from->name : "?", from ? from->ip : "?", from ? from->port : 0, msg_to_str( *MsgPnt ) );
		*flags &= ~(u_int32_t) SHIP_IsHost;
	}
}

/* The ship slot that sent a message. Every message carries it in byte 1
 * except MSG_INIT, whose byte 1 is PlayerReady[0]: the host's slot is its
 * WhoIAm field (offset 24). */
static int msg_sender( const BYTE * MsgPnt )
{
	if( *MsgPnt == MSG_INIT )
		return MsgPnt[ offsetof( INITMSG, WhoIAm ) ];
	return MsgPnt[1];
}

/* the transport still lists this player (a slot's binding can outlive a
 * player who dropped without our noticing yet) */
static bool player_is_connected( const network_player_t * player )
{
	for( const network_player_t * p = network_players.first; p; p = p->next )
		if( p == player )
			return true;
	return false;
}

/* The list messages carry a count of entries in a fixed array; a count
 * beyond the array would make the handlers read past the message. */
static int list_count_limit( const BYTE * MsgPnt, int * count )
{
	switch( *MsgPnt )
	{
	case MSG_SHORTPICKUP:		*count = ( (const SHORTPICKUPMSG *) MsgPnt )->HowManyPickups;		return MAXGENPICKUPCOUNT;
	case MSG_SHORTREGENSLOT:	*count = ( (const SHORTREGENSLOTMSG *) MsgPnt )->HowManyRegenSlots;	return MAXGENREGENSLOTCOUNT;
	case MSG_SHORTTRIGGER:		*count = ( (const SHORTTRIGGERMSG *) MsgPnt )->HowManyTriggers;		return MAXGENTRIGGERCOUNT;
	case MSG_SHORTTRIGVAR:		*count = ( (const SHORTTRIGVARMSG *) MsgPnt )->HowManyTrigVars;		return MAXGENTRIGVARCOUNT;
	case MSG_SHORTMINE:			*count = ( (const SHORTMINEMSG *) MsgPnt )->HowManyMines;			return MAXGENMINECOUNT;
	}
	*count = 0;
	return -1;
}

/* The limits MsgCheckFields checks a message body against, from the running
 * game. With no level loaded, or one still loading (its triggers come after
 * the mesh), a group is only checked against the per-group tables' size
 * (MAXGROUPS), a trigger mod or regen slot only for sign; the pickups and
 * mines that arrive then are queued and checked against the level when the
 * queue is replayed (RegenerateQuedPickups, RegenerateQuedMines, and
 * PickupPool::init_one for the regen slot). */
static MsgCheckLimits MsgCheckLimitsNow( network_player_t * from, int sender )
{
	MsgCheckLimits l = {};
	bool loading = MyGameStatus >= STATUS_InitView_0 && MyGameStatus <= STATUS_InitView_9;
	bool level = Mloadheader.state && !loading;
	bool me = WhoIAm < MAX_PLAYERS;

	l.sender = sender;
	l.from_host = host_network_player != nullptr && host_network_player == from;
	l.groups = level ? Mloadheader.num_groups : MAXGROUPS;
	l.regen_points = level ? NumRegenPoints : -1;
	l.trig_mods = level ? NumOfTrigMods : INDEX_NONE;
	l.triggers = level ? NumOfTriggers : -1;
	l.trig_vars = level ? NumOfTrigVars : -1;
	l.goals = Goals.count();
	l.pickup_sections_left = me ? Ships[WhoIAm].Pickups : 0;
	l.regen_sections_left = me ? Ships[WhoIAm].RegenSlots : 0;
	l.mine_sections_left = me ? Ships[WhoIAm].Mines : 0;
	l.trigger_sections_left = me ? Ships[WhoIAm].Triggers : 0;
	l.trigvar_sections_left = me ? Ships[WhoIAm].TrigVars : 0;
	l.pickup_types = PICKUP_Flag4 + 1;
	l.pickup_n64_first = PICKUP_StablizerCrystal;
	l.pickup_n64_last = PICKUP_BlackHoleGunPart4;
	static_assert( PICKUP_BlackHoleGunPart4 < MAXPICKUPTYPES, "pickup tables cover the N64 types" );
	l.bgobjects = MAXBGOBJECTS;
	l.primary_weapons = TOTALPRIMARYWEAPONS;
	l.secondary_weapons = TOTALSECONDARYWEAPONS;
	l.power_levels = MAXPOWERLEVELS;
	l.enemies = MAXENEMIES;
	l.owner_ship = OWNER_SHIP;
	l.owner_kinds = OWNER_MINE + 1;
	l.player_primaries = MAXPRIMARYWEAPONS;
	l.primary_fire_alt1 = NME_LIGHTNING;
	l.primary_fire_alt2 = NME_POWERLASER;
	l.player_secondaries = MAXSECONDARYWEAPONS;
	l.secondary_fire_first = ENEMYSPIRALMISSILE;
	l.secondary_fire_last = ENEMYFIREBALL;
	l.first_mine = PURGEMINE;
	l.last_mine = SPIDERMINE;
	l.pine_missile = PINEMISSILE;
	l.titan_shrapnel = TITANSTARSHRAPNEL;
	return l;
}

/* MSG_SHIPHEALTH: flash and store the sender's hull/shield; it runs after EvaluateMessageRejected like every other message. True: the message is done */
[[gnu::always_inline]] static inline bool EvaluateShipHealthMsg( BYTE *& MsgPnt )
{
	SHIPHEALTHMSG *ShipHealthMsg;

	switch (*MsgPnt)
	{
	case MSG_SHIPHEALTH:
		DebugPrintf("received msg_shiphealth\n");
		ShipHealthMsg = (SHIPHEALTHMSG *)MsgPnt;
		if( ShipHealthMsg->WhoIAm != WhoIAm)
		{
			if(ShipHealthMsg->Hull < PlayerHealths[ShipHealthMsg->WhoIAm].Hull ||
				ShipHealthMsg->Shield < PlayerHealths[ShipHealthMsg->WhoIAm].Shield )
			{
				ShipHealthColour[ShipHealthMsg->WhoIAm] = RED;
				ShipHealthColourInterval[ShipHealthMsg->WhoIAm] = 30.0F;
			}
			else if(ShipHealthMsg->Hull > PlayerHealths[ShipHealthMsg->WhoIAm].Hull ||
				ShipHealthMsg->Shield > PlayerHealths[ShipHealthMsg->WhoIAm].Shield )
			{
				ShipHealthColour[ShipHealthMsg->WhoIAm] = GREEN;
				ShipHealthColourInterval[ShipHealthMsg->WhoIAm] = 30.0F;
			}

			PlayerHealths[ShipHealthMsg->WhoIAm].Hull = ShipHealthMsg->Hull;
			PlayerHealths[ShipHealthMsg->WhoIAm].Shield = ShipHealthMsg->Shield;
		}
		return true;
	}
	return false;
}

/* validate an incoming message: known type, right size, a valid active sender id that is not me, and host-only messages from the host. True: drop it */
[[gnu::always_inline]] static inline bool EvaluateMessageRejected( network_player_t *& from, DWORD & len, BYTE *& MsgPnt )
{
	if( ! msg_is_valid( *MsgPnt ) )
	{
		DebugPrintf("EvaluateMessage: from %s (%s:%d) dropping for unknown type: %d\n",
			from->name, from->ip, from->port, *MsgPnt );
		return true;
	}

	// check the size of the packet is proper for message type

	if( (DWORD) RealPacketSize[*MsgPnt] != len )
	{
		DebugPrintf("EvaluateMessage: from %s (%s:%d) dropping %s (%d) for invalid size of %d expected %d\n",
			from->name, from->ip, from->port, msg_to_str(*MsgPnt), *MsgPnt, len, RealPacketSize[*MsgPnt]);
		return true;
	}

	// check player id is valid

	{
		int id = msg_sender( MsgPnt );

		// make sure player id in valid range

		if ( *MsgPnt != MSG_HEREIAM && ( id < 0 || id >= MAX_PLAYERS ))
		{
			DebugPrintf("EvaluateMessage: from %s (%s:%d) dropping %s (%d) for player id being out of range: %d\n",
				from->name, from->ip, from->port, msg_to_str(*MsgPnt), *MsgPnt, id );
			return true;
		}

		// make sure packet doens't appear to come from my self

		if ( id == WhoIAm ) // next check would also catch this since GameStatus[] isn't maintained for your self..
		{
			DebugPrintf("EvaluateMessage: from %s (%s:%d) dropping %s (%d) for using my player id: %d\n",
				from->name, from->ip, from->port, msg_to_str(*MsgPnt), *MsgPnt, id );
			return true;
		}

		// make sure player id is a valid player

		if (
			*MsgPnt != MSG_HEREIAM && // player id not valid yet
			*MsgPnt != MSG_INIT && *MsgPnt != MSG_STATUS && *MsgPnt != MSG_LONGSTATUS && // will add to following structures
			(GameStatus[id] == STATUS_Left || GameStatus[id] == STATUS_LeftCrashed || GameStatus[id] == STATUS_Null)
			){
			DebugPrintf("EvaluateMessage: from %s (%s:%d) dropping %s (%d) for using inactive player id: %d\n",
				from->name, from->ip, from->port, msg_to_str(*MsgPnt), *MsgPnt, id );
			return true;
		}

		// a slot speaks through one connection: the one it is bound to
		// (a binding left by a player who is no longer connected moves on)

		if( *MsgPnt != MSG_HEREIAM && Ships[id].network_player != nullptr && Ships[id].network_player != from )
		{
			if( player_is_connected( Ships[id].network_player ) )
			{
				DebugPrintf("EvaluateMessage: from %s (%s:%d) dropping %s (%d) for player id %d, which belongs to another connection\n",
					from->name, from->ip, from->port, msg_to_str(*MsgPnt), *MsgPnt, id );
				return true;
			}
			Ships[id].network_player = from;
		}
	}

	// list messages: the count must fit the list

	{
		int count;
		int limit = list_count_limit( MsgPnt, &count );
		if( limit >= 0 && count > limit )
		{
			DebugPrintf("EvaluateMessage: from %s (%s:%d) dropping %s (%d) with %d entries, at most %d fit\n",
				from->name, from->ip, from->port, msg_to_str(*MsgPnt), *MsgPnt, count, limit );
			return true;
		}
	}

	// every other field the handlers use as an index, count or divisor
	{
		const char * field = MsgCheckFields( MsgPnt, MsgCheckLimitsNow( from, msg_sender( MsgPnt ) ) );
		if( field )
		{
			DebugPrintf("EvaluateMessage: from %s (%s:%d) dropping %s (%d): %s out of range\n",
				from->name, from->ip, from->port, msg_to_str(*MsgPnt), *MsgPnt, field );
			return true;
		}
	}

	// a level name is read as a string
	if( *MsgPnt == MSG_LONGSTATUS )
		( (LONGSTATUSMSG *) MsgPnt )->LevelName[ sizeof( ( (LONGSTATUSMSG *) MsgPnt )->LevelName ) - 1 ] = 0;

	// messages that only the host should send to you

	switch (*MsgPnt)
	{
	case MSG_NETSETTINGS:
	case MSG_TEAMGOALS:
	case MSG_YOUQUIT:
	case MSG_INIT:
	case MSG_SETTIME:
	case MSG_SHORTPICKUP:
	case MSG_SHORTMINE:
	case MSG_SHORTTRIGVAR:
	case MSG_SHORTTRIGGER:
	case MSG_SHORTREGENSLOT:
	case MSG_LONGSTATUS:
	case MSG_SCORESNAPSHOT:

		// (no host known yet: nobody may send them)
		if(IsHost || host_network_player == nullptr || host_network_player != from)
		{
			DebugPrintf("EvaluateMessage: from %s (%s:%d) dropping %s (%d) because only the host ",
				from->name, from->ip, from->port, msg_to_str(*MsgPnt), *MsgPnt);
			if(IsHost)
			{
				DebugPrintf_("(ME)");
			}
			else if(host_network_player == nullptr)
			{
				DebugPrintf_("(not known yet)");
			}
			else
			{
				DebugPrintf_("%s (%s:%d)",
					host_network_player->name, host_network_player->ip, host_network_player->port );
			}
			DebugPrintf_(" is allowed to send this.\n");
			return true;
		}

	default:
		break;
	}

	// MSG_INIT answers this machine's MSG_HEREIAM and sets its slot (WhoIAm,
	// any byte) and the game's settings: it is only taken while waiting for
	// a player number, never in a game

	if( *MsgPnt == MSG_INIT && MyGameStatus != STATUS_GetPlayerNum )
	{
		DebugPrintf("EvaluateMessage: from %s (%s:%d) dropping %s (%d): not waiting for a player number\n",
			from->name, from->ip, from->port, msg_to_str(*MsgPnt), *MsgPnt );
		return true;
	}

	// messages that only the host should receive

	switch (*MsgPnt)
	{
	case MSG_REQTIME:
	case MSG_HEREIAM:
		if( ! IsHost )
		{
			DebugPrintf("EvaluateMessage: from %s (%s:%d) dropping %s (%d) because I am not the host...\n",
				from->name, from->ip, from->port, msg_to_str(*MsgPnt), *MsgPnt );
			return true;
		}
	default:
		break;
	}
	return false;
}

void EvaluateMessage( network_player_t * from, DWORD len , BYTE * MsgPnt )
{
	// Work on an aligned copy, and only of what fits a message: the
	// handlers read multi-byte fields through record pointers.
	// every message has at least its code and its sender's slot
	if( len < 2 || len > sizeof( EvalBuff ) )
	{
		DebugPrintf("EvaluateMessage: from %s (%s:%d) dropping a message of %u bytes\n",
			from->name, from->ip, from->port, (unsigned) len );
		return;
	}
	memcpy( EvalBuff, MsgPnt, len );
	MsgPnt = EvalBuff;

	// check if it's a valid packet: type, exact size, sender, list counts

	if( EvaluateMessageRejected( from, len, MsgPnt ) )
		return;

	ClearForeignHostClaim( from, MsgPnt );

	if( EvaluateShipHealthMsg( MsgPnt ) )
		return;

	// set flag sfx volume
	FlagVolume = FlagSfxSlider.value / ( FlagSfxSlider.max / GLOBAL_MAX_SFX );

	if( msg_sender( MsgPnt ) < MAX_PLAYERS )
	{
		timer_run( &LastPacketTime[ msg_sender( MsgPnt ) ] );

		if ( DebugViews.Debug )
		{
			PacketGot[*MsgPnt]++;
			PacketSize[*MsgPnt]+=len;
		}

	}

	if( MyGameStatus == STATUS_GetPlayerNum )
		if ( *MsgPnt != MSG_INIT )
			return;

	if  ( ( ( ( MyGameStatus >= STATUS_InitView_0 ) && ( MyGameStatus <= STATUS_InitView_9 ) ) ||
		( MyGameStatus == STATUS_Joining ) ||
		( MyGameStatus == STATUS_PreStartingMultiplayerSynch ) ||
		( MyGameStatus == STATUS_WaitingToStartMultiPlayerClient ) ||
		( MyGameStatus == STATUS_WaitingToStartTeamGame ) ) )
	{
		switch (*MsgPnt)
		{
		case MSG_SECBULLPOSDIR:
			if( !EvaluatePreGameSecBullPosDir( MsgPnt ) )
				return;
			break;

		case MSG_DROPPICKUP:
			if( !EvaluatePreGameDropPickup( MsgPnt ) )
				return;
			break;

		case MSG_VERYSHORTDROPPICKUP:
			if( !EvaluatePreGameVeryShortDropPickup( MsgPnt ) )
				return;
			break;

		case MSG_KILLPICKUP:
			if( !EvaluatePreGameKillPickup( MsgPnt ) )
				return;
			break;

		case MSG_SHORTREGENSLOT:
		case MSG_SHORTTRIGGER:
		case MSG_SHORTTRIGVAR:
		case MSG_SHORTMINE:
		case MSG_SHORTPICKUP:
		case MSG_YOUQUIT:
		case MSG_BIKENUM:
		case MSG_STATUS:
		case MSG_LONGSTATUS:
		case MSG_TEAMGOALS:
			break;

		default:
			return;
		}
	}
	else
	{
		// Some messages should be ignored when im not in normal multiplayer mode
		if( MyGameStatus != STATUS_Normal )
		{
			switch (*MsgPnt)
			{
			case MSG_SECBULLPOSDIR:
			case MSG_DROPPICKUP:
			case MSG_VERYSHORTDROPPICKUP:
			case MSG_KILLPICKUP:
			case MSG_VERYSHORTFUPDATE:
			case MSG_GROUPONLY_VERYSHORTFUPDATE:
			case MSG_FUPDATE:
			case MSG_SHIPHEALTH:
			case MSG_TEAMGOALS:
				return;

			default:
				break;
			}
		}
	}

	if (MyGameStatus == STATUS_StartingMultiplayer)
	{
		switch (*MsgPnt)
		{
		case MSG_VERYSHORTUPDATE:
		case MSG_UPDATE:
		case MSG_INIT:
		case MSG_STATUS:
		case MSG_LONGSTATUS:
		case MSG_HEREIAM:
		case MSG_TEXTMSG:
		case MSG_YOUQUIT:
		case MSG_BIKENUM:
			break;
		default:
			return;
		}
	}
	switch( *MsgPnt )
	{

	case MSG_YOUQUIT:
		EvaluateYouQuitMsg( MsgPnt );
		return;

	case MSG_VERYSHORTFUPDATE:
		EvaluateVeryShortFUpdateMsg( MsgPnt );
		return;

	case MSG_GROUPONLY_VERYSHORTFUPDATE:
		EvaluateGroupOnlyVeryShortFUpdateMsg( MsgPnt );
		return;

	case MSG_VERYSHORTUPDATE:
		EvaluateVeryShortUpdateMsg( from, MsgPnt );
		return;

	case MSG_UPDATE:
		EvaluateUpdateMsg( from, MsgPnt );
		return;

	case MSG_FUPDATE:
		EvaluateFUpdateMsg( MsgPnt );
		return;

	case MSG_HEREIAM:
		EvaluateHereIAmMsg( from, MsgPnt );
		return;

	case MSG_INIT:
		EvaluateInitMsg( from, MsgPnt );
		return;

	case MSG_DROPPICKUP:
		EvaluateDropPickupMsg( MsgPnt );
		return;

	case MSG_VERYSHORTDROPPICKUP:
		EvaluateVeryShortDropPickupMsg( MsgPnt );
		return;

	case MSG_KILLPICKUP:
		EvaluateKillPickupMsg( MsgPnt );
		return;

	case MSG_TEAMGOALS:
		EvaluateTeamGoalsMsg( MsgPnt );
		return;

	case MSG_SCORESNAPSHOT:
		EvaluateScoreSnapshotMsg( MsgPnt );
		return;

	case MSG_SHOCKWAVE:
		EvaluateShockwaveMsg( MsgPnt );
		return;

	case MSG_BGOUPDATE:
		EvaluateBGOUpdateMsg( MsgPnt );
		return;

	case MSG_PRIMBULLPOSDIR:
		EvaluatePrimBullPosDirMsg( MsgPnt );
		return;

	case MSG_SECBULLPOSDIR:
		EvaluateSecBullPosDirMsg( MsgPnt );
		return;

	case MSG_TITANBITS:
		EvaluateTitanBitsMsg( MsgPnt );
		return;
	case MSG_SHIPHIT:
		EvaluateShipHitMsg( MsgPnt );
		return;
	case MSG_SHORTSHIPHIT:
		EvaluateShortShipHitMsg( MsgPnt );
		return;
	case MSG_SHIPDIED:
		EvaluateShipDiedMsg( MsgPnt );
		return;
	case MSG_STATUS:
		EvaluateStatusMsg( from, MsgPnt );
		return;

	case MSG_NETSETTINGS:
		EvaluateNetSettingsMsg( MsgPnt );
		return;

	case MSG_LONGSTATUS:
		EvaluateLongStatusMsg( from, MsgPnt );
		return;

	case MSG_SHORTPICKUP:
		EvaluateShortPickupMsg( MsgPnt );
		return;

	case MSG_SHORTREGENSLOT:
		EvaluateShortRegenSlotMsg( MsgPnt );
		return;

	case MSG_SHORTTRIGGER:
		EvaluateShortTriggerMsg( MsgPnt );
		return;

	case MSG_SHORTTRIGVAR:
		EvaluateShortTrigVarMsg( MsgPnt );
		return;

	case MSG_SHORTMINE:
		EvaluateShortMineMsg( MsgPnt );
		return;

	case MSG_TEXTMSG:
		EvaluateTextMsg( from, MsgPnt );
		return;

	case MSG_SETTIME:
		EvaluateSetTimeMsg( MsgPnt );
		return;

	case MSG_REQTIME:
		EvaluateReqTimeMsg();
		return;

	case MSG_BIKENUM:
		EvaluateBikeNumMsg( MsgPnt );
		return;
	}

	DebugPrintf("Evaluate Message: from %s (%s:%d) unhandled message of type: %s (%d)\n",
			from->name, from->ip, from->port,
			msg_to_str(*MsgPnt), *MsgPnt);
}

/* MSG_INIT -- false: SendGameMessage returns */
[[gnu::always_inline]] static inline bool SendInitMsg( BYTE & msg, network_player_t *& to, BYTE & ShipNum, BYTE & mask, DWORD & nBytes, int & flags, int & i )
{
	INITMSG *InitMsg;

	DebugPrintf("net_msg: MSG_INIT\n");

	// only host is allowed to send a MSG_INIT
	if( !IsHost )
		return false;

	// MSG_INIT only needs to be sent once
	if( ShipNum != UNASSIGNED_SHIP )
		return false;

	// MSG_INIT only needs to be sent once
	for( i = 0; i < MAX_PLAYERS; i++ )
		if( Ships[i].network_player == to ) // we have already assigned this user
		{
			// at this point enet reliability will assure that the last sent message
			// does reach there...  If it doesn't... Well then the player has some
			// really bad connection... and the connection will most likely shutdown...
			// none the less probably better not to let such a problem player in...
			DebugPrintf("Ignoring MSG_INIT request from player %s (%d) %s\n",
						Ships[i].network_player->name, i,
						"because I already replied to him...");
		return false;
	}

	// setup the basic message flags
	flags |= NETWORK_RELIABLE;
	nBytes = sizeof( INITMSG );
	InitMsg = (INITMSG *)&CommBuff[0];
	InitMsg->MsgCode	= msg;
	InitMsg->WhoIAm  = WhoIAm;

	//
	// Check player has right version to join the game
	//

	if( PXMPVINT != mask )
	{
		InitMsg->YouAre = MAX_PLAYERS+3; // bad version
		return true;
	}

	//
	//  Assign the player a slot (aka unique player number across all computers)
	//

	{
		int new_player_id = -1;

		//
		// check to see if max players reached
		//

		int player_count  = 1; // count myself
		for( i = 0; i < MAX_PLAYERS; i++ )
			if(	! (GameStatus[i] == STATUS_Left || GameStatus[i] == STATUS_LeftCrashed || GameStatus[i] == STATUS_Null) )
				player_count++;

		DebugPrintf("MSG_INIT: current player_count %d\n",player_count);

		if( player_count >= MaxPlayersSlider.value )
		{
			DebugPrintf("MSG_INIT: game is full... denying connection...\n");
			InitMsg->YouAre = MAX_PLAYERS+2;
			return true;
		}

		//
		// find a player slot for new player
		//

		// first look for null slots so we can preserve scores of players who left
		for( i = 0; i < MAX_PLAYERS; i++ )
			if(	i != WhoIAm ) // host slot is maintained in MyGameStatus not GameStatus[WhoIAm]
				if( GameStatus[i] == STATUS_Null )
				{
					new_player_id = i; // found an unused slot
			DebugPrintf("MSG_INIT: player assigned to unused slot\n");
			break;
		}

		// if we didn't find a never used slot then assign a slot from a player who left
		if( new_player_id == -1 )
			for( i = 0; i < MAX_PLAYERS; i++ )
				if(	i != WhoIAm ) // host slot is maintained in MyGameStatus not GameStatus[WhoIAm]
					if(	GameStatus[i] == STATUS_Left || GameStatus[i] == STATUS_LeftCrashed )
					{
						new_player_id = i; // found an old slot
			DebugPrintf("MSG_INIT: player assigned to reused slot\n");
			break;
		}

		DebugPrintf("MSG_INIT: new_player_id set to %d\n", new_player_id);

		/* The full-game check above leaves a free slot whenever it
		 * lets a join through; refuse rather than index slot -1 if
		 * that ever stops being true. */
		if( new_player_id == -1 )
		{
			InitMsg->YouAre = MAX_PLAYERS+2;
			return true;
		}

		InitMsg->YouAre = (BYTE) new_player_id;	// tell new player who he is

		//
		// setup the new player
		//

		InitShipStructure( new_player_id, true );							// zero out player and the old score
		GameStatus[new_player_id]			= STATUS_GetPlayerNum;			// player now goes into "get player number" stage
		TeamNumber[new_player_id]			= 0;							// starts off on team zero
		Ships[new_player_id].network_player	= to;							// save network pointer
		set_player_name( new_player_id, to->name );							// copy in their name

		//
		// the current game state is saved and propagated to the player over the next few frames
		// this is why you see the screen that says, "mines left, pickups left, etc..."
		//

		if(	MyGameStatus == STATUS_Normal ) // should this be here? maybe this info isn't ready unless in game already?
		{
			CopyPickups(	(u_int16_t) new_player_id );
			CopyRegenSlots( (u_int16_t) new_player_id );
			CopyTriggers(	(u_int16_t) new_player_id );
			CopyTrigVars(	(u_int16_t) new_player_id );
			CopyMines(		(u_int16_t) new_player_id );
		}
	}

	//
	//  If they got this far they are allowed into the game
	//  so tell them everything they need to know about game
	//

	InitMsg->OverallGameStatus		= MyGameStatus;					// games overall status is equal to host status
	InitMsg->Seed1					= CopyOfSeed1;
	InitMsg->Seed2					= CopyOfSeed2;
	InitMsg->ColPerspective			= (BYTE)ColPerspective;
	InitMsg->NetUpdateInterval		= NetUpdateInterval;
	InitMsg->RandomPickups			= RandomPickups;
	InitMsg->NumPrimaryPickups		= (BYTE)NumPrimaryPickups;
	InitMsg->MaxKills				= (BYTE)MaxKills;
	InitMsg->GoalScore				= GoalScore;
	InitMsg->BountyBonusInterval		= BountyBonusInterval;
	InitMsg->RandomStartPosModify	= RandomStartPosModify;
	InitMsg->TeamGame				= TeamGame;
	InitMsg->CTF						= CTF;
	InitMsg->CaptureTheFlag			= CaptureTheFlag;
	InitMsg->BountyHunt				= BountyHunt;
	InitMsg->ResetKillsPerLevel		= ResetKillsPerLevel;
	InitMsg->UseShortPackets			= UseShortPackets;
	InitMsg->CTF_Type				= CTFSlider.value;
	InitMsg->TimeLimit				= TimeLimit.value;

	PackPickupInfo( InitMsg->PickupFlags );												// currently enabled pickups

	Stats.pack_for_joiner( InitMsg->KillStats, InitMsg->KillCounter, InitMsg->BonusStats );		// other players kill stats, kill counts and bonus stats
	memmove( InitMsg->PlayerReady,	PlayerReady,	sizeof(InitMsg->PlayerReady));		// other players ready status//memcpy
	memmove( InitMsg->GameStatus,		GameStatus,		sizeof(InitMsg->GameStatus));		// other players game status//memcpy
	memmove( InitMsg->TeamNumber,		TeamNumber,		sizeof(InitMsg->TeamNumber));		// what team everyone is on//memcpy

	copy_field( InitMsg->LevelName, sizeof( InitMsg->LevelName ), ShortLevelNames[NewLevelNum] );						// level we are on

	return true;
}

/* MSG_STATUS */
[[gnu::always_inline]] static inline void SendStatusMsg( BYTE & msg, DWORD & nBytes, int & flags )
{
	STATUSMSG *StatusMsg;

	DebugPrintf("net_msg: MSG_STATUS\n");

	StatusMsg							= (STATUSMSG *)&CommBuff[0];
	StatusMsg->MsgCode					= msg;
	StatusMsg->WhoIAm					= WhoIAm;
	StatusMsg->IsHost					= IsHost;
	StatusMsg->Status					= MyGameStatus;
	StatusMsg->TeamNumber				= TeamNumber[WhoIAm];
	StatusMsg->IAmReady					= PlayerReady[WhoIAm];
	StatusMsg->Pickups					= Ships[WhoIAm].Pickups;
	StatusMsg->RegenSlots				= Ships[WhoIAm].RegenSlots;
	StatusMsg->Mines						= Ships[WhoIAm].Mines;
	StatusMsg->Triggers					= Ships[WhoIAm].Triggers;
	StatusMsg->TrigVars					= Ships[WhoIAm].TrigVars;
	nBytes = sizeof( STATUSMSG );
	flags |= NETWORK_RELIABLE;
}

/* MSG_LONGSTATUS */
[[gnu::always_inline]] static inline void SendLongStatusMsg( BYTE & msg, DWORD & nBytes, int & flags )
{
	LONGSTATUSMSG *LongStatusMsg;

	DebugPrintf("net_msg: MSG_LONGSTATUS\n");

	LongStatusMsg = (LONGSTATUSMSG *)&CommBuff[0];
	LongStatusMsg->MsgCode				= msg;
	LongStatusMsg->WhoIAm				= WhoIAm;
	LongStatusMsg->Status.MsgCode		= msg;
	LongStatusMsg->Status.IsHost			= IsHost;
	// telling everyone what I am currently doing....
	LongStatusMsg->Status.Status			= MyGameStatus;
	LongStatusMsg->Status.TeamNumber		= TeamNumber[WhoIAm];
	LongStatusMsg->Status.IAmReady		= PlayerReady[WhoIAm];
	LongStatusMsg->Status.Pickups		= Ships[WhoIAm].Pickups;
	LongStatusMsg->Status.RegenSlots		= Ships[WhoIAm].RegenSlots;
	LongStatusMsg->Status.Mines			= Ships[WhoIAm].Mines;
	LongStatusMsg->Status.Triggers		= Ships[WhoIAm].Triggers;
	LongStatusMsg->Status.TrigVars		= Ships[WhoIAm].TrigVars;
	copy_field( LongStatusMsg->LevelName, sizeof( LongStatusMsg->LevelName ), ShortLevelNames[NewLevelNum] );
	{ // send update if level change
		static int16_t MyNewLevelNum = 0;
		if(MyNewLevelNum != NewLevelNum)
			reset_tracker();
		MyNewLevelNum = NewLevelNum;
	}
	LongStatusMsg->RandomStartPosModify = RandomStartPosModify;
	nBytes = sizeof( LONGSTATUSMSG );
	flags |= NETWORK_RELIABLE;
}

/* MSG_TEXTMSG */
[[gnu::always_inline]] static inline void SendTextMsg( BYTE & msg, BYTE & Type, DWORD & nBytes, int & flags, int & MessageColour )
{
	TEXTMSG *TextMsg;

	DebugPrintf("net_msg: MSG_TEXTMSG\n");

	TextMsg = (TEXTMSG *)&CommBuff[0];
	TextMsg->MsgCode	= msg;
	TextMsg->WhoIAm	= WhoIAm;

	switch( Type )
	{
	case TEXTMSGTYPE_Taunt1:
		copy_field( TextMsg->Text, sizeof( TextMsg->Text ), &MacroText1.text[0] );
		TextMsg->TextMsgType = Type;
		MessageColour = MsgColours.TauntMessageColour;
		break;
	case TEXTMSGTYPE_Taunt2:
		copy_field( TextMsg->Text, sizeof( TextMsg->Text ), &MacroText2.text[0] );
		TextMsg->TextMsgType = Type;
		MessageColour = MsgColours.TauntMessageColour;
		break;
	case TEXTMSGTYPE_Taunt3:
		copy_field( TextMsg->Text, sizeof( TextMsg->Text ), &MacroText3.text[0] );
		TextMsg->TextMsgType = Type;
		MessageColour = MsgColours.TauntMessageColour;
		break;
	case TEXTMSGTYPE_TitleMessage:
		copy_field( TextMsg->Text, sizeof( TextMsg->Text ), &MacroText4.text[0] );
		TextMsg->TextMsgType = Type;
		MessageColour = MsgColours.SystemMessageColour;
		break;
	case TEXTMSGTYPE_JoiningTeamGame:
		TextMsg->TextMsgType = Type;
		MessageColour = MsgColours.SystemMessageColour;
		break;
	case TEXTMSGTYPE_EnteredWatchMode:
		TextMsg->TextMsgType = Type;
		MessageColour = MsgColours.SystemMessageColour;
		break;
	case TEXTMSGTYPE_ExitedWatchMode:
		TextMsg->TextMsgType = Type;
		MessageColour = MsgColours.SystemMessageColour;
		break;
	case TEXTMSGTYPE_QuickTaunt:
		copy_field( TextMsg->Text, sizeof( TextMsg->Text ), &QuickText.text[0] );
		TextMsg->TextMsgType = Type;
		MessageColour = MsgColours.MyMessageColour;
		AddPlayerMessageToQue( MessageColour, "%s", (char*) &TextMsg->Text[0] );
		// sending version request
		if(strcmp(&TextMsg->Text[0], (const char *) "version") == 0)
		{
			// display my version number
			AddColourMessageToQue(MsgColours.SystemMessageColour, "%s", YourVersion );
		}
		break;
	case TEXTMSGTYPE_QuickTauntWhisper:
		copy_field( TextMsg->Text, sizeof( TextMsg->Text ), &QuickTextWhisper.text[0] );
		TextMsg->TextMsgType = Type;
		MessageColour = MsgColours.MyMessageColour;
		AddPlayerMessageToQue( MessageColour, "%s", (char*) &TextMsg->Text[0] );
		break;
	case TEXTMSGTYPE_CaptureFlagMessage:
		TextMsg->TextMsgType = Type;
		copy_field( TextMsg->Text, sizeof( TextMsg->Text ), CTFMessage );
		PlaySfx( SFX_MyTeamGotFlag , FlagVolume );
		MessageColour = MsgColours.FlagMessageColour;
		break;
	case TEXTMSGTYPE_ScoredWithFlag:
		TextMsg->TextMsgType = Type;
		TextMsg->Text[0] = 0;
		PlaySfx( SFX_MyTeamScored, FlagVolume );
		MessageColour = MsgColours.FlagMessageColour;
		flags |= NETWORK_RELIABLE;
		break;
	case TEXTMSGTYPE_ReturningFlag:
		TextMsg->TextMsgType = Type;
		TextMsg->Text[0] = 0;
		MessageColour = MsgColours.FlagMessageColour;
		break;
	case TEXTMSGTYPE_ReturnedFlag:
		TextMsg->TextMsgType = Type;
		TextMsg->Text[0] = 0;
		MessageColour = MsgColours.FlagMessageColour;
		break;
	case TEXTMSGTYPE_FlagDriftedIn:
		TextMsg->TextMsgType = Type;
		TextMsg->Text[0] = 0;
		MessageColour = MsgColours.FlagMessageColour;
		break;
	case TEXTMSGTYPE_FlagEscaped:
		TextMsg->TextMsgType = Type;
		TextMsg->Text[0] = 0;
		MessageColour = MsgColours.FlagMessageColour;
		break;
	case TEXTMSGTYPE_BountyMessage:
		TextMsg->TextMsgType = Type;
		TextMsg->Text[0] = 0;
		PlaySfx( SFX_MyTeamGotFlag , FlagVolume );
		MessageColour = MsgColours.FlagMessageColour;
		break;
	case TEXTMSGTYPE_SpeechTaunt:
		TextMsg->TextMsgType = Type;
		TextMsg->Text[0] = CurrentTauntVariant;
		MessageColour = MsgColours.PlayerMessageColour;
		break;
	default:
		TextMsg->TextMsgType = TEXTMSGTYPE_Taunt1;
	}
	// put a null at the end just in case...
	TextMsg->Text[MAXTEXTMSG-1] = 0;
	nBytes = sizeof( TEXTMSG );

	// quick taunt already delt with
	if (MyGameStatus != STATUS_StartingMultiplayer && Type != TEXTMSGTYPE_QuickTaunt && Type != TEXTMSGTYPE_QuickTauntWhisper)
		AddColourMessageToQue( MessageColour, "%s", (char*) &TextMsg->Text[0] );
}

/* MSG_SHIPHEALTH */
[[gnu::always_inline]] static inline void SendShipHealthMsg( BYTE & msg, DWORD & nBytes, int & flags )
{
	SHIPHEALTHMSG *ShipHealthMsg;

	DebugPrintf("net_msg: MSG_SHIPHEALTH\n");

	ShipHealthMsg = (SHIPHEALTHMSG *)&CommBuff[0];
	ShipHealthMsg->MsgCode = msg;
	ShipHealthMsg->WhoIAm = WhoIAm;
	ShipHealthMsg->Hull = (u_int8_t) Ships[WhoIAm].Object.Hull;
	ShipHealthMsg->Shield = (u_int8_t) Ships[WhoIAm].Object.Shield;
	nBytes = sizeof( SHIPHEALTHMSG );
	flags |= NETWORK_RELIABLE;
}

/* MSG_YOUQUIT */
[[gnu::always_inline]] static inline void SendYouQuitMsg( BYTE & msg, network_player_t *& to, BYTE & ShipNum, DWORD & nBytes, int & flags )
{
	YOUQUITMSG *YouQuitMsg;

	DebugPrintf("net_msg: MSG_YOUQUIT\n");

	YouQuitMsg = (YOUQUITMSG *)&CommBuff[0];
	YouQuitMsg->MsgCode = msg;
	YouQuitMsg->WhoIAm = WhoIAm;
	YouQuitMsg->You = ShipNum;
	nBytes = sizeof( YOUQUITMSG );
	to = Ships[ShipNum].network_player;
	flags |= NETWORK_RELIABLE;
}

/* MSG_BIKENUM */
[[gnu::always_inline]] static inline void SendBikeNumMsg( BYTE & msg, DWORD & nBytes, int & flags )
{
	BIKENUMMSG *BikeNumMsg;

	DebugPrintf("net_msg: MSG_BIKENUM\n");

	BikeNumMsg = (BIKENUMMSG *)&CommBuff[0];
	BikeNumMsg->MsgCode = msg;
	BikeNumMsg->WhoIAm = WhoIAm;
	BikeNumMsg->BikeNum = (BYTE) Ships[WhoIAm].BikeNum;
	nBytes = sizeof( BIKENUMMSG );
	flags |= NETWORK_RELIABLE;
}

/* MSG_HEREIAM */
[[gnu::always_inline]] static inline void SendHereIAmMsg( BYTE & msg, DWORD & nBytes, int & flags )
{
	HEREIAMMSG *HereIAmMsg;

	DebugPrintf("net_msg: MSG_HEREIAM\n");

	HereIAmMsg = (HEREIAMMSG *)&CommBuff[0];
	HereIAmMsg->MsgCode = msg;
	HereIAmMsg->WhoIAm = WhoIAm;
	HereIAmMsg->MPVersion = PXMPVINT;
	nBytes = sizeof( HEREIAMMSG );
	flags |= NETWORK_RELIABLE;
}

/* MSG_VERYSHORTUPDATE */
[[gnu::always_inline]] static inline void SendVeryShortUpdateMsg( BYTE & msg, DWORD & nBytes, int & flags, channel_t & channel )
{
	VERYSHORTUPDATEMSG *VeryShortUpdateMsg;

	VeryShortUpdateMsg = (VERYSHORTUPDATEMSG *)&CommBuff[0];
	VeryShortUpdateMsg->MsgCode = msg;
	VeryShortUpdateMsg->WhoIAm = WhoIAm;
	VeryShortUpdateMsg->ShortGlobalShip = VeryShortGlobalShip;
	nBytes = sizeof( VERYSHORTUPDATEMSG );
	channel = CHANNEL_BIKE_POSITIONS;
	flags = NETWORK_SEQUENCED;
}

/* MSG_UPDATE */
[[gnu::always_inline]] static inline void SendUpdateMsg( BYTE & msg, DWORD & nBytes, int & flags, channel_t & channel )
{
	UPDATEMSG *UpdateMsg;

	UpdateMsg = (UPDATEMSG *)&CommBuff[0];
	UpdateMsg->MsgCode = msg;
	UpdateMsg->WhoIAm = WhoIAm;
	UpdateMsg->ShortGlobalShip = ShortGlobalShip;
	nBytes = sizeof( UPDATEMSG );
	channel = CHANNEL_BIKE_POSITIONS;
	flags = NETWORK_SEQUENCED;
}

/* MSG_FUPDATE */
[[gnu::always_inline]] static inline void SendFUpdateMsg( BYTE & msg, DWORD & nBytes, int & flags, channel_t & channel )
{
	FUPDATEMSG *FUpdateMsg;

	DebugPrintf("net_msg: MSG_FUPDATE\n");

	FUpdateMsg = (FUPDATEMSG *)&CommBuff[0];
	FUpdateMsg->MsgCode = msg;
	FUpdateMsg->WhoIAm = WhoIAm;
	FUpdateMsg->ShortGlobalShip = FShortGlobalShip;
	nBytes = sizeof( FUPDATEMSG );
	channel = CHANNEL_BIKE_POSITIONS;
	flags = NETWORK_SEQUENCED;
	Interval = NetUpdateInterval; // reset pps timer
}

/* MSG_VERYSHORTFUPDATE */
[[gnu::always_inline]] static inline void SendVeryShortFUpdateMsg( BYTE & msg, DWORD & nBytes, int & flags, channel_t & channel )
{
	VERYSHORTFUPDATEMSG *VeryShortFUpdateMsg;

	DebugPrintf("net_msg: MSG_VERYSHORTFUPDATE\n");

	VeryShortFUpdateMsg = (VERYSHORTFUPDATEMSG *)&CommBuff[0];
	VeryShortFUpdateMsg->MsgCode = msg;
	VeryShortFUpdateMsg->WhoIAm = WhoIAm;
	VeryShortFUpdateMsg->ShortGlobalShip = FVeryShortGlobalShip;
	nBytes = sizeof( VERYSHORTFUPDATEMSG );
	channel = CHANNEL_BIKE_POSITIONS;
	flags = NETWORK_SEQUENCED;
	Interval = NetUpdateInterval; // reset pps timer
}

/* MSG_GROUPONLY_VERYSHORTFUPDATE */
[[gnu::always_inline]] static inline void SendGroupOnlyVeryShortFUpdateMsg( BYTE & msg, DWORD & nBytes, int & flags, channel_t & channel )
{
	GROUPONLY_VERYSHORTFUPDATEMSG *GroupOnly_VeryShortFUpdateMsg;

	DebugPrintf("net_msg: MSG_GROUPONLY_VERYSHORTFUPDATE\n");

	GroupOnly_VeryShortFUpdateMsg = (GROUPONLY_VERYSHORTFUPDATEMSG *)&CommBuff[0];
	GroupOnly_VeryShortFUpdateMsg->MsgCode = msg;
	GroupOnly_VeryShortFUpdateMsg->WhoIAm = WhoIAm;
	GroupOnly_VeryShortFUpdateMsg->ShortGlobalShip = GroupOnly_FVeryShortGlobalShip;
	nBytes = sizeof( GROUPONLY_VERYSHORTFUPDATEMSG );
	channel = CHANNEL_BIKE_POSITIONS;
	flags = NETWORK_SEQUENCED;
}

/* MSG_DROPPICKUP */
[[gnu::always_inline]] static inline void SendDropPickupMsg( BYTE & msg, DWORD & nBytes, int & flags )
{
	DROPPICKUPMSG *DropPickupMsg;

	DebugPrintf("net_msg: MSG_DROPPICKUP\n");

	DropPickupMsg = (DROPPICKUPMSG *) &CommBuff[0];
	DropPickupMsg->MsgCode = msg;
	DropPickupMsg->WhoIAm = WhoIAm;
	DropPickupMsg->PickupInfo = TempPickup;
	nBytes = sizeof( DROPPICKUPMSG );
	flags |= NETWORK_RELIABLE;
}

/* MSG_VERYSHORTDROPPICKUP */
[[gnu::always_inline]] static inline void SendVeryShortDropPickupMsg( BYTE & msg, DWORD & nBytes, int & flags )
{
	VERYSHORTDROPPICKUPMSG *VeryShortDropPickupMsg;

	DebugPrintf("net_msg: MSG_VERYSHORTDROPPICKUP\n");

	VeryShortDropPickupMsg = (VERYSHORTDROPPICKUPMSG *) &CommBuff[0];
	VeryShortDropPickupMsg->MsgCode = msg;
	VeryShortDropPickupMsg->WhoIAm = WhoIAm;
	VeryShortDropPickupMsg->PickupInfo = VeryShortTempPickup;
	nBytes = sizeof( VERYSHORTDROPPICKUPMSG );
	flags |= NETWORK_RELIABLE;
}

/* MSG_KILLPICKUP */
[[gnu::always_inline]] static inline void SendKillPickupMsg( BYTE & msg, DWORD & nBytes, int & flags )
{
	KILLPICKUPMSG *KillPickupMsg;

	DebugPrintf("net_msg: MSG_KILLPICKUP\n");

	KillPickupMsg = (KILLPICKUPMSG *) &CommBuff[0];
	KillPickupMsg->MsgCode = msg;
	KillPickupMsg->WhoIAm = WhoIAm;
	KillPickupMsg->KillPickupInfo = TempKillPickup;
	nBytes = sizeof( KILLPICKUPMSG );
	flags |= NETWORK_RELIABLE;
}

/* MSG_TEAMGOALS */
[[gnu::always_inline]] static inline void SendTeamGoalsMsg( BYTE & msg, DWORD & nBytes, int & flags )
{
	TEAMGOALSMSG *TeamGoalsMsg;

	DebugPrintf("net_msg: MSG_TEAMGOALS\n");

	TeamGoalsMsg = (TEAMGOALSMSG *) &CommBuff[0];
	TeamGoalsMsg->MsgCode = msg;
	TeamGoalsMsg->WhoIAm = WhoIAm;
	TeamGoalsMsg->TeamGoalsInfo = TempTeamGoals;
	nBytes = sizeof( TEAMGOALSMSG );
	flags |= NETWORK_RELIABLE;
}

/* MSG_SHOCKWAVE */
[[gnu::always_inline]] static inline void SendShockwaveMsg( BYTE & msg, DWORD & nBytes )
{
	SHOCKWAVEMSG *ShockwaveMsg;

	DebugPrintf("net_msg: MSG_SHOCKWAVE\n");

	ShockwaveMsg = (SHOCKWAVEMSG *) &CommBuff[0];
	ShockwaveMsg->MsgCode = msg;
	ShockwaveMsg->WhoIAm = WhoIAm;
	ShockwaveMsg->ShockwaveInfo = TempShockwave;
	nBytes = sizeof( SHOCKWAVEMSG );
}

/* MSG_BGOUPDATE */
[[gnu::always_inline]] static inline void SendBGOUpdateMsg( BYTE & msg, DWORD & nBytes, int & flags )
{
	BGOUPDATEMSG *BGOUpdateMsg;

	DebugPrintf("net_msg: MSG_BGOUPDATE\n");

	BGOUpdateMsg = (BGOUPDATEMSG *) &CommBuff[0];
	BGOUpdateMsg->MsgCode = msg;
	BGOUpdateMsg->WhoIAm = WhoIAm;
	BGOUpdateMsg->BGOUpdateInfo = TempBGOUpdate;
	nBytes = sizeof( BGOUPDATEMSG );
	flags |= NETWORK_RELIABLE;
}

/* MSG_PRIMBULLPOSDIR */
[[gnu::always_inline]] static inline void SendPrimBullPosDirMsg( BYTE & msg, DWORD & nBytes )
{
	PRIMBULLPOSDIRMSG *PrimBullPosDirMsg;

	DebugPrintf("net_msg: MSG_PRIMBULLPOSDIR\n");
	PrimBullPosDirMsg = (PRIMBULLPOSDIRMSG *)&CommBuff[0];
	PrimBullPosDirMsg->MsgCode = msg;
	PrimBullPosDirMsg->WhoIAm = WhoIAm;
	PrimBullPosDirMsg->PrimBullPosDir = TempPrimBullPosDir;
	nBytes = sizeof( PRIMBULLPOSDIRMSG );
}

/* MSG_SECBULLPOSDIR */
[[gnu::always_inline]] static inline void SendSecBullPosDirMsg( BYTE & msg, DWORD & nBytes, int & flags )
{
	SECBULLPOSDIRMSG *SecBullPosDirMsg;

	DebugPrintf("net_msg: MSG_SECBULLPOSDIR\n");
	SecBullPosDirMsg = (SECBULLPOSDIRMSG *)&CommBuff[0];
	SecBullPosDirMsg->MsgCode = msg;
	SecBullPosDirMsg->WhoIAm = WhoIAm;
	SecBullPosDirMsg->SecBullPosDir = TempSecBullPosDir;
	nBytes = sizeof( SECBULLPOSDIRMSG );
	flags |= NETWORK_RELIABLE;
}

/* MSG_TITANBITS */
[[gnu::always_inline]] static inline void SendTitanBitsMsg( BYTE & msg, DWORD & nBytes, int & flags )
{
	TITANBITSMSG *TitanBitsMsg;

	DebugPrintf("net_msg: MSG_TITANBITS\n");

	TitanBitsMsg = (TITANBITSMSG *)&CommBuff[0];
	TitanBitsMsg->MsgCode = msg;
	TitanBitsMsg->WhoIAm = WhoIAm;
	TitanBitsMsg->TitanBits = TempTitanBits;
	nBytes = sizeof( TITANBITSMSG );
	flags |= NETWORK_RELIABLE;
}

/* MSG_SHIPHIT */
[[gnu::always_inline]] static inline void SendShipHitMsg( BYTE & msg, BYTE & ShipNum, DWORD & nBytes, int & flags )
{
	SHIPHITMSG *ShipHitMsg;

	DebugPrintf("net_msg: MSG_SHIPHIT\n");

	ShipHitMsg = (SHIPHITMSG *)&CommBuff[0];
	ShipHitMsg->MsgCode = msg;
	ShipHitMsg->You = ShipNum;
	ShipHitMsg->WhoHitYou = WhoIAm;
	ShipHitMsg->ShipHit = TempShipHit;
	nBytes = sizeof( SHIPHITMSG );
	flags |= NETWORK_RELIABLE;
}

/* MSG_SHORTSHIPHIT */
[[gnu::always_inline]] static inline void SendShortShipHitMsg( BYTE & msg, BYTE & ShipNum, DWORD & nBytes, int & flags )
{
	SHORTSHIPHITMSG *ShortShipHitMsg;

	DebugPrintf("net_msg: MSG_SHORTSHIPHIT\n");

	ShortShipHitMsg = (SHORTSHIPHITMSG *)&CommBuff[0];
	ShortShipHitMsg->MsgCode = msg;
	ShortShipHitMsg->You = ShipNum;
	ShortShipHitMsg->WhoHitYou = WhoIAm;
	ShortShipHitMsg->ShipHit = ShortTempShipHit;
	nBytes = sizeof( SHORTSHIPHITMSG );
	flags |= NETWORK_RELIABLE;
}

/* MSG_SHIPDIED */
[[gnu::always_inline]] static inline void SendShipDiedMsg( BYTE & msg, BYTE & Type, DWORD & nBytes, int & flags )
{
	SHIPDIEDMSG *ShipDiedMsg;

	DebugPrintf("net_msg: MSG_SHIPDIED\n");

	ShipDiedMsg = (SHIPDIEDMSG *)&CommBuff[0];
	ShipDiedMsg->MsgCode = msg;
	ShipDiedMsg->WhoIAm = WhoIAm;
	ShipDiedMsg->Pos = Ships[WhoIAm].Object.Pos;
	ShipDiedMsg->WhoKilledMe = Ships[WhoIAm].ShipThatLastKilledMe;
	ShipDiedMsg->Type	= Type;
	ShipDiedMsg->WeaponType = TempDied.WeaponType;
	ShipDiedMsg->Weapon = TempDied.Weapon;
	nBytes = sizeof( SHIPDIEDMSG );
	flags |= NETWORK_RELIABLE;
}

/* MSG_REQTIME */
[[gnu::always_inline]] static inline void SendReqTimeMsg( BYTE & msg, DWORD & nBytes, int & flags )
{
	REQTIMEMSG *ReqTimeMsg;

	DebugPrintf("net_msg: MSG_REQTIME\n");
	ReqTimeMsg = (REQTIMEMSG *)&CommBuff[0];
	ReqTimeMsg->MsgCode = msg;
	ReqTimeMsg->WhoIAm = WhoIAm;
	nBytes = sizeof( REQTIMEMSG );
	flags |= NETWORK_RELIABLE;
}

/* MSG_SETTIME */
[[gnu::always_inline]] static inline void SendSetTimeMsg( BYTE & msg, DWORD & nBytes, int & flags )
{
	SETTIMEMSG *SetTimeMsg;

	DebugPrintf("net_msg: MSG_SETTIME\n");

	SetTimeMsg = (SETTIMEMSG *)&CommBuff[0];
	SetTimeMsg->MsgCode = msg;
	SetTimeMsg->WhoIAm = WhoIAm;
	SetTimeMsg->TimeInfo = TempTimeSet;
	nBytes = sizeof( SETTIMEMSG );
	flags |= NETWORK_RELIABLE;
}

/* MSG_NETSETTINGS */
[[gnu::always_inline]] static inline void SendNetSettingsMsg( BYTE & msg, DWORD & nBytes, int & flags )
{
	NETSETTINGSMSG *NetSettingsMsg;

	DebugPrintf("net_msg: MSG_NETSETTINGS\n");

	NetSettingsMsg						= (NETSETTINGSMSG *)&CommBuff[0];
	NetSettingsMsg->MsgCode				= msg;
	NetSettingsMsg->WhoIAm				= WhoIAm;
	NetSettingsMsg->IsHost				= IsHost;
	NetSettingsMsg->PacketsPerSecond		= NetUpdateInterval;
	NetSettingsMsg->CollisionPerspective	= ColPerspective;
	NetSettingsMsg->ShortPackets			= UseShortPackets;
	nBytes = sizeof( NETSETTINGSMSG );
	flags |= NETWORK_RELIABLE;
}

/* MSG_SHORTPICKUP */
[[gnu::always_inline]] static inline void SendShortPickupMsg( BYTE & msg, network_player_t *& to, BYTE & ShipNum, DWORD & nBytes, int & flags )
{
	SHORTPICKUPMSG *ShortPickupMsg;

	DebugPrintf("net_msg: MSG_SHORTPICKUP\n");

	ShortPickupMsg = (SHORTPICKUPMSG *)&CommBuff[0];
	ShortPickupMsg->MsgCode	= msg;
	ShortPickupMsg->WhoIAm	= WhoIAm;
	ShortPickupMsg->Pickups	= Ships[ShipNum].Pickups;
	GenPickupList( ShipNum, &ShortPickupMsg->ShortPickup[0] , &ShortPickupMsg->HowManyPickups , Ships[ShipNum].Pickups );
	nBytes = sizeof( SHORTPICKUPMSG );
	to = Ships[ShipNum].network_player;
	flags |= NETWORK_RELIABLE;
}

/* MSG_SHORTREGENSLOT */
[[gnu::always_inline]] static inline void SendShortRegenSlotMsg( BYTE & msg, network_player_t *& to, BYTE & ShipNum, DWORD & nBytes, int & flags )
{
	SHORTREGENSLOTMSG *ShortRegenSlotMsg;

	DebugPrintf("net_msg: MSG_SHORTREGENSLOT\n");

	ShortRegenSlotMsg = (SHORTREGENSLOTMSG *)&CommBuff[0];
	ShortRegenSlotMsg->MsgCode		= msg;
	ShortRegenSlotMsg->WhoIAm		= WhoIAm;
	ShortRegenSlotMsg->RegenSlots	= Ships[ShipNum].RegenSlots;
	GenRegenSlotList( ShipNum, &ShortRegenSlotMsg->ShortRegenSlot[0] , &ShortRegenSlotMsg->HowManyRegenSlots , Ships[ShipNum].RegenSlots );
	nBytes	= sizeof( SHORTREGENSLOTMSG );
	to = Ships[ShipNum].network_player;
	flags |= NETWORK_RELIABLE;
}

/* MSG_SHORTTRIGGER */
[[gnu::always_inline]] static inline void SendShortTriggerMsg( BYTE & msg, network_player_t *& to, BYTE & ShipNum, DWORD & nBytes, int & flags )
{
	SHORTTRIGGERMSG *ShortTriggerMsg;

	DebugPrintf("net_msg: MSG_SHORTTRIGGER\n");

	ShortTriggerMsg = (SHORTTRIGGERMSG *)&CommBuff[0];
	ShortTriggerMsg->MsgCode		= msg;
	ShortTriggerMsg->WhoIAm		= WhoIAm;
	ShortTriggerMsg->Triggers	= Ships[ShipNum].Triggers;
	GenTriggerList( ShipNum, &ShortTriggerMsg->ShortTrigger[0] , &ShortTriggerMsg->HowManyTriggers, Ships[ShipNum].Triggers );
	nBytes	= sizeof( SHORTTRIGGERMSG );
	to	= Ships[ShipNum].network_player;
	flags |= NETWORK_RELIABLE;
}

/* MSG_SHORTTRIGVAR */
[[gnu::always_inline]] static inline void SendShortTrigVarMsg( BYTE & msg, network_player_t *& to, BYTE & ShipNum, DWORD & nBytes, int & flags )
{
	SHORTTRIGVARMSG *ShortTrigVarMsg;

	DebugPrintf("net_msg: MSG_SHORTTRIGVAR\n");

	ShortTrigVarMsg = (SHORTTRIGVARMSG *)&CommBuff[0];
	ShortTrigVarMsg->MsgCode		= msg;
	ShortTrigVarMsg->WhoIAm		= WhoIAm;
	ShortTrigVarMsg->TrigVars	= Ships[ShipNum].TrigVars;
	GenTrigVarList( ShipNum, &ShortTrigVarMsg->ShortTrigVar[0] , &ShortTrigVarMsg->HowManyTrigVars, Ships[ShipNum].TrigVars );
	nBytes = sizeof( SHORTTRIGVARMSG );
	to = Ships[ShipNum].network_player;
	flags |= NETWORK_RELIABLE;
}

/* MSG_SHORTMINE */
[[gnu::always_inline]] static inline void SendShortMineMsg( BYTE & msg, network_player_t *& to, BYTE & ShipNum, DWORD & nBytes, int & flags )
{
	SHORTMINEMSG *ShortMineMsg;

	DebugPrintf("net_msg: MSG_SHORTMINE\n");

	ShortMineMsg				= (SHORTMINEMSG *)&CommBuff[0];
	ShortMineMsg->MsgCode	= msg;
	ShortMineMsg->WhoIAm		= WhoIAm;
	ShortMineMsg->Mines		= Ships[ShipNum].Mines;
	GenMineList( ShipNum, &ShortMineMsg->ShortMine[0] , &ShortMineMsg->HowManyMines, Ships[ShipNum].Mines );
	nBytes	= sizeof( SHORTMINEMSG );
	to = Ships[ShipNum].network_player;
	flags |= NETWORK_RELIABLE;
}

void SendGameMessage( BYTE msg, network_player_t * to, BYTE ShipNum, BYTE Type, BYTE mask )
{
	// network variables
	DWORD			nBytes = 0;
	int				flags  = 0;
	channel_t		channel = CHANNEL_MAIN;

	// temp variables
	int				i;

	// text variables
	int				MessageColour = GREEN;

	// set flag sfx volume
	FlagVolume = FlagSfxSlider.value / ( FlagSfxSlider.max / GLOBAL_MAX_SFX );

	// padding and unset fields go out as zeros
	memset( CommBuff, 0, sizeof( CommBuff ) );

	switch( msg )
	{

	case MSG_SHIPHEALTH:
		SendShipHealthMsg( msg, nBytes, flags );
		break;

	case MSG_YOUQUIT:
		SendYouQuitMsg( msg, to, ShipNum, nBytes, flags );
		break;


	case MSG_BIKENUM:
		SendBikeNumMsg( msg, nBytes, flags );
		break;

	case MSG_HEREIAM:
		SendHereIAmMsg( msg, nBytes, flags );
		break;


		// should probably break this up into small MSG_INIT_(N) steps...
		// instead of MSG_HEREIAM have a MSG_REQUEST_INIT which specifies the INIT (N) to reply with
		// the host can keep track of where the player is for security
		// this would reduce the need for one giant paacket instead having smaller ones
		// and the first thing that should be done is negotiate valid player number and version numbers
		// other wise whats the point of sending all this extra stuff...

	case MSG_INIT:
		if( !SendInitMsg( msg, to, ShipNum, mask, nBytes, flags, i ) )
			return;
		break;


	case MSG_VERYSHORTUPDATE: // short packets on
		SendVeryShortUpdateMsg( msg, nBytes, flags, channel );
		break;


	case MSG_UPDATE: // short packets off
		SendUpdateMsg( msg, nBytes, flags, channel );
		break;

		// following 3 pkts are bullet pkts
		// they also contain the player position information
		// so they must be sent on the player position channel

		// BUG: we should really break apart fire updates and position updates
		// InitOnePrimBull() and InitOneSecBull() support sending over network
		// probably just use those and turn off the f updates...

	case MSG_FUPDATE: // short packets off + fire weapon data
		SendFUpdateMsg( msg, nBytes, flags, channel );
		break;


	case MSG_VERYSHORTFUPDATE: // short packets on + fire weapon data
		SendVeryShortFUpdateMsg( msg, nBytes, flags, channel );
		break;


	case MSG_GROUPONLY_VERYSHORTFUPDATE:
		SendGroupOnlyVeryShortFUpdateMsg( msg, nBytes, flags, channel );
		break;


	case MSG_DROPPICKUP:
		SendDropPickupMsg( msg, nBytes, flags );
		break;


	case MSG_VERYSHORTDROPPICKUP:
		SendVeryShortDropPickupMsg( msg, nBytes, flags );
		break;


	case MSG_KILLPICKUP:
		SendKillPickupMsg( msg, nBytes, flags );
		break;


	case MSG_TEAMGOALS:
		SendTeamGoalsMsg( msg, nBytes, flags );
		break;


	case MSG_SHOCKWAVE:
		SendShockwaveMsg( msg, nBytes );
		break;


	case MSG_BGOUPDATE:
		SendBGOUpdateMsg( msg, nBytes, flags );
		break;


	case MSG_PRIMBULLPOSDIR:
		SendPrimBullPosDirMsg( msg, nBytes );
		break;

		// appears to be mines..

	case MSG_SECBULLPOSDIR:
		SendSecBullPosDirMsg( msg, nBytes, flags );
		break;


	case MSG_TITANBITS:
		SendTitanBitsMsg( msg, nBytes, flags );
		break;


	case MSG_SHIPHIT:
		SendShipHitMsg( msg, ShipNum, nBytes, flags );
		break;


	case MSG_SHORTSHIPHIT:
		SendShortShipHitMsg( msg, ShipNum, nBytes, flags );
		break;


	case MSG_SHIPDIED:
		SendShipDiedMsg( msg, Type, nBytes, flags );
		break;


	case MSG_REQTIME:
		SendReqTimeMsg( msg, nBytes, flags );
		break;


	case MSG_SETTIME:
		SendSetTimeMsg( msg, nBytes, flags );
		break;

	case MSG_STATUS:
		SendStatusMsg( msg, nBytes, flags );
		break;

	case MSG_NETSETTINGS:
		SendNetSettingsMsg( msg, nBytes, flags );
		break;

	case MSG_LONGSTATUS:
		SendLongStatusMsg( msg, nBytes, flags );
		break;


	case MSG_SHORTPICKUP:
		SendShortPickupMsg( msg, to, ShipNum, nBytes, flags );
		break;


	case MSG_SHORTREGENSLOT:
		SendShortRegenSlotMsg( msg, to, ShipNum, nBytes, flags );
		break;


	case MSG_SHORTTRIGGER:
		SendShortTriggerMsg( msg, to, ShipNum, nBytes, flags );
		break;


	case MSG_SHORTTRIGVAR:
		SendShortTrigVarMsg( msg, to, ShipNum, nBytes, flags );
		break;


	case MSG_SHORTMINE:
		SendShortMineMsg( msg, to, ShipNum, nBytes, flags );
		break;

	case MSG_TEXTMSG:
		SendTextMsg( msg, Type, nBytes, flags, MessageColour );
		break;

	}

	// a code no case above builds: nothing to send
	if( nBytes == 0 )
	{
		DebugPrintf("SendGameMessage: no message built for code %d\n", msg);
		return;
	}

	// only record if message is sent to whole of the group....

	BytesPerSecSent += nBytes;

	if(!to)
		network_broadcast( (void*) &CommBuff[0], nBytes, (network_flags_t)flags, channel );
	else
		network_send( to, (void*) &CommBuff[0], nBytes, (network_flags_t)flags, channel );

}


/*===================================================================
	Procedure	:		Create a regen effect...
	Input		:		u_int16_t ship....
	Output		:		nothing
===================================================================*/


void CreateReGen( u_int16_t ship )
{
	u_int16_t	Model;

	if( ship == WhoIAm )
	{
		if ( !Random_Range( 4 ) )
			PlaySfxWithTrigger( SFX_PlayerGenerate, SFX_BIKER_GP );
		else
			PlaySfx( SFX_PlayerGenerate, 1.0F );
	}else{
		PlayPannedSfx( SFX_PlayerGenerate, Ships[ ship ].Object.Group , &Ships[ ship ].Object.Pos, 0.0F );
	}

	Model =	FindFreeModel();
	if( Model != INDEX_NONE )
	{
		Models[ Model ].OwnerType = OWNER_SHIP;
		Models[ Model ].Owner = ship;
		Models[ Model ].ModelNum = MODEL_Sphere;
		Models[ Model ].Type = MODTYPE_Field;
		Models[ Model ].Flags = MODFLAG_Nothing;
		Models[ Model ].Visible = true;
		Models[ Model ].Pos = Ships[ship].Object.Pos;
		Models[ Model ].Mat = MATRIX_Identity;
		MatrixTranspose( &Models[ Model ].Mat, &Models[ Model ].InvMat );
		Models[ Model ].Func = MODFUNC_Regen;
		Models[ Model ].MaxScale = 2.0F;
		Models[ Model ].Scale = 1.0F;
		Models[ Model ].Group = Ships[ship].Object.Group;
		Models[ Model ].LifeCount = 600.0F;
	}
}

/*===================================================================
	Procedure	:		FindSameLevel....
	Input		:		char * Name
	Output		:		int -1 no level....
===================================================================*/
int FindSameLevel( char * Name )
{
	int i;
	for (i = 0; i < NumLevels; i++)
	{
		if( strcasecmp( (char*) &ShortLevelNames[i][0] , Name ) == 0 )
		{
			return i;
		}
	}
	return -1;
}


/*===================================================================
	Procedure	:		Build Ship Flags...
	Input		:		BYTE Player
	Output		:		u_int32_t Flags
===================================================================*/
u_int32_t BuildShipFlags( BYTE Player )
{
	u_int32_t Flags;

	Flags = Ships[Player].Object.Flags;    // Flags

	Flags &= ~( SHIP_IsHost + SHIP_Enable + SHIP_Invul + SHIP_PowerLevelBit1+SHIP_PowerLevelBit2 + SHIP_ModeBit1 + SHIP_ModeBit2 +
				SHIP_Shield + SHIP_HullBit1+SHIP_HullBit2 + SHIP_NumMultiplesBit1 + SHIP_NumMultiplesBit2 + SHIP_NumMultiplesBit3 + SHIP_NumMultiplesBit4 );
	if( IsHost ) Flags |= SHIP_IsHost;
	if( Ships[ Player ].enable ) Flags |= SHIP_Enable;
	if( Ships[Player].InvulTimer ) Flags |= SHIP_Invul;
	Flags |= (Ships[Player].Object.PowerLevel&3) << SHIP_PowerLevel_Bit1;
	Flags |= (Ships[Player].Object.Mode&3) << SHIP_Mode_Bit1;
	if( Ships[Player].Object.Shield > 0.0F )
	{
		Flags |= SHIP_Shield;
	}
	if( Ships[Player].Object.Hull > 64.0F )
	{
		Flags |= SHIP_HullBit1+SHIP_HullBit2;
	}else{
		Flags |= ( (u_int32_t) ( Ships[Player].Object.Hull * (1.0F/16.0F) ) ) << SHIP_Hull_Bit1;
	}
	Flags |= (Ships[ Player ].NumMultiples&15) << SHIP_NumMultiples_Bit1;
	if( Ships[Player].headlights ) Flags |= SHIP_Light;
	return Flags;
}

/*===================================================================
	Procedure	:		Build Ship Flags...
	Input		:		BYTE Player
	Output		:		u_int32_t Flags
===================================================================*/
void UnPackShipFlags( BYTE Player , u_int32_t Flags )
{
	Ships[ Player ].Object.Flags = Flags;
	if( ( Flags & SHIP_Enable ) ) Ships[ Player ].enable = 1;
	else Ships[ Player ].enable = 0;
	if( ( Flags & SHIP_Invul ) ) Ships[ Player ].Invul = true;
	else Ships[ Player ].Invul = false;

	Ships[Player].Object.PowerLevel = (int16_t)((Flags >> SHIP_PowerLevel_Bit1 ) & 3);
	Ships[Player].Object.Mode = (BYTE)((Flags >> SHIP_Mode_Bit1 ) & 3);

	if( ( Flags & SHIP_Shield ) ) Ships[ Player ].Object.Shield = 1.0F;
	else Ships[ Player ].Object.Shield = 0.0F;
	Ships[Player].Object.Hull = ( ( (Flags>>SHIP_Hull_Bit1) & 3 ) + 1 ) * 16.0F;

	Ships[Player].NumMultiples = (BYTE)((Flags >> SHIP_NumMultiples_Bit1 ) & 15);
}

/*===================================================================
	Procedure	:		Set Ship Bank and Mat..
	Input		:		OBJECT *
	Output		:		void
===================================================================*/
void SetShipBankAndMat( OBJECT * ShipObjPnt )
{
	QUAT	StepQuat;
	StepQuat.MakeEuler(0.0F, 0.0F, ShipObjPnt->Bank);
	ShipObjPnt->Quat.Multiply(&StepQuat, &ShipObjPnt->FinalQuat);
	ShipObjPnt->FinalQuat.ToMatrix(&ShipObjPnt->FinalMat);
	MatrixTranspose( &ShipObjPnt->FinalMat, &ShipObjPnt->FinalInvMat );
}

