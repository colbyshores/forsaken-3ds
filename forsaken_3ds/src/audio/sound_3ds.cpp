/* sound_3ds.cpp -- sound.h for the 3DS, on libctru's DSP service (ndsp)
 *
 * sound_load parses the RIFF WAV itself (PCM, 8 or 16 bit, mono or stereo)
 * and reads the PCM into linear memory, which the DSP reads directly; 8-bit
 * data is flipped to the signed form ndsp expects. The PCM is held only
 * while linear memory has room (sound_cache.h): a load that does not fit
 * frees the PCM of the least recently used buffer nothing is playing, and a
 * buffer whose PCM was freed reads it back from romfs when next played.
 * sound_source claims an ndsp channel from a
 * pool of MAX_SFX_VOICES (channels 0-7) for the life of the source. When all
 * are taken, the channel claimed longest ago is reset and handed over: the
 * evicted source goes silent and is left with no channel (-1). Channel 23
 * belongs to music_3ds.cpp. Volume (millibels) and pan become the channel's
 * left/right mix. The listener calls are no-ops; sfx.cpp pans in software.
 *
 * sound_init first copies romfs:/dspfirm.cdc to sdmc:/3ds/dspfirm.cdc if the
 * SD copy is missing, because ndspInit loads the DSP firmware from there.
 * Only development .3dsx builds carry the romfs copy (see sound_3ds.h for the
 * boot-time warning when neither exists); without the firmware sound_init
 * fails and the game runs silent.
 */

#ifdef __3DS__

#include <3ds.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <sys/stat.h>     /* mkdir() for dspfirm.cdc bootstrap */

#include "game/main.h"
#include "audio/sound_3ds.h"
#include "audio/sound_cache.h"
#include "util/util.h"
#include "audio/sound.h"
#include "data/file.h"

/* ---- configuration ---- */

constexpr int MAX_CHANNELS = 24;
/* DSP frames (about 4.9 ms each) a buffer whose PCM found no room waits
 * before sound_source tries to read it back again: 0.53 s, the 32 frames
 * at 60 fps process_looping in sfx.cpp waits between failed starts. */
constexpr u_int32_t SOUND_RETRY_FRAMES = 109;
constexpr int MAX_PATH_LEN = 500;

/* The volume floor is AudioOpts.sound_minimum_volume (sfx.cpp). */



/* ---- internal structs ---- */

struct sound_buffer_t {
	void  *data;          /* linear-allocated PCM, nullptr while not resident */
	u_int32_t size;       /* data size in bytes */
	u_int32_t data_offset; /* where the PCM starts in the file */
	u_int32_t sample_rate;
	u_int16_t channels;   /* 1=mono, 2=stereo */
	u_int16_t bits;       /* 8 or 16 */
	bool released;        /* sound_release_buffer ran; freed with its last source */
	bool retry_wait;      /* the last read-back found no room ... */
	u_int32_t retry_frame; /* ... at this DSP frame count */
	SoundCacheEntry cache;
	char path[MAX_PATH_LEN];
};

struct sound_source_t {
	int channel;            /* ndsp channel index, -1 if none */
	sound_buffer_t *buffer;
	ndspWaveBuf wavebuf;
	bool playing;
	bool looping;
	float volume;
	float pan;
	char path[MAX_PATH_LEN];
};

namespace {

/* The ndsp service and the SFX channel pool (one instance, g_sound).
 *
 * The DSP firmware mixes channels in software and starts skipping audio
 * when too many channels are active simultaneously (which killed both SFX
 * and music under heavy combat). Capping total concurrent SFX voices keeps
 * the DSP under its mixing budget. Music owns channel 23 directly via
 * music_3ds.cpp; SFX stay in 0-(MAX_SFX_VOICES-1).
 *
 * When all SFX slots are full, alloc_channel evicts the OLDEST-allocated
 * channel (round-robin replacement) so a new gunshot doesn't get silently
 * dropped. */
constexpr int MAX_SFX_VOICES = 8;

class SoundSystem {
	public:
	bool init();
	void destroy();

