#pragma once

/* text_editor_3ds.h -- the game-rendered text editor on the bottom screen
 *
 * A touch keyboard drawn by the game inside its own frame, for typing while
 * a network session runs: the main loop, network service and simulation
 * carry on while the player types, which the blocking system keyboard
 * applet does not allow. It edits a private draft (text_editor_model.h)
 * and hands it over only on Send, once.
 *
 * API (one editor, process lifetime):
 *
 *   TextEditorRequest req = { "SAY", initial_text, max_len, is_file_name };
 *   text_editor_open( req );     open with a fresh draft; replaces any open one
 *   text_editor_is_open();
 *   text_editor_poll( kDown, kHeld, touch );
 *                                once per main-loop pass while open, before
 *                                the game sees input: types, edits, and
 *                                returns Sent or Cancelled when the player
 *                                finishes (the editor is closed by then)
 *   text_editor_text();          the draft, valid after Sent until the next open
 *   text_editor_draw();          queue the editor's screen polys; call with
 *                                bottom-screen routing on, once or more a
 *                                frame (it queues only once per poll)
 *   text_editor_drawn();         true if draw ran since the last poll
 *   text_editor_close();         close and discard the draft
 *
 * Input while open (the caller gives the editor all of it and the game none):
 * touch a key and release on the same key to press it; B deletes before the
 * caret, D-pad left / right move the caret, START sends. Shift raises the
 * next letter (the font draws both cases with the same glyphs, so the Shift
 * key lights up while it is on); SYM / ABC switches to punctuation and back.
 * Send is greyed out while the draft is empty or blank.
 *
 * Nothing here blocks, waits on the GPU or touches the file system.
 */

#ifdef __3DS__

#include <3ds.h>

struct TextEditorRequest {
	const char *title;		/* shown above the draft */
	const char *initial;	/* starting draft (may be empty) */
	int max_len;			/* most characters the destination keeps */
	bool file_name;			/* the text becomes a file name: refuse \ / : * ? " < > | */
};

enum class TextEditorEvent : u8 {
	None,		/* still open (or was not open) */
	Sent,		/* closed; text_editor_text() is the draft to commit */
	Cancelled,	/* closed; the draft is discarded */
};

void text_editor_open( const TextEditorRequest &req );
bool text_editor_is_open( void );
TextEditorEvent text_editor_poll( u32 kDown, u32 kHeld, const touchPosition &touch );
const char *text_editor_text( void );
void text_editor_draw( void );
bool text_editor_drawn( void );
void text_editor_close( void );

/* An untextured one-frame screen-poly box, flagged for the bottom screen
 * when routing is on (as the glyphs around it are). Boxes are non-solid
 * polys, drawn before the solid glyphs. The chat button uses it too. */
void text_editor_box( int x1, int y1, int x2, int y2, u8 r, u8 g, u8 b );

#endif /* __3DS__ */
