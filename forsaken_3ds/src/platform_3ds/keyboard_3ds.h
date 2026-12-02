#pragma once

/* keyboard_3ds.h -- the platform side of menu text entry (keyboard_3ds.cpp).
 * The menu-facing calls (platform_text_input_begin / _result / _cancel and
 * platform_text_editor_*) are declared in util/platform.h. */

#include <3ds.h>

/* Open the system keyboard if a menu asked for it and no network session is
 * live (otherwise switch the request to the game-rendered editor). Called at
 * the start of the input poll, outside any citro3d frame; blocks while the
 * keyboard is shown. Returns true if it was shown. */
bool keyboard_3ds_service( void );

/* Feed one main-loop pass of input to the game-rendered editor. True while
 * the editor owns input (open at the start of this pass): the caller then
 * gives the game none of this pass's input. */
bool keyboard_3ds_poll( u32 kDown, u32 kHeld, const touchPosition &touch );