	int  alloc_channel(sound_source_t **evicted);
	void free_channel(int ch);
	/* Record the source holding a channel alloc_channel returned. */
	void set_owner(int ch, sound_source_t *src) { channel_owner[ch] = src; }

	private:
	bool       ndsp_initialized = false;
	bool       channel_used[MAX_CHANNELS] = {};
	u_int64_t  channel_alloc_time[MAX_CHANNELS] = {};
	u_int64_t  alloc_seq = 0;
	/* The source holding each SFX channel, so an evicted source can be told
	   it no longer has one (otherwise its volume/pan/release calls would act
	   on the sound that took the channel over). */
	sound_source_t *channel_owner[MAX_SFX_VOICES] = {};
};

/* A free SFX channel, or the oldest one taken over. *evicted is set to the
 * source that lost its channel (nullptr if none did): the caller lets go of
 * that source's buffer, since a source without a channel never plays it
 * again (sound_play returns at once). */
int SoundSystem::alloc_channel(sound_source_t **evicted)
{
	int i, oldest_idx = 0;
	u_int64_t oldest = (u_int64_t)-1;

	*evicted = nullptr;
	for (i = 0; i < MAX_SFX_VOICES; i++)
	{
		if (!channel_used[i])
		{
			channel_used[i] = true;
			channel_alloc_time[i] = ++alloc_seq;
			return i;
		}
		if (channel_alloc_time[i] < oldest)
		{
			oldest = channel_alloc_time[i];
			oldest_idx = i;
		}
	}

	/* All slots full — evict the oldest. Its source keeps no channel. */
	ndspChnReset(oldest_idx);
	if (channel_owner[oldest_idx])
	{
		channel_owner[oldest_idx]->channel = -1;
		*evicted = channel_owner[oldest_idx];
	}
	channel_owner[oldest_idx] = nullptr;
	channel_alloc_time[oldest_idx] = ++alloc_seq;
	return oldest_idx;
}

void SoundSystem::free_channel(int ch)
{
	if (ch >= 0 && ch < MAX_SFX_VOICES)
	{
		channel_used[ch] = false;
		channel_owner[ch] = nullptr;
	}
}

/* ---- init / destroy ---- */

/* ndspInit requires the DSP firmware blob at sdmc:/3ds/dspfirm.cdc.
 * Development .3dsx builds bundle a copy in romfs (the CIA and the release
 * .3dsx do not); copy it to the SD if the SD copy is missing or
 * zero-length, so emulator and dev runs need no separate dump step. */
void ensure_dspfirm_on_sd(void)
{
	const char *sd_path  = "sdmc:/3ds/dspfirm.cdc";
	const char *src_path = "romfs:/dspfirm.cdc";
	FILE *test = fopen(sd_path, "rb");
	if (test) {
		fseek(test, 0, SEEK_END);
		long sz = ftell(test);
		fclose(test);
		if (sz > 0) return;        /* already there */
	}
	FILE *src = fopen(src_path, "rb");
	if (!src) return;              /* no bundled copy — user is on their own */

	mkdir("sdmc:/3ds", 0777);      /* harmless if it already exists */

	FILE *dst = fopen(sd_path, "wb");
	if (!dst) { fclose(src); return; }
	char buf[4096];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), src)) > 0)
		fwrite(buf, 1, n, dst);
	fclose(dst);
	fclose(src);
	DebugPrintf("sound_init: extracted dspfirm.cdc to %s\n", sd_path);
}

bool SoundSystem::init()
{
	if (ndsp_initialized)
		return true;

	ensure_dspfirm_on_sd();

	Result rc = ndspInit();
	if (R_FAILED(rc))
	{
		DebugPrintf("sound_init: ndspInit failed (0x%08lx)\n", rc);
		return false;
	}

	ndspSetOutputMode(NDSP_OUTPUT_STEREO);
	memset(channel_used, 0, sizeof(channel_used));

	ndsp_initialized = true;
	DebugPrintf("sound_init: ndsp initialized\n");
	return true;
}

