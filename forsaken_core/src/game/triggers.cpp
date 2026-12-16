
/*===================================================================
		Include Files...
===================================================================*/

#include <stdio.h>

#include "game/main.h"
#include "math/new3d.h"
#include "math/quat.h"
#include "game/main.h"
#include "game/compobjects.h"
#include "game/bgobjects.h"
#include "game/object.h"
#include "net/networking.h"
#include "data/file.h"
#include "data/save_check.h"
#include "game/triggers.h"
#include "game/pickups.h"
#include "game/enemies.h"
#include "data/mload.h"
#include "game/water.h"
#include "game/spotfx.h"
#include "rendering/text.h"
#include "game/trigarea.h"
#include "game/extforce.h"
#include "rendering/rtlight.h"
#include "game/camera.h"
#include "game/teleport.h"
#include "rendering/screenpolys.h"
#include "util/util.h"
#include "game/oct2.h"
#include "world/node.h"
#include "util/file_reader.h"


/*===================================================================
		Defines
===================================================================*/
constexpr int TRG_VERSION_NUMBER = 1;
/* Most entries a saved game may give the delayed trigger mod queue (the
 * queue grows in play; see TriggerState::grow_mod_que). */
constexpr int MAX_TRIGMODQUES = 65536;

#define FLAG_MASK( N )	( 1 << ( (N) - 1 ) )

/*===================================================================
		Globals ...
===================================================================*/
TRIGGERVAR * DecreaseTemperature = nullptr;
TRIGGERVAR * TimeLimitTrigger = nullptr;
int	NumOfTrigMods = 0;
TRIGGERMOD	*TrigMods = nullptr;
int	NumOfTrigVars = 0;
int	NumOfTriggers = 0;

namespace {

/* The level's trigger script state (one instance, g_triggers): the trigger
 * var, trigger, event and condition tables read from the .trg file, the
 * conditions that came true this frame, the delayed trigger mod queue, the
 * per-player copies sent to joining players, and the LEVEL_END,
 * AvatarActivated and NME_COUNT vars. Built by Triggerload and freed by
 * ReleaseTriggers;
 * the queue and active list are filled as trigger mods apply and drained
 * each frame by ProcessActiveConditions; saved with the game. TrigMods[],
 * the counts other files read, DecreaseTemperature and TimeLimitTrigger
 * stay global. */
class TriggerState {
	public:
	bool  load( char * Filename );
	void  release();
	void  apply_mod( TRIGGERMOD * TrigMod );
	/* Out of line, as AddCondition was: TestAllConditions reaches it only
	 * when a trigger's conditions all hold. */
	[[gnu::noinline]] void add_condition( CONDITION * Con );
	void  process_active_conditions();
	bool  grow_mod_que( int Count );
	void  gen_trigger_list( u_int16_t Ship, SHORTTRIGGER * TriggerSlots, BYTE * NumTriggerSlots, BYTE Section );
	void  regen_trigger_list( SHORTTRIGGER * Slots, BYTE Num );
	void  copy_triggers( u_int16_t Player );
	void  gen_trigvar_list( u_int16_t Ship, SHORTTRIGVAR * TrigVarSlots, BYTE * NumTrigVarSlots, BYTE Section );
	void  regen_trigvar_list( SHORTTRIGVAR * Slots, BYTE Num );
	void  copy_trigvars( u_int16_t Player );
	void  how_many_secrets( int * NumOfSecrets , int * SecretsFound );
	bool  has_level_ended();
	void  set_level_ended();
	void  update_n64_enemy_count();
	void  n64_enemy_count_state( bool * Active, int * Count ) const { *Active = EnemyCountActive; *Count = EnemyCount; }
	bool  restore_n64_enemy_count( bool Active, int Count );
	bool  is_avatar_active();
	FILE *save( FILE * fp );
	FILE *restore( FILE * fp );

	private:
	/* Out of line, as AddTriggerModQue and ProcessTriggerModQue were:
	 * inlined, they would double the per-frame apply_mod and
	 * process_active_conditions. */
	[[gnu::noinline]] void add_mod_que( TRIGGERMOD * TrigMod );
	[[gnu::noinline]] void process_mod_que();
	[[gnu::always_inline]] inline void load_release_previous( int & i );
	[[gnu::always_inline]] inline bool load_allocate( int & i );
	[[gnu::always_inline]] inline bool load_records( int & i, int & j, int & k, TRIGGERVAR *& v, TRIGGER *& t, TRIGGERMOD *& m, EVENT *& e, CONDITION *& c, FileReader & in );
	[[gnu::always_inline]] inline void load_find_special_trigvars( int & i, TRIGGERVAR *& TVpnt );

	CONDITION **   ActiveConditions = nullptr;
	int            NumOfActiveConditions = 0;
	TRIGGERMODQUE *TrigModQue = nullptr;
	int            NumOfTrigModQues = 0;
	TRIGGERVAR *   Level_End = nullptr;
	TRIGGERVAR *   AvatarActivated = nullptr;
	TRIGGERVAR *   NME_Count = nullptr;
	bool           EnemyCountActive = false;
	int            EnemyCount = 0;
	TRIGGERVAR *   TrigVars = nullptr;
	TRIGGER *      Triggers = nullptr;
	EVENT *        Events = nullptr;
	CONDITION *    Conditions = nullptr;
	int            NumOfEvents = 0;
	int            NumOfConditions = 0;
	int            init_shortcopy = 0;
	SHORTTRIGGER * ShortTriggerCopy[ MAX_PLAYERS ] = {};
	SHORTTRIGVAR * ShortTrigVarCopy[ MAX_PLAYERS ] = {};
};

} // namespace


/*===================================================================
	Procedure	:		Add a trigger mod to the que..
	Input		:		TRIGGERMOD	* TrigMod
	Output		:		nothing
===================================================================*/
void TriggerState::add_mod_que( TRIGGERMOD * TrigMod )
{
	int i;

	for( i = 0 ; i < NumOfTrigModQues ; i++ )
	{
		if( TrigModQue[i].Time == 0.0F )
			break;
	}
	if( ( i == NumOfTrigModQues ) && !grow_mod_que( NumOfTrigModQues * 2 ) )
	{
		DebugPrintf( "Couldn't find slot in Trigger Que\n" );
		return;
	}
	TrigModQue[i].Time = TrigMod->Time;
	TrigModQue[i].TriggerMod = TrigMod;
}

/*===================================================================
	Procedure	:		Grow the delayed trigger mod queue
	Input		:		int Count (the new number of entries)
	Output		:		false if the memory could not be had
	Notes		:		Remastered's queue is a growable array:
					kexForsakenTriggerMgr::AddTriggerModQue @0x6b1950
					reallocates it when no entry is free, so no delayed
					mod is ever dropped. The 1998 queue was fixed at twice
					the mod count and dropped a mod when full. A trigger
					zone that applies a delayed mod every frame the player
					is in it fills that: genstation's Core1 room (zone 7,
					mod 82 -> mod 83 after 12.7 s) held all 210 entries, so
					Core1's end chain (NumCores += 1, the checkend pulse) was
					dropped and the level could never end.
===================================================================*/
bool TriggerState::grow_mod_que( int Count )
{
	if( Count <= NumOfTrigModQues )
		return true;
	TRIGGERMODQUE * Grown = (TRIGGERMODQUE *) realloc( TrigModQue, Count * sizeof( TRIGGERMODQUE ) );
	if( !Grown )
		return false;
	for( int i = NumOfTrigModQues; i < Count; i++ )
	{
		Grown[ i ].Time = 0.0F;
		Grown[ i ].TriggerMod = nullptr;
	}
	TrigModQue = Grown;
	NumOfTrigModQues = Count;
	return true;
}
/*===================================================================
	Procedure	:		Add a trigger mod to the que..
	Input		:		TRIGGERMOD	* TrigMod
	Output		:		nothing
===================================================================*/
void TriggerState::process_mod_que()
{
	int i;
	TRIGGERMOD * TrigMod;
	for( i = 0 ; i < NumOfTrigModQues ; i++ )
	{
		if( TrigModQue[i].Time != 0.0F )
		{
			TrigModQue[i].Time -= framelag;
			if( TrigModQue[i].Time <= 0.0F )
			{
				TrigModQue[i].Time = 0.0F;
				TrigMod = TrigModQue[i].TriggerMod;
				ModifyTriggerVar( TrigMod->TrigVar, TrigMod->Op, TrigMod->Val );
			}
		}
	}
}


