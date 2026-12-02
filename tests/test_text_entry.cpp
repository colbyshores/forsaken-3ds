/* test_text_entry.cpp -- host tests for 3DS menu text entry
 *
 * Covers the pure parts the 3DS build shares with this test unchanged:
 * - the draft (forsaken_3ds/src/platform_3ds/text_editor_model.cpp): length
 *   limits, filtering, caret editing, backspace, one-shot Shift, the
 *   Symbols page, Send at most once per draft, Cancel, blank Send refused;
 * - the key layout: every key on screen, no overlaps, gaps hit nothing, a
 *   touch on a key's last pixel still hits it and one past does not, and
 *   every character the draft accepts has a key;
 * - TextEntrySessionLive (forsaken_core/src/ui/text_entry.h): which path a
 *   text field gets in each session state (setup, pending connect, empty
 *   and full host lobby, match, intermission, after disconnect, single
 *   player).
 */
#include <stdio.h>
#include <string.h>

#include "platform_3ds/text_editor_model.h"
#include "ui/text_entry.h"

static int failures = 0;

#define CHECK(cond, ...) do { \
	if (!(cond)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); \
		putchar('\n'); failures++; } \
} while (0)

static const TextEditKey *find_char_key(bool symbols, char c)
{
	int n;
	const TextEditKey *keys = text_edit_keys(symbols, &n);
	for (int i = 0; i < n; i++)
		if (keys[i].kind == TextEditKeyKind::Char && keys[i].ch == c)
			return &keys[i];
	return nullptr;
}

static const TextEditKey *find_kind(bool symbols, TextEditKeyKind kind)
{
	int n;
	const TextEditKey *keys = text_edit_keys(symbols, &n);
	for (int i = 0; i < n; i++)
		if (keys[i].kind == kind)
			return &keys[i];
	return nullptr;
}

static TextEditResult tap(TextEditDraft &d, TextEditKeyKind kind)
{
	const TextEditKey *k = find_kind(d.symbols(), kind);
	return k ? d.press(*k) : TextEditResult::None;
}

static TextEditResult tap_char(TextEditDraft &d, char c)
{
	const TextEditKey *k = find_char_key(d.symbols(), c);
	return k ? d.press(*k) : TextEditResult::None;
}

static void test_reset_and_limits(void)
{
	TextEditDraft d;
	d.reset("abc", 10, false);
	CHECK(!strcmp(d.text(), "abc") && d.length() == 3 && d.caret() == 3, "reset keeps initial, caret at end");
	CHECK(d.limit() == 10, "limit 10");

	d.reset("a|b\tc", 10, false);
	CHECK(!strcmp(d.text(), "abc"), "reset drops | and control chars: '%s'", d.text());

	d.reset("a/b:c*d?e\"f<g>h\\i", 64, true);
	CHECK(!strcmp(d.text(), "abcdefghi"), "file-name reset drops filename chars: '%s'", d.text());

	d.reset("abcdef", 3, false);
	CHECK(!strcmp(d.text(), "abc"), "reset cuts to the limit: '%s'", d.text());

	d.reset("", 3, false);
	CHECK(d.type('a') && d.type('b') && d.type('c'), "three fit");
	CHECK(!d.type('d') && d.length() == 3, "fourth refused at limit 3");

	d.reset(nullptr, 0, false);
	CHECK(d.limit() == TEXT_EDIT_MAX_CHARS && d.length() == 0, "limit 0 means the maximum");
	for (int i = 0; i < TEXT_EDIT_MAX_CHARS; i++)
		d.type('x');
	CHECK(d.length() == TEXT_EDIT_MAX_CHARS, "fills to %d", TEXT_EDIT_MAX_CHARS);
	CHECK(!d.type('y') && (int)strlen(d.text()) == TEXT_EDIT_MAX_CHARS, "no overflow past the maximum");

	d.reset("", 9999, false);
	CHECK(d.limit() == TEXT_EDIT_MAX_CHARS, "oversized limit clamps");
}