void SoundSystem::destroy()
{
	if (!ndsp_initialized)
		return;

	ndspExit();
	ndsp_initialized = false;
	DebugPrintf("sound_destroy: ndsp shut down\n");
}

SoundSystem g_sound;

/* The loaded sound buffers and the PCM bytes they hold (sound_cache.h). */
SoundCache g_sound_cache;

} // namespace

/* Returns true if we expect ndspInit() to succeed later — either the
 * firmware blob is on the virtual SD already, or we have a copy in romfs
 * that ensure_dspfirm_on_sd() will install on first launch. Called at
 * startup (before c3d_context_init) so we can show a user-friendly warning if
 * the firmware is missing on a CIA install. */
bool sound_check_dsp_firmware_available(void)
{
	FILE *f = fopen("sdmc:/3ds/dspfirm.cdc", "rb");
	if (f)
	{
		fseek(f, 0, SEEK_END);
		long sz = ftell(f);
		fclose(f);
		if (sz > 0) return true;
	}
	f = fopen("romfs:/dspfirm.cdc", "rb");
	if (f)
	{
		fseek(f, 0, SEEK_END);
		long sz = ftell(f);
		fclose(f);
		if (sz > 0) return true;       /* dev .3dsx build, will be auto-copied */
	}
	return false;
}

/* Top-screen console warning shown when neither firmware copy exists (a
 * CIA or release .3dsx on a console that never ran dsp1). Runs before
 * c3d_context_init so we can cleanly hand over the top screen to citro3d
 * once the user dismisses it.
 *
 * Requires gfxInit() to have run already. */
void sound_show_missing_firmware_warning(void)
{
	consoleInit(GFX_TOP, nullptr);

	printf("\x1b[2J");                 /* clear */
	printf("\n  FORSAKEN 3DS: AUDIO DISABLED\n");
	printf("  ----------------------------\n\n");
	printf("  The 3DS DSP firmware is missing.\n\n");
	printf("  Installing custom firmware on a 3DS\n");
	printf("  does not automatically dump it -- there\n");
	printf("  is a separate one-time tool for that.\n\n");
	printf("  To enable audio:\n\n");
	printf("    1. Download dsp1.3dsx from\n");
	printf("         github.com/zoogie/DSP1\n");
	printf("    2. Run it from the Homebrew Launcher\n");
	printf("    3. Relaunch Forsaken\n\n");
	printf("  Press A to continue without audio.\n");

	/* Block until A is pressed. */
	while (aptMainLoop())
	{
		hidScanInput();
		u32 down = hidKeysDown();
		if (down & KEY_A) break;
		if (down & (KEY_START | KEY_SELECT)) break;
		gspWaitForVBlank();
	}

	/* Clear the console so when citro3d takes over the top screen
	 * there's no leftover text bleeding through the first frame. */
	printf("\x1b[2J");
	gfxFlushBuffers();
	gfxSwapBuffers();
	gspWaitForVBlank();

	/* consoleInit disables double buffering on the target screen so text
	 * writes don't flicker. citro3d assumes double-buffered output and
	 * will race the display if we leave it single-buffered, producing
	 * striped corruption on every frame. Restore the default format and
	 * re-enable double buffering before handing the screen back. */
	gfxSetScreenFormat(GFX_TOP, GSP_BGR8_OES);
	gfxSetDoubleBuffering(GFX_TOP, true);
	gfxFlushBuffers();
	gfxSwapBuffers();
	gspWaitForVBlank();
	gfxSwapBuffers();
	gspWaitForVBlank();
}

bool sound_init(void) { return g_sound.init(); }
void sound_destroy(void) { g_sound.destroy(); }

/* ---- 3D listener (no-ops: ndsp has no 3D positioning) ---- */

bool sound_listener_position(float x, float y, float z)
{
	(void)x; (void)y; (void)z;
	return true;
}

bool sound_listener_velocity(float x, float y, float z)
{
	(void)x; (void)y; (void)z;
	return true;
}