/*===================================================================
	Procedure	:		Update a trigger var..and then checks to see if
						all the triggers associated with any condition that this
						trigger is used in is complete if it is Set the events off...
	Input		:		TRIGGERMOD	* TrigMod
	Output		:		nothing
===================================================================*/
void TriggerState::apply_mod( TRIGGERMOD * TrigMod )
{
	while ( TrigMod )
	{
		if( TrigMod->Time != 0.0F )
		{
			add_mod_que( TrigMod );
		}else{
			ModifyTriggerVar( TrigMod->TrigVar, TrigMod->Op, TrigMod->Val );
		}
		TrigMod = TrigMod->Next;
	}
}


/*===================================================================
	Procedure	:		Update a trigger var..and then checks to see if
						all the triggers associated with any condition that this
						trigger is used in is complete if it is Set the events off...
	Input		:		TRIGGERVAR * TrigVar
						int	Op
						int	Val
	Output		:		nothing
===================================================================*/
void ModifyTriggerVar( TRIGGERVAR * TrigVar , int Op , int Val )
{
	bool	Doit;
	int		i;
	TRIGGER	* Trig;
	int		old_state;
	u_int32_t	flags;
	int		count;

	old_state = TrigVar->State;
	switch( Op )
	{
	case TRIGGEROP_Set:
		TrigVar->State = Val;
		break;
	case TRIGGEROP_Reset:
		TrigVar->State = TrigVar->InitState;
		break;
	case TRIGGEROP_Inc:
		TrigVar->State += Val;
		break;
	case TRIGGEROP_Dec:
		TrigVar->State -= Val;
		break;
	case TRIGGEROP_Or:
		TrigVar->State |= Val;
		break;
	case TRIGGEROP_And:
		TrigVar->State &= Val;
		break;
	case TRIGGEROP_Xor:
		TrigVar->State ^= Val;
		break;
	case TRIGGEROP_Multiply:
		TrigVar->State *= Val;
		break;
	case TRIGGEROP_Divide:
		TrigVar->State /= Val;
		break;
	case TRIGGEROP_Random:
		TrigVar->State = (int) Random_Range( (u_int16_t) Val );
		break;
	case TRIGGEROP_Setflag:
		TrigVar->State |= FLAG_MASK( Val );
		break;
	case TRIGGEROP_Clearflag:
		TrigVar->State &= ~FLAG_MASK( Val );
		break;
	}

	if( TrigVar->State == old_state ) return;


	for( i = 0 ; i < TrigVar->NumOfTriggers ; i++ )
	{
		Trig = TrigVar->Triggers[i];
		Doit = false;

		switch( Trig->Type )
		{
		case TRIGGERTYPE_Equal:
			if( TrigVar->State == Trig->ActiveState )
				Doit = true;
			break;
		case TRIGGERTYPE_NotEqual:
			if( TrigVar->State != Trig->ActiveState )
				Doit = true;
			break;
		case TRIGGERTYPE_Less:
			if( TrigVar->State < Trig->ActiveState )
				Doit = true;
			break;
		case TRIGGERTYPE_Greater:
			if( TrigVar->State > Trig->ActiveState )
				Doit = true;
			break;
		case TRIGGERTYPE_LessEqual:
			if( TrigVar->State <= Trig->ActiveState )
				Doit = true;
			break;
		case TRIGGERTYPE_GreaterEqual:
			if( TrigVar->State >= Trig->ActiveState )
				Doit = true;
			break;
		case TRIGGERTYPE_FlagCount:
			count = 0;
			for ( flags = TrigVar->State; flags; flags >>= 1 )
			{
				if ( flags & 1 )
					count++;
			}
			if ( count == Trig->ActiveState )
				Doit = true;
			break;
		case TRIGGERTYPE_FlagTest:
			if ( TrigVar->State & FLAG_MASK( Trig->ActiveState ) )
				Doit = true;
			break;
		}

		if ( Doit )
		{
			if( !(strncasecmp( "secret" , &TrigVar->Name[0], 6 ) ) )
			{
				PlaySfx( SFX_Secret, 1.0F );
			}
		}

		Trig->Active = Doit;

		if( Trig->Active )
		{
			TestAllConditions( Trig );
		}
	}
}

/*===================================================================
	Procedure	:		Test all Conditions..
	Input		:		TRIGGER * Trig
	Output		:		nothing
===================================================================*/
void TestAllConditions( TRIGGER * Trig )
{
	int i,e;
	TRIGGER * Trig2;
	CONDITION * Con;

	for( i = 0 ; i < Trig->NumOfConditions ; i ++ )
	{
		Con = Trig->Conditions[i];

		for( e = 0 ; e < Con->NumOfTriggers ; e ++ )
		{
			Trig2 = Con->Triggers[e];
			if( !Trig2->Active )
				break;

		}



		if( e == Con->NumOfTriggers )
		{
			AddCondition( Con );
		}
	}
}


/*===================================================================
	Procedure	:		Add Condition to the list of conditions that
						have been proved true and will therefor have
						there event list processed...
	Input		:		CONDITION * Con..
	Output		:		nothing
===================================================================*/
void TriggerState::add_condition( CONDITION * Con )
{
	int i;

	for( i = 0 ; i < NumOfActiveConditions ; i++ )
	{
		if( ActiveConditions[i] == Con )
		{
			break;
		}
	}
	if( i != NumOfActiveConditions )
	{
		// it was allready in the list...
		return;
	}else{
		// it is a new condition...
		ActiveConditions[NumOfActiveConditions] = Con;
		NumOfActiveConditions++;
	}
}

/*===================================================================
	Procedure	:		Process active conditions..
	Input		:		nothing
	Output		:		nothing
===================================================================*/
void TriggerState::process_active_conditions()
{
	int i,f;
	CONDITION * Con;

	for( i = 0 ; i < NumOfActiveConditions ; i++ )
	{
		Con = ActiveConditions[i];


		// all triggers are Active so do the event List....
		for( f = 0 ; f < Con->NumOfEvents ; f++ )
		{
			ProcessEvent( Con->Events[f] );
		}
	}
	NumOfActiveConditions = 0;

	process_mod_que();
}

