/* keyboard_3ds.cpp -- text entry for menu text fields: system keyboard or game editor
 *
 * The 3DS has no keyboard, so a menu text field (the pilot name, an address,
 * a lobby or chat message) asks for one through platform_text_input_begin.
 * There are two, chosen by whether a network session is live
 * (ui/text_entry.h):
 *
 * - No session (pilot name, host address and ports before connecting): the
 *   system keyboard applet. It takes over both screens and the GPU, so it
 *   must not open inside a citro3d frame, and the menu code that asks for it
 *   runs mid-frame. So begin only records the request; HidPoller::poll calls
 *   keyboard_3ds_service at the start of the next main-loop pass, before
 *   anything is drawn, and that opens the keyboard. It blocks the main loop
 *   while shown, so the frame timer is rebased afterwards. The session is
 *   checked again at that moment, because a lobby can open between the
 *   request and the service.
 *
 * - A session (lobby, team screen, match, intermission): the game-rendered
 *   editor (text_editor_3ds.h) on the bottom screen. The main loop, network
 *   service and simulation keep running; keyboard_3ds_poll feeds it the
 *   pass's input, and the caller gives the game none while it is open.
 *
 * Either way the menu picks the result up with platform_text_input_result
 * and finishes the field through its usual RETURN / ESCAPE handling.
 *
 * Each request has a ticket. begin returns it, result answers only for it,
 * and a newer begin replaces the old request, so a result can only reach the
 * field that asked. Every pass, a pending or open request whose field the
 * menu no longer edits (MenuTextInputWanted: the menu changed, the match
 * started, the host left) is dropped without a result, closing the editor
 * and discarding the draft. An editor opened for a session that has since
 * ended, or one that nothing has drawn for EDITOR_UNDRAWN_LIMIT passes (a
 * screen that has no bottom pass for it), is cancelled instead, so the field
 * gets ESCAPE and input goes back to the game.
 *
 * Every field takes printable ASCII only (the game's font has nothing else).
 * A field that becomes a file name (the pilot name: pilots\NAME.txt) also
 * refuses what the menu's filename filter would drop (\ / : * ? " < > |).
 * The system keyboard says so and stays open; the editor greys those keys.
 */
#include <3ds.h>
#include <string.h>

#include "util/platform.h"
#include "game/oct2.h"
#include "ui/title.h"
#include "ui/text_entry.h"
#include "platform_3ds/keyboard_3ds.h"
#include "platform_3ds/text_editor_3ds.h"
#include "platform_3ds/text_editor_model.h"

namespace {

/* Passes the editor may stay open without being drawn before it gives up. */
constexpr int EDITOR_UNDRAWN_LIMIT = 30;
/* Passes the title keeps drawing the (empty) bottom screen after the editor
 * closes, so neither of its two display buffers keeps the editor's image. */
constexpr int BOTTOM_CLEAR_PASSES = 3;
/* The system keyboard's own buffer limit. */
constexpr int SYSTEM_KEYBOARD_MAX = 255;

enum class EntryState : u8 {
	Idle,			/* no request */
	NativePending,	/* waiting for keyboard_3ds_service to open the system keyboard */
	EditorOpen,		/* the game-rendered editor is up */
	Finished,		/* a result waits for platform_text_input_result */
};

/* The one text-entry request (g_entry): its ticket, what the field gave
 * (label, text, limit, file-name rule), which path serves it, and the
 * result. ticket_counter numbers requests from 1 and never returns 0. */
class TextEntry {
	public:
	u_int32_t begin( const char *label, const char *initial, int max_len, bool file_name );
	bool take( u_int32_t t, char *out, size_t out_size, bool *accepted );
	bool service();
	bool poll( u32 kDown, u32 kHeld, const touchPosition &touch );
	bool bottom_wanted() const { return state == EntryState::EditorOpen || clear_passes > 0; }
	void editor_drawn() { if ( clear_passes > 0 && state != EntryState::EditorOpen ) clear_passes--; }

	private:
	void open_editor();
	void finish( const char *text, bool accepted );
	void drop();
	static SwkbdCallbackResult filter( void *user, const char **message, const char *text, size_t len );

