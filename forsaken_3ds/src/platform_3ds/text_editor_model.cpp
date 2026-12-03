/* text_editor_model.cpp -- the game-rendered text editor's draft and key layout
 *
 * See text_editor_model.h. Plain C++ with no platform calls; the 3DS build
 * and the host tests compile the same file.
 */
#include <string.h>

#include "platform_3ds/text_editor_model.h"

namespace {

/* Key grid: ten columns 31 px apart starting at x = 5 (the last key ends at
 * x = 314), four rows 31 px apart starting at y = 82, then the action row. */
constexpr int16_t KEY_W = 29;
constexpr int16_t KEY_H = 28;
constexpr int16_t ACTION_Y = 206;
constexpr int16_t ACTION_H = 30;

constexpr int16_t col_x( int col ) { return static_cast<int16_t>( 5 + col * 31 ); }
constexpr int16_t row_y( int row ) { return static_cast<int16_t>( 82 + row * 31 ); }

constexpr TextEditKey ch( int row, int col, char c )
{
	return { TextEditKeyKind::Char, c, col_x( col ), row_y( row ), KEY_W, KEY_H };
}

constexpr TextEditKey act( TextEditKeyKind kind, int x, int w )
{
	return { kind, 0, static_cast<int16_t>( x ), ACTION_Y, static_cast<int16_t>( w ), ACTION_H };
}

/* Both pages share the digit row and the action row. */
constexpr TextEditKey LETTER_KEYS[] = {
	ch( 0, 0, '1' ), ch( 0, 1, '2' ), ch( 0, 2, '3' ), ch( 0, 3, '4' ), ch( 0, 4, '5' ),
	ch( 0, 5, '6' ), ch( 0, 6, '7' ), ch( 0, 7, '8' ), ch( 0, 8, '9' ), ch( 0, 9, '0' ),
	ch( 1, 0, 'q' ), ch( 1, 1, 'w' ), ch( 1, 2, 'e' ), ch( 1, 3, 'r' ), ch( 1, 4, 't' ),
	ch( 1, 5, 'y' ), ch( 1, 6, 'u' ), ch( 1, 7, 'i' ), ch( 1, 8, 'o' ), ch( 1, 9, 'p' ),
	ch( 2, 0, 'a' ), ch( 2, 1, 's' ), ch( 2, 2, 'd' ), ch( 2, 3, 'f' ), ch( 2, 4, 'g' ),
	ch( 2, 5, 'h' ), ch( 2, 6, 'j' ), ch( 2, 7, 'k' ), ch( 2, 8, 'l' ), ch( 2, 9, '\'' ),
	{ TextEditKeyKind::Shift, 0, col_x( 0 ), row_y( 3 ), KEY_W, KEY_H },
	ch( 3, 1, 'z' ), ch( 3, 2, 'x' ), ch( 3, 3, 'c' ), ch( 3, 4, 'v' ), ch( 3, 5, 'b' ),
	ch( 3, 6, 'n' ), ch( 3, 7, 'm' ), ch( 3, 8, ',' ), ch( 3, 9, '.' ),
	act( TextEditKeyKind::Symbols, 5, 44 ), act( TextEditKeyKind::Space, 53, 100 ),
	act( TextEditKeyKind::Backspace, 157, 44 ), act( TextEditKeyKind::Cancel, 205, 56 ),
	act( TextEditKeyKind::Send, 265, 50 ),
};

constexpr TextEditKey SYMBOL_KEYS[] = {
	ch( 0, 0, '1' ), ch( 0, 1, '2' ), ch( 0, 2, '3' ), ch( 0, 3, '4' ), ch( 0, 4, '5' ),
	ch( 0, 5, '6' ), ch( 0, 6, '7' ), ch( 0, 7, '8' ), ch( 0, 8, '9' ), ch( 0, 9, '0' ),
	ch( 1, 0, '!' ), ch( 1, 1, '@' ), ch( 1, 2, '#' ), ch( 1, 3, '$' ), ch( 1, 4, '%' ),
	ch( 1, 5, '^' ), ch( 1, 6, '&' ), ch( 1, 7, '*' ), ch( 1, 8, '(' ), ch( 1, 9, ')' ),
	ch( 2, 0, '-' ), ch( 2, 1, '_' ), ch( 2, 2, '=' ), ch( 2, 3, '+' ), ch( 2, 4, '[' ),
	ch( 2, 5, ']' ), ch( 2, 6, '{' ), ch( 2, 7, '}' ), ch( 2, 8, ';' ), ch( 2, 9, ':' ),
	ch( 3, 0, '"' ), ch( 3, 1, '/' ), ch( 3, 2, '\\' ), ch( 3, 3, '<' ), ch( 3, 4, '>' ),
	ch( 3, 5, '?' ), ch( 3, 6, '`' ), ch( 3, 7, '~' ), ch( 3, 8, ',' ), ch( 3, 9, '.' ),
	act( TextEditKeyKind::Symbols, 5, 44 ), act( TextEditKeyKind::Space, 53, 100 ),
	act( TextEditKeyKind::Backspace, 157, 44 ), act( TextEditKeyKind::Cancel, 205, 56 ),
	act( TextEditKeyKind::Send, 265, 50 ),
};

constexpr int LETTER_KEY_COUNT = static_cast<int>( sizeof( LETTER_KEYS ) / sizeof( LETTER_KEYS[ 0 ] ) );
constexpr int SYMBOL_KEY_COUNT = static_cast<int>( sizeof( SYMBOL_KEYS ) / sizeof( SYMBOL_KEYS[ 0 ] ) );

bool is_lower( char c ) { return c >= 'a' && c <= 'z'; }

} // namespace

