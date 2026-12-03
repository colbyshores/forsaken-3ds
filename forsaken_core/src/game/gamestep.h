#pragma once

/* gamestep.h -- the game step of one frame, run by MainGame (oct2.cpp).
 *
 * A frame with no game time (framelag 0: a menu is open in single player,
 * see CalculateFramelag) runs no game step; the scene is still drawn.
 * Remastered does the same: kexGameInstance::Tick skips the game state's
 * Tick while the in-game menu has the game paused. Run with no time, the
 * step still did everything that is not scaled by framelag: zone "is in"
 * mods applied every paused frame, a dying enemy whose collision flag was
 * set was removed, a pickup inside the ship's radius was collected and a
 * one-off animation past its end finished; ApplyTriggerMod's paused-frame
 * return then dropped the trigger mods of the last three for good.
 *
 * The level countdown is the one single-player timer in the step that
 * measures the wall time since its last call (CountdownClock::update,
 * timer_run); it is restarted on a paused frame, so the next frame with
 * time does not take the pause off the clock.
 *
 * Header-only, and always inlined into MainGame, so the host tests run the
 * same code.
 */

#include "game/oct2.h"
#include "rendering/screenpolys.h"

void MainRoutines( void );

[[gnu::always_inline]] inline void RunGameStep( void )
{
	if( framelag != 0.0F )
		MainRoutines();
	else
		Countdown.restart_timer();
}