	char label_text[ 32 ] = {};
	char initial_text[ TEXT_EDIT_MAX_CHARS + 1 ] = {};
	char result_text[ TEXT_EDIT_MAX_CHARS + 1 ] = {};
	int limit = 0;
	bool file_name = false;
	u_int32_t ticket = 0;
	u_int32_t ticket_counter = 0;
	EntryState state = EntryState::Idle;
	bool was_accepted = false;
	bool editor_for_session = false;
	int undrawn_passes = 0;
	int clear_passes = 0;
};

TextEntry g_entry;

void copy_text( char *dst, size_t dst_size, const char *src )
{
	size_t n = src ? strlen( src ) : 0;
	if ( n >= dst_size )
		n = dst_size - 1;
	if ( n )
		memcpy( dst, src, n );
	dst[ n ] = 0;
}

u_int32_t TextEntry::begin( const char *label, const char *initial, int max_len, bool name_is_file )
{
	if ( state == EntryState::EditorOpen )
		text_editor_close();	/* a new field replaces the old draft */

	if ( ++ticket_counter == 0 )
		ticket_counter = 1;
	ticket = ticket_counter;
	copy_text( label_text, sizeof( label_text ), label );
	copy_text( initial_text, sizeof( initial_text ), initial );
	limit = ( max_len > 0 && max_len < TEXT_EDIT_MAX_CHARS ) ? max_len : TEXT_EDIT_MAX_CHARS;
	file_name = name_is_file;
	was_accepted = false;

	if ( TextEntrySessionLiveNow() )
		open_editor();
	else
		state = EntryState::NativePending;
	return ticket;
}

void TextEntry::open_editor()
{
	TextEditorRequest req = { label_text, initial_text, limit, file_name };
	text_editor_open( req );
	state = EntryState::EditorOpen;
	editor_for_session = TextEntrySessionLiveNow();
	undrawn_passes = 0;
}

void TextEntry::finish( const char *text, bool accepted )
{
	if ( state == EntryState::EditorOpen )
	{
		text_editor_close();
		clear_passes = BOTTOM_CLEAR_PASSES;
	}
	copy_text( result_text, sizeof( result_text ), accepted ? text : "" );
	was_accepted = accepted;
	state = EntryState::Finished;
}

/* Forget the request without a result (its field has gone). */
void TextEntry::drop()
{
	if ( state == EntryState::EditorOpen )
	{
		text_editor_close();
		clear_passes = BOTTOM_CLEAR_PASSES;
	}
	state = EntryState::Idle;
	ticket = 0;
}

bool TextEntry::take( u_int32_t t, char *out, size_t out_size, bool *accepted )
{
	if ( state != EntryState::Finished || t != ticket || !out_size )
		return false;
	copy_text( out, out_size, result_text );
	*accepted = was_accepted;
	state = EntryState::Idle;
	ticket = 0;
	return true;
}

SwkbdCallbackResult TextEntry::filter( void *user, const char **message, const char *text, size_t len )
{
	bool name_is_file = *(const bool *)user;
	for ( size_t i = 0; i < len; i++ )
	{
		unsigned char c = (unsigned char)text[ i ];
		if ( c < 0x20 || c > 0x7E )
		{
			*message = "Accented letters and symbols\noutside plain ASCII can't be shown.";
			return SWKBD_CALLBACK_CONTINUE;
		}
		if ( name_is_file && strchr( "\\/:*?\"<>|", c ) )
		{
			*message = "A name can't contain\n\\ / : * ? \" < > |";
			return SWKBD_CALLBACK_CONTINUE;
		}
	}
	return SWKBD_CALLBACK_OK;
}

/* At the start of a main-loop pass, outside any frame: open the system
 * keyboard for a pending request, unless its field has gone or a session
 * has started since it was made. Blocks until the player closes it.
 * Returns true if it was shown. */
bool TextEntry::service()
{
	if ( state != EntryState::NativePending )
		return false;
	if ( !MenuTextInputWanted( ticket ) )
	{
		drop();
		return false;
	}
	if ( TextEntrySessionLiveNow() )
	{
		open_editor();
		return false;
	}

	int native_limit = limit < SYSTEM_KEYBOARD_MAX ? limit : SYSTEM_KEYBOARD_MAX;
	SwkbdState kb;
	swkbdInit( &kb, SWKBD_TYPE_WESTERN, 2, native_limit );
	swkbdSetInitialText( &kb, initial_text );
	swkbdSetValidation( &kb, SWKBD_NOTEMPTY_NOTBLANK, 0, 0 );
	swkbdSetFilterCallback( &kb, filter, &file_name );

	char buf[ SYSTEM_KEYBOARD_MAX + 1 ] = {};
	SwkbdButton button = swkbdInputText( &kb, buf, sizeof( buf ) );

	finish( buf, button == SWKBD_BUTTON_CONFIRM );
	/* The game stood still while the keyboard was up: start the next
	 * frame's interval now rather than step the game by the whole visit. */
	RebaseFrameTimer();
	return true;
}

/* One pass of input for an open editor. True if the editor was open at the
 * start of the pass (the caller then suppresses the pass's input, including
 * the press that closed it). */
bool TextEntry::poll( u32 kDown, u32 kHeld, const touchPosition &touch )
{
	if ( state != EntryState::EditorOpen )
		return false;

	if ( !MenuTextInputWanted( ticket ) )
	{
		drop();
		return true;
	}
	if ( editor_for_session && !TextEntrySessionLiveNow() )
	{
		finish( "", false );
		return true;
	}
	if ( text_editor_drawn() )
		undrawn_passes = 0;
	else if ( ++undrawn_passes >= EDITOR_UNDRAWN_LIMIT )
	{
		finish( "", false );
		return true;
	}

	switch ( text_editor_poll( kDown, kHeld, touch ) )
	{
	case TextEditorEvent::Sent:
		finish( text_editor_text(), true );
		break;
	case TextEditorEvent::Cancelled:
		finish( "", false );
		break;
	case TextEditorEvent::None:
		break;
	}
	return true;
}

}

u_int32_t platform_text_input_begin( const char *label, const char *initial, int max_len, bool file_name )
{
	return g_entry.begin( label, initial, max_len, file_name );
}
bool platform_text_input_result( u_int32_t ticket, char *out, size_t out_size, bool *accepted ) { return g_entry.take( ticket, out, out_size, accepted ); }

bool platform_text_editor_is_open( void ) { return text_editor_is_open(); }
bool platform_text_editor_bottom_wanted( void ) { return g_entry.bottom_wanted(); }
void platform_text_editor_draw( void )
{
	text_editor_draw();
	g_entry.editor_drawn();
}

bool keyboard_3ds_service( void ) { return g_entry.service(); }
bool keyboard_3ds_poll( u32 kDown, u32 kHeld, const touchPosition &touch ) { return g_entry.poll( kDown, kHeld, touch ); }