bool sound_listener_orientation(
	float fx, float fy, float fz,
	float ux, float uy, float uz)
{
	(void)fx; (void)fy; (void)fz;
	(void)ux; (void)uy; (void)uz;
	return true;
}

/* ---- simple WAV loader (replaces SDL_LoadWAV) ---- */

/* minimal WAV header parsing */
struct wav_header_t {
	char     riff[4];
	u_int32_t file_size;
	char     wave[4];
};

struct wav_chunk_t {
	char     id[4];
	u_int32_t size;
};

struct wav_fmt_t {
	u_int16_t format;
	u_int16_t channels;
	u_int32_t sample_rate;
	u_int32_t byte_rate;
	u_int16_t block_align;
	u_int16_t bits_per_sample;
};

/* Linear memory for n bytes of PCM. When it does not fit, free the PCM of
 * the buffers sound_cache.h picks (nothing playing them, settled: one of at
 * least n bytes, else a run of neighbours that together reach n, else the
 * least recently used one) and try again, until it fits or no buffer may be
 * freed. Freeing happens only here, so a level that fits keeps every sound
 * it has loaded, as before. */
static void *alloc_pcm(u_int32_t n)
{
	SoundCacheEntry *v[SOUND_CACHE_RUN_MAX];
	for (;;)
	{
		void *p = linearAlloc(n);
		if (p)
			return p;
		/* Cannot fit even with every freeable buffer gone: keep them all
		 * rather than empty the cache for a load that fails anyway. */
		if (linearSpaceFree() + g_sound_cache.freeable_bytes(ndspGetFrameCount()) < n)
			return nullptr;
		int k = g_sound_cache.victims(ndspGetFrameCount(), n, v);
		if (!k)
			return nullptr;
		for (int i = 0; i < k; i++)
		{
			sound_buffer_t *b = (sound_buffer_t *)v[i]->owner;
			linearFree(b->data);
			b->data = nullptr;
			g_sound_cache.unloaded(v[i]);
		}
	}
}

/* Read buffer's PCM into linear memory, from f (open on the file, at any
 * position) or, when f is nullptr, from buffer->path. Returns false when
 * linear memory has no room even after alloc_pcm freed what it may (the
 * buffer stays valid, without PCM) or when the file cannot be read
 * (*read_error set: the buffer is unusable). */
static bool page_in(sound_buffer_t *buffer, FILE *f, bool *read_error)
{
	FILE *own = nullptr;
	void *data;
	bool ok;

	*read_error = false;
	data = alloc_pcm(buffer->size);
	if (!data)
	{
		buffer->retry_wait = true;
		buffer->retry_frame = ndspGetFrameCount();
		DebugPrintf("sound: no linear memory for %u bytes of %s\n",
			buffer->size, buffer->path);
		return false;
	}

	if (!f)
		f = own = fopen(buffer->path, "rb");
	ok = f && fseek(f, buffer->data_offset, SEEK_SET) == 0 &&
		fread(data, 1, buffer->size, f) == buffer->size;
	if (own)
		fclose(own);
	if (!ok)
	{
		DebugPrintf("sound: cannot read the PCM of %s\n", buffer->path);
		linearFree(data);
		*read_error = true;
		return false;
	}

	/* WAV 8-bit PCM is UNSIGNED (silence = 128), but ndsp's
	 * NDSP_FORMAT_*_PCM8 decodes SIGNED 8-bit (silence = 0). Feeding the
	 * unsigned bytes straight to the DSP puts a half-scale DC offset on
	 * every sample and splits the waveform around the silence level, which
	 * reads as loud garble. This bites ~70% of Forsaken's sound set — every
	 * biker taunt and the bike-computer / pickup announcer voice (e.g.
	 * BRE = Brenda) are 8-bit, which is exactly what sounded broken.
	 * Convert unsigned -> signed in place by flipping the sign bit
	 * (0..255 -> -128..127, silence 128 -> 0); correct for interleaved
	 * stereo too since each byte is one sample. 16-bit WAV is already
	 * signed and matches PCM16, so it is left untouched. */
	if (buffer->bits == 8)
	{
		u_int8_t *p = (u_int8_t *)data;
		u_int32_t k;
		for (k = 0; k < buffer->size; k++)
			p[k] ^= 0x80u;
	}

	/* flush CPU cache so DSP sees correct data */
	DSP_FlushDataCache(data, buffer->size);
	buffer->retry_wait = false;
	buffer->data = data;
	g_sound_cache.loaded(&buffer->cache, buffer->size, (uintptr_t)data,
		(u_int32_t)linearGetSize(data));
	return true;
}

