/* test_net_check.cpp -- MsgCheckFields (net/msg_check.cpp), field by field
 *
 * Every received game message passes EvaluateMessageRejected, which calls
 * MsgCheckFields on its body. Each row below starts from a valid message of
 * one type, sets one field, and states the verdict: nullptr (accepted) for
 * the largest value the game sends and for its sentinels, the field's name
 * (rejected) for the first value past them. The limits are a loaded level's,
 * built from the engine constants the game passes (MsgCheckLimitsNow).
 * Then MsgClearForeignHostClaim: a ship update's host claim is kept only
 * from the host's connection.
 */

#include "net/msg_check.h"
#include "game/primary.h"
#include "game/secondary.h"
#include "game/triggers.h"
#include "game/pickups.h"
#include "game/bgobjects.h"
#include "game/enemies.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

constexpr int SENDER = 1;
constexpr int GROUPS = 30;
constexpr int REGEN_POINTS = MAXGENREGENSLOTCOUNT + 4;		// two sections, the second partial
constexpr int TRIG_MODS = 40;
constexpr int TRIGGERS = MAXGENTRIGGERCOUNT + 7;
constexpr int TRIG_VARS = MAXGENTRIGVARCOUNT + 3;
constexpr int GOALS = 2;
constexpr int SECTIONS_LEFT = 2;