/*===================================================================
	Function	:	Event List Procs..
===================================================================*/
#ifdef EDITION_REMASTER
void EVENT_EnemySetTargetNode( u_int8_t * Data );
void EVENT_EnemySetNextTargetNode( u_int8_t * Data );
void EVENT_SetEnemyAnimSeq( u_int8_t * Data );
void EVENT_SetLevelEnd( u_int8_t * Data );
void EVENT_SetDefendBGObject( u_int8_t * Data );
void EVENT_ClearDefendBGObject( u_int8_t * Data );
#endif
void SetLevelEnd( void );
void (* EventList[ ])( u_int8_t * Data ) = {
		EVENT_PickupGenerate,			// TRIGGEREVENT_Pickup				0
		EVENT_EnemyGenerate,			// TRIGGEREVENT_Enemy				1
		EVENT_OpenDoor,					// TRIGGEREVENT_OpenDoor			2
		EVENT_CloseDoor,				// TRIGGEREVENT_CloseDoor			3
		EVENT_LockDoor,					// TRIGGEREVENT_LockDoor			4
		EVENT_UnlockDoor,				// TRIGGEREVENT_UnlockDoor			5
		EVENT_StartBGOAnim,				// TRIGGEREVENT_StartBGOAnim		6
		EVENT_StopBGOAnim,				// TRIGGEREVENT_StopBGOAnim			7
		EVENT_StartTexAnim,				// TRIGGEREVENT_StartTexAnim		8
		EVENT_StopTexAnim,				// TRIGGEREVENT_StopTexAnim			9
		EVENT_StartExternalForce,		// TRIGGEREVENT_StartExternalForce	10
		EVENT_StopExternalForce,		// TRIGGEREVENT_StopExternalForce	11
		EVENT_TeleportEnable,			// TRIGGEREVENT_EnableTeleport		12
		EVENT_TeleportDisable,			// TRIGGEREVENT_DisableTeleport		13
		EVENT_WaterFill,				// TRIGGEREVENT_WaterFill			14
		EVENT_WaterDrain,				// TRIGGEREVENT_WaterDrain			15
		EVENT_StartSpotFX,				// TRIGGEREVENT_StartSpotFX			16
		EVENT_StopSpotFX,				// TRIGGEREVENT_StopSpotFX			17
		EVENT_ShowMessages,				// TRIGGEREVENT_ShowMessage			18
		EVENT_EnableLight,				// TRIGGEREVENT_LightEnable			19
		EVENT_DisableLight,				// TRIGGEREVENT_LightDisable		20
		EVENT_TriggerAreaEnable,		// TRIGGEREVENT_TriggerAreaEnable	21
		EVENT_TriggerAreaDisable,		// TRIGGEREVENT_TriggerAreaDisable	22
		EVENT_CameraEnable,				// TRIGGEREVENT_CameraEnable		23
		EVENT_CameraDisable,			// TRIGGEREVENT_CameraDisable		24
#ifdef EDITION_REMASTER
		EVENT_EnemySetTargetNode,		// TRIGGEREVENT_EnemySetTargetNode		25
		EVENT_EnemySetNextTargetNode,	// TRIGGEREVENT_EnemySetNextTargetNode	26
		EVENT_SetEnemyAnimSeq,			// KEX SetEnemyAnimSeq					27
		EVENT_SetLevelEnd,				// KEX SetLevelEnd (genstation checkend)	28
		EVENT_SetDefendBGObject,		// KEX SetDefendBGObject				29
		EVENT_ClearDefendBGObject,		// KEX ClearDefendBGObject			30
#else
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		nullptr,
#endif
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		nullptr,
};

/*===================================================================
	Procedure	:		Process Event...
	Input		:		EVENT * Event
	Output		:		nothing
===================================================================*/
void ProcessEvent( EVENT * Event )
{
	if( EventList[ Event->Type ] )
		( * EventList[ Event->Type ] )( (u_int8_t*) &Event->Data);		//go off and do his thing...
}


/*===================================================================
	Procedure	:		Generate a Pickup Event..
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_PickupGenerate( u_int8_t * Data )
{
	InitSlotPickup( (u_int16_t) *Data );
}

/*===================================================================
	Procedure	:		Generate an Enemy Event..
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_EnemyGenerate( u_int8_t * Data )
{
	EnableEnemy( (u_int16_t) *Data );
}

/*===================================================================
	Procedure	:		Start SpotFX
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_StartSpotFX( u_int8_t * Data )
{
	u_int16_t	*	Data2;

	Data2 = (u_int16_t *) Data;

	EnableSpotFX( *Data2 );
}

/*===================================================================
	Procedure	:		Stop SpotFX
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_StopSpotFX( u_int8_t * Data )
{
	u_int16_t	*	Data2;

	Data2 = (u_int16_t *) Data;

	DisableSpotFX( *Data2 );
}

/*===================================================================
	Procedure	:		Open BGObject Door
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_OpenDoor( u_int8_t * Data )
{
	OpenDoor( (u_int16_t) *Data );
}

/*===================================================================
	Procedure	:		Close BGObject Door
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_CloseDoor( u_int8_t * Data )
{
	CloseDoor( (u_int16_t) *Data );
}

/*===================================================================
	Procedure	:		Lock BGObject Door
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_LockDoor( u_int8_t * Data )
{
	LockDoor( (u_int16_t) *Data );
}

/*===================================================================
	Procedure	:		Unlock BGObject Door
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_UnlockDoor( u_int8_t * Data )
{
	UnlockDoor( (u_int16_t) *Data );
}

/*===================================================================
	Procedure	:		Start BGObject Anim
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_StartBGOAnim( u_int8_t * Data )
{
	StartBGOAnim( (u_int16_t) *Data );
}

/*===================================================================
	Procedure	:		Start BGObject Anim
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_StopBGOAnim( u_int8_t * Data )
{
	StopBGOAnim( (u_int16_t) *Data );
}
/*===================================================================
	Procedure	:		Start Texture Anim
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_StartTexAnim( u_int8_t * Data )
{
	TriggerBackgroundAnimationGo( (u_int16_t *) Data );
}

/*===================================================================
	Procedure	:		Start Texture Anim
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_StopTexAnim( u_int8_t * Data )
{
	TriggerBackgroundAnimationStop( (u_int16_t *) Data );
}
/*===================================================================
	Procedure	:		Start Water Fill
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_WaterFill( u_int8_t * Data )
{
	TriggerWaterFill( (u_int16_t *) Data );
}
/*===================================================================
	Procedure	:		Start Water Drain
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_WaterDrain( u_int8_t * Data )
{
	TriggerWaterDrain( (u_int16_t *) Data );
}
/*===================================================================
	Procedure	:		Start Water Drain
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_ShowMessages( u_int8_t * Data )
{
	TriggerTextMessage( (u_int16_t *) Data );
}
/*===================================================================
	Procedure	:		Start External Force
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_StartExternalForce( u_int8_t * Data )
{
	StartExternalForce( (u_int16_t *) Data );
}
/*===================================================================
	Procedure	:		Stop External Force
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_StopExternalForce( u_int8_t * Data )
{
	StopExternalForce( (u_int16_t *) Data );
}
/*===================================================================
	Procedure	:		Enable real-time light
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_EnableLight( u_int8_t * Data )
{
	EnableRTLight( (u_int16_t *) Data );
}
/*===================================================================
	Procedure	:		Disable real-time light
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_DisableLight( u_int8_t * Data )
{
	DisableRTLight( (u_int16_t *) Data );
}
/*===================================================================
	Procedure	:		Enable trigger area
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_TriggerAreaEnable( u_int8_t * Data )
{
	EnableTriggerArea( (u_int16_t *) Data );
}
/*===================================================================
	Procedure	:		Disable trigger area
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_TriggerAreaDisable( u_int8_t * Data )
{
	DisableTriggerArea( (u_int16_t *) Data );
}
/*===================================================================
	Procedure	:		Enable Camera
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_CameraEnable( u_int8_t * Data )
{
	EnableRemoteCamera( (u_int16_t *) Data );
}
/*===================================================================
	Procedure	:		Disable Camera
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_CameraDisable( u_int8_t * Data )
{
	DisableRemoteCamera( (u_int16_t *) Data );
}
/*===================================================================
	Procedure	:		Enable Teleport
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_TeleportEnable( u_int8_t * Data )
{
	StartTeleport( (u_int16_t *) Data );
}
/*===================================================================
	Procedure	:		Disable Teleport
	Input		:		u_int8_t * Data
	Output		:		nothing
===================================================================*/
void EVENT_TeleportDisable( u_int8_t * Data )
{
	StopTeleport( (u_int16_t *) Data );
}


