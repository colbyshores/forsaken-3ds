/* text_editor_3ds.cpp -- the game-rendered text editor on the bottom screen
 *
 * See text_editor_3ds.h for the API and the controls. The draft and the key
 * layout are text_editor_model.cpp; this file adds the 3DS input and the
 * drawing.
 *
 * Drawing reuses what the bottom-screen HUD already draws with: Print4x5Text
 * glyphs and untextured screen-poly boxes, queued while the caller has
 * bottom-screen routing on and drained by the caller's bottom pass (oct2.cpp
 * in a match, title.cpp in a lobby). No console, no framebuffer writes, no
 * second render path. The boxes are non-solid screen polys, drawn before the
 * solid glyphs, so labels sit on top of their keys.
 */

#ifdef __3DS__

#include <3ds.h>
#include <stdio.h>
#include <string.h>

#include "game/main.h"
#include "rendering/screenpolys.h"
#include "rendering/text.h"
#include "platform_3ds/text_editor_3ds.h"
#include "platform_3ds/text_editor_model.h"

namespace {

constexpr int TITLE_Y = 4;
constexpr int PANEL_TOP = 15;
constexpr int PANEL_BOTTOM = TEXT_EDIT_DRAFT_Y + TEXT_EDIT_LINES * TEXT_EDIT_LINE_H;
constexpr int HINT_Y = 68;

struct BoxColour {
	u_int8_t r, g, b;
};

constexpr BoxColour PANEL_COLOUR    = {  16,  16,  40 };
constexpr BoxColour KEY_COLOUR      = {  48,  48,  72 };
constexpr BoxColour PRESSED_COLOUR  = { 200, 150,  30 };
constexpr BoxColour ACTIVE_COLOUR   = {  40, 120,  60 };
constexpr BoxColour SEND_COLOUR     = {  40, 110,  40 };
constexpr BoxColour DISABLED_COLOUR = {  36,  36,  36 };
constexpr BoxColour CANCEL_COLOUR   = { 120,  40,  40 };
constexpr BoxColour CARET_COLOUR    = { 255, 200,   0 };

void add_box( int x1, int y1, int x2, int y2, BoxColour c )
{
	text_editor_box( x1, y1, x2, y2, c.r, c.g, c.b );
}

/* The editor (one instance, g_editor): the draft, the request's title, and
 * the touch in progress — the key it started on and where it is now. A key
 * is pressed when a touch that began while the editor was open ends on the
 * key it began on, so a touch carried over from whatever opened the editor,
 * or dragged off a key, types nothing. drawn_since_poll limits drawing to
 * once per main-loop pass (the stereo gameplay path asks once per eye) and
 * tells the caller the editor is on screen. */
class TextEditor {
	public:
	void open( const TextEditorRequest &req );
	void close();
	bool is_open() const { return open_now; }
	TextEditorEvent poll( u32 kDown, u32 kHeld, const touchPosition &touch );
	void draw();
	bool drawn() const { return drawn_since_poll; }
	const char *text() const { return draft.text(); }

	private:
	void draw_draft();
	void draw_keys();
	bool key_held( const TextEditKey &k ) const;

