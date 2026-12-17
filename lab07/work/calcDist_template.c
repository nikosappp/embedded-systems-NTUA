/* calcDist_template.c -- the kNN kernel as a template: change the defines and the machine, not the code.
 *
 * Upload it as your kernel (or copy it into calcDist.c) and set the defines in Compile & simulate,
 * for example "VEC=4". The SPM size is set on the grid (the memory settings): the studio passes it to
 * the compiler as CGRA_SPM_BYTES, and the tile size follows it.
 *
 *   VEC=0 | 4 | 8      0 (default): scalar C, runs on any machine. 4: C vector type int4, one movie per
 *                      lane, on Vector 4. 8: one movie per lane on Vector 8 -- YOUR EXERCISE: the
 *                      VEC == 8 block below is a placeholder to fill in.
 *   TILING=1 | 0       1 (default): copy the ratings into the SPM one tile at a time, and compute from
 *                      the SPM. 0: read the ratings straight from the GM (VEC=0 only: vector loads only
 *                      reach the SPM).
 *   TILE_BYTES=n       SPM bytes for one tile of ratings. Default: half the SPM (CGRA_SPM_BYTES / 2);
 *                      the rest keeps the stack, the query and, with SQRT_TABLE_GM=0, the square-root
 *                      table. A tile holds the largest power of two of movies (32 bytes each) that fits,
 *                      at most all 1024 (with VEC=4 or 8: at least 8 movies).
 *   SQRT_TABLE_GM=1 | 0  where the square-root table (12.5 KiB) lives: 1 (default) the GM, 0 the SPM
 *                      (then the SPM must be at least 32 KiB).
 *
 * How the vector version splits the work: each movie is a row of 32 ratings (one byte per user, 8
 * 32-bit words) in the GM. The copy into the SPM TRANSPOSES each tile: word w of every movie of the
 * tile goes to the row tile_t[w], so tile_t[w][m], tile_t[w][m+1], ... are word w of neighbouring
 * movies. One vector load of tile_t[w][m..] then brings word w (users 4w..4w+3) of VEC movies; each
 * lane accumulates its own movie, and a movie's sum comes out of its lane with no additions across
 * lanes. The transposing copy is a strided stream (cgra_mem.h): one GM load and one SPM store per
 * word, like a plain copy.
 */
#include "calcDist.h"

#ifndef VEC
#define VEC 0
#endif
#ifndef TILING
#define TILING 1
#endif
#ifndef SQRT_TABLE_GM
#define SQRT_TABLE_GM 1
#endif
#ifndef CGRA_SPM_BYTES
#define CGRA_SPM_BYTES 65536   /* host build: the presets' SPM */
#endif

#if VEC != 0 && VEC != 4 && VEC != 8
#error "VEC must be 0, 4 or 8"
#endif
#if VEC != 0 && !TILING
#error "VEC=4 and VEC=8 need TILING=1: vector loads only reach the SPM"
#endif

#if SQRT_TABLE_GM
#define CGRA_SQRT_LUT_AS AS_GM   /* the table in the GM: see cgra_sqrt.h */
#endif
#include "dist_table.h"          /* dist_q8_table[S] == dist_q8(S) */
#include "cgra_mem.h"            /* cgra_memcpy_gm_to_spm, cgra_stream_* */

#define WORDS (USERS_NUM / 4)    /* 32-bit words per movie: 8 */
#define ROW_BYTES (WORDS * 4)    /* 32 */

/* ---- tile size from the SPM size ---- */
#ifndef TILE_BYTES
#define TILE_BYTES (CGRA_SPM_BYTES / 2)
#endif
#define FIT (TILE_BYTES / ROW_BYTES)   /* movies that fit in TILE_BYTES */
#define POW2_FLOOR(x) ((x) >= 1024 ? 1024 : (x) >= 512 ? 512 : (x) >= 256 ? 256 : (x) >= 128 ? 128 : \
                       (x) >= 64 ? 64 : (x) >= 32 ? 32 : (x) >= 16 ? 16 : (x) >= 8 ? 8 : (x) >= 4 ? 4 : \
                       (x) >= 2 ? 2 : (x) >= 1 ? 1 : 0)
#define TILE_MOVIES (POW2_FLOOR(FIT) < MOVIES_NUM ? POW2_FLOOR(FIT) : MOVIES_NUM)
#if TILING && TILE_MOVIES == 0
#error "TILE_BYTES is smaller than one movie (32 bytes)"
#endif
#if TILING && MOVIES_NUM % TILE_MOVIES != 0
#error "the tile must divide MOVIES_NUM"
#endif

#if VEC == 0
/* =============================== scalar ============================================================ */
static unsigned query_w[WORDS] __attribute__((aligned(32)));                 /* the query movie */
#if TILING
static unsigned tile[TILE_MOVIES * WORDS] __attribute__((aligned(32)));     /* TILE_MOVIES movies, rows */
typedef const unsigned *row_ptr;
#else
typedef const AS_GM unsigned *row_ptr;
#endif

/* 4 ratings per 32-bit word, unpacked with shifts and masks */
static inline unsigned word_dist(unsigned q, unsigned x)
{
	int d0 = (int)(q & 255) - (int)(x & 255);
	int d1 = (int)((q >> 8) & 255) - (int)((x >> 8) & 255);
	int d2 = (int)((q >> 16) & 255) - (int)((x >> 16) & 255);
	int d3 = (int)(q >> 24) - (int)(x >> 24);
	return (unsigned)(d0 * d0 + d1 * d1 + d2 * d2 + d3 * d3);
}

