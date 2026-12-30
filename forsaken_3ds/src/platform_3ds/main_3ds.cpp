/*
 * main_3ds.cpp - Nintendo 3DS platform layer replacing main_sdl.cpp
 *
 * Initializes the 3DS hardware (gfx, HID, romfs),
 * sets up the Citro3D context on the top screen, and provides
 * the platform_*() functions consumed by main.cpp.
 */

#ifdef __3DS__

#include <3ds.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

#include "game/main.h"
#include "platform_3ds/main_3ds.h"
#include "util/util.h"
#include "rendering/render.h"
#include "rendering/stereo_style.h"
#include "rendering/wide_mode.h"
#include "util/hunk_alloc.h"
#include "audio/sound_3ds.h"
#include "game/debugview.h"


/* ---- 3DS heap configuration ---- */
/* Heap sizing — runtime-detected via __system_allocateHeaps override.
 *
 * The shipping unified CIA (assets/forsaken.rsf) requests SystemModeExt
 * (124 MB on N3DS) but deliberately omits SystemMode: 96MB (the OG HIMEM
 * grant request, which crashes some OG HOME menus before our code can
 * run). The opt-in HIMEM CIA (assets/forsaken_himem.rsf) does request
 * SystemMode for OG users who want full quality and have a working menu.
 *
 * In either case we don't know at compile time how much memory the OS
 * will hand us, so the heap sizes are picked at runtime in the
 * __system_allocateHeaps weak override below. Detection signal:
 * osGetMemRegionSize(MEMREGION_APPLICATION) — the actual region the OS
 * gave us:
 *   - >= 96 MB (N3DS SystemModeExt = 124 MB, or OG HIMEM = 96 MB):
 *     32+32 MB heap, 512² texture pack via render_c3d.cpp.
 *   - <  96 MB (OG without HIMEM grant = 64 MB):
 *     32+22 MB heap, 256² texture pack via render_c3d.cpp. */
#ifndef MALLOC_HEAP_MB
#define MALLOC_HEAP_MB 32
#endif
#ifndef LINEAR_HEAP_MB
#define LINEAR_HEAP_MB 32
#endif
u32 __ctru_heap_size        = MALLOC_HEAP_MB * 1024 * 1024;
u32 __ctru_linear_heap_size = LINEAR_HEAP_MB * 1024 * 1024;
u32 __stacksize__           = 256 * 1024; /* override libctru's 32 KB default */

/* __system_allocateHeaps — weak override of libctru's default. Runs
 * before C++ ctors and main() but after svc syscalls are wired up, so
 * osGetMemRegionSize is safe to call here. Mirrors the steps in
 * libctru-2.7.0's default (svcControlMemory ×2 + mappableInit + sbrk
 * fakes); diverges only in choosing heap sizes based on region. */
#include <3ds/os.h>
#include <3ds/svc.h>
#include <3ds/allocator/mappable.h>

extern u32 __ctru_heap;
extern u32 __ctru_linear_heap;
extern char *fake_heap_start, *fake_heap_end;

/* extern "C" is load-bearing: libctru calls this by its C name and links
 * its own weak default otherwise. A mangled C++ name compiles and links
 * cleanly and silently loses the override (tier detection gone). */