#ifdef EDITION_REMASTER

/*===================================================================
	KEX event 25 = NodeEnable.  Verified via Ghidra decompile of
	kexForsakenNodeManager::EnableNode @ 0x697020:
		node->flags &= 0xffdf;  (clears the 0x20 disabled bit)

	The .trg file's "TRIGGEREVENT_EnemySetTargetNode" name is
	misleading — KEX uses this event to enable a node in the AI
	spline graph at runtime.  Combined with NodeDisable (event 26)
	on the previous wait, this transitions the drone forward one
	shaft segment per switch.

	The drone's TNode advance happens implicitly: when a lift
	completes its lever's trigger pair fires (EnableNode on the
	next wait/top, DisableNode on the current wait), the wait
	suppressor in enemies.cpp releases (because the now-disabled
	wait has 0x20 set), the close-to-TNode logic sets
	PickNewNodeNow, and FindSuitableSplineNode picks the newly
	enabled neighbor.
===================================================================*/
void EVENT_EnemySetTargetNode( u_int8_t * Data )
{
	u_int32_t	node_idx;
	NODE		*	node;

	memcpy( &node_idx, Data, sizeof( u_int32_t ) );
	if( (int32_t)node_idx >= NodeNetworkHeader.NumOfNodes ) return;
	node = NodeNetworkHeader.FirstNode + node_idx;
	node->Flags &= ~0x20;
}

/*===================================================================
	KEX event 26 = NodeDisable.  Verified via Ghidra decompile of
	kexForsakenNodeManager::DisableNode @ 0x697070:
		node->flags |= 0x20;  (sets the disabled bit)

	Paired with NodeEnable on the next wait/top in the same lift's
	post-anim trigger conditions.
===================================================================*/
void EVENT_EnemySetNextTargetNode( u_int8_t * Data )
{
	u_int32_t	node_idx;
	NODE		*	node;

	memcpy( &node_idx, Data, sizeof( u_int32_t ) );
	if( (int32_t)node_idx >= NodeNetworkHeader.NumOfNodes ) return;
	node = NodeNetworkHeader.FirstNode + node_idx;
	node->Flags |= 0x20;
}

/*===================================================================
	KEX event 27 = SetEnemyAnimSeq (kexForsakenTriggerMgr::ProcessEvent
	@0x6aee80 case 0x1b -> kexForsakenLevel::SetEnemyAnimSeq @0x5eef20):
		u16 enemy (its index in the level's .NME), u16 sequence,
		u16 speed; the speed is divided by 50.704227 (3600 / 71).
	KEX's anim time runs at 60 ticks/s in units of 60*60/71 per second
	and the port's at 71 framelag/s in ANIM_SECOND (60) per second, so
	the same divided value is the port's Object.AnimSpeed.
	Only munitions uses it, on Boss_DreadNaught (stop / activate / squish).
	kexForsakenEnemy::SetAnimSeq (0x5eee30) rejects a sequence outside
	0 .. count-1 (the u16 widened to int, so never negative), and the
	speed is set even when the sequence is rejected.
===================================================================*/
void EVENT_SetEnemyAnimSeq( u_int8_t * Data )
{
	u_int16_t	Index;
	u_int16_t	Seq;
	u_int16_t	Speed;
	ENEMY	*	Enemy;

	memcpy( &Index, Data, sizeof( u_int16_t ) );
	memcpy( &Seq, Data + 2, sizeof( u_int16_t ) );
	memcpy( &Speed, Data + 4, sizeof( u_int16_t ) );
	if( Index >= MAXENEMIES ) return;
	Enemy = &Enemies[ Index ];
	if( !Enemy->Used ) return;
	if( Enemy->Object.AnimSeqs && ( Seq < (u_int16_t) EnemyTypes[ Enemy->Type ].NumAnimSeqs ) )
		SetCurAnimSeq( (int16_t) Seq, &Enemy->Object );
	Enemy->Object.AnimSpeed = (float) Speed / 50.704227F;
}

/*===================================================================
	KEX event 28 = SetLevelEnd (kexForsakenTriggerMgr::ProcessEvent
	@0x6aee80 case 0x1c -> EVENT_SetLevelEnd @0x6adb60): sets the level's
	LEVEL_END trigger variable to 1. genstation's checkend chain fires it
	when the reactor sequence finishes.
===================================================================*/
void EVENT_SetLevelEnd( u_int8_t * Data )
{
	(void) Data;
	SetLevelEnd();
}

/*===================================================================
	KEX event 29 = SetDefendBGObject (EVENT_SetDefendBGObject @0x6ae400):
	u16 BGObject index; makes it the mission's defend target and calls its
	FindNearestNode virtual. genstation sets core BGOs 3..6 this way.
===================================================================*/
void EVENT_SetDefendBGObject( u_int8_t * Data )
{
	u_int16_t Index;
	memcpy( &Index, Data, sizeof( u_int16_t ) );
	SetDefendBGObject( Index );
}

/*===================================================================
	KEX event 30 = ClearDefendBGObject (EVENT_ClearDefendBGObject @0x6adcd0):
	drops the mission's defend target (genstation clears it when a core's
	sequence completes).
===================================================================*/
void EVENT_ClearDefendBGObject( u_int8_t * Data )
{
	(void) Data;
	ClearDefendBGObject();
}
#endif /* EDITION_REMASTER */

/*===================================================================
	Procedure	:		Load .Trg File
	Input		:		char	*	Filename
	Output		:		bool	true/false
===================================================================*/
/* free the previous level's trigger data and reset the per-player trigger state */
inline void TriggerState::load_release_previous( int & i )
{
	if ( TrigVars )
	{
		for ( i = 0; i < NumOfTrigVars; i++ )
		{
			if ( TrigVars[ i ].Triggers )
				free( TrigVars[ i ].Triggers );
		}
		free( TrigVars );
	}
	TrigVars = nullptr;

	if ( Triggers )
	{
		for ( i = 0; i < NumOfTriggers; i++ )
		{
			if ( Triggers[ i ].Conditions )
				free( Triggers[ i ].Conditions );
		}
		free( Triggers );
	}
	Triggers = nullptr;

	if ( Events )
	{
		free( Events );
	}
	Events = nullptr;

	if ( Conditions )
	{
		for ( i = 0; i < NumOfConditions; i++ )
		{
			if ( Conditions[ i ].Triggers )
				free( Conditions[ i ].Triggers );
			if ( Conditions[ i ].Events )
				free( Conditions[ i].Events );
		}
		free( Conditions );
	}
	Conditions = nullptr;

	if ( TrigModQue )
	{
		free( TrigModQue );
	}
	TrigModQue = nullptr;

	for ( i = 0; i < MAX_PLAYERS; i++ )
	{
		if ( init_shortcopy && ShortTriggerCopy[ i ] )
			free( ShortTriggerCopy[ i ] );
		ShortTriggerCopy[ i ] = nullptr;
		if ( init_shortcopy && ShortTrigVarCopy[ i ] )
			free( ShortTrigVarCopy[ i ] );
		ShortTrigVarCopy[ i ] = nullptr;
	}
	init_shortcopy = 1;

	if ( ActiveConditions )
	{
		free( ActiveConditions );
	}
	ActiveConditions = nullptr;
}