	TextEditDraft draft;
	char title[ 32 ] = {};
	const TextEditKey *touch_key = nullptr;
	bool touching = false;
	int touch_x = 0;
	int touch_y = 0;
	bool open_now = false;
	bool drawn_since_poll = false;
};

TextEditor g_editor;

void TextEditor::open( const TextEditorRequest &req )
{
	draft.reset( req.initial, req.max_len, req.file_name );
	snprintf( title, sizeof( title ), "%s", ( req.title && req.title[ 0 ] ) ? req.title : "TEXT" );
	touch_key = nullptr;
	touching = false;
	drawn_since_poll = false;
	open_now = true;
}

void TextEditor::close()
{
	open_now = false;
	touching = false;
	touch_key = nullptr;
}

TextEditorEvent TextEditor::poll( u32 kDown, u32 kHeld, const touchPosition &touch )
{
	drawn_since_poll = false;
	if ( !open_now )
		return TextEditorEvent::None;

	TextEditResult r = TextEditResult::None;

	if ( kDown & KEY_TOUCH )
	{
		touching = true;
		touch_x = touch.px;
		touch_y = touch.py;
		touch_key = text_edit_key_at( draft.symbols(), touch_x, touch_y );
	}
	else if ( touching && ( kHeld & KEY_TOUCH ) )
	{
		touch_x = touch.px;
		touch_y = touch.py;
	}
	else if ( touching )
	{
		/* Released: hidTouchRead reads 0,0 now, so judge by the last
		 * position the touch was seen at. */
		touching = false;
		if ( touch_key && text_edit_key_at( draft.symbols(), touch_x, touch_y ) == touch_key )
			r = draft.press( *touch_key );
		touch_key = nullptr;
	}

	if ( r == TextEditResult::None )
	{
		if ( kDown & KEY_START )
		{
			const TextEditKey send = { TextEditKeyKind::Send, 0, 0, 0, 0, 0 };
			r = draft.press( send );
		}
		else if ( kDown & KEY_B )
			draft.backspace();
		else if ( kDown & KEY_DLEFT )
			draft.caret_left();
		else if ( kDown & KEY_DRIGHT )
			draft.caret_right();
	}

	if ( r == TextEditResult::Send )
	{
		close();
		return TextEditorEvent::Sent;
	}
	if ( r == TextEditResult::Cancel )
	{
		close();
		return TextEditorEvent::Cancelled;
	}
	return TextEditorEvent::None;
}

bool TextEditor::key_held( const TextEditKey &k ) const
{
	return touching && touch_key == &k && text_edit_key_at( draft.symbols(), touch_x, touch_y ) == &k;
}

void TextEditor::draw()
{
	if ( !open_now || drawn_since_poll )
		return;
	drawn_since_poll = true;

	char count[ 16 ];
	snprintf( count, sizeof( count ), "%d/%d", draft.length(), draft.limit() );
	Print4x5Text( title, TEXT_EDIT_DRAFT_X, TITLE_Y, YELLOW );
	Print4x5Text( count, TEXT_EDIT_SCREEN_W - TEXT_EDIT_DRAFT_X - FontWidth * (int)strlen( count ), TITLE_Y, GRAY );

	add_box( 4, PANEL_TOP, TEXT_EDIT_SCREEN_W - 4, PANEL_BOTTOM, PANEL_COLOUR );
	draw_draft();
	Print4x5Text( "B:DEL  DPAD:MOVE  START:SEND", TEXT_EDIT_DRAFT_X, HINT_Y, DARKGRAY );
	draw_keys();
}

/* The draft lines around the caret (the last TEXT_EDIT_LINES lines up to
 * the caret's), and the caret as a bar before its character cell. */
void TextEditor::draw_draft()
{
	int caret_line = draft.caret() / TEXT_EDIT_COLS;
	int first = caret_line - ( TEXT_EDIT_LINES - 1 );
	if ( first < 0 )
		first = 0;

	char line[ TEXT_EDIT_COLS + 1 ];
	for ( int l = 0; l < TEXT_EDIT_LINES; l++ )
	{
		int start = ( first + l ) * TEXT_EDIT_COLS;
		if ( start >= draft.length() )
			break;
		int n = draft.length() - start;
		if ( n > TEXT_EDIT_COLS )
			n = TEXT_EDIT_COLS;
		memcpy( line, draft.text() + start, n );
		line[ n ] = 0;
		Print4x5Text( line, TEXT_EDIT_DRAFT_X, TEXT_EDIT_DRAFT_Y + l * TEXT_EDIT_LINE_H, WHITE );
	}

	int cx = TEXT_EDIT_DRAFT_X + ( draft.caret() - caret_line * TEXT_EDIT_COLS ) * FontWidth - 1;
	int cy = TEXT_EDIT_DRAFT_Y + ( caret_line - first ) * TEXT_EDIT_LINE_H - 1;
	add_box( cx, cy, cx + 2, cy + FontHeight + 2, CARET_COLOUR );
}

void TextEditor::draw_keys()
{
	int count;
	const TextEditKey *keys = text_edit_keys( draft.symbols(), &count );
	for ( int i = 0; i < count; i++ )
	{
		const TextEditKey &k = keys[ i ];
		char label[ 8 ] = {};
		const char *text = label;
		bool enabled = true;
		BoxColour colour = KEY_COLOUR;

		switch ( k.kind )
		{
		case TextEditKeyKind::Char:
			label[ 0 ] = ( draft.shift() && k.ch >= 'a' && k.ch <= 'z' ) ? (char)( k.ch - 'a' + 'A' ) : k.ch;
			enabled = text_edit_char_allowed( k.ch, draft.file_name() );
			break;
		case TextEditKeyKind::Shift:
			text = "SHF";
			if ( draft.shift() )
				colour = ACTIVE_COLOUR;
			break;
		case TextEditKeyKind::Symbols:
			text = draft.symbols() ? "ABC" : "SYM";
			break;
		case TextEditKeyKind::Space:
			text = "SPACE";
			break;
		case TextEditKeyKind::Backspace:
			text = "DEL";
			break;
		case TextEditKeyKind::Cancel:
			text = "CANCEL";
			colour = CANCEL_COLOUR;
			break;
		case TextEditKeyKind::Send:
			text = "SEND";
			enabled = draft.can_send();
			colour = enabled ? SEND_COLOUR : DISABLED_COLOUR;
			break;
		}

		if ( !enabled && k.kind == TextEditKeyKind::Char )
			colour = DISABLED_COLOUR;
		else if ( key_held( k ) )
			colour = PRESSED_COLOUR;

		add_box( k.x, k.y, k.x + k.w, k.y + k.h, colour );
		int w = FontWidth * (int)strlen( text );
		Print4x5Text( text, k.x + ( k.w - w ) / 2, k.y + ( k.h - FontHeight ) / 2, enabled ? WHITE : DARKGRAY );
	}
}

} // namespace

