/* test_sound_cache.cpp -- host test for forsaken_3ds/src/audio/sound_cache.h
 *
 * The bookkeeping that decides which sound's PCM sound_3ds.cpp frees when
 * linear memory is short: never one with a live source, never one released
 * fewer than DSP_SETTLE_FRAMES DSP frames ago, otherwise the least recently
 * used of those large enough for the load (else the least recently used);
 * and the held-bytes count stays the sum of the resident entries.
 * The last case drives the cache the way sound_3ds.cpp does (free victims
 * until a load fits a byte limit) with random plays and checks those rules
 * on every step.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio/sound_cache.h"

static int failures = 0;

/* sound_cache.h's argument (a stop reaches the DSP with the next frame
 * handed over, while it may still play the one before) is for 3 frames;
 * changing the constant must change this test too. */
static_assert(DSP_SETTLE_FRAMES == 3, "sound_cache.h argues for 3 DSP frames");

#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

struct Buf {
	SoundCacheEntry e;
	int id;
};

/* Load n bytes at an address no other test buffer touches (a gap after
 * each), so no two are neighbours unless a test places them so. */
static uintptr_t next_addr = 0x100000;

static void load(SoundCache &c, Buf &b, u_int32_t n)
{
	c.loaded(&b.e, n, next_addr, n);
	next_addr += n + 0x1000;
}

/* LRU order among idle, settled, resident entries. */
static void test_lru_order()
{
	SoundCache c;
	Buf b[3];
	for (int i = 0; i < 3; i++) {
		b[i].id = i;
		c.add(&b[i].e, &b[i]);
		load(c, b[i], 100);
	}
	/* use 0, then 1, then 2; release them in the same order at frame 10 */
	for (int i = 0; i < 3; i++)
		c.acquire(&b[i].e);
	for (int i = 0; i < 3; i++)
		c.release(&b[i].e, 10);
	CHECK(c.victim(20, 0) == &b[0].e);
	/* play 0 again: 1 is now the oldest */
	c.acquire(&b[0].e);
	c.release(&b[0].e, 11);
	CHECK(c.victim(20, 0) == &b[1].e);
	CHECK(c.victim(20, 0)->owner == &b[1]);
}

/* A buffer with a live source is never chosen, however old. */
static void test_pinned()
{
	SoundCache c;
	Buf a, b;
	c.add(&a.e, &a);
	c.add(&b.e, &b);
	load(c, a, 10);
	load(c, b, 10);
	c.acquire(&a.e);			/* a: oldest use, still playing */
	c.acquire(&b.e);
	c.release(&b.e, 5);
	CHECK(c.victim(100, 0) == &b.e);
	c.acquire(&b.e);			/* both playing */
	CHECK(c.victim(100, 0) == nullptr);
	/* two sources on one buffer: it stays pinned until both let go */
	c.acquire(&a.e);
	c.release(&a.e, 50);
	CHECK(a.e.sources == 1);
	CHECK(c.victim(100, 0) == nullptr);
	c.release(&a.e, 60);
	CHECK(c.victim(100, 0) == &a.e);
	/* a release with no source does not underflow */
	c.release(&a.e, 61);
	CHECK(a.e.sources == 0);
}