sound_buffer_t *sound_load(char *path)
{
	FILE *f;
	wav_header_t header;
	wav_chunk_t chunk;
	wav_fmt_t fmt;
	sound_buffer_t *buffer;
	char *file_path = convert_path(path);
	bool found_fmt = false, found_data = false, read_error;

	f = fopen(file_path, "rb");
	if (!f)
	{
		DebugPrintf("sound_load: cannot open %s\n", file_path);
		return nullptr;
	}

	/* read RIFF header */
	if (fread(&header, sizeof(header), 1, f) != 1 ||
		memcmp(header.riff, "RIFF", 4) != 0 ||
		memcmp(header.wave, "WAVE", 4) != 0)
	{
		DebugPrintf("sound_load: not a valid WAV file: %s\n", file_path);
		fclose(f);
		return nullptr;
	}

	buffer = (sound_buffer_t *)malloc(sizeof(sound_buffer_t));
	if (!buffer) { fclose(f); return nullptr; }
	memset(buffer, 0, sizeof(sound_buffer_t));
	copy_string(buffer->path, sizeof(buffer->path), file_path);

	/* scan chunks: the format, and where the PCM is */
	while (fread(&chunk, sizeof(chunk), 1, f) == 1)
	{
		if (memcmp(chunk.id, "fmt ", 4) == 0)
		{
			if (fread(&fmt, sizeof(fmt), 1, f) != 1)
				break;
			/* skip any extra fmt bytes */
			if (chunk.size > sizeof(fmt))
				fseek(f, chunk.size - sizeof(fmt), SEEK_CUR);
			buffer->sample_rate = fmt.sample_rate;
			buffer->channels    = fmt.channels;
			buffer->bits        = fmt.bits_per_sample;
			found_fmt = true;
		}
		else if (memcmp(chunk.id, "data", 4) == 0)
		{
			buffer->size = chunk.size;
			buffer->data_offset = (u_int32_t)ftell(f);
			found_data = true;
			fseek(f, chunk.size, SEEK_CUR);
		}
		else
		{
			/* skip unknown chunk */
			fseek(f, chunk.size, SEEK_CUR);
		}

		/* align to 2-byte boundary */
		if (chunk.size & 1)
			fseek(f, 1, SEEK_CUR);
	}

	if (!found_fmt || !found_data || !buffer->size)
	{
		DebugPrintf("sound_load: incomplete WAV: %s\n", file_path);
		fclose(f);
		free(buffer);
		return nullptr;
	}

	/* Read the PCM now, while the file is open. If linear memory has no
	 * room the buffer is returned without it: sound_source tries again on
	 * every play, so a sound is not lost for the rest of the level because
	 * memory was short once (sfx.cpp gives up on a sound whose load fails). */
	g_sound_cache.add(&buffer->cache, buffer);
	if (!page_in(buffer, f, &read_error) && read_error)
	{
		fclose(f);
		g_sound_cache.remove(&buffer->cache);
		free(buffer);
		return nullptr;
	}
	fclose(f);

	DebugPrintf("sound_load: loaded %s (%u Hz, %d ch, %d bit, %u bytes)\n",
		file_path, buffer->sample_rate, buffer->channels,
		buffer->bits, buffer->size);

	return buffer;
}

/* ---- source management ---- */

static void drop_buffer(sound_source_t *src);