/* allocate this level's trigger arrays. True: Triggerload fails. */
inline bool TriggerState::load_allocate( int & i )
{
	if ( NumOfTrigVars )
	{
		TrigVars = (TRIGGERVAR *) calloc( NumOfTrigVars, sizeof( TRIGGERVAR ) );
		if ( !TrigVars )
		{
			Msg( "TriggerLoad() malloc failed for %d triggervars", NumOfTrigVars );
			return true;
		}
		for ( i = 0; i < MAX_PLAYERS; i++ )
		{
			ShortTrigVarCopy[ i ] = (SHORTTRIGVAR *) calloc( NumOfTrigVars, sizeof( SHORTTRIGVAR ) );
			if ( !ShortTrigVarCopy[ i ] )
			{
				Msg( "TriggerLoad() malloc failed for %d short triggervars for player %d of %d",
					NumOfTrigVars, i, MAX_PLAYERS );
				return true;
			}
		}
	}

	if ( NumOfTriggers )
	{
		Triggers = (TRIGGER *) calloc( NumOfTriggers, sizeof( TRIGGER ) );
		if ( !Triggers )
		{
			Msg( "TriggerLoad() malloc failed for %d triggers", NumOfTriggers );
			return true;
		}
		for ( i = 0; i < MAX_PLAYERS; i++ )
		{
			ShortTriggerCopy[ i ] = (SHORTTRIGGER *) calloc( NumOfTriggers, sizeof( SHORTTRIGGER ) );
			if ( !ShortTriggerCopy[ i ] )
			{
				Msg( "TriggerLoad() malloc failed for %d short triggers for player %d of %d",
					NumOfTriggers, i, MAX_PLAYERS );
				return true;
			}
		}
	}

	if ( NumOfTrigMods )
	{
		TrigMods = (TRIGGERMOD *) calloc( NumOfTrigMods, sizeof( TRIGGERMOD ) );
		if ( !TrigMods )
		{
			Msg( "TriggerLoad() malloc failed for %d triggermods", NumOfTrigMods );
			return true;
		}
		TrigModQue = (TRIGGERMODQUE *) calloc( NumOfTrigModQues, sizeof( TRIGGERMODQUE ) );
		if ( !TrigModQue )
		{
			Msg( "TriggerLoad() malloc failed for %d triggermodques", NumOfTrigModQues );
			return true;
		}
		for( i = 0 ; i < NumOfTrigModQues ; i++ )
		{
			TrigModQue[i].Time = 0.0F;
		}
	}

	if ( NumOfEvents )
	{
		Events = (EVENT *) calloc( NumOfEvents, sizeof( EVENT ) );
		if ( !Events )
		{
			Msg( "TriggerLoad() malloc failed for %d events", NumOfEvents );
			return true;
		}
	}

	if ( NumOfConditions )
	{
		Conditions = (CONDITION *) calloc( NumOfConditions, sizeof( CONDITION ) );
		if ( !Conditions )
		{
			Msg( "TriggerLoad() malloc failed for %d conditions", NumOfConditions );
			return true;
		}
		ActiveConditions = (CONDITION **) calloc( NumOfConditions, sizeof( CONDITION ) );
		if ( !ActiveConditions )
		{
			Msg( "TriggerLoad() malloc failed for %d active conditions", NumOfConditions );
			return true;
		}
	}
	return false;
}

/* read the trigger variables, triggers, trigger mods, events and conditions. True: Triggerload fails. */
inline bool TriggerState::load_records( int & i, int & j, int & k, TRIGGERVAR *& v, TRIGGER *& t, TRIGGERMOD *& m, EVENT *& e, CONDITION *& c, FileReader & in )
{
	for ( i = 0; i < NumOfTrigVars; i++ )
	{
		v = &TrigVars[ i ];
		in.bytes( v->Name, sizeof( v->Name ) );

		if( !(strncasecmp( "secret" , &v->Name[0], 6 ) ) )
		{
			DebugPrintf("Loaded secret: name=%s\n",v->Name);
		}

		v->InitState = in.i32();
		v->State = v->InitState;
		v->NumOfTriggers = in.i32();
		if ( v->NumOfTriggers )
		{
			v->Triggers = (TRIGGER **) calloc( v->NumOfTriggers, sizeof( TRIGGER * ) );
			if ( !v->Triggers )
			{
				Msg( "TriggerLoad() malloc failed for %d triggers in trigvar %d of %d",
					v->NumOfTriggers, i, NumOfTrigVars );
				return true;
			}
		}
		else
			v->Triggers = nullptr;
		for ( j = 0; j < v->NumOfTriggers; j++ )
		{
			k = in.i32();
			if ( k >= NumOfTriggers )
				return true;
			v->Triggers[ j ] = &Triggers[ k ];
		}
	}

	for ( i = 0; i < NumOfTriggers; i++ )
	{
		t = &Triggers[ i ];
		t->Type = in.u8();
		j = in.i32();
		if ( j >= NumOfTrigVars )
			return true;
		t->TrigVar = &TrigVars[ j ];
		t->ActiveState = in.i32();
		t->Active = 0;
		t->NumOfConditions = in.i32();
		if ( t->NumOfConditions )
		{
			t->Conditions = (CONDITION **) calloc( t->NumOfConditions, sizeof( CONDITION * ) );
			if ( !t->Conditions )
			{
				Msg( "TriggerLoad() malloc failed for %d conditions in trigger %d of %d\n",
					t->NumOfConditions, i, NumOfTriggers );
				return true;
			}
		}
		else
			t->Conditions = nullptr;
		for ( j = 0; j < t->NumOfConditions; j++ )
		{
			k = in.i32();
			if ( k >= NumOfConditions )
				return true;
			t->Conditions[ j ] = &Conditions[ k ];
		}
	}

	for ( i = 0; i < NumOfTrigMods; i++ )
	{
		m = &TrigMods[ i ];
		m->Op = in.i32();
		j = in.i32();
		if ( j >= NumOfTrigVars )
			return true;
		m->TrigVar = &TrigVars[ j ];
		m->Val = in.i32();
		m->Time = in.f32() * 60.0f;

		j = in.i32();
		if ( j >= NumOfTrigMods )
			return true;
		m->Next = ( j < 0 ) ? nullptr : &TrigMods[ j ];

	}

	for ( i = 0; i < NumOfEvents; i++ )
	{
		e = &Events[ i ];
		e->Type = in.u8();
		in.bytes( e->Data, MAXDATAPEREVENT );
	}

	for ( i = 0; i < NumOfConditions; i++ )
	{
		c = &Conditions[ i ];
		c->NumOfTriggers = in.i32();
		if ( c->NumOfTriggers )
		{
			c->Triggers =  (TRIGGER **) calloc( c->NumOfTriggers, sizeof( TRIGGER * ) );
			if ( !c->Triggers )
			{
				Msg( "TriggerLoad() malloc failed for %d triggers in condition %d of %d",
					c->NumOfTriggers, i, NumOfConditions );
				return true;
			}
		}
		else
			c->Triggers = nullptr;
		for ( j = 0; j < c->NumOfTriggers; j++ )
		{
			k = in.i32();
			if ( k >= NumOfTriggers )
				return true;
			c->Triggers[ j ] = &Triggers[ k ];
		}
		c->NumOfEvents = in.i32();
		if ( c->NumOfEvents )
		{
			c->Events = (EVENT **) calloc( c->NumOfEvents, sizeof( EVENT * ) );
			if ( !c->Events )
			{
				Msg( "TriggerLoad() malloc failed for %d events in condition %d of %d",
					c->NumOfEvents, i, NumOfConditions );
				return true;
			}
		}
		else
			c->Events = nullptr;
		for ( j = 0; j < c->NumOfEvents; j++ )
		{
			k = in.i32();
			if ( k > NumOfEvents )
				return true;
			c->Events[ j ] = &Events[ k ];
		}
	}
	return false;
}