/* The DSP may read a stopped channel's samples for two more frames. */
static void test_settle()
{
	SoundCache c;
	Buf a;
	c.add(&a.e, &a);
	load(c, a, 10);
	c.acquire(&a.e);
	c.release(&a.e, 1000);
	CHECK(c.victim(1000, 0) == nullptr);
	CHECK(c.victim(1000 + DSP_SETTLE_FRAMES - 1, 0) == nullptr);
	CHECK(c.victim(1000 + DSP_SETTLE_FRAMES, 0) == &a.e);
	/* the value itself: sound_cache.h argues the DSP can read for two more
	 * frames, so 1002 is too early and 1003 the first safe frame */
	CHECK(c.victim(1001, 0) == nullptr);
	CHECK(c.victim(1002, 0) == nullptr);
	CHECK(c.victim(1003, 0) == &a.e);
	CHECK(c.freeable_bytes(1002) == 0);
	CHECK(c.freeable_bytes(1003) == 10);
	/* the counter restarted at 0 below the stamp (wake from sleep, ndsp
	 * re-initialised): settled at once, also by a later stamp-relative
	 * reading; a compare written as dsp_frame < idle_since + N would keep
	 * it pinned until the counter climbed back past the old stamp */
	c.acquire(&a.e);
	c.release(&a.e, 1000);
	CHECK(c.victim(5, 0) == &a.e);
	CHECK(c.victim(0, 0) == &a.e);
	/* across the u32 wrap of the DSP frame counter */
	c.acquire(&a.e);
	c.release(&a.e, 0xffffffffu);
	CHECK(c.victim(0, 0) == nullptr);
	CHECK(c.victim(DSP_SETTLE_FRAMES - 2, 0) == nullptr);
	CHECK(c.victim(DSP_SETTLE_FRAMES - 1, 0) == &a.e);
	/* a buffer loaded but never played was never read by the DSP; frame 0
	 * is its stamp, so it is eligible once the counter passes the settle */
	Buf n;
	c.add(&n.e, &n);
	load(c, n, 10);
	c.acquire(&a.e);
	CHECK(c.victim(DSP_SETTLE_FRAMES, 0) == &n.e);
}

/* A load of need bytes frees the least recently used buffer holding at
 * least need bytes (its block alone makes room); only when none is that
 * large does the least recently used one go. */
static void test_large_enough()
{
	SoundCache c;
	Buf b[4];
	const u_int32_t size[4] = { 20, 30, 200, 150 };
	for (int i = 0; i < 4; i++) {
		b[i].id = i;
		c.add(&b[i].e, &b[i]);
		load(c, b[i], size[i]);
		c.acquire(&b[i].e);
	}
	for (int i = 0; i < 4; i++)		/* use order 0, 1, 2, 3 */
		c.release(&b[i].e, 10);
	CHECK(c.victim(20, 0) == &b[0].e);		/* plain LRU */
	CHECK(c.victim(20, 25) == &b[1].e);		/* 0 is too small */
	CHECK(c.victim(20, 100) == &b[2].e);	/* LRU of 2 and 3 */
	CHECK(c.victim(20, 150) == &b[2].e);
	CHECK(c.victim(20, 151) == &b[2].e);
	CHECK(c.victim(20, 201) == &b[0].e);	/* none large enough: LRU */
	/* the large one pinned: the other large one, then LRU */
	c.acquire(&b[2].e);
	CHECK(c.victim(20, 100) == &b[3].e);
	CHECK(c.victim(20, 160) == &b[0].e);
	/* a large one still settling does not count */
	c.release(&b[2].e, 19);
	CHECK(c.victim(20, 160) == &b[0].e);
	CHECK(c.victim(22, 160) == &b[2].e);
}

/* When no buffer alone is large enough, victims frees the least recently
 * used run of neighbours that together reach the size, and plain LRU only
 * when no run does. */