static void test_filtering(void)
{
	CHECK(text_edit_char_allowed(' ', false) && text_edit_char_allowed('~', false), "space and ~ allowed");
	CHECK(!text_edit_char_allowed('|', false), "| never (font has no glyph)");
	CHECK(!text_edit_char_allowed('\x7f', false) && !text_edit_char_allowed('\n', false), "DEL / newline refused");
	CHECK(!text_edit_char_allowed((char)0xE9, false), "non-ASCII refused");
	const char *bad = "\\/:*?\"<>";
	for (const char *c = bad; *c; c++)
	{
		CHECK(text_edit_char_allowed(*c, false), "'%c' allowed in a message", *c);
		CHECK(!text_edit_char_allowed(*c, true), "'%c' refused in a file name", *c);
	}
	TextEditDraft d;
	d.reset("", 15, true);
	d.press({ TextEditKeyKind::Symbols, 0, 0, 0, 0, 0 });
	CHECK(tap_char(d, '/') == TextEditResult::None && d.length() == 0, "file-name draft refuses / key");
	CHECK(tap_char(d, '-') == TextEditResult::Edited && !strcmp(d.text(), "-"), "file-name draft takes -");
}

static void test_caret_and_backspace(void)
{
	TextEditDraft d;
	d.reset("", 0, false);
	CHECK(!d.backspace(), "backspace on empty does nothing");
	CHECK(!d.caret_left() && !d.caret_right(), "caret stays on empty");
	d.type('a'); d.type('c');
	CHECK(d.caret_left() && d.caret() == 1, "caret left");
	d.type('b');
	CHECK(!strcmp(d.text(), "abc") && d.caret() == 2, "insert mid-text: '%s'", d.text());
	CHECK(d.backspace() && !strcmp(d.text(), "ac") && d.caret() == 1, "backspace mid-text: '%s'", d.text());
	d.caret_left();
	CHECK(!d.backspace() && !strcmp(d.text(), "ac"), "backspace at start does nothing");
	CHECK(d.caret_right() && d.caret_right() && !d.caret_right(), "caret stops at end");
	CHECK(tap(d, TextEditKeyKind::Backspace) == TextEditResult::Edited && !strcmp(d.text(), "a"), "DEL key");
	CHECK(tap(d, TextEditKeyKind::Space) == TextEditResult::Edited && !strcmp(d.text(), "a "), "SPACE key");
}

static void test_shift_and_symbols(void)
{
	TextEditDraft d;
	d.reset("", 0, false);
	CHECK(tap(d, TextEditKeyKind::Shift) == TextEditResult::Edited && d.shift(), "shift on");
	tap_char(d, 'h');
	CHECK(!d.shift(), "shift is one-shot");
	tap_char(d, 'i');
	CHECK(!strcmp(d.text(), "Hi"), "Shift raises one letter: '%s'", d.text());
	tap(d, TextEditKeyKind::Shift);
	tap(d, TextEditKeyKind::Shift);
	CHECK(!d.shift(), "shift toggles off");
	tap(d, TextEditKeyKind::Shift);
	tap_char(d, '1');
	CHECK(!d.shift() && !strcmp(d.text(), "Hi1"), "shift on a digit types the digit and releases: '%s'", d.text());

	CHECK(find_kind(false, TextEditKeyKind::Shift) && !find_kind(true, TextEditKeyKind::Shift), "Shift only on the letter page");
	tap(d, TextEditKeyKind::Symbols);
	CHECK(d.symbols(), "symbols page");
	CHECK(tap_char(d, '!') == TextEditResult::Edited && !strcmp(d.text(), "Hi1!"), "symbol typed: '%s'", d.text());
	tap(d, TextEditKeyKind::Symbols);
	CHECK(!d.symbols(), "back to letters");
}

