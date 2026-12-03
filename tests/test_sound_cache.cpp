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

#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

struct Buf {
	SoundCacheEntry e;
	int id;
};

static void load(SoundCache &c, Buf &b, u_int32_t n)
{
	c.loaded(&b.e, n);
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
			c.loaded(&b[i].e, size[i]);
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

int main()
{
	test_lru_order();
	test_pinned();
	test_settle();
	test_large_enough();
	test_accounting();
	test_simulation();
	if (failures) {
		printf("test_sound_cache: %d FAILED\n", failures);
		return 1;
	}
	printf("test_sound_cache: all passed\n");
	return 0;
}