static void test_runs()
{
	SoundCache c;
	Buf b[6];
	SoundCacheEntry *out[SOUND_CACHE_RUN_MAX];
	/* blocks: [0 1 2] adjacent at 0x1000, gap, [3 4] adjacent at 0x9000,
	 * gap, 5 alone at 0x20000; each 0x100 bytes */
	const uintptr_t at[6] = { 0x1000, 0x1100, 0x1200, 0x9000, 0x9100, 0x20000 };
	for (int i = 0; i < 6; i++) {
		b[i].id = i;
		c.add(&b[i].e, &b[i]);
		c.loaded(&b[i].e, 0x100, at[i], 0x100);
		c.acquire(&b[i].e);
	}
	/* use order: 5 oldest, then 3, 4, 0, 1, 2 */
	const int order[6] = { 5, 3, 4, 0, 1, 2 };
	for (int i = 0; i < 6; i++)
		c.release(&b[order[i]].e, 10);
	/* one buffer is enough: plain LRU */
	CHECK(c.victims(20, 0x100, out) == 1 && out[0] == &b[5].e);
	/* 0x200: runs {3,4} (newest member 4) and {0,1} / {1,2}; {3,4} is the
	 * oldest run, though 5 is older than any of them */
	CHECK(c.victims(20, 0x200, out) == 2);
	CHECK((out[0] == &b[3].e && out[1] == &b[4].e));
	/* 0x300: only {0,1,2} reaches it */
	CHECK(c.victims(20, 0x300, out) == 3);
	CHECK(out[0] == &b[0].e && out[1] == &b[1].e && out[2] == &b[2].e);
	/* 0x400: no run reaches it: the LRU buffer alone */
	CHECK(c.victims(20, 0x400, out) == 1 && out[0] == &b[5].e);
	/* a pinned member breaks the run: {0,1,2} gone, {3,4} too small */
	c.acquire(&b[1].e);
	CHECK(c.victims(20, 0x300, out) == 1 && out[0] == &b[5].e);
	/* a member still settling breaks it too */
	c.release(&b[1].e, 19);
	CHECK(c.victims(20, 0x300, out) == 1 && out[0] == &b[5].e);
	CHECK(c.victims(22, 0x300, out) == 3);
	/* a buffer without PCM is not part of a run */
	c.unloaded(&b[4].e);
	CHECK(c.victims(22, 0x200, out) == 2 && out[0] != &b[4].e && out[1] != &b[4].e);
	/* freeable_bytes: blocks of the resident, idle, settled ones (4 has no
	 * PCM; 1 was released at 19) */
	CHECK(c.freeable_bytes(22) == 5 * 0x100);
	CHECK(c.freeable_bytes(21) == 4 * 0x100);
	/* nothing freeable */
	for (int i = 0; i < 6; i++)
		c.acquire(&b[i].e);
	CHECK(c.victims(22, 0x100, out) == 0);
	CHECK(c.freeable_bytes(22) == 0);
}

/* Entries without PCM are never chosen; bytes held follow load/unload. */
static void test_accounting()
{
	SoundCache c;
	Buf a, b;
	c.add(&a.e, &a);
	c.add(&b.e, &b);
	CHECK(c.bytes_held() == 0);
	CHECK(c.victim(100, 0) == nullptr);	/* nothing resident */
	load(c, a, 300);
	load(c, b, 500);
	CHECK(c.bytes_held() == 800);
	c.unloaded(&a.e);
	CHECK(c.bytes_held() == 500);
	CHECK(!a.e.resident && a.e.bytes == 0);
	CHECK(c.victim(100, 0) == &b.e);
	c.unloaded(&b.e);
	c.remove(&b.e);
	c.remove(&a.e);
	CHECK(c.bytes_held() == 0);
	CHECK(c.victim(100, 0) == nullptr);
	/* remove from the middle, head and tail of the list */
	Buf x[4];
	for (int i = 0; i < 4; i++) {
		c.add(&x[i].e, &x[i]);
		load(c, x[i], 1);
	}
	c.remove(&x[2].e);
	c.remove(&x[3].e);
	c.remove(&x[0].e);
	CHECK(c.victim(100, 0) == &x[1].e);
	c.remove(&x[1].e);
	CHECK(c.victim(100, 0) == nullptr);
}

/* Random plays against a byte limit, freeing victims the way alloc_pcm
 * does. Checks: a freed entry never has a source or a fresh release and is
 * the least recently used of the entries that may be freed (against an
 * independent use counter), the held bytes equal the resident sum and stay
 * within the limit, and a live entry is always resident. */
