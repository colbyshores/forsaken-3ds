#pragma once

/* sound_cache.h -- which loaded sound effects may give their memory back
 *
 * The DSP reads a sound's PCM straight from linear memory, the pool that
 * also holds every texture and vertex buffer. On the Old 3DS tier (22 MB
 * linear) a level leaves 2-4 MB of it free, and a long level plays more
 * distinct sounds than that holds. sound_3ds.cpp therefore keeps each
 * buffer's PCM only while there is room: when a load does not fit, it frees
 * the PCM of the least recently used buffer that nothing is playing and
 * tries again, and reads a freed buffer's PCM back from romfs the next time
 * it is played. The buffer itself (the handle sfx.cpp keeps) stays valid.
 *
 * This header is the bookkeeping only (no memory, files or DSP calls), so it
 * is host-testable (tests/test_sound_cache.cpp). Each buffer embeds one
 * SoundCacheEntry; SoundCache links them and answers which one to free.
 *
 * Rules:
 *  - A buffer with a live source (sources > 0) is never chosen: a source is
 *    alive from sound_source until sound_release_source, so a playing or
 *    queued sound keeps its PCM.
 *  - After the last source lets go, the PCM is kept for DSP_SETTLE_FRAMES
 *    more DSP frames: stopping a channel reaches the DSP only with a later
 *    parameter update, and until then it may still read the samples.
 *  - Of the rest, the one used longest ago (use = a source taken or
 *    released) among those at least as large as the load goes first: its
 *    memory alone makes room, as the freed block is at least the size the
 *    load asks for. Only when none is that large does the one used longest
 *    ago go, and the loader tries again; freed neighbours join, but the
 *    holes of scattered small buffers often do not, and freeing them in
 *    plain LRU order emptied five buffers (315 KB) to fit one 100 KB load
 *    in an emulator trace of powerdown on the 22 MB tier.
 */

#include <sys/types.h>

/* DSP audio frames (160 samples, about 4.9 ms each, counted by
 * ndspGetFrameCount: frames the ndsp thread has handed to the DSP) between
 * the last source letting go of a buffer and its PCM being freed.
 * ndspChnWaveBufClear only marks the channel; the ndsp thread writes the
 * stop into the next frame it hands over, and the DSP may still be playing
 * the frame handed over before that one. Three frames is the first count
 * past both. The counter restarts at 0 after sleep, which makes older
 * stamps look settled; the DSP was restarted then, so they are. */
constexpr u_int32_t DSP_SETTLE_FRAMES = 3;

struct SoundCacheEntry {
	SoundCacheEntry *prev;
	SoundCacheEntry *next;
	void *owner;			/* the sound_buffer_t holding this entry */
	u_int32_t bytes;		/* PCM bytes held, 0 when not resident */
	u_int32_t sources;		/* live sources reading this buffer */
	u_int32_t last_use;		/* SoundCache use stamp; larger is more recent */
	u_int32_t idle_since;	/* DSP frame count when sources last fell to 0 */
	bool resident;			/* PCM is in memory */
};

/* The set of loaded sound buffers (one instance, in sound_3ds.cpp): every
 * live entry in a list, the use clock, and the PCM bytes held. Used by
 * sound_load, sound_source, sound_release_source and sound_release_buffer. */
class SoundCache {
	public:
	/* A new buffer (no PCM yet, no sources). */
	void add(SoundCacheEntry *e, void *owner)
	{
		e->owner = owner;
		e->bytes = 0;
		e->sources = 0;
		e->last_use = ++clock;
		e->idle_since = 0;
		e->resident = false;
		e->prev = nullptr;
		e->next = head;
		if (head)
			head->prev = e;
		head = e;
	}

	/* The buffer is being destroyed (its PCM already unloaded). */
	void remove(SoundCacheEntry *e)
	{
		if (e->prev)
			e->prev->next = e->next;
		else
			head = e->next;
		if (e->next)
			e->next->prev = e->prev;
		e->prev = e->next = nullptr;
	}

	void loaded(SoundCacheEntry *e, u_int32_t n)
	{
		e->resident = true;
		e->bytes = n;
		held += n;
	}

	void unloaded(SoundCacheEntry *e)
	{
		held -= e->bytes;
		e->bytes = 0;
		e->resident = false;
	}

	void acquire(SoundCacheEntry *e)
	{
		e->sources++;
		e->last_use = ++clock;
	}

	/* dsp_frame: the DSP frame count now (ndspGetFrameCount). */
	void release(SoundCacheEntry *e, u_int32_t dsp_frame)
	{
		if (e->sources)
			e->sources--;
		e->last_use = ++clock;
		if (!e->sources)
			e->idle_since = dsp_frame;
	}

	/* The resident buffer to free first to make room for need bytes, or
	 * nullptr if none may be freed (a live source, or released fewer than
	 * DSP_SETTLE_FRAMES ago): the least recently used of those holding at
	 * least need bytes, else the least recently used. Unsigned differences
	 * keep both counters correct across wrap-around. */
	SoundCacheEntry *victim(u_int32_t dsp_frame, u_int32_t need) const
	{
		SoundCacheEntry *best = nullptr, *best_big = nullptr;
		u_int32_t best_age = 0, best_big_age = 0;
		for (SoundCacheEntry *e = head; e; e = e->next) {
			if (!e->resident || e->sources)
				continue;
			if (dsp_frame - e->idle_since < DSP_SETTLE_FRAMES)
				continue;
			u_int32_t age = clock - e->last_use;
			if (!best || age > best_age) {
				best = e;
				best_age = age;
			}
			if (e->bytes >= need && (!best_big || age > best_big_age)) {
				best_big = e;
				best_big_age = age;
			}
		}
		return best_big ? best_big : best;
	}

	u_int32_t bytes_held() const { return held; }

	private:
	SoundCacheEntry *head = nullptr;
	u_int32_t clock = 0;
	u_int32_t held = 0;
};