static void test_send_and_cancel(void)
{
	TextEditDraft d;
	d.reset("", 0, false);
	CHECK(!d.can_send() && tap(d, TextEditKeyKind::Send) == TextEditResult::None, "empty Send refused");
	d.type(' '); d.type(' ');
	CHECK(!d.can_send() && tap(d, TextEditKeyKind::Send) == TextEditResult::None, "blank Send refused");
	d.type('x');
	CHECK(d.can_send(), "Send allowed with text");
	CHECK(tap(d, TextEditKeyKind::Send) == TextEditResult::Send, "first Send commits");
	CHECK(tap(d, TextEditKeyKind::Send) == TextEditResult::None && !d.can_send(), "second Send does nothing");
	CHECK(!strcmp(d.text(), "  x"), "draft kept for the caller after Send: '%s'", d.text());

	d.reset("", 0, false);
	CHECK(d.can_send() == false, "reset re-arms (still blank)");
	d.type('y');
	CHECK(d.can_send() && tap(d, TextEditKeyKind::Send) == TextEditResult::Send, "Send again after reset");

	d.reset("draft", 0, false);
	CHECK(tap(d, TextEditKeyKind::Cancel) == TextEditResult::Cancel, "Cancel reported");
}

static void test_layout(void)
{
	for (int page = 0; page < 2; page++)
	{
		bool sym = page == 1;
		int n;
		const TextEditKey *keys = text_edit_keys(sym, &n);
		CHECK(n == 45, "page %d has 45 keys (got %d)", page, n);
		for (int i = 0; i < n; i++)
		{
			const TextEditKey &k = keys[i];
			CHECK(k.x >= 0 && k.y >= 0 && k.x + k.w <= TEXT_EDIT_SCREEN_W && k.y + k.h <= TEXT_EDIT_SCREEN_H,
				"page %d key %d on screen", page, i);
			CHECK(k.y >= 76, "page %d key %d below the draft and hint lines", page, i);
			CHECK(text_edit_key_at(sym, k.x + k.w / 2, k.y + k.h / 2) == &k, "page %d key %d hit at centre", page, i);
			CHECK(text_edit_key_at(sym, k.x, k.y) == &k, "page %d key %d hit at top-left", page, i);
			CHECK(text_edit_key_at(sym, k.x + k.w - 1, k.y + k.h - 1) == &k, "page %d key %d hit at last pixel", page, i);
			CHECK(text_edit_key_at(sym, k.x + k.w, k.y) != &k, "page %d key %d not hit one past its right edge", page, i);
			for (int j = i + 1; j < n; j++)
			{
				const TextEditKey &o = keys[j];
				bool overlap = k.x < o.x + o.w && o.x < k.x + k.w && k.y < o.y + o.h && o.y < k.y + k.h;
				CHECK(!overlap, "page %d keys %d and %d overlap", page, i, j);
			}
		}
		CHECK(text_edit_key_at(sym, 2, 100) == nullptr, "left margin hits nothing");
		CHECK(text_edit_key_at(sym, 100, 111) == nullptr, "gap between rows hits nothing");
		CHECK(text_edit_key_at(sym, 100, 40) == nullptr, "draft area hits nothing");
		CHECK(text_edit_key_at(sym, -5, -5) == nullptr, "off screen hits nothing");
	}

	/* Every character a message draft accepts can be typed. */
	for (int c = 0x20; c <= 0x7E; c++)
	{
		if (!text_edit_char_allowed((char)c, false))
			continue;
		bool typable = c == ' ' || find_char_key(false, (char)c) || find_char_key(true, (char)c)
			|| (c >= 'A' && c <= 'Z' && find_char_key(false, (char)(c - 'A' + 'a')));
		CHECK(typable, "no key types '%c'", c);
	}
}