extern "C" void __system_allocateHeaps(void)
{
	u32 tmp = 0;
	u64 region_size = osGetMemRegionSize(MEMREGION_APPLICATION);

	if (region_size >= 96 * 1024 * 1024) {
		/* N3DS SystemModeExt (124 MB) or OG HIMEM (96 MB) — full heap. */
		__ctru_heap_size        = 32 * 1024 * 1024;
		__ctru_linear_heap_size = 32 * 1024 * 1024;
	} else {
		/* OG Application (64 MB), no HIMEM — tight-budget heap.
		 * Validated on real OG hardware via YandyTheGnome's testing. */
		__ctru_heap_size        = 32 * 1024 * 1024;
		__ctru_linear_heap_size = 22 * 1024 * 1024;
	}

	__ctru_heap = 0x08000000;
	svcControlMemory(&tmp, __ctru_heap, 0, __ctru_heap_size,
					 MEMOP_ALLOC, (MemPerm)(MEMPERM_READ | MEMPERM_WRITE));

	svcControlMemory(&__ctru_linear_heap, 0, 0, __ctru_linear_heap_size,
					 MEMOP_ALLOC_LINEAR, (MemPerm)(MEMPERM_READ | MEMPERM_WRITE));

	/* CRITICAL: initialize the "mappable" allocator that backs
	 * mappableAlloc() — gspInit uses this to reserve the virtual
	 * address for svcMapMemoryBlock(GSP_SHARED_MEM). Skipping this
	 * step causes a NULL-deref crash deep in libctru's gspInit on
	 * the first gfxInit(). libctru 2.7.0's default __system_allocateHeaps
	 * does this call right after the two svcControlMemory calls;
	 * any override has to mirror it. */
	mappableInit(0x10000000, 0x14000000);

	fake_heap_start = (char *)__ctru_heap;
	fake_heap_end   = (char *)__ctru_heap + __ctru_heap_size;
}

/* ---- init state tracking ---- */

static bool _video_initialized = false;

/* CFGU (the system-config service) answers the model-gated 3DS guards:
 * whether this console can drive the top panel at 800 columns (issue #8) and
 * whether the bottom backlight shares the top LCD panel (issue #9). Tracked so
 * platform_shutdown only exits a service that actually started — cfguExit on an
 * uninitialised CFGU is not something to discover on a console. */
static bool _cfgu_initialized = false;

/* ---- tick counter ---- */

static u_int64_t _ticks_base = 0;

u64 platform_wall_ms(void)
{
	return osGetTime();
}

u_int32_t platform_get_ticks(void)
{
	u_int64_t now = svcGetSystemTick();
	/* 268 MHz sysclock -> ms */
	return (u_int32_t)((now - _ticks_base) * 1000ULL / SYSCLOCK_ARM11);
}

void platform_delay(u_int32_t ms)
{
	svcSleepThread((u_int64_t)ms * 1000000ULL);
}

/* ---- R1: FPSCR FZ|DN (AGENTS.md §3) ----
 *
 * Rationale (keep with the asm): decay loops can reach denormal (subnormal)
 * values, and the VFP11 handles denormals slowly; Flush-to-Zero (bit 24) and
 * Default-NaN (bit 25) are this engine's chosen numerical mode. FPSCR is
 * per-thread state, so main and every float worker thread must establish it
 * at its own entry — main's state says nothing about a worker's. Modern
 * libctru already initializes FZ|DN on supported entry paths — verified
 * 2026-10-25 by disassembling the linked libctru.a (devkitARM 15.2.0):
 * initThreadVars executes mov r1,#0x03000000; vmsr fpscr,r1 on the main and
 * threadCreate paths, matching this helper's FZ|DN exactly; these helpers are
 * the defensive pin with read-back, not a speedup claim. Never toggle FZ|DN mid-gameplay: it changes numerical
 * semantics for everything running on that thread.
 */
int vfp_set_fz_dn(void)
{
	uint32_t fpscr;

	__asm__ __volatile__("vmrs %0, fpscr" : "=r"(fpscr));
	fpscr |= (1u << 24) | (1u << 25); /* FZ | DN */
	__asm__ __volatile__("vmsr fpscr, %0" : : "r"(fpscr) : "cc");

	/* Read back: a toolchain or CPU that dropped the write must stop us
	 * before gameplay, not silently run in a different numerical mode. */
	__asm__ __volatile__("vmrs %0, fpscr" : "=r"(fpscr));
	return (fpscr & ((1u << 24) | (1u << 25))) == ((1u << 24) | (1u << 25));
}

