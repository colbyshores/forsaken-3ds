/* aifire.cpp -- turret fire mode and the shared gun driver.
 * AI_TURRET_FIREATTARGET is AIMODE_FIRE for TURRET_AI enemies, entered from
 * AI_TURRET_SCAN; every RESET_VALIDATE_TIME it rechecks range and LOS and
 * closes back to SCAN when the player is lost. AI_UPDATEGUNS, called by most
 * modes, aims each GUNOBJECT at the target with look-ahead and fires it on
 * reload (single shots or bursts); it fires only while AI_ICANSEEPLAYER is
 * set, except for SPLINE enemies. A shot leaves along the gun's
 * forward; Remaster guns can instead fire straight at the target (AutoAim)
 * or along their FIREPOS direction (GunShotDir).
 */

#include	<stdio.h>
#include <math.h>

#include "game/main.h"
#include "math/new3d.h"
#include "math/quat.h"
#include "data/mload.h"
#include "game/compobjects.h"
#include "game/bgobjects.h"
#include "game/object.h"
#include "world/node.h"
#include "net/networking.h"
#include "game/ships.h"
#include "rendering/text.h"
#include "game/triggers.h"
#include "math/sphere.h"
#include "game/pickups.h"
#include "game/compobjects.h"
#include "game/enemies.h"
#include "ai/ai.h"
#include "game/primary.h"
#include "game/secondary.h"
#include "game/oct2.h"
#include "game/boss_maldroid.h"

/*===================================================================
	Procedure	:	TURRET Fire At Target..
	Input		:	ENEMY * Enemy
	Output		:	Nothing
===================================================================*/
void AI_TURRET_FIREATTARGET( ENEMY * Enemy )
{
	OBJECT * TObject;

	TObject = (OBJECT*) Enemy->TShip;


	if( (Enemy->Type != ENEMY_MissileTurret) )
	{
		if( Enemy->Object.Animating && !(Enemy->Object.CurAnimSeq == TURRETSEQ_Fire) )
		{
			return;
		}
	}else{
		if( !Enemy->Object.Animating )
		{
			SetCurAnimSeq( TURRETSEQ_Open, &Enemy->Object );
		}
	}



	AI_THINK( Enemy , true , true );


	// Is it time to validate target ?
	if ( Enemy->Timer == 0.0F )
	{
		if( !TObject || !( Enemy->AIFlags & AI_ANYPLAYERINRANGE ) || !AI_ClearLOS( &Enemy->Object.Pos ,Enemy->Object.Group , &TObject->Pos ) )
		{
			Enemy->AIFlags &= ~AI_ICANSEEPLAYER;
			SetCurAnimSeq( TURRETSEQ_Closing, &Enemy->Object );
			AI_SetSCAN( Enemy );
			return;
		}
		Enemy->Timer  =	RESET_VALIDATE_TIME + (float) Random_Range( (u_int16_t) RESET_VALIDATE_TIME );

	}else{
		Enemy->Timer -= framelag;
		if( Enemy->Timer < 0.0F )
			Enemy->Timer = 0.0F;
	}

	Enemy->AIFlags |= AI_ICANSEEPLAYER;
	AI_UPDATEGUNS( Enemy );
}

/* Bullet speed AI_LookAhead leads a secondary-weapon gun with. */
[[gnu::always_inline]] static inline float GunSecLookSpeed( u_int16_t GunType )
{
#ifdef EDITION_REMASTER
	const float Speed = MaldroidGunLookSpeed( GunType, SecondaryWeaponAttribs[ GunTypes[ GunType ].WeaponType ].Speed );
	return GunTypes[ GunType ].KexFlight ? ( Speed * KEX_TICK ) : Speed;	/* lead the speed it will fly */
#else
	return SecondaryWeaponAttribs[ GunTypes[ GunType ].WeaponType ].Speed;
#endif
}