static void test_session_predicate(void)
{
	/* Disconnected setup: pilot name, host address and ports on the title. */
	CHECK(!TextEntrySessionLive(STATUS_Title, NETWORK_DISCONNECTED, 0), "title, no session: system keyboard");
	/* Pending connect (joining, connect in progress, still on the title). */
	CHECK(TextEntrySessionLive(STATUS_Title, NETWORK_CONNECTING, 0), "pending connect: editor");
	CHECK(TextEntrySessionLive(STATUS_GetPlayerNum, NETWORK_DISCONNECTED, 0), "getting a player number: editor");
	/* Empty host lobby: PC sets CONNECTED at network_host; the 3DS stub never does. */
	CHECK(TextEntrySessionLive(STATUS_StartingMultiplayer, NETWORK_CONNECTED, 0), "empty host lobby (PC): editor");
	CHECK(TextEntrySessionLive(STATUS_StartingMultiplayer, NETWORK_DISCONNECTED, 0), "empty host lobby (stub): editor");
	/* Full lobby, synch. */
	CHECK(TextEntrySessionLive(STATUS_StartingMultiplayer, NETWORK_CONNECTED, 3), "full lobby: editor");
	CHECK(TextEntrySessionLive(STATUS_StartingMultiplayerSynch, NETWORK_SYNCHING, 1), "synch: editor");
	CHECK(TextEntrySessionLive(STATUS_WaitingToStartTeamGame, NETWORK_DISCONNECTED, 0), "team game wait: editor");
	/* Match. */
	CHECK(TextEntrySessionLive(STATUS_Normal, NETWORK_CONNECTED, 2), "match: editor");
	CHECK(TextEntrySessionLive(STATUS_Normal, NETWORK_CONNECTED, 0), "match, alone: editor");
	/* Intermission. */
	CHECK(TextEntrySessionLive(STATUS_LevelEnd, NETWORK_CONNECTED, 1), "level end: editor");
	CHECK(TextEntrySessionLive(STATUS_ViewingScore, NETWORK_DISCONNECTED, 0), "score: editor");
	CHECK(TextEntrySessionLive(STATUS_WaitingAfterScore, NETWORK_DISCONNECTED, 0), "after score: editor");
	CHECK(TextEntrySessionLive(STATUS_BetweenLevels, NETWORK_CONNECTED, 1), "between levels with peers: editor");
	/* A remote player listed always counts. */
	CHECK(TextEntrySessionLive(STATUS_Title, NETWORK_DISCONNECTED, 1), "player listed: editor");
	/* A failed synch still has its socket. */
	CHECK(TextEntrySessionLive(STATUS_Title, NETWORK_SYNCH_FAILED, 0), "synch failed: editor");
	/* Disconnect: network_cleanup sets DISCONNECTED, the title takes over. */
	CHECK(!TextEntrySessionLive(STATUS_Title, NETWORK_DISCONNECTED, 0), "after disconnect: system keyboard");
	CHECK(!TextEntrySessionLive(STATUS_Left, NETWORK_DISCONNECTED, 0), "left: system keyboard");
	/* Single player never counts. */
	CHECK(!TextEntrySessionLive(STATUS_SinglePlayer, NETWORK_DISCONNECTED, 0), "single player: system keyboard");
	CHECK(!TextEntrySessionLive(STATUS_BetweenLevels, NETWORK_DISCONNECTED, 0), "single-player between levels: system keyboard");
	CHECK(!TextEntrySessionLive(STATUS_ViewingStats, NETWORK_DISCONNECTED, 0), "single-player stats: system keyboard");
}

int main(void)
{
	test_reset_and_limits();
	test_filtering();
	test_caret_and_backspace();
	test_shift_and_symbols();
	test_send_and_cancel();
	test_layout();
	test_session_predicate();
	if (failures)
	{
		printf("test_text_entry: %d failure(s)\n", failures);
		return 1;
	}
	printf("test_text_entry: all passed\n");
	return 0;
}