void vfp_thread_fz_dn(void)
{
	/* Worker entry: same FZ|DN establishment as main (per-thread FPSCR,
	 * denormal stall rationale above). A worker has no clean failure path
	 * mid-audio; set and continue — main has already verified the hardware
	 * honors the write before gameplay started. */
	(void)vfp_set_fz_dn();
}

/* ---- platform init ---- */

bool platform_init(void)
{
	_ticks_base = svcGetSystemTick();

	/* DebugViews.Debug starts true (debugview.h); ParseCommandLine clears it, but only
	 * after platform_init and the Lua config load have run (AppInit).
	 * Clear it here first so DebugPrintf is a no-op from the start: with
	 * Debug set, DebugPrintf("...%f...") calls go through vsnprintf ->
	 * _dtoa_r, which is slow and has been seen to crash inside _dtoa_r
	 * on hardware. */
	DebugViews.Debug = false;

	/* Verify __system_allocateHeaps set up mappableInit correctly.  Our
	 * override mirrors libctru's default init sequence (svcControlMemory
	 * ×2 + mappableInit + sbrk fakes) — if a future libctru version
	 * changes that sequence and we miss the update, gfxInit() crashes
	 * deep in gspInit (NULL deref at FAR=0x800) instead of failing
	 * loudly here.  Catch the regression at the right place: probe
	 * mappableAlloc and verify it returns an address inside the
	 * range our override passed to mappableInit. */
	{
		void *probe = mappableAlloc(4096);
		uintptr_t addr = (uintptr_t)probe;
		if (probe == nullptr || addr < 0x10000000 || addr >= 0x14000000) {
			svcBreak(USERBREAK_PANIC);
		}
		mappableFree(probe);
	}

	/* New 3DS: enable the 804 MHz clock + 2 MB L2 cache. */
	bool is_n3ds = false;
	APT_CheckNew3DS(&is_n3ds);
	if (is_n3ds) {
		osSetSpeedupEnable(true);
	}

	/* Q3-style hunk arena for per-mesh textureGroups[] arrays. The
	 * level mesh's Mloadheader.Group[].renderObject[].textureGroups[]
	 * and the model loaders' Mx(a)loadheader.Group.renderObject[]
	 * .textureGroups[] used to be inline MAX_TEXTURE_GROUPS-sized
	 * arrays in BSS; they're now small per-mesh hunk allocations
	 * sized to numTextureGroups. Hundreds of small allocs per level
	 * is exactly what the hunk is for — bulk-freed via
	 * Hunk_FreeAll(TAG_LEVEL) on level transition. 8 MB easily covers
	 * the densest level. */
	{
		bool ok = Hunk_Init(8 * 1024 * 1024);
		if (!ok) return false;
	}

	/* Game data is the romfs embedded in the .3dsx / CIA. A missing romfs
	 * is reported later by missing_folders() in AppInit. */
	romfsInit();

	/* Set working directory so relative paths (data/, configs/) resolve */
	chdir("romfs:/");

	/* Create save game directory on SD card (romfs is read-only) */
	mkdir("sdmc:/3ds", 0777);
	mkdir("sdmc:/3ds/forsaken", 0777);
	mkdir("sdmc:/3ds/forsaken/savegame", 0777);

	/* CFGU: the model query behind platform_wide_mode_supported(). Failure is
	 * not fatal — the wide-mode support query then answers "no", the menu row is
	 * grayed and the option is forced off, which is the safe side of a service
	 * we cannot read. */
	_cfgu_initialized = R_SUCCEEDED(cfguInit());

	/* Bring up IRRST so the New 3DS C-stick / OG Circle Pad Pro read works.
	 * hidCstickRead is a macro for irrstCstickRead, but libctru does NOT
	 * start IRRST in its default init — without this the read compiles,
	 * links and silently returns zero (the C-stick feature looks present and
	 * does nothing). The same ir:rst path serves the New 3DS nub and the OG
	 * Circle Pad Pro, so one init covers both. Harmless on OG with no CPP. */
	irrstInit();

	return true;
}