#ifdef EDITION_REMASTER
/* the frame a gun's shot leaves in, as KEX's kexForsakenAIBrain::UpdateGuns
 * (ForsakenEx 0x5d5710) sends it: along the gun's forward (the 1998 rule), or
 * for a gun with AutoAim straight from the muzzle at the target, or with
 * FireAlongFirePosDir along the gun-relative FIREPOS direction. When the
 * direction is not the gun's forward it is made unit length and the gun's
 * up vector is turned to be perpendicular to it, because the shot's
 * orientation is built from that pair (QUAT::FromDirAndUp) while it moves
 * along the direction alone: a skewed pair draws a climbing missile level
 * and makes homing snap its course. KEX builds the orientation from the
 * direction alone. */
[[gnu::always_inline]] static inline void GunShotDir( ENEMY * Enemy, GUNOBJECT * GObject, FIREPOS * FirePosPnt, VECTOR & FireOffset, OBJECT * TObject, VECTOR & TempVector, VECTOR & TempUpVector )
{
	VECTOR	Up;
	float	Along;

	ApplyMatrix( &GObject->Mat, &SlideUp, &TempUpVector );
	if( GunTypes[GObject->Type].AutoAim )
	{
		TempVector.x = TObject->Pos.x - ( Enemy->Object.Pos.x + FireOffset.x );
		TempVector.y = TObject->Pos.y - ( Enemy->Object.Pos.y + FireOffset.y );
		TempVector.z = TObject->Pos.z - ( Enemy->Object.Pos.z + FireOffset.z );
		if( ( TempVector.x * TempVector.x ) + ( TempVector.y * TempVector.y ) + ( TempVector.z * TempVector.z ) <= 1.0F )
		{
			ApplyMatrix( &GObject->Mat, &Forward, &TempVector );
			return;
		}
	}
	else if( GunTypes[GObject->Type].FireAlongFirePosDir )
	{
		ApplyMatrix( &GObject->Mat, &FirePosPnt->Dir[GObject->FirePosCount], &TempVector );
	}
	else
	{
		ApplyMatrix( &GObject->Mat, &Forward, &TempVector );
		return;
	}

	NormaliseVector( &TempVector );
	Along = DotProduct( &TempUpVector, &TempVector );
	Up.x = TempUpVector.x - ( Along * TempVector.x );
	Up.y = TempUpVector.y - ( Along * TempVector.y );
	Up.z = TempUpVector.z - ( Along * TempVector.z );
	if( ( Up.x * Up.x ) + ( Up.y * Up.y ) + ( Up.z * Up.z ) > 1.0e-4F )
	{
		NormaliseVector( &Up );
		TempUpVector = Up;
	}
}

/* fire a gun's secondary weapon and return the missile (INDEX_NONE if
 * none). A homing missile from a HomeOnTarget gun
 * gets an open view cone (cosine -1), so it locks on to the target as soon
 * as it can see it, whichever way it was launched, and keeps it while it
 * can: KEX steers an enemy projectile at its owner's target from launch
 * without a view-cone search (kexParticle::AimAtTarget, ForsakenEx
 * 0x711550). The 1998 line-of-sight test for the lock is kept, except for
 * a KexFlight gun, whose missile is flown wholly as KEX flies it. */
[[gnu::always_inline]] static inline u_int16_t FireGunSecondary( ENEMY * Enemy, GUNOBJECT * GObject, VECTOR & FireOffset, VECTOR & TempVector, VECTOR & TempUpVector, VECTOR & TempOffset )
{
	u_int16_t	Missile;

	Missile = InitOneSecBull( OWNER_ENEMY, Enemy->Index, ++Enemy->BulletID, Enemy->Object.Group,
							  &Enemy->Object.Pos, &FireOffset, &TempVector, &TempUpVector,
							  &TempOffset, GunTypes[GObject->Type].WeaponType, false );
	if( ( Missile != INDEX_NONE ) && GunTypes[GObject->Type].HomeOnTarget && ( SecBulls[ Missile ].MoveType == MISMOVE_HOMING ) )
	{
		SecBulls[ Missile ].ViewCone = -1.0F;
		SecBulls[ Missile ].Flags |= SECFLAGS_OwnerTargetOnly;	/* the open cone is for ships: no mine or missile search */
	}
	if( ( Missile != INDEX_NONE ) && GunTypes[GObject->Type].KexFlight )
	{
		for( u_int16_t Ship = 0; Ship < MAX_PLAYERS; Ship++ )
		{
			if( &Ships[ Ship ].Object == (OBJECT *) Enemy->TShip )
				LaunchKexMissile( Missile, Ship );
		}
	}
	return Missile;
}
#endif