const TextEditKey *text_edit_keys( bool symbols, int *count )
{
	*count = symbols ? SYMBOL_KEY_COUNT : LETTER_KEY_COUNT;
	return symbols ? SYMBOL_KEYS : LETTER_KEYS;
}

const TextEditKey *text_edit_key_at( bool symbols, int x, int y )
{
	int count;
	const TextEditKey *keys = text_edit_keys( symbols, &count );
	for ( int i = 0; i < count; i++ )
	{
		const TextEditKey &k = keys[ i ];
		if ( x >= k.x && x < k.x + k.w && y >= k.y && y < k.y + k.h )
			return &k;
	}
	return nullptr;
}

bool text_edit_char_allowed( char c, bool file_name )
{
	if ( c < 0x20 || c > 0x7E || c == '|' )
		return false;
	if ( file_name && strchr( "\\/:*?\"<>", c ) )
		return false;
	return true;
}

void TextEditDraft::reset( const char *initial, int max_len, bool file_name )
{
	max_chars = ( max_len > 0 && max_len < TEXT_EDIT_MAX_CHARS ) ? max_len : TEXT_EDIT_MAX_CHARS;
	name_is_file = file_name;
	len = 0;
	for ( const char *c = initial ? initial : ""; *c && len < max_chars; c++ )
		if ( text_edit_char_allowed( *c, name_is_file ) )
			buf[ len++ ] = *c;
	buf[ len ] = 0;
	caret_pos = len;
	shift_on = false;
	symbols_on = false;
	sent = false;
}

bool TextEditDraft::type( char c )
{
	if ( !text_edit_char_allowed( c, name_is_file ) || len >= max_chars )
		return false;
	memmove( buf + caret_pos + 1, buf + caret_pos, len - caret_pos + 1 );
	buf[ caret_pos ] = c;
	caret_pos++;
	len++;
	return true;
}

bool TextEditDraft::backspace()
{
	if ( caret_pos == 0 )
		return false;
	memmove( buf + caret_pos - 1, buf + caret_pos, len - caret_pos + 1 );
	caret_pos--;
	len--;
	return true;
}

bool TextEditDraft::caret_left()
{
	if ( caret_pos == 0 )
		return false;
	caret_pos--;
	return true;
}

bool TextEditDraft::caret_right()
{
	if ( caret_pos == len )
		return false;
	caret_pos++;
	return true;
}

bool TextEditDraft::can_send() const
{
	if ( sent )
		return false;
	for ( int i = 0; i < len; i++ )
		if ( buf[ i ] != ' ' )
			return true;
	return false;
}

TextEditResult TextEditDraft::press( const TextEditKey &key )
{
	switch ( key.kind )
	{
	case TextEditKeyKind::Char:
		{
			char c = key.ch;
			if ( shift_on && is_lower( c ) )
				c = static_cast<char>( c - 'a' + 'A' );
			if ( !type( c ) )
				return TextEditResult::None;
			shift_on = false;	/* Shift raises one character */
			return TextEditResult::Edited;
		}
	case TextEditKeyKind::Shift:
		shift_on = !shift_on;
		return TextEditResult::Edited;
	case TextEditKeyKind::Symbols:
		symbols_on = !symbols_on;
		return TextEditResult::Edited;
	case TextEditKeyKind::Space:
		return type( ' ' ) ? TextEditResult::Edited : TextEditResult::None;
	case TextEditKeyKind::Backspace:
		return backspace() ? TextEditResult::Edited : TextEditResult::None;
	case TextEditKeyKind::Cancel:
		return TextEditResult::Cancel;
	case TextEditKeyKind::Send:
		if ( !can_send() )
			return TextEditResult::None;
		sent = true;
		return TextEditResult::Send;
	}
	return TextEditResult::None;
}