sound_source_t *sound_source(sound_buffer_t *buffer)
{
	sound_source_t *src, *evicted;
	int ch;

	if (!buffer)
	{
		DebugPrintf("sound_source: null buffer\n");
		return nullptr;
	}

	/* The PCM was freed to make room for other sounds: read it back. A
	 * buffer that found no room tries again only after SOUND_RETRY_FRAMES,
	 * so a sound played every frame does not search the cache every frame
	 * (process_looping in sfx.cpp backs off its own retries the same way). */
	if (!buffer->data)
	{
		bool read_error;
		if (buffer->retry_wait &&
			ndspGetFrameCount() - buffer->retry_frame < SOUND_RETRY_FRAMES)
			return nullptr;
		if (!page_in(buffer, nullptr, &read_error))
			return nullptr;
	}

	/* Pinned from here: nothing below may free this buffer's PCM. */
	g_sound_cache.acquire(&buffer->cache);

	ch = g_sound.alloc_channel(&evicted);
	if (evicted)
		drop_buffer(evicted);
	if (ch < 0)
	{
		DebugPrintf("sound_source: no free channels\n");
		g_sound_cache.release(&buffer->cache, ndspGetFrameCount());
		return nullptr;
	}

	src = (sound_source_t *)malloc(sizeof(sound_source_t));
	if (!src)
	{
		g_sound.free_channel(ch);
		g_sound_cache.release(&buffer->cache, ndspGetFrameCount());
		return nullptr;
	}
	memset(src, 0, sizeof(sound_source_t));

	src->channel = ch;
	g_sound.set_owner(ch, src);
	src->buffer  = buffer;
	src->playing = false;
	src->looping = false;
	src->volume  = 1.0f;
	src->pan     = 0.0f;
	copy_string( src->path, MAX_PATH_LEN, buffer->path );

	/* configure ndsp channel */
	ndspChnReset(ch);
	ndspChnSetInterp(ch, NDSP_INTERP_LINEAR);
	ndspChnSetRate(ch, (float)buffer->sample_rate);

	if (buffer->bits == 8)
		ndspChnSetFormat(ch, buffer->channels == 2 ? NDSP_FORMAT_STEREO_PCM8 : NDSP_FORMAT_MONO_PCM8);
	else
		ndspChnSetFormat(ch, buffer->channels == 2 ? NDSP_FORMAT_STEREO_PCM16 : NDSP_FORMAT_MONO_PCM16);

	/* default volume mix: equal L/R */
	float mix[12] = {0};
	mix[0] = 1.0f; /* left */
	mix[1] = 1.0f; /* right */
	ndspChnSetMix(ch, mix);

	return src;
}

static void setup_wavebuf(sound_source_t *src)
{
	memset(&src->wavebuf, 0, sizeof(ndspWaveBuf));
	src->wavebuf.data_vaddr = src->buffer->data;
	src->wavebuf.nsamples = src->buffer->size /
		(src->buffer->channels * (src->buffer->bits / 8));
	src->wavebuf.looping = src->looping;
	src->wavebuf.status = NDSP_WBUF_FREE;

	DSP_FlushDataCache(src->buffer->data, src->buffer->size);
}

/* ---- playback ---- */

void sound_play(sound_source_t *src)
{
	if (!src || src->channel < 0) return;
	src->looping = false;
	src->playing = true;
	setup_wavebuf(src);
	ndspChnWaveBufAdd(src->channel, &src->wavebuf);
}

void sound_play_looping(sound_source_t *src)
{
	if (!src || src->channel < 0) return;
	src->looping = true;
	src->playing = true;
	setup_wavebuf(src);
	ndspChnWaveBufAdd(src->channel, &src->wavebuf);
}

bool sound_is_playing(sound_source_t *src)
{
	if (!src || src->channel < 0) return false;
	return ndspChnIsPlaying(src->channel);
}

/* ---- parameters ---- */

void sound_set_pitch(sound_source_t *src, float pitch)
{
	if (!src || src->channel < 0) return;
	float rate = (float)src->buffer->sample_rate * (pitch > 0.0f ? pitch : 1.0f);
	ndspChnSetRate(src->channel, rate);
}

