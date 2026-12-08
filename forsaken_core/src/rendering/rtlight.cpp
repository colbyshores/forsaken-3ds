#include <stdio.h>
#include <math.h>

#include "game/main.h"
#include <type_traits>
#include "data/file.h"
#include "data/save_check.h"
#include "math/new3d.h"
#include "math/quat.h"
#include "data/mload.h"
#include "game/compobjects.h"
#include "game/object.h"
#include "net/networking.h"
#include "game/triggers.h"
#include "game/pickups.h"
#include "util/util.h"
#include "rendering/rtlight.h"
#include "rendering/lights.h"
#include "game/oct2.h"

/******************************************************************************************
	Defines
*******************************************************************************************/
constexpr int RTL_VERSION_NUMBER = 2;


constexpr auto HALF_PI = (0.5F * PI);
constexpr auto TWO_PI = (2.0F * PI);


#define fread_var( F, V ) \
	if ( fread( &(V), sizeof( V ), 1, (F) ) != 1 ) \
	{\
		rt_lights = 0;\
		fclose( F );\
		Msg( "LoadRTLights() error reading '" #V "' from Real-Time Lights (.RTL) file " );\
		return false;\
	}


#define RANDOM() ( (float) rand() / RAND_MAX )

/******************************************************************************************
	Globals
*******************************************************************************************/
namespace {

/* The level's real-time lights (one instance, g_rtlights): loaded from the
 * level's .RTL file, animated each frame, switched by triggers, and saved
 * with the game. */
class RealTimeLights {
	public:
	bool  load();
	bool  release();
	void  process();
	void  enable( u_int16_t *data );
	void  disable( u_int16_t *data );
	FILE *save( FILE *fp );
	FILE *restore( FILE *fp );
	void      claim_saved( const SaveListWalk & InUse, SaveListWalk & Claimed );

	private:
	u_int16_t rt_lights = 0;
	RT_LIGHT *rt_light = nullptr;
};

} // namespace

/******************************************************************************************
	Load real-time game lights for level
*******************************************************************************************/
bool RealTimeLights::load()
{
	FILE	*	fp;
	int8_t		Filename[ 256 ];
	const char	*	NewExt = ".RTL";
	u_int32_t		MagicNumber;
	u_int32_t		VersionNumber;
	int			j;
	RT_LIGHT *	light;
	u_int16_t		type;
	XLIGHT	*	xlight;
	RT_FIXED_LIGHT		*fixed;
	RT_PULSING_LIGHT	*pulse;
	RT_FLICKERING_LIGHT	*flicker;
	RT_SPOT_LIGHT		*spot;

	Change_Ext( (char*)&LevelNames[ LevelNum ][ 0 ], (char*)&Filename[ 0 ], sizeof( Filename ), (char*)NewExt );


	fp = file_open( (char*)&Filename[ 0 ], "rb" );

	if( fp )
	{
		fread_var( fp, MagicNumber );
		fread_var( fp, VersionNumber );

		if( ( MagicNumber != MAGIC_NUMBER ) || ( VersionNumber != RTL_VERSION_NUMBER  ) )
		{
			fclose( fp );
			Msg( "LoadRTLights() Incompatible Real-Time Lights (.RTL) file %s", &Filename[ 0 ] );
			return( false );
		}

		fread_var( fp, rt_lights );

		if ( rt_lights )
		{
			rt_light = (RT_LIGHT *) calloc( rt_lights, sizeof( RT_LIGHT ) );
			if ( !rt_light )
			{
				fclose( fp );
				Msg( "LoadRTLights() malloc failed for %d Real-Time Lights ", rt_lights );
				rt_lights = 0;
				return false ;
			}

			for ( j = 0; j < rt_lights; j++ )
			{
				rt_light[ j ].xlight = INDEX_NONE;
				rt_light[ j ].enabled = false;
			}

			for ( j = 0; j < rt_lights; j++ )
			{
				light = &rt_light[ j ];
				fread_var( fp, type );
				light->type = (LIGHTTYPE) type;
				fread_var( fp, light->group );
				fread_var( fp, light->pos.x );
				fread_var( fp, light->pos.y );
				fread_var( fp, light->pos.z );
				fread_var( fp, light->range );
				fread_var( fp, light->r );
				fread_var( fp, light->g );
				fread_var( fp, light->b );
				light->r *= 255.0F;
				light->g *= 255.0F;
				light->b *= 255.0F;
				fread_var( fp, type );
				light->generation_type = (GENTYPE) type;
				fread_var( fp, light->generation_delay );
				switch ( light->type )
				{
				case LIGHT_FIXED:
					fixed = &light->fixed;
					fread_var( fp, type );
					fixed->on_type = (PULSETYPE) type;
					fread_var( fp, type );
					fixed->off_type = (PULSETYPE) type;
					fread_var( fp, fixed->on_time );
					fread_var( fp, fixed->off_time );
					fixed->on_time *= ANIM_SECOND;
					fixed->off_time *= ANIM_SECOND;
					break;
				case LIGHT_PULSING:
					pulse = &light->pulse;
					fread_var( fp, type );
					pulse->type = (PULSETYPE) type;
					fread_var( fp, pulse->on_time );
					fread_var( fp, pulse->stay_on_time );
					fread_var( fp, pulse->off_time );
					fread_var( fp, pulse->stay_off_time );
					pulse->on_time *= ANIM_SECOND;
					pulse->stay_on_time *= ANIM_SECOND;
					pulse->off_time *= ANIM_SECOND;
					pulse->stay_off_time *= ANIM_SECOND;
					pulse->stay_on_point = pulse->on_time + pulse->stay_on_time;
					pulse->off_point = pulse->stay_on_point + pulse->off_time;
					pulse->total_time = pulse->off_point + pulse->stay_off_time;
					break;
				case LIGHT_FLICKERING:
					flicker = &light->flicker;
					fread_var( fp, flicker->stay_on_chance );
					fread_var( fp, flicker->stay_off_chance );
					fread_var( fp, flicker->stay_on_time );
					fread_var( fp, flicker->stay_off_time );
					flicker->stay_on_time *= ANIM_SECOND;
					flicker->stay_off_time *= ANIM_SECOND;
					break;
				case LIGHT_SPOT:
					spot = &light->spot;
					fread_var( fp, spot->dir.x );
					fread_var( fp, spot->dir.y );
					fread_var( fp, spot->dir.z );
					fread_var( fp, spot->up.x );
					fread_var( fp, spot->up.y );
					fread_var( fp, spot->up.z );
					fread_var( fp, spot->cone );
					fread_var( fp, spot->rotation_period );
					if ( spot->rotation_period )
						spot->rotation_speed = 2 * PI / ( spot->rotation_period * ANIM_SECOND );
					else
						spot->rotation_speed = 0.0F;
					spot->angle = 0.0F;
					break;
				}
				light->now_time = 0.0F;
				switch ( light->generation_type )
				{
				case GENTYPE_Initialised:
					light->enabled = true;
					light->state = STATE_TURNING_ON;
					light->delay = 0.0F;
					break;
				case GENTYPE_Time:
					light->enabled = false;
					light->state = STATE_OFF;
					light->delay = light->generation_delay * ANIM_SECOND;
					break;
				case GENTYPE_Trigger:
					light->enabled = false;
					light->state = STATE_OFF;
					light->delay = 0.0F;
					break;
				}
				light->xlight = FindFreeXLight();
				if ( light->xlight != INDEX_NONE )
				{
					xlight = &XLights[ light->xlight ];
					xlight->Pos = light->pos;
					xlight->Size = light->range;
					xlight->SizeCount = 0.0F;
					xlight->r = light->r;
					xlight->g = light->g;
					xlight->b = light->b;
					xlight->Group = light->group;
					xlight->Visible = false;
					if ( light->type == LIGHT_SPOT )
					{
						xlight->Type = SPOT_LIGHT;
						xlight->CosArc = (float) fast_cosf( D2R( light->spot.cone * 0.5F ) );
					}
				}
			}
		}
		fclose( fp );
	}

	return true;
}


/******************************************************************************************
	Release real-time game lights for level
*******************************************************************************************/
bool RealTimeLights::release()
{
	int j;
	RT_LIGHT *light;

	if ( rt_light )
	{
		for ( j = 0; j < rt_lights; j++ )
		{
			light = &rt_light[ j ];
			if ( light->xlight != INDEX_NONE )
			{
				KillUsedXLight( light->xlight );
				light->xlight = INDEX_NONE;
			}
		}

		free( rt_light );
	}
	rt_light = nullptr;
	rt_lights = 0;

	return true;
}

static void InterpLightOn( RT_LIGHT *light, float t, PULSETYPE type )
{
	XLIGHT *xlight;

	xlight = &XLights[ light->xlight ];
	switch ( type )
	{
	case PULSE_BLINK:
		t = 1.0F;
		break;
	case PULSE_RAMP:
		break;
	case PULSE_HALFWAVE:
		t = (float) fast_sinf( HALF_PI * t );
		break;
	case PULSE_WAVE:
		t = 0.5F + 0.5F * (float) fast_sinf( PI * t - HALF_PI );
		break;
	}
	xlight->r = t * light->r;
	xlight->g = t * light->g;
	xlight->b = t * light->b;
	xlight->Visible = ( t > 0.0F ) ? true : false;
	light->intensity = t;
}


static void InterpLightOff( RT_LIGHT *light, float t, PULSETYPE type )
{
	XLIGHT *xlight;

	xlight = &XLights[ light->xlight ];
	switch ( type )
	{
	case PULSE_BLINK:
		t = 0.0F;
		break;
	case PULSE_RAMP:
		t = 1.0F - t;
		break;
	case PULSE_HALFWAVE:
		t = (float) fast_sinf( HALF_PI + HALF_PI * t );
		break;
	case PULSE_WAVE:
		t = 0.5F + 0.5F * (float) fast_sinf( PI * t + HALF_PI );
		break;
	}
	xlight->r = t * light->r;
	xlight->g = t * light->g;
	xlight->b = t * light->b;
	xlight->Visible = ( t > 0.0F ) ? true : false;
	light->intensity = t;
}


static float TurnOnPoint( RT_LIGHT *light, PULSETYPE type )
{
	float t = 0.0f;

	switch ( type )
	{
	case PULSE_BLINK:
		t = light->intensity;
		break;
	case PULSE_RAMP:
		t = light->intensity;
		break;
	case PULSE_HALFWAVE:
		/* @vfp-exempt R6 — inverse trig has no LUT form (fast trig is sin/cos only); LUT-izing is new numeric work needing a fidelity capture. measured n/a. Verified 2026-10-25. */
		t = (float) asinf( light->intensity ) / HALF_PI;
		break;
	case PULSE_WAVE:
		/* @vfp-exempt R6 — inverse trig has no LUT form (fast trig is sin/cos only); LUT-izing is new numeric work needing a fidelity capture. measured n/a. Verified 2026-10-25. */
		t = ( (float) asinf( light->intensity ) + HALF_PI ) / PI;
		break;
	}

	return t;
}


static float TurnOffPoint( RT_LIGHT *light, PULSETYPE type )
{
	float t = 0.0f;

	switch ( type )
	{
	case PULSE_BLINK:
		t = 1.0F - light->intensity;
		break;
	case PULSE_RAMP:
		t = 1.0F - light->intensity;
		break;
	case PULSE_HALFWAVE:
		/* @vfp-exempt R6 — inverse trig has no LUT form (fast trig is sin/cos only); LUT-izing is new numeric work needing a fidelity capture. measured n/a. Verified 2026-10-25. */
		t = ( HALF_PI - (float) asinf( light->intensity ) ) / HALF_PI;
		break;
	case PULSE_WAVE:
		/* @vfp-exempt R6 — inverse trig has no LUT form (fast trig is sin/cos only); LUT-izing is new numeric work needing a fidelity capture. measured n/a. Verified 2026-10-25. */
		t = ( HALF_PI - (float) asinf( light->intensity ) ) / PI;
		break;
	}

	return t;
}


/******************************************************************************************
	Process real-time game lights
*******************************************************************************************/
void RealTimeLights::process()
{
	int j;
	RT_LIGHT *light;
	XLIGHT *xlight;
	RT_FIXED_LIGHT *fixed;
	RT_PULSING_LIGHT *pulse;
	RT_FLICKERING_LIGHT *flicker;
	RT_SPOT_LIGHT *spot;
	float chance;
	MATRIX rotmat;

	for ( j = 0; j < rt_lights; j++ )
	{
		light = &rt_light[ j ];
		if ( light->xlight == INDEX_NONE )
			continue; // only happens if run out of XLIGHTs
		xlight = &XLights[ light->xlight ];
		if ( light->delay > 0.0F )
		{
			light->delay -= framelag;
			if ( light->delay <= 0.0F )
			{
				light->enabled = true;
			}
		}
		if ( light->enabled )
		{
			switch ( light->type )
			{
			case LIGHT_FIXED:
				fixed = &light->fixed;
				switch ( light->state )
				{
				case STATE_OFF:
					light->now_time = 0.0F;
					xlight->Visible = false;
					light->intensity = 0.0F;
					break;
				case STATE_TURNING_ON:
					if ( light->delay < 0.0F )
					{
						light->now_time += -light->delay;
						light->delay = 0.0F;
					}
					else
						light->now_time += framelag;
					xlight->Visible = true;
					if ( light->now_time < fixed->on_time )
					{
						InterpLightOn( light, light->now_time / fixed->on_time, fixed->on_type );
					}
					else
					{
						xlight->r = light->r;
						xlight->g = light->g;
						xlight->b = light->b;
						xlight->Visible = true;
						light->state = STATE_ON;
					}
					break;
				case STATE_ON:
					xlight->r = light->r;
					xlight->g = light->g;
					xlight->b = light->b;
					xlight->Visible = true;
					break;
				case STATE_TURNING_OFF:
					light->now_time += framelag;
					xlight->Visible = true;
					if ( light->now_time < fixed->off_time )
					{
						InterpLightOff( light, light->now_time / fixed->off_time, fixed->off_type );
					}
					else
					{
						light->state = STATE_OFF;
						light->now_time = 0.0F;
						xlight->Visible = false;
					}
					break;
				}
				break;
			case LIGHT_PULSING:
				pulse = &light->pulse;
				if ( light->delay < 0.0F )
				{
					light->now_time += -light->delay;
					light->delay = 0.0F;
				}
				else
					light->now_time += framelag;
				if ( light->now_time > pulse->total_time )
				{
					light->now_time = FMOD( light->now_time, pulse->total_time );
				}
				if ( light->now_time < pulse->on_time )
				{
					// light is turning on
					light->state = STATE_TURNING_ON;
					InterpLightOn( light, light->now_time / pulse->on_time, pulse->type );
					xlight->Visible = true;
				}
				else if ( light->now_time < pulse->stay_on_point )
				{
					// light is staying on
					light->state = STATE_ON;
					xlight->r = light->r;
					xlight->g = light->g;
					xlight->b = light->b;
					xlight->Visible = true;
				}
				else if ( light->now_time < pulse->off_point )
				{
					// light is turning off
					light->state = STATE_TURNING_OFF;
					InterpLightOff( light, ( light->now_time - pulse->stay_on_point ) / pulse->off_time, pulse->type );
					xlight->Visible = true;
				}
				else // light->now_time < pulse->total_time
				{
					// light is staying off
					light->state = STATE_OFF;
					xlight->Visible = false;
				}
				break;
			case LIGHT_FLICKERING:
				flicker = &light->flicker;
				chance = RANDOM();
				if ( light->delay < 0.0F )
				{
					light->now_time += -light->delay;
					light->delay = 0.0F;
				}
				else
					light->now_time += framelag;
				if ( light->state == STATE_ON )
				{
					// check chance of switching off
					if ( light->now_time > flicker->stay_on_time &&
						chance > flicker->stay_on_chance )
					{
						light->state = STATE_OFF;
						light->now_time = 0.0F;
						xlight->Visible = false;
					}
				}
				else // light is off
				{
					// check chance of switching on
					if ( light->now_time > flicker->stay_off_time &&
						chance > flicker->stay_off_chance )
					{
						light->state = STATE_ON;
						light->now_time = 0.0F;
						xlight->Visible = true;
					}
				}
				break;
			case LIGHT_SPOT:
				spot = &light->spot;
				if ( spot->rotation_speed )
				{
					// rotate spotlight beam
					if ( light->delay < 0.0F )
					{
						light->now_time += -light->delay;
						light->delay = 0.0F;
					}
					else
						light->now_time += framelag;
					spot->angle = light->now_time * spot->rotation_speed;
					if ( spot->angle > TWO_PI )
						spot->angle = FMOD( spot->angle, TWO_PI );
					MatrixFromAxisAndAngle( spot->angle, &spot->up, &rotmat );
					ApplyMatrix( &rotmat, &spot->dir, &xlight->Dir );
					NormaliseVector( &xlight->Dir );
				}
				light->state = STATE_ON;
				xlight->Visible = true;
				break;
			}
		}
		else
		{
			// light is disabled, check if turning off
			if ( light->state == STATE_TURNING_OFF )
			{
				switch ( light->type )
				{
				case LIGHT_FIXED:
					fixed = &light->fixed;
					light->now_time += framelag;
					if ( light->now_time < fixed->off_time )
					{
						InterpLightOff( light, light->now_time / fixed->off_time, fixed->off_type );
						xlight->Visible = true;
					}
					else
					{
						light->state = STATE_OFF;
						light->now_time = 0.0F;
						xlight->Visible = false;
					}
					break;
				case LIGHT_PULSING:
					pulse = &light->pulse;
					light->now_time += framelag;
					if ( light->now_time < pulse->off_time )
					{
						InterpLightOff( light, light->now_time / pulse->off_time, pulse->type );
						xlight->Visible = true;
					}
					else
					{
						light->state = STATE_OFF;
						light->now_time = 0.0F;
						xlight->Visible = false;
					}
					break;
				case LIGHT_FLICKERING:
					light->state = STATE_OFF;
					xlight->Visible = false;
					break;
				case LIGHT_SPOT:
					light->state = STATE_OFF;
					xlight->Visible = false;
					break;
				}
			}
			else if ( light->delay <= 0.0F )
			{
				light->state = STATE_OFF;
				xlight->Visible = false;
			}
		}
	}
}

/******************************************************************************************
	Enable real-time game light
*******************************************************************************************/
void RealTimeLights::enable( u_int16_t *data )
{
	int id;
	RT_LIGHT *light;

	id = *data;
	if ( id >= rt_lights )
		return;
	light = &rt_light[ id ];
	if ( !light->enabled )
	{
		light->delay = light->generation_delay * ANIM_SECOND;
		if ( !light->delay )
			light->enabled = true;
	}
	switch ( light->state )
	{
	case STATE_OFF:
		light->state = STATE_TURNING_ON;
		light->now_time = 0.0F;
		break;
	case STATE_TURNING_ON:
		break;
	case STATE_ON:
		break;
	case STATE_TURNING_OFF:
		light->state = STATE_TURNING_ON;
		switch ( light->type )
		{
		case LIGHT_FIXED:
			light->now_time = light->fixed.on_time * TurnOnPoint( light, light->fixed.on_type );
			break;
		case LIGHT_PULSING:
			light->now_time = light->pulse.on_time * TurnOnPoint( light, light->pulse.type );
			break;
		case LIGHT_FLICKERING:
			break;
		case LIGHT_SPOT:
			break;
		}
		break;
	}
}

/******************************************************************************************
	Disable real-time game light
*******************************************************************************************/
void RealTimeLights::disable( u_int16_t *data )
{
	int id;
	RT_LIGHT *light;

	id = *data;
	if ( id >= rt_lights )
		return;
	light = &rt_light[ id ];
	light->enabled = false;
	switch ( light->state )
	{
	case STATE_OFF:
		break;
	case STATE_TURNING_ON:
		light->state = STATE_TURNING_OFF;
		switch ( light->type )
		{
		case LIGHT_FIXED:
			light->now_time = light->fixed.off_time * TurnOffPoint( light, light->fixed.off_type );
			break;
		case LIGHT_PULSING:
			light->now_time = light->pulse.off_time * TurnOffPoint( light, light->pulse.type );
			break;
		default:
			break;
		}
		break;
	case STATE_ON:
		light->state = STATE_TURNING_OFF;
		light->now_time = 0.0F;
		break;
	case STATE_TURNING_OFF:
		light->now_time -= light->pulse.stay_on_point;
		break;
	}
}

/*===================================================================
	Procedure	:	Save RTLights Array & Connected Global Variables
	Input		:	FILE	*	File Pointer
	Output		:	FILE	*	Updated File Pointer
===================================================================*/
FILE * RealTimeLights::save( FILE * fp )
{
	int			i;
	RT_LIGHT *	RTLPtr;

	if( fp )
	{
		fwrite( &rt_lights, sizeof( u_int16_t ), 1, fp );

		RTLPtr = rt_light;

		for( i = 0; i < rt_lights; i++ )
		{
			fwrite( &RTLPtr->xlight, sizeof( u_int16_t ), 1, fp );
			fwrite( &RTLPtr->enabled, sizeof( bool ), 1, fp );
			fwrite( &RTLPtr->state, sizeof( LIGHTSTATE ), 1, fp );
			fwrite( &RTLPtr->now_time, sizeof( float ), 1, fp );
			fwrite( &RTLPtr->delay, sizeof( float ), 1, fp );
			fwrite( &RTLPtr->intensity, sizeof( float ), 1, fp );
			RTLPtr++;
		}
	}

	return( fp );
}

/* A light the save has on holds a dynamic light, which it kills when it
 * goes off. */
void RealTimeLights::claim_saved( const SaveListWalk & InUse, SaveListWalk & Claimed )
{
	for( int i = 0; i < rt_lights; i++ )
		save_claim( rt_light[ i ].xlight, InUse, Claimed, MAXXLIGHTS );
}

/*===================================================================
	Procedure	:	Load RTLights Array & Connected Global Variables
	Input		:	FILE	*	File Pointer
	Output		:	FILE	*	Updated File Pointer
===================================================================*/
FILE * RealTimeLights::restore( FILE * fp )
{
	int			i;
	RT_LIGHT *	RTLPtr;
	u_int16_t		NumLights;

	if( fp )
	{
		file_read( &NumLights, sizeof( u_int16_t ), 1, fp );

		if( NumLights != rt_lights )
		{
			fclose( fp );
			return( nullptr );
		}

		RTLPtr = rt_light;

		for( i = 0; i < rt_lights; i++ )
		{
			{
				/* as wide as the enum, which is one byte on the 3DS */
				std::underlying_type<LIGHTSTATE>::type	State;

				if( !save_read_index( fp, RTLPtr->xlight, MAXXLIGHTS ) ||
					!save_read_bool( fp, RTLPtr->enabled ) ||
					!save_read_range( fp, State, STATE_OFF, STATE_TURNING_OFF + 1 ) )
				{
					fclose( fp );
					return( nullptr );
				}
				RTLPtr->state = (LIGHTSTATE) State;
			}
			file_read( &RTLPtr->now_time, sizeof( float ), 1, fp );
			file_read( &RTLPtr->delay, sizeof( float ), 1, fp );
			file_read( &RTLPtr->intensity, sizeof( float ), 1, fp );
			RTLPtr++;
		}
	}

	return( fp );
}

namespace { RealTimeLights g_rtlights; }

bool LoadRTLights( void ) { return g_rtlights.load(); }
bool ReleaseRTLights( void ) { return g_rtlights.release(); }
void ProcessRTLights( void ) { g_rtlights.process(); }
void EnableRTLight( u_int16_t *data ) { g_rtlights.enable( data ); }
void DisableRTLight( u_int16_t *data ) { g_rtlights.disable( data ); }
FILE * SaveRealTimeLights( FILE * fp ) { return g_rtlights.save( fp ); }
FILE * LoadRealTimeLights( FILE * fp ) { return g_rtlights.restore( fp ); }

void ClaimSavedRTLights( const SaveListWalk & InUse, SaveListWalk & Claimed ) { g_rtlights.claim_saved( InUse, Claimed ); }