/* ---- video / Citro3D init ---- */

/* 3DS top screen: 400x240 (5:3 landscape).
 * Same aspect ratio as the Open Pandora (800x480) which runs Forsaken
 * natively at 5:3 without any letterboxing.  Render at the full native
 * resolution for maximum screen utilisation. */
constexpr int SCREEN_WIDTH = 400;
constexpr int SCREEN_HEIGHT = 240;

bool platform_init_video(void)
{
	/* Initialize 3DS graphics service (GSP) - required before Citro3D.
	 *
	 * Use VRAM for framebuffers (third arg `true`).  gfxInitDefault()
	 * places framebuffers at the START of the linear heap (top buffer at
	 * 0x30000000, ~280 KB each, double-buffered) without marking those
	 * pages as occupied in libctru's linearAlloc bookkeeping.  Subsequent
	 * linearAlloc() calls — including every BSP vertex buffer Mload
	 * allocates — happily return overlapping addresses.  Each frame, the
	 * GPU's display transfer (VRAM render target → libctru framebuffer)
	 * writes the rendered top-screen image into those linear-heap pages,
	 * clobbering whatever buffer happens to share the address space.
	 * Where the screen pixels are black (clear / skybox / sky portal),
	 * the corresponding bytes in the overlapping linearAlloc buffer
	 * become 0 — vertex floats turn to 0.0f, triangles collapse to the
	 * origin, and that BSP geometry vanishes.
	 *
	 * Tloloc Temple was hit hardest because its BSP layout placed many
	 * groups in the framebuffer-overlapping address range.  Hardware-only
	 * — Mandarine/Citra emulators don't model the linearAlloc/framebuffer
	 * overlap so the bug never surfaces in emulation.
	 *
	 * Putting the framebuffers in VRAM (0x1F000000+) takes them entirely
	 * off the linear heap and removes the overlap.  VRAM has 6 MB on OG
	 * 3DS — easily room for the framebuffers (~2 MB total) plus citro3d
	 * render targets (~2 MB) plus headroom; HD textures stay in linear
	 * heap (vram=false on Tex3DS_TextureImportStdio). */
	gfxInit(GSP_BGR8_OES, GSP_BGR8_OES, true);

	/* TODO: VRAM framebuffers come up holding whatever was last written to
	 * those addresses (GPU debris, a previous .3dsx's render target, or
	 * just uninitialised noise).  Manifests as ~2 s of corruption on the
	 * top screen during the title-screen load and persistent garbage on
	 * the bottom screen until the gameplay HUD first draws over it.
	 *
	 * A naive `memset(gfxGetFramebuffer(...), 0, w*h*3)` here crashes with
	 * a data abort writing to VRAM (FAR=0x1f300000) — the framebuffer
	 * mapping isn't fully writable from CPU at this point in init.  The
	 * proper fix is GPU-side: clear via C3D_RenderTargetClear after
	 * c3d_renderer_init has created the targets.  Punted for now;
	 * the initial corruption is cosmetic and short-lived. */

	/* [3DS] The top screen starts flat: no stereoscopic 3D and no 800px wide
	 * mode, whatever the config says, so the first frame is a plain 400x240
	 * picture. platform_update_top_screen (called before every FSBeginScene by
	 * DisplayTitle and MainGameRender) is the only thing that changes the mode
	 * afterwards — see platform_wide_mode_supported and c3d_set_top_mode.
	 *
	 * The same is true of 2x antialiasing: the config is not read until GetGamePrefs,
	 * which runs after this, so render_init -> c3d_renderer_init makes the initial
	 * eye pair at scale 1 and topWantsAA off. The first platform_update_top_screen
	 * sees the config's AA setting disagreeing with that and rebuilds the pair at
	 * 480x400 before anything has been drawn to the old one.
	 *
	 * gfxSet3D and gfxSetWide write the same mode byte in libctru (gfxTopMode:
	 * 0 flat, 1 stereo, 2 wide), so the order here does not matter, but both are
	 * written because both are the state being established. */
	gfxSetWide(false);
	gfxSet3D(false);

	/* CIA installs don't bundle the Nintendo DSP firmware (legal blob), so
	 * users who haven't run dsp1 separately will boot with no audio and no
	 * explanation. Check now — while we still have a plain framebuffer that
	 * the console library can render to — and show a friendly warning with
	 * dsp1 instructions if the blob is missing. Dismissing the screen hands
	 * the top screen back to citro3d as usual. */
	{
		if (!sound_check_dsp_firmware_available()) {
			sound_show_missing_firmware_warning();
		}
	}

	/* Initialize the Citro3D context */
	c3d_context_init();

	_video_initialized = true;

	render_info.ThisMode.w = SCREEN_WIDTH;
	render_info.ThisMode.h = SCREEN_HEIGHT;
	render_info.window_size.cx = SCREEN_WIDTH;
	render_info.window_size.cy = SCREEN_HEIGHT;
	render_info.WindowsDisplay.w = SCREEN_WIDTH;
	render_info.WindowsDisplay.h = SCREEN_HEIGHT;
	render_info.NumModes = 1;
	render_info.CurrMode = 0;
	/* Mode is a dynamic-mode list on PC/SDL (populated by render_mode_select).
	 * On 3DS we have exactly one fixed mode — point Mode at the inline
	 * ThisMode so code like `render_info.Mode[CurrMode].w` (SetGamePrefs,
	 * shutdown path) doesn't dereference NULL and data-abort. */
	render_info.Mode = &render_info.ThisMode;
	render_info.fullscreen = true;

	/* Standard landscape aspect ratio. The backend's projection fix
	 * applies a proper -90° rotation ([[0,1],[-1,0]], det=+1), which
	 * rotates axes without swapping the _11/_22 scales. An earlier hack
	 * inverted this to H/W assuming a reflection that swapped the scales;
	 * with the proper rotation in place that hack over-compensates and
	 * distorts vfov. */
	render_info.aspect_ratio = (float)SCREEN_WIDTH / (float)SCREEN_HEIGHT;

	DebugPrintf("platform_init_video: citro3d context created %dx%d\n",
		SCREEN_WIDTH, SCREEN_HEIGHT);

	if (!render_init(&render_info))
	{
		DebugPrintf("platform_init_video: render_init failed\n");
		return false;
	}

	return true;
}