MsgCheckLimits level_limits( bool from_host = false )
{
	MsgCheckLimits l = {};
	l.sender = SENDER;
	l.from_host = from_host;
	l.groups = GROUPS;
	l.regen_points = REGEN_POINTS;
	l.trig_mods = TRIG_MODS;
	l.triggers = TRIGGERS;
	l.trig_vars = TRIG_VARS;
	l.goals = GOALS;
	l.pickup_sections_left = SECTIONS_LEFT;
	l.regen_sections_left = SECTIONS_LEFT;
	l.mine_sections_left = SECTIONS_LEFT;
	l.trigger_sections_left = SECTIONS_LEFT;
	l.trigvar_sections_left = SECTIONS_LEFT;
	l.pickup_types = PICKUP_Flag4 + 1;
	l.pickup_n64_first = PICKUP_StablizerCrystal;
	l.pickup_n64_last = PICKUP_BlackHoleGunPart4;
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

alignas( 8 ) BYTE msg[ 4096 ];

template< typename T > T * as() { return (T *) msg; }

// a valid message of the type: what the game itself would send
void base( BYTE type )
{
	memset( msg, 0, sizeof( msg ) );
	msg[0] = type;
	msg[1] = SENDER;
	switch( type )
	{
	case MSG_UPDATE: as< UPDATEMSG >()->ShortGlobalShip.Status = STATUS_Normal; break;
	case MSG_VERYSHORTUPDATE: as< VERYSHORTUPDATEMSG >()->ShortGlobalShip.Status = STATUS_Normal; break;
	case MSG_PRIMBULLPOSDIR:
		as< PRIMBULLPOSDIRMSG >()->PrimBullPosDir.OwnerType = OWNER_SHIP;
		as< PRIMBULLPOSDIRMSG >()->PrimBullPosDir.OwnerID = SENDER;
		break;
	case MSG_SECBULLPOSDIR:
		as< SECBULLPOSDIRMSG >()->SecBullPosDir.OwnerType = OWNER_SHIP;
		as< SECBULLPOSDIRMSG >()->SecBullPosDir.Owner = SENDER;
		break;
	case MSG_TITANBITS:
		as< TITANBITSMSG >()->TitanBits.OwnerType = OWNER_SHIP;
		as< TITANBITSMSG >()->TitanBits.Owner = SENDER;
		as< TITANBITSMSG >()->TitanBits.Weapon = TITANSTARSHRAPNEL;
		break;
	case MSG_SHOCKWAVE:
		as< SHOCKWAVEMSG >()->ShockwaveInfo.Owner = SENDER;
		as< SHOCKWAVEMSG >()->ShockwaveInfo.ShockwaveSize = 1.0F;
		break;
	case MSG_STATUS: as< STATUSMSG >()->Status = STATUS_Normal; break;
	case MSG_LONGSTATUS: as< LONGSTATUSMSG >()->Status.Status = STATUS_Normal; break;
	case MSG_INIT:
		for( int i = 0; i < MAX_PLAYERS; i++ )
		{
			as< INITMSG >()->GameStatus[i] = STATUS_Normal;
			as< INITMSG >()->TeamNumber[i] = 255;
		}
		as< INITMSG >()->NetUpdateInterval = 3.0F;
		break;
	case MSG_NETSETTINGS: as< NETSETTINGSMSG >()->PacketsPerSecond = 3.0F; break;
	case MSG_DROPPICKUP:
		as< DROPPICKUPMSG >()->PickupInfo.TriggerMod = INDEX_NONE;
		as< DROPPICKUPMSG >()->PickupInfo.RegenSlot = -1;
		break;
	case MSG_VERYSHORTDROPPICKUP:
		as< VERYSHORTDROPPICKUPMSG >()->PickupInfo.TriggerMod = INDEX_NONE;
		as< VERYSHORTDROPPICKUPMSG >()->PickupInfo.RegenSlot = 255;
		break;
	case MSG_SHORTPICKUP:
		as< SHORTPICKUPMSG >()->HowManyPickups = 1;
		as< SHORTPICKUPMSG >()->ShortPickup[0].RegenSlot = -1;
		as< SHORTPICKUPMSG >()->ShortPickup[0].TriggerMod = INDEX_NONE;
		break;
	case MSG_SHORTREGENSLOT:
		as< SHORTREGENSLOTMSG >()->HowManyRegenSlots = 1;
		as< SHORTREGENSLOTMSG >()->RegenSlots = SECTIONS_LEFT;
		as< SHORTREGENSLOTMSG >()->ShortRegenSlot[0].TriggerMod = INDEX_NONE;
		break;
	case MSG_SHORTTRIGGER:
		as< SHORTTRIGGERMSG >()->HowManyTriggers = 1;
		as< SHORTTRIGGERMSG >()->Triggers = SECTIONS_LEFT;
		break;
	case MSG_SHORTTRIGVAR:
		as< SHORTTRIGVARMSG >()->HowManyTrigVars = 1;
		as< SHORTTRIGVARMSG >()->TrigVars = SECTIONS_LEFT;
		break;
	case MSG_SHORTMINE:
		as< SHORTMINEMSG >()->HowManyMines = 1;
		as< SHORTMINEMSG >()->ShortMine[0].Owner = SENDER;
		as< SHORTMINEMSG >()->ShortMine[0].Weapon = PURGEMINE;
		break;
	case MSG_TEAMGOALS:
		for( int i = 0; i < MAX_TEAMS; i++ )
			as< TEAMGOALSMSG >()->TeamGoalsInfo.TeamGoals[i] = INDEX_NONE;
		break;
	case MSG_SCORESNAPSHOT:
		as< SCORESNAPSHOTMSG >()->Rows = SCORE_SNAPSHOT_ROWS;	// piece 0
		break;
	}
}

u_int32_t ship_flags( int multiples, int power, int mode )
{
	return ( (u_int32_t) multiples << SHIP_NumMultiples_Bit1 ) | ( (u_int32_t) power << SHIP_PowerLevel_Bit1 ) |
		( (u_int32_t) mode << SHIP_Mode_Bit1 );
}

struct Case {
	const char * what;
	BYTE type;
	void ( *set )();
	const char * expect;		// nullptr: accepted
	bool from_host;
};

#define OK( TYPE, WHAT, BODY ) { WHAT, TYPE, []{ BODY; }, nullptr, false }
#define NO( TYPE, WHAT, BODY, FIELD ) { WHAT, TYPE, []{ BODY; }, FIELD, false }
#define OK_HOST( TYPE, WHAT, BODY ) { WHAT, TYPE, []{ BODY; }, nullptr, true }
#define NO_HOST( TYPE, WHAT, BODY, FIELD ) { WHAT, TYPE, []{ BODY; }, FIELD, true }

const float NaN = std::nanf( "" );
const float INF = HUGE_VALF;

#define UPD as< UPDATEMSG >()->ShortGlobalShip
#define FUPD as< FUPDATEMSG >()->ShortGlobalShip
#define VSU as< VERYSHORTUPDATEMSG >()->ShortGlobalShip
#define VSF as< VERYSHORTFUPDATEMSG >()->ShortGlobalShip
#define GRP as< GROUPONLY_VERYSHORTFUPDATEMSG >()->ShortGlobalShip
#define PB as< PRIMBULLPOSDIRMSG >()->PrimBullPosDir
#define SB as< SECBULLPOSDIRMSG >()->SecBullPosDir
#define TB as< TITANBITSMSG >()->TitanBits
#define SW as< SHOCKWAVEMSG >()->ShockwaveInfo
#define BGO as< BGOUPDATEMSG >()->BGOUpdateInfo
#define HIT as< SHIPHITMSG >()->ShipHit
#define SHIT as< SHORTSHIPHITMSG >()->ShipHit
#define DIED ( *as< SHIPDIEDMSG >() )
#define STAT ( *as< STATUSMSG >() )
#define LSTAT as< LONGSTATUSMSG >()->Status
#define INIT ( *as< INITMSG >() )
#define DROP as< DROPPICKUPMSG >()->PickupInfo
#define VDROP as< VERYSHORTDROPPICKUPMSG >()->PickupInfo
#define KILL as< KILLPICKUPMSG >()->KillPickupInfo
#define SPU ( *as< SHORTPICKUPMSG >() )
#define SRS ( *as< SHORTREGENSLOTMSG >() )
#define STR ( *as< SHORTTRIGGERMSG >() )
#define STV ( *as< SHORTTRIGVARMSG >() )
#define SMN ( *as< SHORTMINEMSG >() )
#define TGL as< TEAMGOALSMSG >()->TeamGoalsInfo
#define SNAP ( *as< SCORESNAPSHOTMSG >() )

const Case cases[] = {
	// every type's valid base is accepted
	OK( MSG_UPDATE, "UPDATE base", ),
	OK( MSG_FUPDATE, "FUPDATE base", ),
	OK( MSG_VERYSHORTUPDATE, "VERYSHORTUPDATE base", ),
	OK( MSG_VERYSHORTFUPDATE, "VERYSHORTFUPDATE base", ),
	OK( MSG_GROUPONLY_VERYSHORTFUPDATE, "GROUPONLY base", ),
	OK( MSG_PRIMBULLPOSDIR, "PRIMBULLPOSDIR base", ),
	OK( MSG_SECBULLPOSDIR, "SECBULLPOSDIR base", ),
	OK( MSG_TITANBITS, "TITANBITS base", ),
	OK( MSG_SHOCKWAVE, "SHOCKWAVE base", ),
	OK( MSG_BGOUPDATE, "BGOUPDATE base", ),
	OK( MSG_SHIPHIT, "SHIPHIT base", ),
	OK( MSG_SHORTSHIPHIT, "SHORTSHIPHIT base", ),
	OK( MSG_SHIPDIED, "SHIPDIED base", ),
	OK( MSG_STATUS, "STATUS base", ),
	OK( MSG_LONGSTATUS, "LONGSTATUS base", ),
	OK( MSG_INIT, "INIT base", ),
	OK( MSG_NETSETTINGS, "NETSETTINGS base", ),
	OK( MSG_SETTIME, "SETTIME base", ),
	OK( MSG_BIKENUM, "BIKENUM base", ),
	OK( MSG_TEXTMSG, "TEXTMSG base", ),
	OK( MSG_DROPPICKUP, "DROPPICKUP base", ),
	OK( MSG_VERYSHORTDROPPICKUP, "VERYSHORTDROPPICKUP base", ),
	OK( MSG_KILLPICKUP, "KILLPICKUP base", ),
	OK( MSG_SHORTPICKUP, "SHORTPICKUP base", ),
	OK( MSG_SHORTREGENSLOT, "SHORTREGENSLOT base", ),
	OK( MSG_SHORTTRIGGER, "SHORTTRIGGER base", ),
	OK( MSG_SHORTTRIGVAR, "SHORTTRIGVAR base", ),
	OK( MSG_SHORTMINE, "SHORTMINE base", ),
	OK( MSG_TEAMGOALS, "TEAMGOALS base", ),
	OK( MSG_YOUQUIT, "YOUQUIT base", ),
	OK( MSG_SHIPHEALTH, "SHIPHEALTH base", ),
	OK( MSG_SCORESNAPSHOT, "SCORESNAPSHOT base", ),

	// ship flags (all five update forms share them; UPDATE and VERYSHORTFUPDATE shown)
	OK( MSG_UPDATE, "UPDATE.Flags max", UPD.Flags = ship_flags( MAXMULTIPLES, MAXPOWERLEVELS - 1, LIMBO_MODE ) ),
	NO( MSG_UPDATE, "UPDATE.Flags orbs", UPD.Flags = ship_flags( MAXMULTIPLES + 1, 0, 0 ), "UPDATE.Flags" ),
	NO( MSG_UPDATE, "UPDATE.Flags power", UPD.Flags = ship_flags( 0, MAXPOWERLEVELS, 0 ), "UPDATE.Flags" ),
	NO( MSG_UPDATE, "UPDATE.Flags mode", UPD.Flags = ship_flags( 0, 0, LIMBO_MODE + 1 ), "UPDATE.Flags" ),
	NO( MSG_VERYSHORTFUPDATE, "VERYSHORTFUPDATE.Flags orbs", VSF.Flags = ship_flags( 15, 0, 0 ), "VERYSHORTFUPDATE.Flags" ),
	NO( MSG_FUPDATE, "FUPDATE.Flags power", FUPD.Flags = ship_flags( 0, 3, 0 ), "FUPDATE.Flags" ),
	NO( MSG_VERYSHORTUPDATE, "VERYSHORTUPDATE.Flags mode", VSU.Flags = ship_flags( 0, 0, 3 ), "VERYSHORTUPDATE.Flags" ),
	NO( MSG_GROUPONLY_VERYSHORTFUPDATE, "GROUPONLY.Flags orbs", GRP.Flags = ship_flags( 9, 0, 0 ), "GROUPONLY.Flags" ),

	// status
	OK( MSG_UPDATE, "UPDATE.Status InitView_9", UPD.Status = STATUS_InitView_9 ),
	OK( MSG_UPDATE, "UPDATE.Status Null (255)", UPD.Status = STATUS_Null ),
	NO( MSG_UPDATE, "UPDATE.Status 253", UPD.Status = 253, "UPDATE.Status" ),
	NO( MSG_UPDATE, "UPDATE.Status 1", UPD.Status = 1, "UPDATE.Status" ),
	NO( MSG_VERYSHORTUPDATE, "VERYSHORTUPDATE.Status InitView_9+1", VSU.Status = STATUS_InitView_9 + 1, "VERYSHORTUPDATE.Status" ),

	// groups
	OK( MSG_UPDATE, "UPDATE.GroupImIn last", UPD.GroupImIn = GROUPS - 1 ),
	NO( MSG_UPDATE, "UPDATE.GroupImIn groups", UPD.GroupImIn = GROUPS, "UPDATE.GroupImIn" ),
	NO( MSG_FUPDATE, "FUPDATE.GroupImIn groups", FUPD.GroupImIn = GROUPS, "FUPDATE.GroupImIn" ),
	NO( MSG_VERYSHORTUPDATE, "VERYSHORTUPDATE.GroupImIn 255", VSU.GroupImIn = 255, "VERYSHORTUPDATE.GroupImIn" ),
	NO( MSG_VERYSHORTFUPDATE, "VERYSHORTFUPDATE.GroupImIn groups", VSF.GroupImIn = GROUPS, "VERYSHORTFUPDATE.GroupImIn" ),
	NO( MSG_GROUPONLY_VERYSHORTFUPDATE, "GROUPONLY.GroupImIn groups", GRP.GroupImIn = GROUPS, "GROUPONLY.GroupImIn" ),

	// fire ids: player weapons, plus the two NME primaries and the enemy secondaries the game also sends
	OK( MSG_FUPDATE, "FUPDATE.Primary last", FUPD.Primary = MAXPRIMARYWEAPONS - 1 ),
	OK( MSG_FUPDATE, "FUPDATE.Primary NME_LIGHTNING", FUPD.Primary = NME_LIGHTNING ),
	OK( MSG_FUPDATE, "FUPDATE.Primary NME_POWERLASER", FUPD.Primary = NME_POWERLASER ),
	NO( MSG_FUPDATE, "FUPDATE.Primary player+1", FUPD.Primary = MAXPRIMARYWEAPONS, "FUPDATE.Primary" ),
	NO( MSG_FUPDATE, "FUPDATE.Primary 255", FUPD.Primary = 255, "FUPDATE.Primary" ),
	OK( MSG_FUPDATE, "FUPDATE.Secondary last", FUPD.Secondary = MAXSECONDARYWEAPONS - 1 ),
	OK( MSG_FUPDATE, "FUPDATE.Secondary ENEMYFIREBALL", FUPD.Secondary = ENEMYFIREBALL ),
	NO( MSG_FUPDATE, "FUPDATE.Secondary ENEMYFIREBALL+1", FUPD.Secondary = ENEMYFIREBALL + 1, "FUPDATE.Secondary" ),
	NO( MSG_VERYSHORTFUPDATE, "VERYSHORTFUPDATE.Primary player+1", VSF.Primary = MAXPRIMARYWEAPONS, "VERYSHORTFUPDATE.Primary" ),
	NO( MSG_VERYSHORTFUPDATE, "VERYSHORTFUPDATE.Secondary 200", VSF.Secondary = 200, "VERYSHORTFUPDATE.Secondary" ),
	NO( MSG_GROUPONLY_VERYSHORTFUPDATE, "GROUPONLY.Primary 20", GRP.Primary = 20, "GROUPONLY.Primary" ),
	NO( MSG_GROUPONLY_VERYSHORTFUPDATE, "GROUPONLY.Secondary 200", GRP.Secondary = 200, "GROUPONLY.Secondary" ),
	OK( MSG_FUPDATE, "FUPDATE.PrimPowerLevel 100", FUPD.PrimPowerLevel = 100 ),
	NO( MSG_FUPDATE, "FUPDATE.PrimPowerLevel 101", FUPD.PrimPowerLevel = 101, "FUPDATE.PrimPowerLevel" ),
	NO( MSG_VERYSHORTFUPDATE, "VERYSHORTFUPDATE.PrimPowerLevel 255", VSF.PrimPowerLevel = 255, "VERYSHORTFUPDATE.PrimPowerLevel" ),
	NO( MSG_GROUPONLY_VERYSHORTFUPDATE, "GROUPONLY.PrimPowerLevel 255", GRP.PrimPowerLevel = 255, "GROUPONLY.PrimPowerLevel" ),

	// floats that become integers or divisors
	NO( MSG_UPDATE, "UPDATE.Pos NaN", UPD.Pos.x = NaN, "UPDATE.floats" ),
	NO( MSG_UPDATE, "UPDATE.Quat 3", UPD.Quat.w = 3.0F, "UPDATE.floats" ),
	NO( MSG_FUPDATE, "FUPDATE.Pos inf", FUPD.Pos.y = INF, "FUPDATE.floats" ),
	OK( MSG_UPDATE, "UPDATE.Pos 1e6", UPD.Pos.z = 1.0e6F ),

	// primary bullets: the sender's own ship only
	NO( MSG_PRIMBULLPOSDIR, "PRIMBULLPOSDIR.OwnerID other", PB.OwnerID = SENDER + 1, "PRIMBULLPOSDIR.Owner" ),
	NO( MSG_PRIMBULLPOSDIR, "PRIMBULLPOSDIR.OwnerType enemy", PB.OwnerType = OWNER_ENEMY, "PRIMBULLPOSDIR.Owner" ),
	OK( MSG_PRIMBULLPOSDIR, "PRIMBULLPOSDIR.Weapon last", PB.Weapon = TOTALPRIMARYWEAPONS - 1 ),
	NO( MSG_PRIMBULLPOSDIR, "PRIMBULLPOSDIR.Weapon total", PB.Weapon = TOTALPRIMARYWEAPONS, "PRIMBULLPOSDIR.Weapon" ),
	NO( MSG_PRIMBULLPOSDIR, "PRIMBULLPOSDIR.Weapon -1", PB.Weapon = -1, "PRIMBULLPOSDIR.Weapon" ),
	NO( MSG_PRIMBULLPOSDIR, "PRIMBULLPOSDIR.Group groups", PB.Group = GROUPS, "PRIMBULLPOSDIR.Group" ),
	OK( MSG_PRIMBULLPOSDIR, "PRIMBULLPOSDIR.PowerLevel last", PB.PowerLevel = MAXPOWERLEVELS - 1 ),
	NO( MSG_PRIMBULLPOSDIR, "PRIMBULLPOSDIR.PowerLevel max", PB.PowerLevel = MAXPOWERLEVELS, "PRIMBULLPOSDIR.PowerLevel" ),
	NO( MSG_PRIMBULLPOSDIR, "PRIMBULLPOSDIR.PowerLevel -1", PB.PowerLevel = -1, "PRIMBULLPOSDIR.PowerLevel" ),
	NO( MSG_PRIMBULLPOSDIR, "PRIMBULLPOSDIR.PLevel 101", PB.PLevel = 101.0F, "PRIMBULLPOSDIR.PLevel" ),
	NO( MSG_PRIMBULLPOSDIR, "PRIMBULLPOSDIR.PLevel NaN", PB.PLevel = NaN, "PRIMBULLPOSDIR.PLevel" ),

	// secondary bullets: the sender's ship, or (host only) another owner kind
	OK( MSG_SECBULLPOSDIR, "SECBULLPOSDIR.Weapon last", SB.Weapon = TOTALSECONDARYWEAPONS - 1 ),
	NO( MSG_SECBULLPOSDIR, "SECBULLPOSDIR.Weapon total", SB.Weapon = TOTALSECONDARYWEAPONS, "SECBULLPOSDIR.Weapon" ),
	NO( MSG_SECBULLPOSDIR, "SECBULLPOSDIR.Weapon -1", SB.Weapon = -1, "SECBULLPOSDIR.Weapon" ),
	NO( MSG_SECBULLPOSDIR, "SECBULLPOSDIR.Owner other ship", SB.Owner = SENDER + 1, "SECBULLPOSDIR.Owner" ),
	NO( MSG_SECBULLPOSDIR, "SECBULLPOSDIR.OwnerType mine, not host", SB.OwnerType = OWNER_MINE, "SECBULLPOSDIR.Owner" ),
	OK_HOST( MSG_SECBULLPOSDIR, "SECBULLPOSDIR.OwnerType mine, host", { SB.OwnerType = OWNER_MINE; SB.Owner = MAXSECONDARYWEAPONBULLETS - 1; SB.Weapon = PINEMISSILE; } ),
	NO_HOST( MSG_SECBULLPOSDIR, "SECBULLPOSDIR.Owner 256, host", { SB.OwnerType = OWNER_MINE; SB.Owner = MAXENEMIES; }, "SECBULLPOSDIR.Owner" ),
	NO_HOST( MSG_SECBULLPOSDIR, "SECBULLPOSDIR.OwnerType 5, host", { SB.OwnerType = OWNER_MINE + 1; }, "SECBULLPOSDIR.Owner" ),
	NO( MSG_SECBULLPOSDIR, "SECBULLPOSDIR.Group groups", SB.Group = GROUPS, "SECBULLPOSDIR.Group" ),
	NO( MSG_SECBULLPOSDIR, "SECBULLPOSDIR.DropDir NaN", SB.DropDir.x = NaN, "SECBULLPOSDIR.floats" ),

	// titan shrapnel
	NO( MSG_TITANBITS, "TITANBITS.Owner other", TB.Owner = SENDER + 1, "TITANBITS.Owner" ),
	NO( MSG_TITANBITS, "TITANBITS.Weapon other", TB.Weapon = TITANSTARSHRAPNEL - 1, "TITANBITS.Weapon" ),
	NO( MSG_TITANBITS, "TITANBITS.Group groups", TB.Group = GROUPS, "TITANBITS.Group" ),
	NO( MSG_TITANBITS, "TITANBITS.Directions inf", TB.Directions[ NUMTITANBITS - 1 ].z = INF, "TITANBITS.Directions" ),

	// shockwave
	NO( MSG_SHOCKWAVE, "SHOCKWAVE.Owner other", SW.Owner = SENDER + 1, "SHOCKWAVE.Owner" ),
	NO( MSG_SHOCKWAVE, "SHOCKWAVE.Group groups", SW.Group = GROUPS, "SHOCKWAVE.Group" ),
	NO( MSG_SHOCKWAVE, "SHOCKWAVE.ShockwaveSize 0", SW.ShockwaveSize = 0.0F, "SHOCKWAVE.ShockwaveSize" ),
	NO( MSG_SHOCKWAVE, "SHOCKWAVE.ShockwaveSize 1001", SW.ShockwaveSize = 1001.0F, "SHOCKWAVE.ShockwaveSize" ),
	NO( MSG_SHOCKWAVE, "SHOCKWAVE.Pos NaN", SW.Pos.x = NaN, "SHOCKWAVE.Pos" ),

	// background objects
	OK( MSG_BGOUPDATE, "BGOUPDATE.BGObject last", BGO.BGObject = MAXBGOBJECTS - 1 ),
	NO( MSG_BGOUPDATE, "BGOUPDATE.BGObject max", BGO.BGObject = MAXBGOBJECTS, "BGOUPDATE.BGObject" ),
	NO( MSG_BGOUPDATE, "BGOUPDATE.Time NaN", BGO.Time = NaN, "BGOUPDATE.Time" ),
	NO( MSG_BGOUPDATE, "BGOUPDATE.Time 1e9", BGO.Time = 1.0e9F, "BGOUPDATE.Time" ),

	// hits
	OK( MSG_SHIPHIT, "SHIPHIT.WeaponType 1", HIT.WeaponType = 1 ),
	NO( MSG_SHIPHIT, "SHIPHIT.WeaponType 2", HIT.WeaponType = 2, "SHIPHIT.WeaponType" ),
	NO( MSG_SHIPHIT, "SHIPHIT.Damage -1", HIT.Damage = -1.0F, "SHIPHIT.Damage" ),
	NO( MSG_SHIPHIT, "SHIPHIT.Damage NaN", HIT.Damage = NaN, "SHIPHIT.Damage" ),
	NO( MSG_SHIPHIT, "SHIPHIT.Force inf", HIT.Force = INF, "SHIPHIT.Force" ),
	NO( MSG_SHIPHIT, "SHIPHIT.Point NaN", HIT.Point.y = NaN, "SHIPHIT.floats" ),
	NO( MSG_SHORTSHIPHIT, "SHORTSHIPHIT.WeaponType 2", SHIT.WeaponType = 2, "SHORTSHIPHIT.WeaponType" ),
	NO( MSG_SHORTSHIPHIT, "SHORTSHIPHIT.Damage 1e6", SHIT.Damage = 1.0e6F, "SHORTSHIPHIT.Damage" ),
	NO( MSG_SHORTSHIPHIT, "SHORTSHIPHIT.Force NaN", SHIT.Force = NaN, "SHORTSHIPHIT.Force" ),

	// deaths: a killer slot, or MAX_PLAYERS for a death no ship caused
	OK( MSG_SHIPDIED, "SHIPDIED.WhoKilledMe last slot", DIED.WhoKilledMe = MAX_PLAYERS - 1 ),
	OK( MSG_SHIPDIED, "SHIPDIED.WhoKilledMe MAX_PLAYERS (no ship)", DIED.WhoKilledMe = MAX_PLAYERS ),
	NO( MSG_SHIPDIED, "SHIPDIED.WhoKilledMe MAX_PLAYERS+1", DIED.WhoKilledMe = MAX_PLAYERS + 1, "SHIPDIED.WhoKilledMe" ),
	NO( MSG_SHIPDIED, "SHIPDIED.WhoKilledMe 255", DIED.WhoKilledMe = 255, "SHIPDIED.WhoKilledMe" ),
	OK( MSG_SHIPDIED, "SHIPDIED.WeaponType 2", DIED.WeaponType = 2 ),
	NO( MSG_SHIPDIED, "SHIPDIED.WeaponType 3", DIED.WeaponType = 3, "SHIPDIED.WeaponType" ),
	NO( MSG_SHIPDIED, "SHIPDIED.Pos NaN", DIED.Pos.x = NaN, "SHIPDIED.Pos" ),

	// status and team
	OK( MSG_STATUS, "STATUS.TeamNumber last", STAT.TeamNumber = MAX_TEAMS - 1 ),
	OK( MSG_STATUS, "STATUS.TeamNumber 255 (no team)", STAT.TeamNumber = 255 ),
	NO( MSG_STATUS, "STATUS.TeamNumber MAX_TEAMS", STAT.TeamNumber = MAX_TEAMS, "STATUS.TeamNumber" ),
	NO( MSG_STATUS, "STATUS.Status 99", STAT.Status = 99, "STATUS.Status" ),
	NO( MSG_LONGSTATUS, "LONGSTATUS.Status 200", LSTAT.Status = 200, "LONGSTATUS.Status" ),
	NO( MSG_LONGSTATUS, "LONGSTATUS.TeamNumber 4", LSTAT.TeamNumber = 4, "LONGSTATUS.TeamNumber" ),

	// game settings
	NO( MSG_INIT, "INIT.GameStatus 138", INIT.GameStatus[ MAX_PLAYERS - 1 ] = STATUS_InitView_9 + 1, "INIT.GameStatus" ),
	NO( MSG_INIT, "INIT.TeamNumber 4", INIT.TeamNumber[3] = 4, "INIT.TeamNumber" ),
	OK( MSG_INIT, "INIT.TeamNumber 3", INIT.TeamNumber[3] = 3 ),
	NO( MSG_INIT, "INIT.PlayerReady 2", INIT.PlayerReady[0] = 2, "INIT.PlayerReady" ),
	OK( MSG_INIT, "INIT.NetUpdateInterval 60", INIT.NetUpdateInterval = 60.0F ),
	OK( MSG_INIT, "INIT.NetUpdateInterval 0.6", INIT.NetUpdateInterval = 0.6F ),
	NO( MSG_INIT, "INIT.NetUpdateInterval 0", INIT.NetUpdateInterval = 0.0F, "INIT.NetUpdateInterval" ),
	NO( MSG_INIT, "INIT.NetUpdateInterval NaN", INIT.NetUpdateInterval = NaN, "INIT.NetUpdateInterval" ),
	NO( MSG_INIT, "INIT.NetUpdateInterval 1e9", INIT.NetUpdateInterval = 1.0e9F, "INIT.NetUpdateInterval" ),
	OK( MSG_INIT, "INIT.CTF_Type 4", INIT.CTF_Type = 4 ),
	// the score tables are the raw bytes of the host's int tables
	OK( MSG_INIT, "INIT.KillStats 300 as an int", { int v = 300; memcpy( &INIT.KillStats[3][4], &v, 4 ); } ),
	OK( MSG_INIT, "INIT.KillStats 1e6 as an int", { int v = 1000000; memcpy( &INIT.KillStats[15][12], &v, 4 ); } ),
	NO( MSG_INIT, "INIT.KillStats 1e6+1 as an int", { int v = 1000001; memcpy( &INIT.KillStats[0][0], &v, 4 ); }, "INIT.KillStats" ),
	NO( MSG_INIT, "INIT.KillStats negative int", INIT.KillStats[15][15] = 0x80, "INIT.KillStats" ),
	NO( MSG_INIT, "INIT.KillCounter -1", { int v = -1; memcpy( &INIT.KillCounter[12], &v, 4 ); }, "INIT.KillCounter" ),
	OK( MSG_INIT, "INIT.BonusStats -50", { int v = -50; memcpy( &INIT.BonusStats[4], &v, 4 ); } ),
	NO( MSG_INIT, "INIT.BonusStats INT_MIN", { int v = -2147483647 - 1; memcpy( &INIT.BonusStats[0], &v, 4 ); }, "INIT.BonusStats" ),
	NO( MSG_INIT, "INIT.CTF_Type 5", INIT.CTF_Type = 5, "INIT.CTF_Type" ),
	NO( MSG_NETSETTINGS, "NETSETTINGS.PacketsPerSecond 0", as< NETSETTINGSMSG >()->PacketsPerSecond = 0.0F, "NETSETTINGS.PacketsPerSecond" ),
	NO( MSG_NETSETTINGS, "NETSETTINGS.PacketsPerSecond -inf", as< NETSETTINGSMSG >()->PacketsPerSecond = -INF, "NETSETTINGS.PacketsPerSecond" ),
	OK( MSG_SETTIME, "SETTIME.Time 1e8", as< SETTIMEMSG >()->TimeInfo.Time = 1.0e8F ),
	NO( MSG_SETTIME, "SETTIME.Time -1", as< SETTIMEMSG >()->TimeInfo.Time = -1.0F, "SETTIME.Time" ),
	NO( MSG_SETTIME, "SETTIME.Time NaN", as< SETTIMEMSG >()->TimeInfo.Time = NaN, "SETTIME.Time" ),
	OK( MSG_BIKENUM, "BIKENUM.BikeNum last", as< BIKENUMMSG >()->BikeNum = MAXBIKETYPES - 1 ),
	NO( MSG_BIKENUM, "BIKENUM.BikeNum max", as< BIKENUMMSG >()->BikeNum = MAXBIKETYPES, "BIKENUM.BikeNum" ),
	OK( MSG_TEXTMSG, "TEXTMSG.TextMsgType SpeechTaunt", as< TEXTMSG >()->TextMsgType = TEXTMSGTYPE_SpeechTaunt ),
	NO( MSG_TEXTMSG, "TEXTMSG.TextMsgType SpeechTaunt+1", as< TEXTMSG >()->TextMsgType = TEXTMSGTYPE_SpeechTaunt + 1, "TEXTMSG.TextMsgType" ),

	// pickups
	OK( MSG_DROPPICKUP, "DROPPICKUP.Type last 1998 (Flag4)", DROP.Type = PICKUP_Flag4 ),
	NO( MSG_DROPPICKUP, "DROPPICKUP.Type Flag4+1", DROP.Type = PICKUP_Flag4 + 1, "DROPPICKUP.Type" ),
	NO( MSG_DROPPICKUP, "DROPPICKUP.Type 99", DROP.Type = PICKUP_StablizerCrystal - 1, "DROPPICKUP.Type" ),
	OK( MSG_DROPPICKUP, "DROPPICKUP.Type first N64", DROP.Type = PICKUP_StablizerCrystal ),
	OK( MSG_DROPPICKUP, "DROPPICKUP.Type last N64", DROP.Type = PICKUP_BlackHoleGunPart4 ),
	NO( MSG_DROPPICKUP, "DROPPICKUP.Type last N64+1", DROP.Type = PICKUP_BlackHoleGunPart4 + 1, "DROPPICKUP.Type" ),
	NO( MSG_DROPPICKUP, "DROPPICKUP.Type MAXPICKUPTYPES", DROP.Type = MAXPICKUPTYPES, "DROPPICKUP.Type" ),
	NO( MSG_DROPPICKUP, "DROPPICKUP.Type -1", DROP.Type = -1, "DROPPICKUP.Type" ),
	NO( MSG_DROPPICKUP, "DROPPICKUP.Group groups", DROP.Group = GROUPS, "DROPPICKUP.Group" ),
	OK( MSG_DROPPICKUP, "DROPPICKUP.TriggerMod last", DROP.TriggerMod = TRIG_MODS - 1 ),
	NO( MSG_DROPPICKUP, "DROPPICKUP.TriggerMod count", DROP.TriggerMod = TRIG_MODS, "DROPPICKUP.TriggerMod" ),
	OK( MSG_DROPPICKUP, "DROPPICKUP.RegenSlot last", DROP.RegenSlot = REGEN_POINTS - 1 ),
	NO( MSG_DROPPICKUP, "DROPPICKUP.RegenSlot count", DROP.RegenSlot = REGEN_POINTS, "DROPPICKUP.RegenSlot" ),
	NO( MSG_DROPPICKUP, "DROPPICKUP.RegenSlot -2", DROP.RegenSlot = -2, "DROPPICKUP.RegenSlot" ),
	NO( MSG_DROPPICKUP, "DROPPICKUP.Speed NaN", DROP.Speed = NaN, "DROPPICKUP.floats" ),
	NO( MSG_DROPPICKUP, "DROPPICKUP.LifeCount inf", DROP.LifeCount = INF, "DROPPICKUP.floats" ),
	OK( MSG_VERYSHORTDROPPICKUP, "VERYSHORTDROPPICKUP.Type last N64", VDROP.Type = PICKUP_BlackHoleGunPart4 ),
	NO( MSG_VERYSHORTDROPPICKUP, "VERYSHORTDROPPICKUP.Type 66", VDROP.Type = 66, "VERYSHORTDROPPICKUP.Type" ),
	NO( MSG_VERYSHORTDROPPICKUP, "VERYSHORTDROPPICKUP.Type 128", VDROP.Type = 128, "VERYSHORTDROPPICKUP.Type" ),
	NO( MSG_VERYSHORTDROPPICKUP, "VERYSHORTDROPPICKUP.Group groups", VDROP.Group = GROUPS, "VERYSHORTDROPPICKUP.Group" ),
	NO( MSG_VERYSHORTDROPPICKUP, "VERYSHORTDROPPICKUP.TriggerMod count", VDROP.TriggerMod = TRIG_MODS, "VERYSHORTDROPPICKUP.TriggerMod" ),
	OK( MSG_VERYSHORTDROPPICKUP, "VERYSHORTDROPPICKUP.RegenSlot last", VDROP.RegenSlot = REGEN_POINTS - 1 ),
	NO( MSG_VERYSHORTDROPPICKUP, "VERYSHORTDROPPICKUP.RegenSlot count", VDROP.RegenSlot = REGEN_POINTS, "VERYSHORTDROPPICKUP.RegenSlot" ),
	NO( MSG_VERYSHORTDROPPICKUP, "VERYSHORTDROPPICKUP.Speed NaN", VDROP.Speed = NaN, "VERYSHORTDROPPICKUP.floats" ),
	OK( MSG_KILLPICKUP, "KILLPICKUP.Owner none", KILL.Owner = INDEX_NONE ),
	OK( MSG_KILLPICKUP, "KILLPICKUP.Owner last", KILL.Owner = MAX_PLAYERS - 1 ),
	NO( MSG_KILLPICKUP, "KILLPICKUP.Owner MAX_PLAYERS", KILL.Owner = MAX_PLAYERS, "KILLPICKUP.Owner" ),
	OK( MSG_KILLPICKUP, "KILLPICKUP.Style 1", KILL.Style = 1 ),
	NO( MSG_KILLPICKUP, "KILLPICKUP.Style 2", KILL.Style = 2, "KILLPICKUP.Style" ),
	NO( MSG_KILLPICKUP, "KILLPICKUP.Style -1", KILL.Style = -1, "KILLPICKUP.Style" ),

	// late-join pickup list (each entry)
	NO( MSG_SHORTPICKUP, "SHORTPICKUP.Type 46", SPU.ShortPickup[0].Type = PICKUP_Flag4 + 1, "SHORTPICKUP.Type" ),
	OK( MSG_SHORTPICKUP, "SHORTPICKUP.Type N64", SPU.ShortPickup[0].Type = PICKUP_BlackHoleGunPart1 ),
	NO( MSG_SHORTPICKUP, "SHORTPICKUP.Group -1", SPU.ShortPickup[0].Group = -1, "SHORTPICKUP.Group" ),
	NO( MSG_SHORTPICKUP, "SHORTPICKUP.Group groups", SPU.ShortPickup[0].Group = GROUPS, "SHORTPICKUP.Group" ),
	OK( MSG_SHORTPICKUP, "SHORTPICKUP.Owner none", SPU.ShortPickup[0].Owner = INDEX_NONE ),
	NO( MSG_SHORTPICKUP, "SHORTPICKUP.Owner MAX_PLAYERS", SPU.ShortPickup[0].Owner = MAX_PLAYERS, "SHORTPICKUP.Owner" ),
	OK( MSG_SHORTPICKUP, "SHORTPICKUP.RegenSlot last", SPU.ShortPickup[0].RegenSlot = REGEN_POINTS - 1 ),
	NO( MSG_SHORTPICKUP, "SHORTPICKUP.RegenSlot count", SPU.ShortPickup[0].RegenSlot = REGEN_POINTS, "SHORTPICKUP.RegenSlot" ),
	NO( MSG_SHORTPICKUP, "SHORTPICKUP.RegenSlot -2", SPU.ShortPickup[0].RegenSlot = -2, "SHORTPICKUP.RegenSlot" ),
	NO( MSG_SHORTPICKUP, "SHORTPICKUP.TriggerMod count", SPU.ShortPickup[0].TriggerMod = TRIG_MODS, "SHORTPICKUP.TriggerMod" ),
	NO( MSG_SHORTPICKUP, "SHORTPICKUP last entry checked", { SPU.HowManyPickups = MAXGENPICKUPCOUNT; SPU.ShortPickup[ MAXGENPICKUPCOUNT - 1 ].Group = GROUPS; }, "SHORTPICKUP.Group" ),
	OK( MSG_SHORTPICKUP, "SHORTPICKUP entries past HowMany ignored", SPU.ShortPickup[1].Group = GROUPS ),
	OK( MSG_SHORTPICKUP, "SHORTPICKUP expected section", SPU.Pickups = SECTIONS_LEFT ),
	NO( MSG_SHORTPICKUP, "SHORTPICKUP.LifeCount NaN", SPU.ShortPickup[0].LifeCount = NaN, "SHORTPICKUP.floats" ),

	// late-join regen slots: the expected section must fit RegenPoints[]
	OK( MSG_SHORTREGENSLOT, "SHORTREGENSLOT last section full", SRS.HowManyRegenSlots = REGEN_POINTS - MAXGENREGENSLOTCOUNT ),
	NO( MSG_SHORTREGENSLOT, "SHORTREGENSLOT last section +1", SRS.HowManyRegenSlots = REGEN_POINTS - MAXGENREGENSLOTCOUNT + 1, "SHORTREGENSLOT.RegenSlots" ),
	NO( MSG_SHORTREGENSLOT, "SHORTREGENSLOT HowMany 255", SRS.HowManyRegenSlots = 255, "SHORTREGENSLOT.RegenSlots" ),
	OK( MSG_SHORTREGENSLOT, "SHORTREGENSLOT other section ignored", { SRS.RegenSlots = SECTIONS_LEFT + 1; SRS.HowManyRegenSlots = 255; } ),
	OK( MSG_SHORTREGENSLOT, "SHORTREGENSLOT.Type none", { SRS.ShortRegenSlot[0].Type = INDEX_NONE; SRS.ShortRegenSlot[0].Group = 999; } ),
	NO( MSG_SHORTREGENSLOT, "SHORTREGENSLOT.Type max", SRS.ShortRegenSlot[0].Type = MAXPICKUPTYPES, "SHORTREGENSLOT.Type" ),
	NO( MSG_SHORTREGENSLOT, "SHORTREGENSLOT.Type 50", SRS.ShortRegenSlot[0].Type = 50, "SHORTREGENSLOT.Type" ),
	NO( MSG_SHORTREGENSLOT, "SHORTREGENSLOT.Group groups", SRS.ShortRegenSlot[0].Group = GROUPS, "SHORTREGENSLOT.Group" ),
	NO( MSG_SHORTREGENSLOT, "SHORTREGENSLOT.Status 4", SRS.ShortRegenSlot[0].Status = 4, "SHORTREGENSLOT.Status" ),
	NO( MSG_SHORTREGENSLOT, "SHORTREGENSLOT.Status -1", SRS.ShortRegenSlot[0].Status = -1, "SHORTREGENSLOT.Status" ),
	NO( MSG_SHORTREGENSLOT, "SHORTREGENSLOT.GenType 3", SRS.ShortRegenSlot[0].GenType = 3, "SHORTREGENSLOT.GenType" ),
	NO( MSG_SHORTREGENSLOT, "SHORTREGENSLOT.RegenType 3", SRS.ShortRegenSlot[0].RegenType = 3, "SHORTREGENSLOT.RegenType" ),
	NO( MSG_SHORTREGENSLOT, "SHORTREGENSLOT.TriggerMod count", SRS.ShortRegenSlot[0].TriggerMod = TRIG_MODS, "SHORTREGENSLOT.TriggerMod" ),
	NO( MSG_SHORTREGENSLOT, "SHORTREGENSLOT.Wait NaN", SRS.ShortRegenSlot[0].Wait = NaN, "SHORTREGENSLOT.floats" ),

	// late-join triggers and trigger variables: the section must fit
	OK( MSG_SHORTTRIGGER, "SHORTTRIGGER last section full", STR.HowManyTriggers = TRIGGERS - MAXGENTRIGGERCOUNT ),
	NO( MSG_SHORTTRIGGER, "SHORTTRIGGER last section +1", STR.HowManyTriggers = TRIGGERS - MAXGENTRIGGERCOUNT + 1, "SHORTTRIGGER.Triggers" ),
	OK( MSG_SHORTTRIGVAR, "SHORTTRIGVAR last section full", STV.HowManyTrigVars = TRIG_VARS - MAXGENTRIGVARCOUNT ),
	NO( MSG_SHORTTRIGVAR, "SHORTTRIGVAR last section +1", STV.HowManyTrigVars = TRIG_VARS - MAXGENTRIGVARCOUNT + 1, "SHORTTRIGVAR.TrigVars" ),

	// late-join mines
	OK( MSG_SHORTMINE, "SHORTMINE expected section", SMN.Mines = SECTIONS_LEFT ),
	NO( MSG_SHORTMINE, "SHORTMINE.Owner MAX_PLAYERS", SMN.ShortMine[0].Owner = MAX_PLAYERS, "SHORTMINE.Owner" ),
	OK( MSG_SHORTMINE, "SHORTMINE.Weapon last mine", SMN.ShortMine[0].Weapon = SPIDERMINE ),
	NO( MSG_SHORTMINE, "SHORTMINE.Weapon before mines", SMN.ShortMine[0].Weapon = PURGEMINE - 1, "SHORTMINE.Weapon" ),
	NO( MSG_SHORTMINE, "SHORTMINE.Weapon after mines", SMN.ShortMine[0].Weapon = SPIDERMINE + 1, "SHORTMINE.Weapon" ),
	NO( MSG_SHORTMINE, "SHORTMINE.Group groups", SMN.ShortMine[0].Group = GROUPS, "SHORTMINE.Group" ),
	NO( MSG_SHORTMINE, "SHORTMINE.LifeCount NaN", SMN.ShortMine[0].LifeCount = NaN, "SHORTMINE.floats" ),

	// late-join score snapshot: the piece's rows, then each value
	OK( MSG_SCORESNAPSHOT, "SCORESNAPSHOT last piece", { SNAP.Piece = SCORE_SNAPSHOT_PIECES - 1; SNAP.Rows = MAX_PLAYERS + 1 - ( SCORE_SNAPSHOT_PIECES - 1 ) * SCORE_SNAPSHOT_ROWS; } ),
	NO( MSG_SCORESNAPSHOT, "SCORESNAPSHOT.Piece count", SNAP.Piece = SCORE_SNAPSHOT_PIECES, "SCORESNAPSHOT.Piece" ),
	NO( MSG_SCORESNAPSHOT, "SCORESNAPSHOT.Piece 255", SNAP.Piece = 255, "SCORESNAPSHOT.Piece" ),
	NO( MSG_SCORESNAPSHOT, "SCORESNAPSHOT.Rows too many", { SNAP.Piece = SCORE_SNAPSHOT_PIECES - 1; SNAP.Rows = SCORE_SNAPSHOT_ROWS; }, "SCORESNAPSHOT.Rows" ),
	NO( MSG_SCORESNAPSHOT, "SCORESNAPSHOT.Rows short", SNAP.Rows = 1, "SCORESNAPSHOT.Rows" ),
	OK( MSG_SCORESNAPSHOT, "SCORESNAPSHOT.KillStats 1e6", SNAP.KillStats[5][16] = 1000000 ),
	NO( MSG_SCORESNAPSHOT, "SCORESNAPSHOT.KillStats 1e6+1", SNAP.KillStats[5][16] = 1000001, "SCORESNAPSHOT.KillStats" ),
	NO( MSG_SCORESNAPSHOT, "SCORESNAPSHOT.KillStats -1", SNAP.KillStats[0][0] = -1, "SCORESNAPSHOT.KillStats" ),
	OK( MSG_SCORESNAPSHOT, "SCORESNAPSHOT.BonusStats -1e6", SNAP.BonusStats[3] = -1000000 ),
	NO( MSG_SCORESNAPSHOT, "SCORESNAPSHOT.BonusStats -1e6-1", SNAP.BonusStats[3] = -1000001, "SCORESNAPSHOT.BonusStats" ),
	NO( MSG_SCORESNAPSHOT, "SCORESNAPSHOT.KillCounter -1", SNAP.KillCounter[0] = -1, "SCORESNAPSHOT.KillCounter" ),
	OK( MSG_SCORESNAPSHOT, "SCORESNAPSHOT rows past Rows unchecked", { SNAP.Piece = SCORE_SNAPSHOT_PIECES - 1; SNAP.Rows = MAX_PLAYERS + 1 - ( SCORE_SNAPSHOT_PIECES - 1 ) * SCORE_SNAPSHOT_ROWS; SNAP.KillStats[ SCORE_SNAPSHOT_ROWS - 1 ][0] = -5; } ),

	// CTF goals
	OK( MSG_TEAMGOALS, "TEAMGOALS.TeamGoals last", TGL.TeamGoals[ MAX_TEAMS - 1 ] = GOALS - 1 ),
	NO( MSG_TEAMGOALS, "TEAMGOALS.TeamGoals count", TGL.TeamGoals[0] = GOALS, "TEAMGOALS.TeamGoals" ),
};

int run_case( const Case & c )
{
	base( c.type );
	c.set();
	const char * got = MsgCheckFields( msg, level_limits( c.from_host ) );
	bool pass = ( got == nullptr && c.expect == nullptr ) ||
		( got != nullptr && c.expect != nullptr && strcmp( got, c.expect ) == 0 );
	if( !pass )
		printf( "FAIL %-50s expected %s, got %s\n", c.what, c.expect ? c.expect : "accept", got ? got : "accept" );
	return pass ? 0 : 1;
}

// the limits without a level (none loaded, or one still loading)
MsgCheckLimits no_level_limits()
{
	MsgCheckLimits l = level_limits();
	l.groups = MAXGROUPS;
	l.regen_points = -1;
	l.trig_mods = INDEX_NONE;
	l.triggers = -1;
	l.trig_vars = -1;
	l.goals = 0;
	l.pickup_sections_left = l.regen_sections_left = l.mine_sections_left = 0;
	l.trigger_sections_left = l.trigvar_sections_left = 0;
	return l;
}

int expect( const char * what, const char * want )
{
	const char * got = MsgCheckFields( msg, no_level_limits() );
	bool pass = ( got == nullptr && want == nullptr ) || ( got && want && strcmp( got, want ) == 0 );
	if( !pass )
		printf( "FAIL (no level) %-40s expected %s, got %s\n", what, want ? want : "accept", got ? got : "accept" );
	return pass ? 0 : 1;
}

// queued messages are checked again when replayed; the lists never come without a level
int run_no_level( int & n )
{
	int fails = 0;
	base( MSG_TEAMGOALS ); fails += expect( "TEAMGOALS with no goals", "TEAMGOALS.(no goals loaded)" );
	base( MSG_DROPPICKUP ); as< DROPPICKUPMSG >()->PickupInfo.Group = MAXGROUPS - 1;
	as< DROPPICKUPMSG >()->PickupInfo.TriggerMod = 1000; as< DROPPICKUPMSG >()->PickupInfo.RegenSlot = 1000;
	fails += expect( "DROPPICKUP group/mod/slot for a level not loaded", nullptr );
	base( MSG_DROPPICKUP ); as< DROPPICKUPMSG >()->PickupInfo.Group = MAXGROUPS;
	fails += expect( "DROPPICKUP group MAXGROUPS", "DROPPICKUP.Group" );
	base( MSG_DROPPICKUP ); as< DROPPICKUPMSG >()->PickupInfo.RegenSlot = -2;
	fails += expect( "DROPPICKUP regen slot -2", "DROPPICKUP.RegenSlot" );
	base( MSG_SHORTREGENSLOT ); as< SHORTREGENSLOTMSG >()->RegenSlots = 0;
	fails += expect( "SHORTREGENSLOT section 0, none expected", "SHORTREGENSLOT.RegenSlots" );
	base( MSG_SHORTTRIGGER ); as< SHORTTRIGGERMSG >()->Triggers = 0;
	fails += expect( "SHORTTRIGGER section 0, none expected", "SHORTTRIGGER.Triggers" );
	base( MSG_SHORTPICKUP ); as< SHORTPICKUPMSG >()->Pickups = 0;
	fails += expect( "SHORTPICKUP section 0, none expected", "SHORTPICKUP.Pickups" );
	base( MSG_SHORTPICKUP ); as< SHORTPICKUPMSG >()->Pickups = 0; as< SHORTPICKUPMSG >()->HowManyPickups = 0;
	fails += expect( "SHORTPICKUP empty section 0 (the end marker)", nullptr );
	base( MSG_SHORTPICKUP ); as< SHORTPICKUPMSG >()->Pickups = 3; as< SHORTPICKUPMSG >()->ShortPickup[0].RegenSlot = 0;
	fails += expect( "SHORTPICKUP regen slot with no table", "SHORTPICKUP.RegenSlot" );
	base( MSG_SHORTMINE ); as< SHORTMINEMSG >()->Mines = 0;
	fails += expect( "SHORTMINE section 0, none expected", "SHORTMINE.Mines" );
	n += 10;
	return fails;
}

} // namespace