void sound_volume(sound_source_t *src, long millibels)
{
	float mix[12] = {0};
	float gain;

	if (!src || src->channel < 0) return;

	if (millibels > 0) millibels = 0;
	gain = (float)powf(10.0, millibels / 2000.0);
	src->volume = gain;

	/* apply pan: -1 (left) to +1 (right) */
	float left  = gain * (1.0f - src->pan) * 0.5f;
	float right = gain * (1.0f + src->pan) * 0.5f;
	if (left  < 0.0f) left  = 0.0f;
	if (right < 0.0f) right = 0.0f;

	mix[0] = left;
	mix[1] = right;
	ndspChnSetMix(src->channel, mix);
}

void sound_pan(sound_source_t *src, long _pan)
{
	float mix[12] = {0};
	float pan;

	if (!src || src->channel < 0) return;

	pan = (float)_pan / 10000.0f;
	if (pan < -1.0f) pan = -1.0f;
	if (pan >  1.0f) pan =  1.0f;
	src->pan = pan;

	float left  = src->volume * (1.0f - pan) * 0.5f;
	float right = src->volume * (1.0f + pan) * 0.5f;

	mix[0] = left;
	mix[1] = right;
	ndspChnSetMix(src->channel, mix);
}

/* ---- release ---- */

/* Wait until a channel stopped at DSP frame idle_since can no longer be
 * reading its samples (DSP_SETTLE_FRAMES, sound_cache.h), sleeping 3 ms at
 * a time: at most about 15 ms, 21 ms in all. Stops waiting early if the
 * DSP frame count does not move across two sleeps (6 ms, more than one
 * frame): ndsp is not running then, so nothing reads the samples. */
static void settle(u_int32_t idle_since)
{
	u_int32_t last = ndspGetFrameCount();
	int still = 0;
	for (int i = 0; i < 7 && ndspGetFrameCount() - idle_since < DSP_SETTLE_FRAMES; i++)
	{
		svcSleepThread(3000000LL);
		u_int32_t now = ndspGetFrameCount();
		if (now == last && ++still == 2)
			break;
		if (now != last)
			still = 0;
		last = now;
	}
}

/* Free a buffer and its PCM. Its last source may have stopped moments ago
 * (sound_release_source just released it, or level end released every
 * source just before every buffer), so the PCM waits out the settle first;
 * at level end the first buffer waits and the rest have settled by then. */
static void destroy_buffer(sound_buffer_t *buffer)
{
	if (buffer->data)
	{
		settle(buffer->cache.idle_since);
		linearFree(buffer->data);
		g_sound_cache.unloaded(&buffer->cache);
	}
	g_sound_cache.remove(&buffer->cache);
	free(buffer);
}

/* src stops reading its buffer: unpin the buffer (stamped now, so its PCM
 * settles from here; the channel was stopped before this call), and free it
 * if sfx.cpp let go of it earlier. Done once per source: the first call
 * clears src->buffer, either when the source loses its channel to another
 * sound (alloc_channel) or when it is released. */
static void drop_buffer(sound_source_t *src)
{
	sound_buffer_t *buffer = src->buffer;

	if (!buffer)
		return;
	src->buffer = nullptr;
	g_sound_cache.release(&buffer->cache, ndspGetFrameCount());
	if (buffer->released && !buffer->cache.sources)
		destroy_buffer(buffer);
}

void sound_release_source(sound_source_t *src)
{
	if (!src) return;
	if (src->channel >= 0)
	{
		ndspChnWaveBufClear(src->channel);
		g_sound.free_channel(src->channel);
	}
	drop_buffer(src);
	free(src);
}

/* sfx.cpp is done with the buffer (level end, or another biker's or bike
 * computer's speech). A source still playing it keeps it, and the buffer
 * goes with that source's sound_release_source. */
void sound_release_buffer(sound_buffer_t *buffer)
{
	if (!buffer) return;
	buffer->released = true;
	if (!buffer->cache.sources)
		destroy_buffer(buffer);
}

#endif /* __3DS__ */