/* ---- 3D slider with emulator override ---- */

float platform_get_3d_slider(void)
{
	float v = osGet3DSliderState();
	if (v < 0.0f) v = 0.0f;
	if (v > 1.0f) v = 1.0f;
	return v;
}

/* ---- System-model guards (issues #8 and #9) ----
 *
 * AUDIT (issue #9 — Old 2DS single-panel backlight): this tree has NO
 * GSPLCD_PowerOffBacklight / GSPLCD_SCREEN_BOTTOM / gspLcd backlight-off path;
 * the bottom screen is always actively drawn (gameplay HUD, automap, control
 * remap overlay, chat, text editor), so the original wedge 2DS cannot be
 * blanked by one today. Any future bottom-backlight-off, battery-saver or
 * dim-bottom path MUST consult platform_single_panel_backlight() first and
 * MUST NOT call GSPLCD_PowerOffBacklight(GSPLCD_SCREEN_BOTTOM) when it is true.
 * The original 2DS (CFG_MODEL_2DS) is one rigid LCD panel with one shared
 * backlight: switching off the bottom backlight blanks the whole display while
 * the game and audio keep running. An unidentified console (CFGU unavailable or
 * query failed) is treated as single-panel so it stays lit. When lighting is
 * needed, call GSPLCD_PowerOnBacklight(GSPLCD_SCREEN_BOTTOM) through the
 * transient gspLcdInit()/gspLcdExit() one-command idiom. Log distinctly:
 * "stays on (one LCD panel)" for CFG_MODEL_2DS, "stays on (model unknown)" when
 * the query failed, and normal "can go dark" for clamshells; clamshell
 * backlight off/on behavior is unchanged. */