static void test_simulation()
{
	const int N = 64;
	const u_int32_t LIMIT = 6000;
	SoundCache c;
	Buf b[N];
	u_int32_t size[N];
	int live[N] = {};
	unsigned long use[N] = {}, use_clock = 0;
	u_int32_t frame = 0;
	int loads = 0, evictions = 0, refused = 0;
	srand(1234);
	for (int i = 0; i < N; i++) {
		size[i] = 50 + (u_int32_t)(rand() % 400);
		b[i].id = i;
		c.add(&b[i].e, &b[i]);
		use[i] = ++use_clock;
	}
	for (int step = 0; step < 200000; step++) {
		frame += (u_int32_t)(rand() % 3);
		int i = rand() % N;
		if (live[i] && rand() % 4) {
			c.release(&b[i].e, frame);
			live[i]--;
			use[i] = ++use_clock;
			continue;
		}
		if (!b[i].e.resident) {
			/* alloc_pcm: free victims until it fits */
			bool fits = false;
			for (;;) {
				if (c.bytes_held() + size[i] <= LIMIT) { fits = true; break; }
				SoundCacheEntry *v = c.victim(frame, size[i]);
				if (!v) break;
				CHECK(v->sources == 0);
				CHECK(frame - v->idle_since >= DSP_SETTLE_FRAMES);
				CHECK(v != &b[i].e);
				/* LRU among the large-enough eligible ones, else among all */
				int vi = ((Buf *)v->owner)->id;
				bool any_big = false;
				for (int k = 0; k < N; k++)
					if (b[k].e.resident && !live[k] && frame - b[k].e.idle_since >= DSP_SETTLE_FRAMES &&
						b[k].e.bytes >= size[i])
						any_big = true;
				CHECK(!any_big || v->bytes >= size[i]);
				for (int k = 0; k < N; k++)
					if (b[k].e.resident && !live[k] && frame - b[k].e.idle_since >= DSP_SETTLE_FRAMES &&
						(!any_big || b[k].e.bytes >= size[i]))
						CHECK(use[k] >= use[vi]);
				c.unloaded(v);
				evictions++;
			}
			if (!fits) {
				/* refused only if nothing may be freed */
				CHECK(c.victim(frame, 0) == nullptr);
				refused++;
				continue;
			}
			c.loaded(&b[i].e, size[i], next_addr, size[i]);
			next_addr += size[i] + 0x1000;
			loads++;
		}
		if (live[i] < 3) {
			c.acquire(&b[i].e);
			live[i]++;
			use[i] = ++use_clock;
		}
		u_int32_t sum = 0;
		for (int k = 0; k < N; k++) {
			if (b[k].e.resident)
				sum += b[k].e.bytes;
			CHECK(b[k].e.sources == (u_int32_t)live[k]);
			if (live[k])
				CHECK(b[k].e.resident);
		}
		CHECK(sum == c.bytes_held());
		CHECK(c.bytes_held() <= LIMIT);
		if (failures > 20)
			break;
	}
	printf("  simulation: %d loads, %d evictions, %d refused\n", loads, evictions, refused);
	CHECK(evictions > 0);
}

/* A first-fit heap like libctru's linear allocator (blocks rounded to
 * 0x80, holes join with free neighbours), for the address-aware path. */
struct Heap {
	static const int MAXB = 256;
	uintptr_t base, size;
	uintptr_t a[MAXB];	/* allocated blocks, sorted by address */
	u_int32_t len[MAXB];
	int n;
	void init(uintptr_t b, uintptr_t s) { base = b; size = s; n = 0; }
	uintptr_t alloc(u_int32_t want, u_int32_t *block)
	{
		u_int32_t L = (want + 0x7f) & ~0x7fu;
		uintptr_t at = base;
		for (int i = 0; i <= n; i++) {
			uintptr_t end = i < n ? a[i] : base + size;
			if (end - at >= L && n < MAXB) {
				for (int j = n; j > i; j--) {
					a[j] = a[j - 1];
					len[j] = len[j - 1];
				}
				a[i] = at;
				len[i] = L;
				n++;
				*block = L;
				return at;
			}
			if (i < n)
				at = a[i] + len[i];
		}
		return 0;
	}
	uintptr_t free_bytes() const
	{
		uintptr_t used = 0;
		for (int i = 0; i < n; i++)
			used += len[i];
		return size - used;
	}
	void release(uintptr_t at)
	{
		for (int i = 0; i < n; i++) {
			if (a[i] != at)
				continue;
			for (int j = i; j < n - 1; j++) {
				a[j] = a[j + 1];
				len[j] = len[j + 1];
			}
			n--;
			return;
		}
		CHECK(!"freed a block that was not allocated");
	}
};