static inline unsigned movie_sum(row_ptr row)
{
	unsigned s = 0;
	for (int w = 0; w < WORDS; w++)
		s += word_dist(query_w[w], row[w]);
	return s;
}

void calcDistancesHW(const AS_GM unsigned char *data_hw, AS_GM int *dists_hw)
{
	const AS_GM unsigned *rows = (const AS_GM unsigned *)data_hw;

	cgra_memcpy_gm_to_spm(query_w, rows + MOVIE_ID * WORDS, sizeof query_w);
#if TILING
	for (int t = 0; t < MOVIES_NUM; t += TILE_MOVIES) {
		cgra_memcpy_gm_to_spm(tile, rows + t * WORDS, sizeof tile);   /* GM -> SPM, one tile */
		for (int i = 0; i < TILE_MOVIES; i++)
			dists_hw[t + i] = dist_q8_table[movie_sum(tile + i * WORDS)];
	}
#else
	for (int i = 0; i < MOVIES_NUM; i++)
		dists_hw[i] = dist_q8_table[movie_sum(rows + i * WORDS)];
#endif
}

#else
/* =============================== vector: one movie per lane ======================================== */
#define COPY_CHUNK 8             /* words per cgra_stream_copy (an even constant) */
#if TILE_MOVIES < COPY_CHUNK
#error "VEC=4 and VEC=8 need a tile of at least 8 movies (TILE_BYTES >= 256)"
#endif

#if VEC == 4
/* ---- Vector 4: 4 movies per vector ---- */
typedef int vint __attribute__((ext_vector_type(4)));        /* int4: one movie's partial sum per lane */
typedef unsigned vuint __attribute__((ext_vector_type(4)));  /* uint4: word w of 4 neighbouring movies */

static volatile vint lanes;      /* the 4 movie sums, stored so that each lane can be read as an int */

/* The 4 lanes are movies i..i+3: one table lookup each, no additions across lanes.
 * Keep the reads in a loop (not unrolled): the toolchain's scheduler does not see that the vector
 * store into `lanes` covers all 4 words, and within one block it may move the scalar reads above the
 * store, so they would return the previous step's sums. A loop is a block of its own, after the store. */
static inline void store_lanes(vint acc, AS_GM int *dists_hw, int i)
{
	lanes = acc;
	const volatile int *l = (const volatile int *)&lanes;
#pragma clang loop unroll(disable)
	for (int j = 0; j < 4; j++)
		dists_hw[i + j] = dist_q8_table[l[j]];
}

#elif VEC == 8
/* ---- Vector 8: 8 movies per vector ---- */
typedef int vint __attribute__((ext_vector_type(8)));        /* int8: one movie's partial sum per lane */
typedef unsigned vuint __attribute__((ext_vector_type(8)));  /* uint8: word w of 8 neighbouring movies */

static volatile vint lanes;      /* the 8 movie sums, stored so that each lane can be read as an int */

/* The 8 lanes are movies i..i+7: one table lookup each, no additions across lanes.
 * The reads stay in a loop (not unrolled), for the same reason as in the VEC == 4 block. */
static inline void store_lanes(vint acc, AS_GM int *dists_hw, int i)
{
	lanes = acc;
	const volatile int *l = (const volatile int *)&lanes;
#pragma clang loop unroll(disable)
	for (int j = 0; j < 8; j++)
		dists_hw[i + j] = dist_q8_table[l[j]];
}
#endif

static int query[USERS_NUM];                                                 /* one int per user */
static unsigned tile_t[WORDS][TILE_MOVIES] __attribute__((aligned(32)));    /* the tile, transposed */

void calcDistancesHW(const AS_GM unsigned char *data_hw, AS_GM int *dists_hw)
{
	const AS_GM unsigned *rows = (const AS_GM unsigned *)data_hw;

	for (int w = 0; w < WORDS; w++) {
		unsigned word = rows[MOVIE_ID * WORDS + w];
		query[4 * w] = word & 0xff; query[4 * w + 1] = (word >> 8) & 0xff;
		query[4 * w + 2] = (word >> 16) & 0xff; query[4 * w + 3] = word >> 24;
	}

	for (int t = 0; t < MOVIES_NUM; t += TILE_MOVIES) {
		/* GM -> SPM, transposed: word w of movies t, t+1, ... lands in tile_t[w][0], [1], ... */
		for (int w = 0; w < WORDS; w++) {
			cgra_stream_gm_to_spm(tile_t[w], 4, rows + t * WORDS + w, ROW_BYTES);
			for (int k = 0; k < TILE_MOVIES / COPY_CHUNK; k++)
				cgra_stream_copy(COPY_CHUNK);
		}
		/* VEC movies per vector: lane j is movie m + j */
		for (int m = 0; m < TILE_MOVIES; m += VEC) {
			vint acc = 0;
			for (int w = 0; w < WORDS; w++) {
				vuint v = *(const vuint *)&tile_t[w][m];
				vint d0 = (vint)(v & 0xff) - query[4 * w], d1 = (vint)((v >> 8) & 0xff) - query[4 * w + 1];
				vint d2 = (vint)((v >> 16) & 0xff) - query[4 * w + 2], d3 = (vint)(v >> 24) - query[4 * w + 3];
				acc += d0 * d0 + d1 * d1 + d2 * d2 + d3 * d3;
			}
			store_lanes(acc, dists_hw, t + m);
		}
	}
}
#endif
