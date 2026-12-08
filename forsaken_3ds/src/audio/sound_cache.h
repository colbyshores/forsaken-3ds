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
 *    load asks for.
 *  - When none is that large, a run of buffers that lie next to each other
 *    in memory and together reach the load's size goes, so their blocks
 *    join into one hole that fits: of all such runs, the one whose most
 *    recently used member was used longest ago. Freeing scattered buffers
 *    in plain LRU order leaves holes that do not join; in emulator traces
 *    on the 22 MB tier it emptied five buffers (315 KB) for one 100 KB load
 *    on powerdown and 15 (907 KB) for one 300 KB load on fishy.
 *  - Only when no run reaches the size does the one used longest ago go,
 *    and the loader tries again.
 *  - Nothing goes when the load cannot fit even with every freeable buffer
 *    gone (free memory plus freeable_bytes is short of it).
 */

#include <stdint.h>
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
	uintptr_t addr;			/* where the PCM block starts, when resident */
	u_int32_t block;		/* the allocator's size of that block */
	bool resident;			/* PCM is in memory */
};

/* The most buffers SoundCache::victims frees for one load, and the most it
 * looks at when searching for a run of neighbours (a level loads far fewer,
 * 49 on fishy; the search ignores any excess). */
constexpr int SOUND_CACHE_RUN_MAX = 32;
constexpr int SOUND_CACHE_SCAN_MAX = 256;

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

	/* n bytes of PCM now held in the block at addr, block bytes long as
	 * the allocator counts it (linearGetSize). */
	void loaded(SoundCacheEntry *e, u_int32_t n, uintptr_t addr, u_int32_t block)
	{
		e->resident = true;
		e->bytes = n;
		e->addr = addr;
		e->block = block;
		held += n;
	}

	void unloaded(SoundCacheEntry *e)
	{
		held -= e->bytes;
		e->bytes = 0;
		e->addr = 0;
		e->block = 0;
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
		SoundCacheEntry *big = lru(dsp_frame, need);
		return big ? big : lru(dsp_frame, 0);
	}

	/* The buffers to free to make room for need bytes, written to out
	 * (SOUND_CACHE_RUN_MAX entries); returns how many, 0 if none may be
	 * freed. One buffer of at least need bytes if there is one; else the
	 * run of neighbouring buffers that reaches need (see the rules above);
	 * else the least recently used buffer alone. */
	int victims(u_int32_t dsp_frame, u_int32_t need, SoundCacheEntry **out) const
	{
		SoundCacheEntry *e = lru(dsp_frame, need);
		if (e) {
			out[0] = e;
			return 1;
		}
		int n = run(dsp_frame, need, out);
		if (n)
			return n;
		e = lru(dsp_frame, 0);
		if (!e)
			return 0;
		out[0] = e;
		return 1;
	}

	u_int32_t bytes_held() const { return held; }

	/* The block bytes victims could free now (every freeable entry). A
	 * load larger than this plus the free memory cannot fit however many
	 * buffers go, so the loader keeps them all and fails at once. */
	u_int32_t freeable_bytes(u_int32_t dsp_frame) const
	{
		u_int32_t sum = 0;
		for (SoundCacheEntry *e = head; e; e = e->next)
			if (freeable(e, dsp_frame))
				sum += e->block;
		return sum;
	}

	private:
	/* May e's PCM be freed now? */
	bool freeable(const SoundCacheEntry *e, u_int32_t dsp_frame) const
	{
		return e->resident && !e->sources &&
			dsp_frame - e->idle_since >= DSP_SETTLE_FRAMES;
	}

	/* The least recently used freeable entry holding at least need bytes. */
	SoundCacheEntry *lru(u_int32_t dsp_frame, u_int32_t need) const
	{
		SoundCacheEntry *best = nullptr;
		u_int32_t best_age = 0;
		for (SoundCacheEntry *e = head; e; e = e->next) {
			if (!freeable(e, dsp_frame) || e->bytes < need)
				continue;
			u_int32_t age = clock - e->last_use;
			if (!best || age > best_age) {
				best = e;
				best_age = age;
			}
		}
		return best;
	}

	/* The run of freeable entries whose blocks follow each other in memory
	 * and together reach need bytes whose most recently used member was
	 * used longest ago (fewest members on a tie); written to out, count
	 * returned, 0 if there is none. Runs only on a load that does not fit,
	 * over the few hundred buffers a level loads at most. */
	int run(u_int32_t dsp_frame, u_int32_t need, SoundCacheEntry **out) const
	{
		SoundCacheEntry *c[SOUND_CACHE_SCAN_MAX];
		int n = 0;
		for (SoundCacheEntry *e = head; e && n < SOUND_CACHE_SCAN_MAX; e = e->next)
			if (freeable(e, dsp_frame))
				c[n++] = e;
		/* by address (insertion sort: n is small and this path is rare) */
		for (int i = 1; i < n; i++) {
			SoundCacheEntry *t = c[i];
			int j = i;
			for (; j > 0 && c[j - 1]->addr > t->addr; j--)
				c[j] = c[j - 1];
			c[j] = t;
		}
		int best_i = -1, best_len = 0;
		u_int32_t best_age = 0;
		for (int i = 0; i < n; i++) {
			u_int32_t sum = 0, age = 0xffffffffu;
			for (int j = i; j < n && j - i < SOUND_CACHE_RUN_MAX; j++) {
				if (j > i && c[j - 1]->addr + c[j - 1]->block != c[j]->addr)
					break;
				sum += c[j]->block;
				u_int32_t a = clock - c[j]->last_use;
				if (a < age)
					age = a;
				if (sum >= need) {
					int len = j - i + 1;
					if (best_i < 0 || age > best_age || (age == best_age && len < best_len)) {
						best_i = i;
						best_len = len;
						best_age = age;
					}
					break;
				}
			}
		}
		for (int k = 0; k < best_len; k++)
			out[k] = c[best_i + k];
		return best_len;
	}

	private:
	SoundCacheEntry *head = nullptr;
	u_int32_t clock = 0;
	u_int32_t held = 0;
};