/* find the trigger variables the engine drives itself (level end, boss activation, temperature) */
inline void TriggerState::load_find_special_trigvars( int & i, TRIGGERVAR *& TVpnt )
{
	TVpnt =	TrigVars;
	if( TVpnt )
	{
		for( i = 0 ; i < NumOfTrigVars ; i ++ )
		{
			if( !(strncasecmp( "LEVEL_END" , &TVpnt->Name[0], 9 ) ) )
			{
				Level_End = TVpnt;
				break;
			}
			TVpnt++;
		}
	}
	if( ChangeLevel_MyGameStatus == STATUS_PostStartingSinglePlayer || ChangeLevel_MyGameStatus == STATUS_SinglePlayer || ( ChangeLevel_MyGameStatus == STATUS_TitleLoadGamePostStartingSinglePlayer) )

	{
		if( !Level_End)
		{
			Msg( "TriggerLoad() Couldnt find a Level_end var");
		}
	}

	// Search for the Avatar boss Activation
	TVpnt =	TrigVars;
	if( TVpnt )
	{
		for( i = 0 ; i < NumOfTrigVars ; i ++ )
		{
			if( !(strncasecmp( "AvatarActivated" , &TVpnt->Name[0], 15 ) ) )
			{
				AvatarActivated = TVpnt;
				break;
			}
			TVpnt++;
		}
	}

	/*===================================================================
		Search for Temperature Variable
	===================================================================*/
	TVpnt =	TrigVars;
	if( TVpnt )
	{
		for( i = 0 ; i < NumOfTrigVars ; i ++ )
		{
			if( !(strncasecmp( "Decreasetemperature" , &TVpnt->Name[0], 19 ) ) )
			{
				DecreaseTemperature = TVpnt;
				break;
			}
			TVpnt++;
		}

		TVpnt =	TrigVars;
		for( i = 0 ; i < NumOfTrigVars ; i ++ )
		{
			if( !(strncasecmp( "Minimumtemperature" , &TVpnt->Name[0], 18 ) ) )
			{
				break;
			}
			TVpnt++;
		}
	}
	/*===================================================================
		Search for Temperature Variable
	===================================================================*/
	TVpnt =	TrigVars;
	if( TVpnt )
	{
		for( i = 0 ; i < NumOfTrigVars ; i ++ )
		{
			if( !(strncasecmp( "Timelimit" , &TVpnt->Name[0], 9 ) ) )
			{
				TimeLimitTrigger = TVpnt;
				break;
			}
			TVpnt++;
		}
	}

	/*===================================================================
		Search for N64 enemy-count HUD/completion switch
	===================================================================*/
	TVpnt = TrigVars;
	if( TVpnt )
	{
		for( i = 0 ; i < NumOfTrigVars ; i ++ )
		{
			if( !(strncasecmp( "NME_COUNT" , &TVpnt->Name[0], 9 ) ) )
			{
				NME_Count = TVpnt;
				break;
			}
			TVpnt++;
		}
	}
}

bool TriggerState::load( char * Filename )
{
	long			File_Size;
	long			Read_Size;
	char		*	Buffer;
	char		*	OrgBuffer;
	int			i, j, k;
	TRIGGERVAR	*	v;
	TRIGGER		*	t;
	TRIGGERMOD	*	m;
	EVENT		*	e;
	CONDITION	*	c;
	u_int32_t			MagicNumber;
	u_int32_t			VersionNumber;
	TRIGGERVAR	*	TVpnt;


	NumOfTrigVars = 0;
	NumOfTriggers = 0;
	NumOfTrigMods = 0;
	NumOfTrigModQues = 0;
	NumOfEvents = 0;
	NumOfConditions = 0;
	Level_End = nullptr;
	AvatarActivated = nullptr;
	NME_Count = nullptr;
	EnemyCountActive = false;
	EnemyCount = 0;
	DecreaseTemperature = nullptr;
	TimeLimitTrigger = nullptr;


	File_Size = Get_File_Size( Filename );
	if( !File_Size ) {
		return true;
	}

	Buffer = (char*)malloc( File_Size );

	if( Buffer == nullptr )
		return false;
	OrgBuffer = Buffer;

	Read_Size = Read_File( Filename, Buffer, File_Size );

	if( Read_Size != File_Size )
		return false;

	FileReader in( Buffer );
	MagicNumber = in.u32();
	VersionNumber = in.u32();

	if( ( MagicNumber != MAGIC_NUMBER ) || ( VersionNumber != TRG_VERSION_NUMBER  ) )
	{
		Msg( "TriggerLoad() Incompatible triggers( .TRG ) file %s", Filename );
		return( false );
	}

	load_release_previous( i );

	NumOfTrigVars = in.i32();
	NumOfTriggers = in.i32();
	NumOfTrigMods = in.i32();
	NumOfTrigModQues = NumOfTrigMods * 2; // bodge it and scarper...
	NumOfEvents = in.i32();
	NumOfConditions = in.i32();
	NumOfActiveConditions = 0;


	if( load_allocate( i ) )
		return false;


	if( load_records( i, j, k, v, t, m, e, c, in ) )
		return false;

	load_find_special_trigvars( i, TVpnt );

	for( i = 0 ; i < NumOfTrigModQues ; i++ )
	{
		TrigModQue[i].Time = 0.0F;
	}
	NumOfActiveConditions = 0;

	free( OrgBuffer );
	return true;
}

/*===================================================================
	Procedure	:		release triggers
	Input		:		none
	Output		:		none
===================================================================*/
void TriggerState::release()
{
	int i;

	if ( TrigVars )
	{
		for ( i = 0; i < NumOfTrigVars; i++ )
		{
			if ( TrigVars[ i ].Triggers )
				free( TrigVars[ i ].Triggers );
		}
		free( TrigVars );
		for ( i = 0; i < MAX_PLAYERS; i++ )
		{
			if ( ShortTrigVarCopy[ i] )
				free( ShortTrigVarCopy[ i ] );
			ShortTrigVarCopy[ i ] = nullptr;
		}
	}
	TrigVars = nullptr;

	if ( Triggers )
	{
		for ( i = 0; i < NumOfTriggers; i++ )
		{
			if ( Triggers[ i ].Conditions )
				free( Triggers[ i ].Conditions );
		}
		free( Triggers );
		for ( i = 0; i < MAX_PLAYERS; i++ )
		{
			if ( ShortTriggerCopy[ i] )
				free( ShortTriggerCopy[ i ] );
			ShortTriggerCopy[ i ] = nullptr;
		}
	}
	Triggers = nullptr;

	if ( Events )
	{
		free( Events );
	}
	Events = nullptr;

	if ( Conditions )
	{
		for ( i = 0; i < NumOfConditions; i++ )
		{
			if ( Conditions[ i ].Triggers )
				free( Conditions[ i ].Triggers );
			if ( Conditions[ i ].Events )
				free( Conditions[ i].Events );
		}
		free( Conditions );
	}
	Conditions = nullptr;

	if ( ActiveConditions )
	{
		free( ActiveConditions );
	}
	ActiveConditions = nullptr;

	if ( TrigMods )
	{
		free( TrigMods );
	}
	TrigMods = nullptr;

	if ( TrigModQue )
	{
		free( TrigModQue );
	}
	TrigModQue = nullptr;
}

/*===================================================================
	Procedure	:	Generate Trigger list for new player
	Input		:	u_int16_t			Ship
				:	SHORTTRIGGER *	Trigger Array to be filled in
				:	BYTE		*	Number of Triggers to be filled in
				:	BYTE			Section group of Triggers
	Output		:	Nothing
===================================================================*/
void TriggerState::gen_trigger_list( u_int16_t Ship, SHORTTRIGGER * TriggerSlots, BYTE * NumTriggerSlots, BYTE Section )
{
	int16_t	Count;
	int16_t	i;
	int16_t	NumUsed = 0;

	for( Count = 0; Count < MAXGENTRIGGERCOUNT; Count++ )
	{
		i = ( Count + ( ( Section - 1 ) * MAXGENTRIGGERCOUNT ) );

		if( i < NumOfTriggers )
		{
			TriggerSlots->Active = ShortTriggerCopy[ Ship ][ i ].Active;
			TriggerSlots++;
			NumUsed++;
		}
	}


	*NumTriggerSlots = (BYTE) NumUsed;
}