/*===================================================================
	Procedure	:	Update an Enemies Guns...
	Input		:	ENEMY * Enemy
	Output		:	Nothing
===================================================================*/
void AI_UPDATEGUNS( ENEMY * Enemy )
{
	OBJECT * TObject;
	GUNOBJECT * GObject;
	VECTOR		TempVector;
	VECTOR		TempUpVector;
	VECTOR		TempOffset = { 0.0F, 0.0F, 0.0F };
	VECTOR		NewPos;
	VECTOR		FireOffset;
	FIREPOS *	FirePosPnt;
	VECTOR		AimOffset;
	u_int16_t		i;
	BYTE		Weapon;

	TObject = (OBJECT*) Enemy->TShip;

	if( !TObject || TObject->Mode != NORMAL_MODE )
		return;

	GObject = Enemy->Object.FirstGun;


	while( GObject )
	{

		if( TObject && ( (Enemy->AIFlags & AI_ICANSEEPLAYER) || (Enemy->Object.ControlType == ENEMY_CONTROLTYPE_SPLINE) ) )
		{
			FirePosPnt = EnemyTypes[Enemy->Type].GunFirePoints[GObject->GunNum>>1];
			ApplyMatrix( &GObject->Mat , &FirePosPnt->Points[GObject->FirePosCount] , &FireOffset );
			FireOffset.x += GObject->FirePos.x;
			FireOffset.y += GObject->FirePos.y;
			FireOffset.z += GObject->FirePos.z;
			FireOffset.x -= Enemy->Object.Pos.x;
			FireOffset.y -= Enemy->Object.Pos.y;
			FireOffset.z -= Enemy->Object.Pos.z;

			ApplyMatrix( &GObject->Mat, EnemyTypes[ Enemy->Type ].GunAimPos[GObject->GunNum>>1], &AimOffset );
			AimOffset.x += Enemy->Object.Pos.x;
			AimOffset.y += Enemy->Object.Pos.y;
			AimOffset.z += Enemy->Object.Pos.z;

			if( !GunTypes[GObject->Type].BurstMasterCount )
			{
				// Normal gun that just fires when it can..

				if( GunTypes[GObject->Type].PrimarySecondary )
				{
					AI_LookAhead( EnemyTypes[Enemy->Type].Behave.Anticipate_Move ,&AimOffset, TObject , &NewPos , GunSecLookSpeed( GObject->Type ));
				}else{
					AI_LookAhead( EnemyTypes[Enemy->Type].Behave.Anticipate_Move ,&AimOffset, TObject , &NewPos , PrimaryWeaponAttribs[GunTypes[GObject->Type].WeaponType].Speed[GunTypes[GObject->Type].PowerLevel]);
				}


				AI_AimAtTarget( &GObject->InvMat , &AimOffset, &NewPos );
				GObject->AIMoveFlags |= AimData.Flags;
				GObject->AI_Angle = AimData.Angle;

				if( GObject->Type == GUN_MetaTankMain )
				{
					if( (GObject->ReloadTime <= (0.5F*60.0F) ) && !Enemy->Object.Animating )
					{
						SetCurAnimSeq( 0, &Enemy->Object );
					}
				}
				if( GObject->ReloadTime <= 0.0F && ( (( ( GObject->AI_Angle.x < GunTypes[GObject->Type].BurstAngle && GObject->AI_Angle.x > -GunTypes[GObject->Type].BurstAngle )
					&& ( GObject->AI_Angle.y < GunTypes[GObject->Type].BurstAngle && GObject->AI_Angle.y > -GunTypes[GObject->Type].BurstAngle ) )  ) || GObject->Type == GUN_MetaTankMain ) )
				{
#ifdef EDITION_REMASTER
					GunShotDir( Enemy, GObject, FirePosPnt, FireOffset, TObject, TempVector, TempUpVector );
#else
					ApplyMatrix( &GObject->Mat, &Forward, &TempVector );
					ApplyMatrix( &GObject->Mat, &SlideUp, &TempUpVector );
#endif

					if( !(Enemy->Object.Flags & SHIP_Scattered ) && (!GunTypes[GObject->Type].Range || ( DistanceVector2Vector( &TObject->Pos , &Enemy->Object.Pos) < GunTypes[GObject->Type].Range ) ))
					{

						if(Enemy->Object.ControlType == ENEMY_CONTROLTYPE_TURRET_AI)
						{
							if( !Enemy->Object.Animating && (Enemy->Type != ENEMY_MissileTurret) )
							{
								SetCurAnimSeq( TURRETSEQ_Fire, &Enemy->Object );
							}
						}

						if( GunTypes[GObject->Type].PrimarySecondary )
						{
#ifdef EDITION_REMASTER
							i = FireGunSecondary( Enemy, GObject, FireOffset, TempVector, TempUpVector, TempOffset );
							MaldroidGunFired( GObject->Type, i );
#else
							InitOneSecBull( OWNER_ENEMY, Enemy->Index, ++Enemy->BulletID, Enemy->Object.Group,
								&Enemy->Object.Pos, &FireOffset, &TempVector, &TempUpVector,
								&TempOffset, GunTypes[GObject->Type].WeaponType, false );
#endif

						}else{
							/* BodgePrimaryWeapon rewrites NME_* weapons to player
							 * pickups when PickupHeld <= PICKUP_Laser. For NME_*
							 * enemy weapons (Pulsar etc.) the rewrite produces
							 * a player weapon that EnemyFirePrimary silently
							 * drops — skip it for already-NME slots. */
							if( GunTypes[GObject->Type].WeaponType >= NME_PULSAR )
								Weapon = GunTypes[GObject->Type].WeaponType;
							else
								Weapon = BodgePrimaryWeapon( GunTypes[GObject->Type].WeaponType, Enemy->PickupHeld );

							i = EnemyFirePrimary( OWNER_ENEMY, Enemy->Index, ++Enemy->BulletID, Weapon,
										Enemy->Object.Group, &Enemy->Object.Pos, &FireOffset, &TempVector, &TempUpVector,
										GunTypes[GObject->Type].PowerLevel, (GunTypes[GObject->Type].PowerLevel +1) * 33.0F, false, GObject );
							if( i != INDEX_NONE )
							{
								PrimBulls[i].FirePoint = GObject->FirePosCount;
							}
						}
						GObject->FirePosCount++;
						if( GObject->FirePosCount >= FirePosPnt->NumPoints )
							GObject->FirePosCount = 0;


						GObject->ReloadTime =GunTypes[GObject->Type].ReloadTime;
					}
				}
			}else{
				// A Gun That Does a Burst...
				if( GObject->BurstCount )
				{

					if( GunTypes[GObject->Type].PrimarySecondary )
					{
						AI_LookAhead( EnemyTypes[Enemy->Type].Behave.Anticipate_Move ,&AimOffset, TObject , &NewPos , GunSecLookSpeed( GObject->Type ));
					}else{
						AI_LookAhead( EnemyTypes[Enemy->Type].Behave.Anticipate_Move ,&AimOffset, TObject , &NewPos , PrimaryWeaponAttribs[GunTypes[GObject->Type].WeaponType].Speed[GunTypes[GObject->Type].PowerLevel]);
					}
					AI_AimAtTarget( &GObject->InvMat , &AimOffset, &NewPos );
					GObject->AIMoveFlags |= AimData.Flags;
					GObject->AIMoveFlags &= ~(AI_CONTROL_TURNLEFT + AI_CONTROL_TURNRIGHT );
					GObject->AI_Angle = AimData.Angle;
					if( GObject->BurstStartSign	< 0.0F )
					{
						GObject->AIMoveFlags |= AI_CONTROL_TURNLEFT;
					}else{
						GObject->AIMoveFlags |= AI_CONTROL_TURNRIGHT;
					}
					if( !(Enemy->Object.Flags & SHIP_Scattered ) &&GObject->ReloadTime <= 0.0F )
					{
#ifdef EDITION_REMASTER
						GunShotDir( Enemy, GObject, FirePosPnt, FireOffset, TObject, TempVector, TempUpVector );
#else
						ApplyMatrix( &GObject->Mat, &Forward, &TempVector );
						ApplyMatrix( &GObject->Mat, &SlideUp, &TempUpVector );
#endif

						if(Enemy->Object.ControlType == ENEMY_CONTROLTYPE_TURRET_AI)
						{
							if( !Enemy->Object.Animating && (Enemy->Type != ENEMY_MissileTurret) )
							{
								SetCurAnimSeq( TURRETSEQ_Fire, &Enemy->Object );
							}
						}

						if( GunTypes[GObject->Type].PrimarySecondary )
						{
#ifdef EDITION_REMASTER
							i = FireGunSecondary( Enemy, GObject, FireOffset, TempVector, TempUpVector, TempOffset );
							MaldroidGunFired( GObject->Type, i );
#else
							InitOneSecBull( OWNER_ENEMY, Enemy->Index, ++Enemy->BulletID, Enemy->Object.Group,
								&Enemy->Object.Pos, &FireOffset, &TempVector, &TempUpVector,
								&TempOffset, GunTypes[GObject->Type].WeaponType, false );
#endif

						}else{
							/* BodgePrimaryWeapon rewrites NME_* weapons to player
							 * pickups when PickupHeld <= PICKUP_Laser. For NME_*
							 * enemy weapons (Pulsar etc.) the rewrite produces
							 * a player weapon that EnemyFirePrimary silently
							 * drops — skip it for already-NME slots. */
							if( GunTypes[GObject->Type].WeaponType >= NME_PULSAR )
								Weapon = GunTypes[GObject->Type].WeaponType;
							else
								Weapon = BodgePrimaryWeapon( GunTypes[GObject->Type].WeaponType, Enemy->PickupHeld );

							i = EnemyFirePrimary( OWNER_ENEMY, Enemy->Index, ++Enemy->BulletID, Weapon,
										Enemy->Object.Group, &Enemy->Object.Pos, &FireOffset, &TempVector, &TempUpVector,
										GunTypes[GObject->Type].PowerLevel, (GunTypes[GObject->Type].PowerLevel +1) * 33.0F, false, GObject );
							if( i != INDEX_NONE )
							{
								PrimBulls[i].FirePoint = GObject->FirePosCount;
							}
						}

						GObject->FirePosCount++;
						if( GObject->FirePosCount >= FirePosPnt->NumPoints )
							GObject->FirePosCount = 0;

						GObject->ReloadTime = GunTypes[GObject->Type].ReloadTime;
						GObject->BurstCount--;
					}
				}

				if( !GObject->BurstCount && GunTypes[GObject->Type].BurstMasterCount )
				{

					if( GunTypes[GObject->Type].PrimarySecondary )
					{
						AI_LookAhead( EnemyTypes[Enemy->Type].Behave.Anticipate_Move ,&AimOffset, TObject , &NewPos , GunSecLookSpeed( GObject->Type ));
					}else{
						AI_LookAhead( EnemyTypes[Enemy->Type].Behave.Anticipate_Move ,&AimOffset, TObject , &NewPos , PrimaryWeaponAttribs[GunTypes[GObject->Type].WeaponType].Speed[GunTypes[GObject->Type].PowerLevel]);
					}

					AI_AimAtTarget( &GObject->InvMat , &AimOffset, &NewPos );
					GObject->AIMoveFlags |= AimData.Flags;
					GObject->AI_Angle = AimData.Angle;
					if( GObject->BurstTime == 0.0F )
					{
						if( (GObject->AI_Angle.y <= GunTypes[GObject->Type].BurstAngle) && (GObject->AI_Angle.y >= -GunTypes[GObject->Type].BurstAngle) )
						{
							GObject->BurstCount = GunTypes[GObject->Type].BurstMasterCount;
							GObject->BurstTime = GunTypes[GObject->Type].BurstMasterTime;
							GObject->BurstStartSign = GObject->AI_Angle.y;
						}
					}
				}

			}
		}
		GObject = GObject->Next;
	}
}