/* add_to_tpage files page -1 under the extra untextured page, where the
 * screen-poly fills draw Frm_Info-less boxes from their own coordinates. */
void text_editor_box( int x1, int y1, int x2, int y2, u8 r, u8 g, u8 b )
{
	u_int16_t i = FindFreeScrPoly();
	if ( i == INDEX_NONE )
		return;
	SCRPOLY &p = ScrPolys[ i ];
	p.Flags = SCRFLAG_UseCoords | ( ScrPolyGetRouteBottom() ? SCRFLAG_BottomHUD : SCRFLAG_Nothing );
	p.Type = SCRTYPE_LastAFrame;
	p.Frm_Info = nullptr;
	p.Frame = 0.0F;
	p.FrameRate = 0.0F;
	p.SeqNum = ScrSeq::Nothing;
	p.LifeCount = 0.0F;
	p.R = r;
	p.G = g;
	p.B = b;
	p.Trans = 255;
	p.x1 = (float)x1;
	p.y1 = (float)y1;
	p.x3 = (float)x2;
	p.y3 = (float)y2;
	p.Col1 = { r, g, b, 255 };
	p.Col2 = p.Col1;
	p.Col3 = p.Col1;
	p.Col4 = p.Col1;
	AddScrPolyToTPage( i, -1 );
}

void text_editor_open( const TextEditorRequest &req ) { g_editor.open( req ); }
bool text_editor_is_open( void ) { return g_editor.is_open(); }
TextEditorEvent text_editor_poll( u32 kDown, u32 kHeld, const touchPosition &touch ) { return g_editor.poll( kDown, kHeld, touch ); }
const char *text_editor_text( void ) { return g_editor.text(); }
void text_editor_draw( void ) { g_editor.draw(); }
bool text_editor_drawn( void ) { return g_editor.drawn(); }
void text_editor_close( void ) { g_editor.close(); }

#endif /* __3DS__ */