/* Random plays against the first-fit heap, alloc_pcm's loop with either
 * victims (runs = true) or the single-buffer victim. Returns evictions.
 * Checks that a freed buffer was freeable, that freeing one large-enough
 * buffer or a run of neighbours always makes the load fit, and that a load
 * fails only when nothing may be freed. */
static int heap_run(bool runs, int *loads_out)
{
	const int N = 48;
	SoundCache c;
	Heap h;
	Buf b[N];
	u_int32_t size[N];
	int live[N] = {};
	u_int32_t frame = 0;
	int loads = 0, evictions = 0;
	SoundCacheEntry *out[SOUND_CACHE_RUN_MAX];
	h.init(0x10000000, 0x10000);
	srand(99);
	for (int i = 0; i < N; i++) {
		/* mostly small effects and a few long ambient loops, as on fishy */
		size[i] = i % 8 ? 0x40 + (u_int32_t)(rand() % 0x600) : 0x1800 + (u_int32_t)(rand() % 0xc00);
		b[i].id = i;
		c.add(&b[i].e, &b[i]);
	}
	for (int step = 0; step < 100000; step++) {
		frame += 1 + (u_int32_t)(rand() % 3);
		int i = rand() % N;
		if (live[i]) {
			c.release(&b[i].e, frame);
			live[i]--;
			continue;
		}
		if (!b[i].e.resident) {
			u_int32_t block;
			uintptr_t at;
			bool must_fit = false;
			while (!(at = h.alloc(size[i], &block))) {
				CHECK(!must_fit);
				/* alloc_pcm's first test: cannot fit at all, keep everything */
				if (runs && h.free_bytes() + c.freeable_bytes(frame) < size[i])
					break;
				int k;
				if (runs)
					k = c.victims(frame, size[i], out);
				else
					k = (out[0] = c.victim(frame, size[i])) ? 1 : 0;
				if (!k)
					break;
				must_fit = k > 1 || out[0]->block >= size[i];
				for (int j = 1; j < k; j++)
					CHECK(out[j - 1]->addr + out[j - 1]->block == out[j]->addr);
				for (int j = 0; j < k; j++) {
					CHECK(out[j]->sources == 0);
					CHECK(frame - out[j]->idle_since >= DSP_SETTLE_FRAMES);
					h.release(out[j]->addr);
					c.unloaded(out[j]);
					evictions++;
				}
			}
			if (!at)
				continue;
			c.loaded(&b[i].e, size[i], at, block);
			loads++;
		}
		c.acquire(&b[i].e);
		live[i]++;
		if (failures > 20)
			break;
	}
	*loads_out = loads;
	return evictions;
}

static void test_heap()
{
	int l_runs, l_lru;
	int e_runs = heap_run(true, &l_runs);
	int e_lru = heap_run(false, &l_lru);
	printf("  heap: victims %d evictions over %d loads; single-buffer LRU %d over %d\n",
		e_runs, l_runs, e_lru, l_lru);
	CHECK(e_runs > 0);
	/* same plays: fewer frees, and so fewer reloads */
	CHECK(e_runs < e_lru);
	CHECK(l_runs < l_lru);
}

int main()
{
	test_lru_order();
	test_pinned();
	test_settle();
	test_large_enough();
	test_runs();
	test_accounting();
	test_simulation();
	test_heap();
	if (failures) {
		printf("test_sound_cache: %d FAILED\n", failures);
		return 1;
	}
	printf("test_sound_cache: all passed\n");
	return 0;
}
