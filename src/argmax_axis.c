#include "argmax_axis.h"
#include <immintrin.h>

/* The function is compiled by the project Makefile without any -O level,
   so the 16-wide path carries its own optimisation attribute.  GCC refuses
   to inline the intrinsics into a function that has not been optimised,
   which is why the attribute sits on these two helpers and not on the
   dispatcher. */
#if defined(__GNUC__) && !defined(__clang__)
#define T2_HOT __attribute__((optimize("O2")))
#else
#define T2_HOT
#endif

/* Largest value in the row, ties resolved to the lowest lane: the compare
   against the broadcast max produces one bit per lane and ctz takes the
   first set bit.  Rows that are all equal come out as lane 0, which is the
   "all equal -> zero" rule. */
T2_HOT __attribute__((target("avx2")))
static int rowmax16(const float *row) {
    __m256 a = _mm256_loadu_ps(row);
    __m256 b = _mm256_loadu_ps(row + 8);
    __m256 m = _mm256_max_ps(a, b);
    m = _mm256_max_ps(m, _mm256_permute2f128_ps(m, m, 0x01));
    m = _mm256_max_ps(m, _mm256_permute_ps(m, 0x4e));
    m = _mm256_max_ps(m, _mm256_permute_ps(m, 0xb1));
    __m256 mx = _mm256_broadcastss_ps(_mm256_castps256_ps128(m));
    int mask = _mm256_movemask_ps(_mm256_cmp_ps(a, mx, _CMP_EQ_OQ));
    mask |= _mm256_movemask_ps(_mm256_cmp_ps(b, mx, _CMP_EQ_OQ)) << 8;
    return mask ? __builtin_ctz((unsigned)mask) : 0;
}

#define T2_ROW16(p, k) rowmax16((p) + (k) * 16)

/* Eight rows per iteration; the rows in a block are independent, so the
   out-of-order core keeps the loads and the horizontal reductions in
   flight instead of serialising one row at a time. */
T2_HOT __attribute__((target("avx2")))
static void run16(const float *x, int *out, size_t n) {
    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        const float *p = x + i * 16;
        out[i + 0] = T2_ROW16(p, 0);
        out[i + 1] = T2_ROW16(p, 1);
        out[i + 2] = T2_ROW16(p, 2);
        out[i + 3] = T2_ROW16(p, 3);
        out[i + 4] = T2_ROW16(p, 4);
        out[i + 5] = T2_ROW16(p, 5);
        out[i + 6] = T2_ROW16(p, 6);
        out[i + 7] = T2_ROW16(p, 7);
    }
    for (; i < n; i++) out[i] = T2_ROW16(x + i * 16, 0);
}

/* Rows of any other width, including c == 0 and c == 1.  The running value
   starts at the first element, never at zero: initialising to zero is what
   made every all-negative row report index 0. */
T2_HOT
static void scalar(const float *x, int *out, size_t n, size_t c) {
    for (size_t i = 0; i < n; i++) {
        if (c == 0) { out[i] = 0; continue; }
        float mx = x[i * c];
        int at = 0;
        for (size_t j = 1; j < c; j++) {
            float v = x[i * c + j];
            if (v > mx) { mx = v; at = (int)j; }
        }
        out[i] = at;
    }
}

void t2_argmax_axis(const float *x, int *out, size_t n, size_t c) {
    if (c == 0) {
        for (size_t i = 0; i < n; i++) out[i] = 0;
        return;
    }
    if (c == 16 && __builtin_cpu_supports("avx2")) {
        run16(x, out, n);
        return;
    }
    scalar(x, out, n, c);
}
