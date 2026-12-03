/* msg_check.cpp -- range checks on the body of a received game message
 *
 * See msg_check.h. Every accept range below is the range this game sends,
 * with its sentinels; the comment beside each check names the array or
 * conversion the field reaches in the handlers. A float is checked when the
 * handlers convert it to an integer or divide by it (NaN and huge values are
 * undefined there); the bounds are generous, far beyond any level.
 */

#include "net/msg_check.h"
#include "net/score_snapshot.h"

namespace {

constexpr float POS_MAX = 1.0e6F;		// world coordinates
constexpr float VEC_MAX = 1.0e4F;		// directions, offsets, movement
constexpr float ANGLE_MAX = 1.0e3F;		// degrees per frame (sent within +-45)
constexpr float QUAT_MAX = 2.0F;		// unit quaternion components
constexpr float DAMAGE_MAX = 1.0e5F;
constexpr float FORCE_MAX = 1.0e3F;
constexpr float TIME_MAX = 1.0e8F;		// countdown / animation time
constexpr float SPEED_MAX = 1.0e4F;
constexpr float LIFE_MAX = 1.0e8F;
constexpr float SHOCKWAVE_MAX = 1.0e3F;
constexpr float POWER_LEVEL_MAX = 100.0F;	// Trojax charge
constexpr float UPDATE_INTERVAL_MIN = 0.5F;	// 60 / packets per second (1..100 on the slider)
constexpr float UPDATE_INTERVAL_MAX = 61.0F;
constexpr int MAX_SHIP_MODE = LIMBO_MODE;	// NORMAL, DEATH, LIMBO
constexpr int TEAM_NONE = 255;				// TeamNumber of a player on no team
constexpr int MAX_CTF_TYPE = 4;				// CTF_STANDARD .. CTF_ONE_TOUCH
constexpr int REGEN_CHUNK = MAXGENREGENSLOTCOUNT;
constexpr int TRIGGER_CHUNK = MAXGENTRIGGERCOUNT;
constexpr int TRIGVAR_CHUNK = MAXGENTRIGVARCOUNT;
constexpr int PU_REGENSTAT_MAX = 3;			// Free, Used, TrigGen, TimeGen
constexpr int PU_GENTYPE_MAX = 2;
constexpr int PU_REGENTYPE_MAX = 2;
constexpr int KILLPICKUP_STYLE_MAX = 1;		// Immediate, Disappear
constexpr int SCORE_MAX = 1000000;			// kills, a kill run, bonus points (either sign)
constexpr int NO_REGEN_SLOT = -1;
constexpr int NO_REGEN_SLOT_SHORT = 255;	// VERYSHORTPICKUPINFO's "none" (-1 as a BYTE)

bool finite( float f )
{
	return __builtin_isfinite( f );
}

bool within( float f, float max )
{
	return finite( f ) && f <= max && f >= -max;
}

bool vec_within( const VECTOR & v, float max )
{
	return within( v.x, max ) && within( v.y, max ) && within( v.z, max );
}

bool quat_within( const QUAT & q )
{
	return within( q.w, QUAT_MAX ) && within( q.x, QUAT_MAX ) && within( q.y, QUAT_MAX ) && within( q.z, QUAT_MAX );
}

bool group_ok( int group, const MsgCheckLimits & l )
{
	return group >= 0 && group < l.groups;
}

bool trig_mod_ok( u_int16_t mod, const MsgCheckLimits & l )
{
	return mod == INDEX_NONE || mod < l.trig_mods;	// becomes &TrigMods[mod]
}

bool pickup_type_ok( int type, const MsgCheckLimits & l )
{
	// PickupAttribs[], NumPickupType[], the names
	return ( type >= 0 && type < l.pickup_types ) || ( type >= l.pickup_n64_first && type <= l.pickup_n64_last );
}

bool team_ok( int team )
{
	return team < MAX_TEAMS || team == TEAM_NONE;	// TeamName[], TeamCol[]
}

// Flags as BuildShipFlags packs them
bool ship_flags_ok( u_int32_t flags, const MsgCheckLimits & l )
{
	int multiples = ( flags >> SHIP_NumMultiples_Bit1 ) & 15;	// OrbModels[MAXMULTIPLES]
	int power = ( flags >> SHIP_PowerLevel_Bit1 ) & 3;			// [MAXPOWERLEVELS] tables
	int mode = ( flags >> SHIP_Mode_Bit1 ) & 3;
	return multiples <= MAXMULTIPLES && power < l.power_levels && mode <= MAX_SHIP_MODE;
}

bool primary_fire_ok( int p, const MsgCheckLimits & l )
{
	return ( p >= 0 && p < l.player_primaries ) || p == l.primary_fire_alt1 || p == l.primary_fire_alt2;
}

bool secondary_fire_ok( int s, const MsgCheckLimits & l )
{
	return ( s >= 0 && s < l.player_secondaries ) || ( s >= l.secondary_fire_first && s <= l.secondary_fire_last );
}

/* A pickup's regen point: none, or a slot of RegenPoints[] (written when the
 * pickup is created). With no level loaded the slot is checked when the
 * queued pickup is created (PickupPool::init_one bounds it by
 * NumRegenPoints), so only the negative values are refused here. */
bool regen_slot_ok( int slot, const MsgCheckLimits & l )
{
	if( slot == NO_REGEN_SLOT )
		return true;
	return slot >= 0 && ( l.regen_points < 0 || slot < l.regen_points );
}

/* the late-join lists: when the message is the section this machine waits
 * for (counter == what it still expects), the section must exist and its
 * entries must fit the table they are written into */
bool section_ok( int msg_counter, int left, int how_many, int chunk, int table )
{
	if( msg_counter != left )
		return true;		// not the expected section: the handler ignores it
	if( left < 1 )
		return false;		// nothing more expected: the counter would wrap
	return ( left - 1 ) * chunk + how_many <= table;
}

/* the pickup and mine lists are created as new objects, not written at an
 * offset: only the counter must not wrap (a list sent while none is
 * expected would be applied and the counter left at 255) */
bool list_section_ok( int msg_counter, int left, int how_many )
{
	return msg_counter != left || how_many == 0 || left >= 1;
}

const char * check_update( const BYTE * msg, const MsgCheckLimits & l )
{
	const SHORTGLOBALSHIP & s = ( (const UPDATEMSG *) msg )->ShortGlobalShip;
	if( !ship_flags_ok( s.Flags, l ) ) return "UPDATE.Flags";
	if( !MsgCheckStatus( s.Status ) ) return "UPDATE.Status";
	if( !group_ok( s.GroupImIn, l ) ) return "UPDATE.GroupImIn";
	if( !vec_within( s.Pos, POS_MAX ) || !vec_within( s.Move_Off, VEC_MAX ) || !vec_within( s.Angle, ANGLE_MAX ) || !quat_within( s.Quat ) )
		return "UPDATE.floats";
	return nullptr;
}

const char * check_fupdate( const BYTE * msg, const MsgCheckLimits & l )
{
	const FSHORTGLOBALSHIP & s = ( (const FUPDATEMSG *) msg )->ShortGlobalShip;
	if( !ship_flags_ok( s.Flags, l ) ) return "FUPDATE.Flags";
	if( !group_ok( s.GroupImIn, l ) ) return "FUPDATE.GroupImIn";
	if( !primary_fire_ok( s.Primary, l ) ) return "FUPDATE.Primary";
	if( !secondary_fire_ok( s.Secondary, l ) ) return "FUPDATE.Secondary";
	if( s.PrimPowerLevel > POWER_LEVEL_MAX ) return "FUPDATE.PrimPowerLevel";
	if( !vec_within( s.Pos, POS_MAX ) || !vec_within( s.Move_Off, VEC_MAX ) || !vec_within( s.Angle, ANGLE_MAX ) || !quat_within( s.Quat ) )
		return "FUPDATE.floats";
	return nullptr;
}

const char * check_veryshortupdate( const BYTE * msg, const MsgCheckLimits & l )
{
	const VERYSHORTGLOBALSHIP & s = ( (const VERYSHORTUPDATEMSG *) msg )->ShortGlobalShip;
	if( !ship_flags_ok( s.Flags, l ) ) return "VERYSHORTUPDATE.Flags";
	if( !MsgCheckStatus( s.Status ) ) return "VERYSHORTUPDATE.Status";
	if( !group_ok( s.GroupImIn, l ) ) return "VERYSHORTUPDATE.GroupImIn";
	return nullptr;
}

const char * check_veryshortfupdate( const BYTE * msg, const MsgCheckLimits & l )
{
	const FVERYSHORTGLOBALSHIP & s = ( (const VERYSHORTFUPDATEMSG *) msg )->ShortGlobalShip;
	if( !ship_flags_ok( s.Flags, l ) ) return "VERYSHORTFUPDATE.Flags";
	if( !group_ok( s.GroupImIn, l ) ) return "VERYSHORTFUPDATE.GroupImIn";
	if( !primary_fire_ok( s.Primary, l ) ) return "VERYSHORTFUPDATE.Primary";
	if( !secondary_fire_ok( s.Secondary, l ) ) return "VERYSHORTFUPDATE.Secondary";
	if( s.PrimPowerLevel > POWER_LEVEL_MAX ) return "VERYSHORTFUPDATE.PrimPowerLevel";
	return nullptr;
}

const char * check_grouponly( const BYTE * msg, const MsgCheckLimits & l )
{
	const GROUPONLY_FVERYSHORTGLOBALSHIP & s = ( (const GROUPONLY_VERYSHORTFUPDATEMSG *) msg )->ShortGlobalShip;
	if( !ship_flags_ok( s.Flags, l ) ) return "GROUPONLY.Flags";
	if( !group_ok( s.GroupImIn, l ) ) return "GROUPONLY.GroupImIn";
	if( !primary_fire_ok( s.Primary, l ) ) return "GROUPONLY.Primary";
	if( !secondary_fire_ok( s.Secondary, l ) ) return "GROUPONLY.Secondary";
	if( s.PrimPowerLevel > POWER_LEVEL_MAX ) return "GROUPONLY.PrimPowerLevel";
	return nullptr;
}

const char * check_primbull( const BYTE * msg, const MsgCheckLimits & l )
{
	const PRIMBULLPOSDIR & b = ( (const PRIMBULLPOSDIRMSG *) msg )->PrimBullPosDir;
	if( b.OwnerType != l.owner_ship || b.OwnerID != l.sender ) return "PRIMBULLPOSDIR.Owner";	// Ships[OwnerID], killer slot
	if( b.Weapon < 0 || b.Weapon >= l.primary_weapons ) return "PRIMBULLPOSDIR.Weapon";		// PrimaryWeaponAttribs[]
	if( !group_ok( b.Group, l ) ) return "PRIMBULLPOSDIR.Group";
	if( b.PowerLevel < 0 || b.PowerLevel >= l.power_levels ) return "PRIMBULLPOSDIR.PowerLevel";
	if( !finite( b.PLevel ) || b.PLevel < 0.0F || b.PLevel > POWER_LEVEL_MAX ) return "PRIMBULLPOSDIR.PLevel";
	if( !vec_within( b.Pos, POS_MAX ) || !vec_within( b.Offset, VEC_MAX ) || !vec_within( b.Dir, VEC_MAX ) || !vec_within( b.Up, VEC_MAX ) )
		return "PRIMBULLPOSDIR.floats";
	return nullptr;
}

const char * check_secbull( const BYTE * msg, const MsgCheckLimits & l )
{
	const SECBULLPOSDIR & b = ( (const SECBULLPOSDIRMSG *) msg )->SecBullPosDir;
	if( b.Weapon < 0 || b.Weapon >= l.secondary_weapons ) return "SECBULLPOSDIR.Weapon";	// SecondaryWeaponAttribs[]
	if( b.OwnerType == l.owner_ship )
	{
		if( b.Owner != l.sender ) return "SECBULLPOSDIR.Owner";
	}
	// a pine missile from a mine no ship owns comes from the host
	else if( !l.from_host || b.Owner >= l.enemies || b.OwnerType >= l.owner_kinds ) return "SECBULLPOSDIR.Owner";
	if( !group_ok( b.Group, l ) ) return "SECBULLPOSDIR.Group";
	if( !vec_within( b.Pos, POS_MAX ) || !vec_within( b.Offset, VEC_MAX ) || !vec_within( b.Dir, VEC_MAX ) ||
		!vec_within( b.UpVector, VEC_MAX ) || !vec_within( b.DropDir, VEC_MAX ) )
		return "SECBULLPOSDIR.floats";
	return nullptr;
}

const char * check_titanbits( const BYTE * msg, const MsgCheckLimits & l )
{
	const TITANBITS & b = ( (const TITANBITSMSG *) msg )->TitanBits;
	if( b.OwnerType != l.owner_ship || b.Owner != l.sender ) return "TITANBITS.Owner";
	if( b.Weapon != l.titan_shrapnel ) return "TITANBITS.Weapon";
	if( !group_ok( b.Group, l ) ) return "TITANBITS.Group";
	if( !vec_within( b.Pos, POS_MAX ) || !vec_within( b.Offset, VEC_MAX ) || !vec_within( b.UpVector, VEC_MAX ) || !vec_within( b.DropDir, VEC_MAX ) )
		return "TITANBITS.floats";
	for( int i = 0; i < NUMTITANBITS; i++ )
		if( !vec_within( b.Directions[i], VEC_MAX ) )
			return "TITANBITS.Directions";
	return nullptr;
}

const char * check_shockwave( const BYTE * msg, const MsgCheckLimits & l )
{
	const SHOCKWAVEINFO & s = ( (const SHOCKWAVEMSG *) msg )->ShockwaveInfo;
	if( s.Owner != l.sender ) return "SHOCKWAVE.Owner";		// HitMe killer slot
	if( !group_ok( s.Group, l ) ) return "SHOCKWAVE.Group";
	if( !finite( s.ShockwaveSize ) || s.ShockwaveSize <= 0.0F || s.ShockwaveSize > SHOCKWAVE_MAX ) return "SHOCKWAVE.ShockwaveSize";
	if( !vec_within( s.Pos, POS_MAX ) ) return "SHOCKWAVE.Pos";
	return nullptr;
}

const char * check_bgoupdate( const BYTE * msg, const MsgCheckLimits & l )
{
	const BGOUPDATEINFO & b = ( (const BGOUPDATEMSG *) msg )->BGOUpdateInfo;
	if( b.BGObject >= l.bgobjects ) return "BGOUPDATE.BGObject";		// BGObjects[MAXBGOBJECTS] write
	if( !within( b.Time, TIME_MAX ) ) return "BGOUPDATE.Time";			// FMOD / floor int casts
	return nullptr;
}

const char * check_shiphit( const BYTE * msg, const MsgCheckLimits & )
{
	const SHIPHIT & h = ( (const SHIPHITMSG *) msg )->ShipHit;
	if( h.WeaponType > 1 ) return "SHIPHIT.WeaponType";
	if( !finite( h.Damage ) || h.Damage < 0.0F || h.Damage > DAMAGE_MAX ) return "SHIPHIT.Damage";
	if( !within( h.Force, FORCE_MAX ) ) return "SHIPHIT.Force";
	if( !vec_within( h.Recoil, VEC_MAX ) || !vec_within( h.Point, POS_MAX ) || !vec_within( h.Dir, VEC_MAX ) ) return "SHIPHIT.floats";
	return nullptr;
}

const char * check_shortshiphit( const BYTE * msg, const MsgCheckLimits & )
{
	const SHORTSHIPHIT & h = ( (const SHORTSHIPHITMSG *) msg )->ShipHit;
	if( h.WeaponType > 1 ) return "SHORTSHIPHIT.WeaponType";
	if( !finite( h.Damage ) || h.Damage < 0.0F || h.Damage > DAMAGE_MAX ) return "SHORTSHIPHIT.Damage";
	if( !within( h.Force, FORCE_MAX ) ) return "SHORTSHIPHIT.Force";
	return nullptr;
}

const char * check_shipdied( const BYTE * msg, const MsgCheckLimits & )
{
	const SHIPDIEDMSG * d = (const SHIPDIEDMSG *) msg;
	// a killer slot, or MAX_PLAYERS: nothing a ship did (KillStats has that row)
	if( d->WhoKilledMe > MAX_PLAYERS ) return "SHIPDIED.WhoKilledMe";
	if( d->WeaponType > 2 ) return "SHIPDIED.WeaponType";
	if( !vec_within( d->Pos, POS_MAX ) ) return "SHIPDIED.Pos";
	return nullptr;
}

const char * check_status_fields( const STATUSMSG & s, const char * status_name, const char * team_name )
{
	if( !MsgCheckStatus( s.Status ) ) return status_name;
	if( !team_ok( s.TeamNumber ) ) return team_name;
	return nullptr;
}

const char * check_init( const BYTE * msg, const MsgCheckLimits & )
{
	const INITMSG * m = (const INITMSG *) msg;
	for( int i = 0; i < MAX_PLAYERS; i++ )
	{
		if( !MsgCheckStatus( m->GameStatus[i] ) ) return "INIT.GameStatus";	// StatusTab[], state tests
		if( !team_ok( m->TeamNumber[i] ) ) return "INIT.TeamNumber";
		if( m->PlayerReady[i] > 1 ) return "INIT.PlayerReady";				// copied into bool[]
	}
	if( !finite( m->NetUpdateInterval ) || m->NetUpdateInterval < UPDATE_INTERVAL_MIN || m->NetUpdateInterval > UPDATE_INTERVAL_MAX )
		return "INIT.NetUpdateInterval";									// (int)( 60 / interval )
	if( m->CTF_Type > MAX_CTF_TYPE ) return "INIT.CTF_Type";
	// the score tables travel as the raw bytes of the host's int tables
	// (GameStats::pack_for_joiner) and are copied back as ints; as ints they
	// are kill counts and bonus points, and sums of them must not overflow
	{
		static_assert( sizeof( int ) == 4 && sizeof( m->KillStats ) % 4 == 0, "the tables are whole ints" );
		int kills[ sizeof( m->KillStats ) / 4 ], counter[ sizeof( m->KillCounter ) / 4 ], bonus[ sizeof( m->BonusStats ) / 4 ];
		memcpy( kills, m->KillStats, sizeof( kills ) );
		memcpy( counter, m->KillCounter, sizeof( counter ) );
		memcpy( bonus, m->BonusStats, sizeof( bonus ) );
		for( int k : kills ) if( k < 0 || k > SCORE_MAX ) return "INIT.KillStats";
		for( int c : counter ) if( c < 0 || c > SCORE_MAX ) return "INIT.KillCounter";
		for( int b : bonus ) if( b < -SCORE_MAX || b > SCORE_MAX ) return "INIT.BonusStats";
	}
	return nullptr;
}

const char * check_netsettings( const BYTE * msg, const MsgCheckLimits & )
{
	const NETSETTINGSMSG * m = (const NETSETTINGSMSG *) msg;
	if( !finite( m->PacketsPerSecond ) || m->PacketsPerSecond < UPDATE_INTERVAL_MIN || m->PacketsPerSecond > UPDATE_INTERVAL_MAX )
		return "NETSETTINGS.PacketsPerSecond";								// holds the update interval
	return nullptr;
}

const char * check_dropppickup( const BYTE * msg, const MsgCheckLimits & l )
{
	const PICKUPINFO & p = ( (const DROPPICKUPMSG *) msg )->PickupInfo;
	if( !pickup_type_ok( p.Type, l ) ) return "DROPPICKUP.Type";
	if( !group_ok( p.Group, l ) ) return "DROPPICKUP.Group";
	if( !trig_mod_ok( p.TriggerMod, l ) ) return "DROPPICKUP.TriggerMod";
	if( !regen_slot_ok( p.RegenSlot, l ) ) return "DROPPICKUP.RegenSlot";		// RegenPoints[slot] write
	if( !vec_within( p.Pos, POS_MAX ) || !vec_within( p.Dir, VEC_MAX ) || !within( p.Speed, SPEED_MAX ) || !within( p.LifeCount, LIFE_MAX ) )
		return "DROPPICKUP.floats";
	return nullptr;
}

const char * check_veryshortdroppickup( const BYTE * msg, const MsgCheckLimits & l )
{
	const VERYSHORTPICKUPINFO & p = ( (const VERYSHORTDROPPICKUPMSG *) msg )->PickupInfo;
	if( !pickup_type_ok( p.Type, l ) ) return "VERYSHORTDROPPICKUP.Type";	// a BYTE stored as int8_t: 128..255 go negative
	if( !group_ok( p.Group, l ) ) return "VERYSHORTDROPPICKUP.Group";
	if( !trig_mod_ok( p.TriggerMod, l ) ) return "VERYSHORTDROPPICKUP.TriggerMod";
	if( p.RegenSlot != NO_REGEN_SLOT_SHORT && !regen_slot_ok( p.RegenSlot, l ) ) return "VERYSHORTDROPPICKUP.RegenSlot";
	if( !within( p.Speed, SPEED_MAX ) || !within( p.LifeCount, LIFE_MAX ) ) return "VERYSHORTDROPPICKUP.floats";
	return nullptr;
}

const char * check_killpickup( const BYTE * msg, const MsgCheckLimits & )
{
	const KILLPICKUPINFO & k = ( (const KILLPICKUPMSG *) msg )->KillPickupInfo;
	if( k.Owner >= MAX_PLAYERS && k.Owner != INDEX_NONE ) return "KILLPICKUP.Owner";	// Names[] in debug output
	if( k.Style < 0 || k.Style > KILLPICKUP_STYLE_MAX ) return "KILLPICKUP.Style";
	return nullptr;
}

const char * check_shortpickup( const BYTE * msg, const MsgCheckLimits & l )
{
	const SHORTPICKUPMSG * m = (const SHORTPICKUPMSG *) msg;
	if( !list_section_ok( m->Pickups, l.pickup_sections_left, m->HowManyPickups ) )
		return "SHORTPICKUP.Pickups";
	for( int i = 0; i < m->HowManyPickups && i < MAXGENPICKUPCOUNT; i++ )
	{
		const SHORTPICKUP & p = m->ShortPickup[i];
		if( !pickup_type_ok( p.Type, l ) ) return "SHORTPICKUP.Type";
		if( !group_ok( p.Group, l ) ) return "SHORTPICKUP.Group";
		if( p.Owner >= MAX_PLAYERS && p.Owner != INDEX_NONE ) return "SHORTPICKUP.Owner";	// Ships[Owner]
		// InitJoinPickup writes RegenPoints[slot] unbounded: the level's table must be known
		if( p.RegenSlot != NO_REGEN_SLOT && ( p.RegenSlot < 0 || p.RegenSlot >= l.regen_points ) ) return "SHORTPICKUP.RegenSlot";
		if( !trig_mod_ok( p.TriggerMod, l ) ) return "SHORTPICKUP.TriggerMod";
		if( !vec_within( p.Pos, POS_MAX ) || !vec_within( p.Dir, VEC_MAX ) || !within( p.Speed, SPEED_MAX ) || !within( p.LifeCount, LIFE_MAX ) )
			return "SHORTPICKUP.floats";
	}
	return nullptr;
}

const char * check_shortregenslot( const BYTE * msg, const MsgCheckLimits & l )
{
	const SHORTREGENSLOTMSG * m = (const SHORTREGENSLOTMSG *) msg;
	if( !section_ok( m->RegenSlots, l.regen_sections_left, m->HowManyRegenSlots, REGEN_CHUNK, l.regen_points ) )
		return "SHORTREGENSLOT.RegenSlots";								// RegenPoints + section offset
	for( int i = 0; i < m->HowManyRegenSlots && i < MAXGENREGENSLOTCOUNT; i++ )
	{
		const SHORTREGENSLOT & r = m->ShortRegenSlot[i];
		if( r.Status < 0 || r.Status > PU_REGENSTAT_MAX ) return "SHORTREGENSLOT.Status";
		if( r.GenType > PU_GENTYPE_MAX ) return "SHORTREGENSLOT.GenType";
		if( r.RegenType > PU_REGENTYPE_MAX ) return "SHORTREGENSLOT.RegenType";
		if( r.Type != INDEX_NONE )	// INDEX_NONE: a slot the level loader marked unusable
		{
			if( !pickup_type_ok( r.Type, l ) ) return "SHORTREGENSLOT.Type";
			if( !group_ok( r.Group, l ) ) return "SHORTREGENSLOT.Group";
		}
		if( !trig_mod_ok( r.TriggerMod, l ) ) return "SHORTREGENSLOT.TriggerMod";
		if( !within( r.GenDelay, TIME_MAX ) || !within( r.Lifespan, TIME_MAX ) || !within( r.Wait, TIME_MAX ) || !vec_within( r.Pos, POS_MAX ) )
			return "SHORTREGENSLOT.floats";
	}
	return nullptr;
}

const char * check_shorttrigger( const BYTE * msg, const MsgCheckLimits & l )
{
	const SHORTTRIGGERMSG * m = (const SHORTTRIGGERMSG *) msg;
	if( !section_ok( m->Triggers, l.trigger_sections_left, m->HowManyTriggers, TRIGGER_CHUNK, l.triggers ) )
		return "SHORTTRIGGER.Triggers";									// &Triggers[section * 60]
	return nullptr;
}

const char * check_shorttrigvar( const BYTE * msg, const MsgCheckLimits & l )
{
	const SHORTTRIGVARMSG * m = (const SHORTTRIGVARMSG *) msg;
	if( !section_ok( m->TrigVars, l.trigvar_sections_left, m->HowManyTrigVars, TRIGVAR_CHUNK, l.trig_vars ) )
		return "SHORTTRIGVAR.TrigVars";									// &TrigVars[section * 60]
	return nullptr;
}

const char * check_shortmine( const BYTE * msg, const MsgCheckLimits & l )
{
	const SHORTMINEMSG * m = (const SHORTMINEMSG *) msg;
	if( !list_section_ok( m->Mines, l.mine_sections_left, m->HowManyMines ) )
		return "SHORTMINE.Mines";
	for( int i = 0; i < m->HowManyMines && i < MAXGENMINECOUNT; i++ )
	{
		const SHORTMINE & s = m->ShortMine[i];
		if( s.Owner >= MAX_PLAYERS ) return "SHORTMINE.Owner";			// cast to BYTE, Ships[] / TeamNumber[]
		if( s.Weapon < l.first_mine || s.Weapon > l.last_mine ) return "SHORTMINE.Weapon";	// SecondaryWeaponAttribs[], SecAmmoUsed[]
		if( !group_ok( s.Group, l ) ) return "SHORTMINE.Group";
		if( !vec_within( s.Pos, POS_MAX ) || !vec_within( s.Offset, VEC_MAX ) || !vec_within( s.Dir, VEC_MAX ) ||
			!vec_within( s.UpVector, VEC_MAX ) || !vec_within( s.DropDir, VEC_MAX ) || !within( s.LifeCount, LIFE_MAX ) )
			return "SHORTMINE.floats";
	}
	return nullptr;
}

const char * check_teamgoals( const BYTE * msg, const MsgCheckLimits & l )
{
	const TEAMGOALSINFO & t = ( (const TEAMGOALSMSG *) msg )->TeamGoalsInfo;
	if( l.goals <= 0 ) return "TEAMGOALS.(no goals loaded)";			// Goal[] is null outside CTF
	for( int i = 0; i < MAX_TEAMS; i++ )
		if( t.TeamGoals[i] != INDEX_NONE && t.TeamGoals[i] >= l.goals )
			return "TEAMGOALS.TeamGoals";
	return nullptr;
}

const char * check_scoresnapshot( const BYTE * msg, const MsgCheckLimits & )
{
	const SCORESNAPSHOTMSG * m = (const SCORESNAPSHOTMSG *) msg;
	if( m->Piece >= SCORE_SNAPSHOT_PIECES ) return "SCORESNAPSHOT.Piece";		// a bit per piece, row offset
	if( m->Rows != ScoreSnapshotRows( m->Piece ) ) return "SCORESNAPSHOT.Rows";	// rows written from Piece * ROWS on
	for( int r = 0; r < m->Rows; r++ )
	{
		for( int v = 0; v < MAX_PLAYERS + 1; v++ )
			if( m->KillStats[r][v] < 0 || m->KillStats[r][v] > SCORE_MAX ) return "SCORESNAPSHOT.KillStats";
		if( m->KillCounter[r] < 0 || m->KillCounter[r] > SCORE_MAX ) return "SCORESNAPSHOT.KillCounter";
		if( m->BonusStats[r] < -SCORE_MAX || m->BonusStats[r] > SCORE_MAX ) return "SCORESNAPSHOT.BonusStats";
	}
	return nullptr;
}

} // namespace

