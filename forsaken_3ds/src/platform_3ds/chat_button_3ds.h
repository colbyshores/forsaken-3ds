#pragma once

/* chat_button_3ds.h -- the Chat touch target on the gameplay bottom screen
 *
 * The deliberate way to open chat in a network match (SELECT no longer
 * does). A box labelled CHAT in a corner of the bottom HUD, shown only while
 * ChatEntryAvailable() (ui/title.h): a network match in play, no menu up.
 * A touch that starts and ends on it calls OpenChatEntry(), which opens the
 * quick-text menu and, through its field, the game-rendered editor.
 *
 * This is the whole of the bottom-HUD integration, kept apart so it can
 * move: a bottom screen with its own toolbar (the automap) can drop this
 * file and call ChatEntryAvailable() / OpenChatEntry() from its own button.
 *
 *   chat_button_poll( kDown, kHeld, touch )  once per main-loop pass, after
 *                                            the input owners; true when it
 *                                            opened chat this pass
 *   platform_chat_button_draw()              (util/platform.h) from the
 *                                            bottom HUD, routing on
 */

#ifdef __3DS__

#include <3ds.h>

bool chat_button_poll( u32 kDown, u32 kHeld, const touchPosition &touch );

#endif /* __3DS__ */