u_int32_t & ship_flags( BYTE type )
{
	switch( type )
	{
	case MSG_UPDATE: return as< UPDATEMSG >()->ShortGlobalShip.Flags;
	case MSG_FUPDATE: return as< FUPDATEMSG >()->ShortGlobalShip.Flags;
	case MSG_VERYSHORTUPDATE: return as< VERYSHORTUPDATEMSG >()->ShortGlobalShip.Flags;
	case MSG_VERYSHORTFUPDATE: return as< VERYSHORTFUPDATEMSG >()->ShortGlobalShip.Flags;
	default: return as< GROUPONLY_VERYSHORTFUPDATEMSG >()->ShortGlobalShip.Flags;
	}
}

/* MsgClearForeignHostClaim: in the five ship updates SHIP_IsHost stays only
 * when the message came from the host's connection; no other bit or byte
 * changes, and no other message is touched. */
int run_host_claims( int & n )
{
	const BYTE updates[] = { MSG_UPDATE, MSG_FUPDATE, MSG_VERYSHORTUPDATE, MSG_VERYSHORTFUPDATE,
		MSG_GROUPONLY_VERYSHORTFUPDATE };
	constexpr u_int32_t OTHER = 0x0000F00Fu;		// bits around SHIP_IsHost (bit 11)
	static_assert( ( OTHER & SHIP_IsHost ) == 0, "OTHER leaves the host bit out" );
	static BYTE expected[ sizeof( msg ) ];
	int fails = 0;
	for( BYTE type : updates )
	{
		for( int c = 0; c < 3; c++ )
		{
			bool claim = c != 2, from_host = c == 0;
			base( type );
			memset( msg + 2, 0xA5, 64 );
			ship_flags( type ) = OTHER | ( claim ? (u_int32_t) SHIP_IsHost : 0u );
			memcpy( expected, msg, sizeof( msg ) );
			bool cleared = claim && !from_host;
			if( cleared )
			{
				u_int32_t * f = (u_int32_t *)( expected + ( (BYTE *) &ship_flags( type ) - msg ) );
				*f &= ~(u_int32_t) SHIP_IsHost;
			}
			bool got = MsgClearForeignHostClaim( msg, from_host );
			if( got != cleared || memcmp( msg, expected, sizeof( msg ) ) )
			{
				printf( "FAIL host claim in type 0x%02x (%s, %s): %s\n", type, claim ? "claimed" : "not claimed",
					from_host ? "from the host" : "from a peer", got != cleared ? "wrong result" : "wrong bytes" );
				fails++;
			}
			n++;
		}
	}
	// every other type, all bits set, from a peer: untouched
	for( int type = 0; type < 256; type++ )
	{
		bool update = false;
		for( BYTE u : updates )
			update = update || u == type;
		if( update )
			continue;
		memset( msg, 0xFF, sizeof( msg ) );
		msg[0] = (BYTE) type;
		memcpy( expected, msg, sizeof( msg ) );
		if( MsgClearForeignHostClaim( msg, false ) || memcmp( msg, expected, sizeof( msg ) ) )
		{
			printf( "FAIL host claim: type 0x%02x changed\n", type );
			fails++;
		}
	}
	n++;
	return fails;
}

int main()
{
	int fails = 0;
	int n = (int)( sizeof( cases ) / sizeof( cases[0] ) );
	for( int i = 0; i < n; i++ )
		fails += run_case( cases[i] );
	fails += run_no_level( n );
	fails += run_host_claims( n );

	// the 30 named STATUS_* values of main.h and InitView_0..9, nothing else
	int statuses = 0;
	for( int s = 0; s < 256; s++ )
		statuses += MsgCheckStatus( s ) ? 1 : 0;
	if( statuses != 40 || !MsgCheckStatus( STATUS_Null ) || !MsgCheckStatus( STATUS_InitView_0 ) || MsgCheckStatus( STATUS_InitView_9 + 1 ) )
	{
		printf( "FAIL %d valid statuses, expected 40\n", statuses );
		fails++;
	}
	n++;

	printf( "test_net_check: %d/%d cases passed\n", n - fails, n );
	return fails ? 1 : 0;
}