bool MsgCheckStatus( int status )
{
	switch( status )
	{
	case STATUS_UNUSED: case STATUS_Title: case STATUS_StartingMultiplayer:
	case STATUS_PreStartingMultiplayerSynch: case STATUS_StartingMultiplayerSynch:
	case STATUS_QuitCurrentGame: case STATUS_GetPlayerNum: case STATUS_Normal:
	case STATUS_LevelEnd: case STATUS_BetweenLevels: case STATUS_ViewingScore:
	case STATUS_WaitingAfterScore: case STATUS_Joining: case STATUS_Left:
	case STATUS_ChangeLevelPostInitView: case STATUS_StartingSinglePlayer:
	case STATUS_PostStartingSinglePlayer: case STATUS_SinglePlayer: case STATUS_ViewingStats:
	case STATUS_TitleLoadGameStartingSinglePlayer: case STATUS_TitleLoadGamePostStartingSinglePlayer:
	case STATUS_InGameLoadGameStartingSinglePlayer: case STATUS_WaitingToStartSinglePlayer:
	case STATUS_WaitingToStartMultiPlayerHost: case STATUS_WaitingToStartMultiPlayerClient:
	case STATUS_WaitingToStartTeamGame: case STATUS_QuittingFromTitles:
	case STATUS_WaitingToStartEndGameSequence: case STATUS_LeftCrashed: case STATUS_Null:
		return true;
	}
	return status >= STATUS_InitView_0 && status <= STATUS_InitView_9;
}