/* CFGU model query cached once: it cannot change while the game runs and the
 * per-frame Visual Settings/guard callers must not hit the service every frame.
 * Returns false when CFGU did not start or the query fails. */
static bool platform_cached_system_model(u8 *model)
{
	static bool queried = false;
	static bool valid = false;
	static u8 cached = 0xFF;

	if (!_cfgu_initialized)
		return false;

	if (!queried) {
		queried = true;
		u8 got = 0xFF;
		if (R_SUCCEEDED(CFGU_GetSystemModel(&got))) {
			cached = got;
			valid = true;
		}
	}

	if (!valid)
		return false;
	if (model)
		*model = cached;
	return true;
}

/* Issue #9 guard for any future bottom-backlight control: true on the original
 * wedge Old 2DS (one LCD panel, one shared backlight) and when the model is
 * unknown; false on clamshell 3DS units and the New 2DS XL, which have separate
 * top/bottom backlights. No backlight path exists in this tree today. */
bool platform_single_panel_backlight(void)
{
	u8 model = 0xFF;
	if (!platform_cached_system_model(&model))
		return true;	/* unknown: keep the display lit */
	return model == CFG_MODEL_2DS;
}

/* ---- 800px (wide) top-screen mode (issue #8) ---- */

/* The hardware answer, cached: the model cannot change while the game runs, and
 * the Visual Settings row asks for it every frame it is drawn.
 *
 * Every model libctru documents can do 800 columns except the Old 2DS — the New
 * 2DS XL is explicitly fine, which is why the test is "not Old 2DS" rather than
 * a list. If CFGU did not start or the query fails, the answer is false: an
 * unidentified console is treated as one that cannot do it, the menu row is
 * hidden, and GetGamePrefs forces the option off. */
bool platform_wide_mode_supported(void)
{
	static int cached = -1;	/* -1 unknown, 0 no, 1 yes */

	if (cached >= 0)
		return cached == 1;

	u8 model = 0xFF;
	if (!platform_cached_system_model(&model)) {
		cached = 0;
		DebugPrintf("platform_wide_mode_supported: model query failed -> no wide mode\n");
		return false;
	}

	cached = (model != CFG_MODEL_2DS) ? 1 : 0;
	DebugPrintf("platform_wide_mode_supported: model %u -> %s\n",
		(unsigned)model, cached ? "wide capable" : "Old 2DS, no wide mode");
	return cached == 1;
}

/* The one place the top screen's display mode is decided, once per rendered
 * frame, before FSBeginScene (which reads the stereo state set here and binds
 * the target chosen here).
 *
 * Wide mode and stereoscopic 3D share one mode byte in libctru, so exactly one
 * of gfxSetWide and gfxSet3D is written per frame: writing gfxSet3D(false) while
 * wide would silently drop the panel back to 400 columns. The wide branch
 * therefore returns before any gfxSet3D call.
 *
 * 2x antialiasing rides the same rebuild: it is a size change to the same targets,
 * so the player's AA setting goes into c3d_set_top_mode alongside the wide request
 * and there is no second mode switch to sequence. Nothing here gates it on hardware
 * — every 3DS model can do it, Old 2DS included — and nothing here has to handle a
 * refusal: if VRAM cannot hold the doubled targets c3d_set_top_mode makes the same
 * mode at 1x, logs it, and returns the wide state that is actually in force, which
 * is what the latch below reads.
 *
 * force_classic is true for the front-end, which is always Classic (issue #6),
 * and false for gameplay, which uses the player's own style. */