/*===================================================================
	Procedure	:	Regeneralte Trigger Info from list for new player
	Input		:	SHORTTRIGGER *	Trigger Array
				:	BYTE			Number of Trigger Slots
	Output		:	Nothing
===================================================================*/
void TriggerState::regen_trigger_list( SHORTTRIGGER * Slots, BYTE Num )
{
	int16_t		Count;
	TRIGGER	*	Ptr;

	Ptr = &Triggers[ ( Ships[ WhoIAm ].Triggers * MAXGENTRIGGERCOUNT ) ];

	for( Count = 0; Count < Num; Count++ )
	{
		Ptr->Active = Slots->Active;
		Slots++;
		Ptr++;
	}
}

/*===================================================================
	Procedure	:	Copy Triggers into copy for player
	Input		:	u_int16_t		Player
	Output		:	Nothing
===================================================================*/
void TriggerState::copy_triggers( u_int16_t Player )
{
	int16_t	Count;

	for( Count = 0; Count < NumOfTriggers; Count++ )
	{
		ShortTriggerCopy[ Player ][ Count ].Active = Triggers[ Count ].Active;
	}
}

/*===================================================================
	Procedure	:	Generate TrigVar list for new player
	Input		:	u_int16_t			Ship
				:	SHORTTRIGVAR *	TrigVar Array to be filled in
				:	BYTE		*	Number of TrigVars to be filled in
				:	BYTE			Section group of TrigVars
	Output		:	Nothing
===================================================================*/
void TriggerState::gen_trigvar_list( u_int16_t Ship, SHORTTRIGVAR * TrigVarSlots, BYTE * NumTrigVarSlots, BYTE Section )
{
	int16_t	Count;
	int16_t	i;
	int16_t	NumUsed = 0;

	for( Count = 0; Count < MAXGENTRIGVARCOUNT; Count++ )
	{
		i = ( Count + ( ( Section - 1 ) * MAXGENTRIGVARCOUNT ) );

		if( i < NumOfTrigVars )
		{
			TrigVarSlots->State = ShortTrigVarCopy[ Ship ][ i ].State;
			TrigVarSlots++;
			NumUsed++;
		}
	}


	*NumTrigVarSlots = (BYTE) NumUsed;
}

/*===================================================================
	Procedure	:	Regeneralte TrigVar Info from list for new player
	Input		:	SHORTTRIGVAR *	TrigVar Array
				:	BYTE			Number of TrigVar Slots
	Output		:	Nothing
===================================================================*/
void TriggerState::regen_trigvar_list( SHORTTRIGVAR * Slots, BYTE Num )
{
	int16_t		Count;
	TRIGGERVAR	*	Ptr;

	Ptr = &TrigVars[ ( Ships[ WhoIAm ].TrigVars * MAXGENTRIGVARCOUNT ) ];

	for( Count = 0; Count < Num; Count++ )
	{
		Ptr->State = Slots->State;
		Slots++;
		Ptr++;
	}
}

/*===================================================================
	Procedure	:	Copy TrigVars into copy for player
	Input		:	u_int16_t		Player
	Output		:	Nothing
===================================================================*/
void TriggerState::copy_trigvars( u_int16_t Player )
{
	int16_t	Count;

	for( Count = 0; Count < NumOfTrigVars; Count++ )
	{
		ShortTrigVarCopy[ Player ][ Count ].State = TrigVars[ Count ].State;
	}
}

/*===================================================================
	Procedure	:	Count how may secrest there are and how many have been found..
	Input		:	int * NumOfSecrets , int * SecretsFound
	Output		:	Nothing
===================================================================*/
void TriggerState::how_many_secrets( int * NumOfSecrets , int * SecretsFound )
{
	int i;
	TRIGGERVAR	* TVpnt;

	*NumOfSecrets = 0;
	*SecretsFound = 0;
	TVpnt =	TrigVars;
	if( !TVpnt )
		return;
	for( i = 0 ; i < NumOfTrigVars ; i ++ )
	{

		if( !(strncasecmp( "secret" , &TVpnt->Name[0], 6 ) ) )
		{
			*NumOfSecrets += 1;
			if( TVpnt->State )
			{
				*SecretsFound += 1;
			}
		}
		TVpnt++;
	}
}
/*===================================================================
	Procedure	:	Has the level ended
	Input		:	Nothing
	Output		:	bool yes/no
===================================================================*/
bool TriggerState::has_level_ended()
{
	TRIGGERVAR	* TVpnt;

	TVpnt = Level_End;

	if( TVpnt )
	{
		if( TVpnt->State )
		{
			// Level is Complete...
			return true;
		}
	}

	return false;
}

/*===================================================================
	Procedure	:		Set the level as ended
	Input		:		Nothing
	Output		:		Nothing
===================================================================*/
void TriggerState::set_level_ended()
{
	if( Level_End )
		Level_End->State = 1;
}

/*===================================================================
	Procedure	:		N64 enemy-count completion rule
	Input		:		Nothing
	Output		:		Nothing
	Notes		:		Remaster kexGameModeSP::Tick: an N64 level activates
					this rule when its NME_COUNT trigger variable is nonzero
					(aztec64/nuken64/shipn64/tuben64 set it from a trigger
					area once the player is in the level). Each game step
					then counts the remaining enemy actors; when the count
					falls from nonzero to zero, LEVEL_END is set. The first
					step that sees NME_COUNT only starts the countdown.
===================================================================*/
void TriggerState::update_n64_enemy_count()
{
	if( !EnemyCountActive )
	{
		if( ( NME_Count == nullptr ) || ( NME_Count->State == 0 ) )
			return;
		EnemyCountActive = true;
		return;
	}

	int count = 0;
	for( const ENEMY * Enemy = FirstEnemyUsed; Enemy != nullptr; Enemy = Enemy->NextUsed )
		count++;

	if( ( EnemyCount != 0 ) && ( count == 0 ) )
		set_level_ended();

	EnemyCount = count;
}

/*===================================================================
	Procedure	:		Restore the enemy-count rule from a saved game
	Input		:		bool Active, int Count (enemies counted last step)
	Output		:		false if Count is out of range (the save is refused)
	Notes		:		Remaster kexGameModeSP::Serialize @0x63bca0 saves the count
					(this+0x20) and the rule's flag (this+0x2d), and
					Deserialize @0x63cab0 restores both, re-running
					InitEnemyCountDown when the flag is set. Without them
					a loaded game re-armed the rule one step late and
					started counting from zero.
===================================================================*/
bool TriggerState::restore_n64_enemy_count( bool Active, int Count )
{
	if( ( Count < 0 ) || ( Count > MAXENEMIES ) )
		return false;
	EnemyCountActive = Active;
	EnemyCount = Active ? Count : 0;
	return true;
}

/*===================================================================
	Procedure	:	Am i in cool pool
	Input		:	Nothing
	Output		:	bool yes/no
===================================================================*/
bool CheckDecreaseTemperature( void )
{
	TRIGGERVAR	* TVpnt;

	TVpnt = DecreaseTemperature;

	if( TVpnt )
	{
		if( TVpnt->State )
		{
			TVpnt->State = 0;
			return true;
		}
	}

	return false;
}

