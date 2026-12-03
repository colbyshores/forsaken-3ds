/* chat_button_3ds.cpp -- the Chat touch target on the gameplay bottom screen
 *
 * See chat_button_3ds.h. The box is text_editor_box and the label
 * Print4x5Text glyphs, queued inside the bottom HUD's routing like the rest
 * of DrawSimplePanel. It acts on release, like the editor's keys, so the
 * touch that opens chat is over before the editor starts reading touches.
 */

#ifdef __3DS__

#include <3ds.h>
#include <stdio.h>

#include "game/main.h"
#include "rendering/text.h"
#include "ui/title.h"
#include "util/platform.h"
#include "platform_3ds/chat_button_3ds.h"
#include "platform_3ds/text_editor_3ds.h"

namespace {

/* Bottom-screen pixels: the top-right corner, clear of the HUD's panels. */
constexpr int BUTTON_X = 264;
constexpr int BUTTON_Y = 4;
constexpr int BUTTON_W = 52;
constexpr int BUTTON_H = 22;

bool inside( int x, int y )
{
	return x >= BUTTON_X && x < BUTTON_X + BUTTON_W && y >= BUTTON_Y && y < BUTTON_Y + BUTTON_H;
}

/* The button (one instance, g_chat_button): whether a touch began on it
 * and where that touch is now. */
class ChatButton {
	public:
	bool poll( u32 kDown, u32 kHeld, const touchPosition &touch );
	void draw() const;

	private:
	bool touching = false;
	int touch_x = 0;
	int touch_y = 0;
};

ChatButton g_chat_button;

bool ChatButton::poll( u32 kDown, u32 kHeld, const touchPosition &touch )
{
	if ( !ChatEntryAvailable() )
	{
		touching = false;
		return false;
	}
	if ( kDown & KEY_TOUCH )
	{
		touch_x = touch.px;
		touch_y = touch.py;
		touching = inside( touch_x, touch_y );
		return false;
	}
	if ( !touching )
		return false;
	if ( kHeld & KEY_TOUCH )
	{
		touch_x = touch.px;
		touch_y = touch.py;
		return false;
	}
	touching = false;
	if ( !inside( touch_x, touch_y ) )
		return false;
	OpenChatEntry();
	return true;
}

void ChatButton::draw() const
{
	if ( !ChatEntryAvailable() )
		return;
	bool held = touching && inside( touch_x, touch_y );
	if ( held )
		text_editor_box( BUTTON_X, BUTTON_Y, BUTTON_X + BUTTON_W, BUTTON_Y + BUTTON_H, 200, 150, 30 );
	else
		text_editor_box( BUTTON_X, BUTTON_Y, BUTTON_X + BUTTON_W, BUTTON_Y + BUTTON_H, 40, 70, 120 );
	Print4x5Text( "CHAT", BUTTON_X + ( BUTTON_W - 4 * FontWidth ) / 2, BUTTON_Y + ( BUTTON_H - FontHeight ) / 2, WHITE );
}

} // namespace

bool chat_button_poll( u32 kDown, u32 kHeld, const touchPosition &touch ) { return g_chat_button.poll( kDown, kHeld, touch ); }
void platform_chat_button_draw( void ) { g_chat_button.draw(); }

#endif /* __3DS__ */