bool MsgClearForeignHostClaim( BYTE * msg, bool from_host )
{
	u_int32_t * flags = nullptr;
	switch( msg[0] )
	{
	case MSG_UPDATE:						flags = &( (UPDATEMSG *) msg )->ShortGlobalShip.Flags; break;
	case MSG_FUPDATE:						flags = &( (FUPDATEMSG *) msg )->ShortGlobalShip.Flags; break;
	case MSG_VERYSHORTUPDATE:				flags = &( (VERYSHORTUPDATEMSG *) msg )->ShortGlobalShip.Flags; break;
	case MSG_VERYSHORTFUPDATE:				flags = &( (VERYSHORTFUPDATEMSG *) msg )->ShortGlobalShip.Flags; break;
	case MSG_GROUPONLY_VERYSHORTFUPDATE:	flags = &( (GROUPONLY_VERYSHORTFUPDATEMSG *) msg )->ShortGlobalShip.Flags; break;
	default: return false;
	}
	if( from_host || !( *flags & SHIP_IsHost ) )
		return false;
	*flags &= ~(u_int32_t) SHIP_IsHost;
	return true;
}

const char * MsgCheckFields( const BYTE * msg, const MsgCheckLimits & l )
{
	switch( msg[0] )
	{
	case MSG_UPDATE:						return check_update( msg, l );
	case MSG_FUPDATE:						return check_fupdate( msg, l );
	case MSG_VERYSHORTUPDATE:				return check_veryshortupdate( msg, l );
	case MSG_VERYSHORTFUPDATE:				return check_veryshortfupdate( msg, l );
	case MSG_GROUPONLY_VERYSHORTFUPDATE:	return check_grouponly( msg, l );
	case MSG_PRIMBULLPOSDIR:				return check_primbull( msg, l );
	case MSG_SECBULLPOSDIR:					return check_secbull( msg, l );
	case MSG_TITANBITS:						return check_titanbits( msg, l );
	case MSG_SHOCKWAVE:						return check_shockwave( msg, l );
	case MSG_BGOUPDATE:						return check_bgoupdate( msg, l );
	case MSG_SHIPHIT:						return check_shiphit( msg, l );
	case MSG_SHORTSHIPHIT:					return check_shortshiphit( msg, l );
	case MSG_SHIPDIED:						return check_shipdied( msg, l );
	case MSG_STATUS:
		return check_status_fields( *(const STATUSMSG *) msg, "STATUS.Status", "STATUS.TeamNumber" );
	case MSG_LONGSTATUS:
		return check_status_fields( ( (const LONGSTATUSMSG *) msg )->Status, "LONGSTATUS.Status", "LONGSTATUS.TeamNumber" );
	case MSG_INIT:							return check_init( msg, l );
	case MSG_NETSETTINGS:					return check_netsettings( msg, l );
	case MSG_SETTIME:
		{
			float t = ( (const SETTIMEMSG *) msg )->TimeInfo.Time;	// countdown digits: (int) and digit tables
			return ( finite( t ) && t >= 0.0F && t <= TIME_MAX ) ? nullptr : "SETTIME.Time";
		}
	case MSG_BIKENUM:
		return ( (const BIKENUMMSG *) msg )->BikeNum < MAXBIKETYPES ? nullptr : "BIKENUM.BikeNum";	// BikerSpeechNames[]
	case MSG_TEXTMSG:
		return ( (const TEXTMSG *) msg )->TextMsgType <= TEXTMSGTYPE_SpeechTaunt ? nullptr : "TEXTMSG.TextMsgType";
	case MSG_DROPPICKUP:					return check_dropppickup( msg, l );
	case MSG_VERYSHORTDROPPICKUP:			return check_veryshortdroppickup( msg, l );
	case MSG_KILLPICKUP:					return check_killpickup( msg, l );
	case MSG_SHORTPICKUP:					return check_shortpickup( msg, l );
	case MSG_SHORTREGENSLOT:				return check_shortregenslot( msg, l );
	case MSG_SHORTTRIGGER:					return check_shorttrigger( msg, l );
	case MSG_SHORTTRIGVAR:					return check_shorttrigvar( msg, l );
	case MSG_SHORTMINE:						return check_shortmine( msg, l );
	case MSG_TEAMGOALS:						return check_teamgoals( msg, l );
	case MSG_SCORESNAPSHOT:					return check_scoresnapshot( msg, l );
	}
	// YOUQUIT, HEREIAM, REQTIME, SHIPHEALTH: no field reaches an index
	return nullptr;
}