/*===================================================================
	Procedure	:	Check if timer enabled
	Input		:	Nothing
	Output		:	Nothing
===================================================================*/
void CheckTimeLimit( void )
{
	TRIGGERVAR	* TVpnt;

	TVpnt = TimeLimitTrigger;

	if( TVpnt )
	{
		if( TVpnt->State )
		{
			Countdown.rearm();

			CreateCountdownDigits();
			StartCountDown( 1, 0 );
			ResetCountDownBombTag( ( TVpnt->State * 100.0F ) );
			TimeLimitTrigger = nullptr;
		}
	}
}

/*===================================================================
	Procedure	:	Has the Avatar Boss been activated...
	Input		:	Nothing
	Output		:	bool yes/no
===================================================================*/
bool TriggerState::is_avatar_active()
{
	TRIGGERVAR	* TVpnt;

	TVpnt = AvatarActivated;

	if( TVpnt )
	{
		if( TVpnt->State )
		{
			// Avatar is Active...
			return true;
		}
	}

	return false;
}

/*===================================================================
	Procedure	:	Save Trigger arrays & Connected Global Variables
	Input		:	FILE	*	File Pointer
	Output		:	FILE	*	Updated File Pointer
===================================================================*/
FILE * TriggerState::save( FILE * fp )
{
	int				i;
	TRIGGERVAR	*	TrigVar;
	TRIGGER		*	Trig;
	TRIGGERMODQUE *	TrigQue;
	int32_t			Index;

	if( fp )
	{
		fwrite( &NumOfTrigVars, sizeof( int ), 1, fp );

		TrigVar = TrigVars;

		for( i = 0; i < NumOfTrigVars; i++ )
		{
			fwrite( &TrigVar->State, sizeof( int ), 1, fp );
			TrigVar++;
		}

		fwrite( &NumOfTriggers, sizeof( int ), 1, fp );

		Trig = Triggers;

		for( i = 0; i < NumOfTriggers; i++ )
		{
			fwrite( &Trig->Active, sizeof( int ), 1, fp );
			Trig++;
		}

		fwrite( &NumOfTrigModQues, sizeof( int ), 1, fp );

		TrigQue = TrigModQue;

		for( i = 0; i < NumOfTrigModQues; i++ )
		{
			fwrite( &TrigQue->Time, sizeof( float ), 1, fp );
			Index = (int32_t) ( TrigQue->TriggerMod - TrigMods );
			fwrite( &Index, sizeof( int32_t ), 1, fp );
			TrigQue++;
		}

	}

	return( fp );
}

/*===================================================================
	Procedure	:	Load Trigger Arrays & Connected Global Variables
	Input		:	FILE	*	File Pointer
	Output		:	FILE	*	Updated File Pointer
===================================================================*/
FILE * TriggerState::restore( FILE * fp )
{
	int				i;
	TRIGGERVAR	*	TrigVar;
	TRIGGER		*	Trig;
	TRIGGERMODQUE *	TrigQue;
	int32_t			Index;
	int				NumTrigVars;
	int				NumTrigs;
	int				NumTrigMods;

	if( fp )
	{
		/*===================================================================
				TrigVars
		===================================================================*/
		file_read( &NumTrigVars, sizeof( int ), 1, fp );

		if( NumOfTrigVars != NumTrigVars )
		{
			fclose( fp );
			return( nullptr );
		}
		TrigVar = TrigVars;

		for( i = 0; i < NumOfTrigVars; i++ )
		{
			file_read( &TrigVar->State, sizeof( int ), 1, fp );
			TrigVar++;
		}

		/*===================================================================
				Triggers
		===================================================================*/
		file_read( &NumTrigs, sizeof( int ), 1, fp );

		if( NumOfTriggers != NumTrigs )
		{
			fclose( fp );
			return( nullptr );
		}

		Trig = Triggers;

		for( i = 0; i < NumOfTriggers; i++ )
		{
			file_read( &Trig->Active, sizeof( int ), 1, fp );
			Trig++;
		}

		/*===================================================================
				TrigMods ( Qued )
		===================================================================*/
		file_read( &NumTrigMods, sizeof( int ), 1, fp );

		/* The queue grows in play (add_mod_que), so a save holds at least
		 * the level's starting size; it is grown to the saved size. The
		 * cap keeps a damaged count from asking for an absurd block. */
		if( ( NumTrigMods < NumOfTrigModQues ) || ( NumTrigMods > MAX_TRIGMODQUES ) ||
			!grow_mod_que( NumTrigMods ) )
		{
			fclose( fp );
			return( nullptr );
		}

		TrigQue = TrigModQue;

		for( i = 0; i < NumOfTrigModQues; i++ )
		{
			/* A free entry (time 0) holds whatever its pointer was, often
			 * none, and is not read; a queued one names its trigger mod. */
			if( !save_read( fp, TrigQue->Time ) || !save_read( fp, Index ) )
			{
				fclose( fp );
				return( nullptr );
			}
			if( ( Index >= 0 ) && ( Index < NumOfTrigMods ) )
				TrigQue->TriggerMod = ( TrigMods + Index );
			else if( TrigQue->Time == 0.0F )
				TrigQue->TriggerMod = nullptr;
			else
			{
				TrigQue->Time = 0.0F;
				fclose( fp );
				return( nullptr );
			}
			TrigQue++;
		}

	}

	return( fp );
}

namespace { TriggerState g_triggers; }

bool Triggerload( char * Filename ) { return g_triggers.load( Filename ); }
void ReleaseTriggers( void ) { g_triggers.release(); }
void ApplyTriggerMod( TRIGGERMOD * TrigMod ) { g_triggers.apply_mod( TrigMod ); }
void AddCondition( CONDITION * Con ) { g_triggers.add_condition( Con ); }
void ProcessActiveConditions( void ) { g_triggers.process_active_conditions(); }
void GenTriggerList( u_int16_t Ship, SHORTTRIGGER * TriggerSlots, BYTE * NumTriggerSlots, BYTE Section ) { g_triggers.gen_trigger_list( Ship, TriggerSlots, NumTriggerSlots, Section ); }
void RegenTriggerList( SHORTTRIGGER * Slots, BYTE Num ) { g_triggers.regen_trigger_list( Slots, Num ); }
void CopyTriggers( u_int16_t Player ) { g_triggers.copy_triggers( Player ); }
void GenTrigVarList( u_int16_t Ship, SHORTTRIGVAR * TrigVarSlots, BYTE * NumTrigVarSlots, BYTE Section ) { g_triggers.gen_trigvar_list( Ship, TrigVarSlots, NumTrigVarSlots, Section ); }
void RegenTrigVarList( SHORTTRIGVAR * Slots, BYTE Num ) { g_triggers.regen_trigvar_list( Slots, Num ); }
void CopyTrigVars( u_int16_t Player ) { g_triggers.copy_trigvars( Player ); }
void HowManySecrets( int * NumOfSecrets , int * SecretsFound ) { g_triggers.how_many_secrets( NumOfSecrets, SecretsFound ); }
bool HasLevelEnded( void ) { return g_triggers.has_level_ended(); }
void SetLevelEnd( void ) { g_triggers.set_level_ended(); }
void UpdateN64EnemyCount( void ) { g_triggers.update_n64_enemy_count(); }
void N64EnemyCountState( bool * Active, int * Count ) { g_triggers.n64_enemy_count_state( Active, Count ); }
bool RestoreN64EnemyCount( bool Active, int Count ) { return g_triggers.restore_n64_enemy_count( Active, Count ); }
bool IsAvatarActive( void ) { return g_triggers.is_avatar_active(); }
FILE * SaveAllTriggers( FILE * fp ) { return g_triggers.save( fp ); }
FILE * LoadAllTriggers( FILE * fp ) { return g_triggers.restore( fp ); }