void platform_update_top_screen(bool force_classic)
{
	const float slider = platform_get_3d_slider();
	const bool supported = platform_wide_mode_supported();

	/* Two latches, because the panel can refuse.
	 *
	 * wide_asked is the hysteresis state: what the panel was last ASKED for, not
	 * what was confirmed on it. c3d_set_top_mode is idempotent, so asking again
	 * for the state already in force costs nothing.
	 *
	 * wide_refused remembers a wide switch the hardware would not grant — no VRAM
	 * for the wide target at either size, or gfxIsWide() still false afterwards.
	 * Without it the refusal repeats every frame: c3d_set_top_mode leaves wideActive
	 * false, so the hysteresis state still says "not wide", the slider is still down,
	 * and the next frame frees the 400x240 pair, fails the wide allocation and
	 * rebuilds the pair again — a full target rebuild and a VBlank wait on every
	 * frame of the game. It is cleared the moment the player's intent changes: the
	 * option goes off, the slider reaches the exit threshold (the same boundary at
	 * which wide mode itself ends), or the console turns out not to support the
	 * mode at all. So the next deliberate request is tried, and only a request made
	 * while nothing has changed is skipped.
	 *
	 * The thresholds and the band between them are in rendering/wide_mode.h. */
	static bool wide_asked = false;
	static bool wide_refused = false;

	if ( !VideoOpts.g_wide_800 || !supported || slider >= WIDE_EXIT_SLIDER )
		wide_refused = false;

	wide_asked = wide_mode_next( wide_asked, VideoOpts.g_wide_800 && !wide_refused,
	                             supported, slider );

	/* c3d_set_top_mode returns the wide state actually in force, and it can
	 * disagree with the request in both directions: a wide switch that could not
	 * get its target back falls back to the 400x240 pair, and a switch back that
	 * could not get the PAIR back leaves wide mode up rather than leave the panel
	 * with no target at all. The latch has to follow the panel, not the wish, or
	 * the next frame asks for something the hardware already refused. An AA request
	 * that did not fit does not show up here at all — same mode, smaller targets,
	 * still the wide state asked for. */
	const bool wide = c3d_set_top_mode(wide_asked, VideoOpts.g_antialias);

	if ( wide_asked && !wide ) {
		wide_asked = false;
		wide_refused = true;
	} else {
		wide_asked = wide;
	}

	render_info.stereo_classic = force_classic ? true : VideoOpts.g_stereo_classic;

	if (wide) {
		/* c3d_set_top_mode already put the panel in wide mode, which is stereo
		 * off by definition. One eye pass, no memo, no eye transfer. */
		render_info.stereo_enabled = false;
		return;
	}

	if (wide_mode_stereo(wide, slider, VideoOpts.g_stereo_depth)) {
		gfxSet3D(true);
		render_info.stereo_enabled = true;
		render_info.stereo_mode = STEREO_MODE_3DS;
		render_info.stereo_eye_sep = stereo_style_eye_sep( slider, VideoOpts.g_stereo_depth,
		                                                   render_info.stereo_classic );
	} else {
		gfxSet3D(false);
		render_info.stereo_enabled = false;
		/* stereo_eye_sep deliberately keeps its previous value while the picture
		 * is mono: world/visi.cpp divides by it on the mono sub-camera path, so
		 * a zero here would be a division by zero for a caller that does not hold
		 * that guard. */
	}
}

/* ---- frame present ---- */


void platform_render_present(render_info_t *info)
{
	(void)info;
	c3d_present();
}

/* ---- shutdown ---- */

void platform_shutdown(void)
{
	/* Tear IRRST down before graphics (mirrors the init pairing). */
	irrstExit();

	if (_video_initialized)
	{
		c3d_context_exit();
		gfxExit();
		_video_initialized = false;
	}
	if (_cfgu_initialized)
	{
		cfguExit();
		_cfgu_initialized = false;
	}
	romfsExit();
}

#endif /* __3DS__ */
