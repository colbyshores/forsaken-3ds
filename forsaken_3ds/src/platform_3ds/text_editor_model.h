#pragma once

/* text_editor_model.h -- the game-rendered text editor's draft and key layout
 *
 * The pure half of text_editor_3ds.cpp: no 3DS calls, so the host tests
 * (tests/test_text_editor.cpp) build it as is.
 *
 * TextEditDraft is the private draft the editor edits: the text, the caret,
 * the destination's length limit, whether the text becomes a file name, and
 * the Shift and Symbols toggles. Nothing leaves it until press() returns
 * Send, and press() returns Send at most once per reset(), so one request
 * commits at most once.
 *
 * The draft accepts the printable ASCII the game's font can draw (0x20-0x7E
 * except '|'; text.cpp's CharTrans has no '|'). A file-name draft also
 * refuses what the menu's TypeFileName filter drops (\ / : * ? " < > |), so
 * a character the field would throw away is never shown as typed.
 *
 * The layout is for the 320x240 bottom screen: a digit row, three letter
 * rows (Shift is the first key of the third) and an action row (Symbols,
 * Space, Backspace, Cancel, Send). The Symbols page swaps the letter rows
 * for punctuation; between the two pages every character the draft accepts
 * has a key. Coordinates are bottom-screen pixels, the same ones
 * hidTouchRead reports.
 */

#include <stdint.h>

/* Longest draft in characters (the terminator is extra). Equal to the menu
 * TEXT field's capacity (MAXTEXTMSG - 1); a request's own limit is smaller
 * or equal. */
constexpr int TEXT_EDIT_MAX_CHARS = 511;

enum class TextEditKeyKind : uint8_t {
	Char,		/* types ch (letters are stored lower case; Shift raises them) */
	Shift,		/* raises the next letter */
	Symbols,	/* switches between the letter and punctuation pages */
	Space,
	Backspace,
	Cancel,
	Send,
};

enum class TextEditResult : uint8_t {
	None,		/* nothing changed (refused character, Send with nothing to send) */
	Edited,		/* the draft, the caret or a toggle changed */
	Send,		/* commit the draft (once per reset) */
	Cancel,		/* discard the draft */
};

struct TextEditKey {
	TextEditKeyKind kind;
	char ch;
	int16_t x, y, w, h;
};

/* Screen layout shared by the drawing and the hit test. */
constexpr int TEXT_EDIT_SCREEN_W = 320;
constexpr int TEXT_EDIT_SCREEN_H = 240;
constexpr int TEXT_EDIT_COLS = 38;		/* draft characters per line (8 px glyphs) */
constexpr int TEXT_EDIT_LINES = 4;		/* draft lines shown */
constexpr int TEXT_EDIT_DRAFT_X = 8;
constexpr int TEXT_EDIT_DRAFT_Y = 18;
constexpr int TEXT_EDIT_LINE_H = 12;

/* The keys of one page (letters or symbols); *count gets how many. */
const TextEditKey *text_edit_keys( bool symbols, int *count );
/* The key under (x, y) on that page, or nullptr. */
const TextEditKey *text_edit_key_at( bool symbols, int x, int y );
/* Can the draft hold c (font and, for file names, the filename filter)? */
bool text_edit_char_allowed( char c, bool file_name );

class TextEditDraft {
	public:
	/* Start a draft from initial (characters it refuses are dropped, and it
	 * is cut to max_len). max_len <= 0 or > TEXT_EDIT_MAX_CHARS means
	 * TEXT_EDIT_MAX_CHARS. */
	void reset( const char *initial, int max_len, bool file_name );

	bool type( char c );		/* insert at the caret; false if refused */
	bool backspace();			/* delete before the caret; false at the start */
	bool caret_left();
	bool caret_right();
	TextEditResult press( const TextEditKey &key );

	/* Send is allowed: something other than spaces has been typed and this
	 * draft has not been sent yet (the system keyboard's NOTEMPTY_NOTBLANK
	 * rule, so both paths accept the same text). */
	bool can_send() const;

	const char *text() const { return buf; }
	int length() const { return len; }
	int caret() const { return caret_pos; }
	int limit() const { return max_chars; }
	bool shift() const { return shift_on; }
	bool symbols() const { return symbols_on; }
	bool file_name() const { return name_is_file; }

	private:
	char buf[ TEXT_EDIT_MAX_CHARS + 1 ] = {};
	int len = 0;
	int caret_pos = 0;
	int max_chars = TEXT_EDIT_MAX_CHARS;
	bool name_is_file = false;
	bool shift_on = false;
	bool symbols_on = false;
	bool sent = false;
};
