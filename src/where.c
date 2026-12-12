#include "where.h"

#include <stdint.h>

/* 构建未带 -O 时也按 O3 生成, 保证大数据量吞吐 */
#if defined(__GNUC__) && !defined(__clang__)
#define T2_HOT __attribute__((optimize("O3")))
#else
#define T2_HOT
#endif

#if defined(__x86_64__) || defined(__i386__)
#include <immintrin.h>

/* 一次处理 64 个: 4 个条件向量 + 8 个数据向量。
   条件非零取 x, 为零取 y; 输出走非临时存储, 不把输出读入缓存,
   省掉一次写分配。 */
T2_HOT __attribute__((target("avx512f")))
static void where_avx512(const float *x, const float *y, const int *c,
                         float *out, size_t n) {
    size_t i = 0;
    size_t head = (size_t)((64u - ((uintptr_t)out & 63u)) & 63u) / sizeof(float);
    if (head > n) head = n;
    for (; i < head; i++) out[i] = c[i] ? x[i] : y[i];

    const __m512i zero = _mm512_setzero_si512();
    for (; i + 64 <= n; i += 64) {
        if (i + 512 < n) {
            _mm_prefetch((const char *)(x + i + 512), _MM_HINT_NTA);
            _mm_prefetch((const char *)(y + i + 512), _MM_HINT_NTA);
            _mm_prefetch((const char *)(c + i + 512), _MM_HINT_NTA);
        }
        __mmask16 m0 = _mm512_cmpneq_epi32_mask(_mm512_loadu_si512((const void *)(c + i)), zero);
        __mmask16 m1 = _mm512_cmpneq_epi32_mask(_mm512_loadu_si512((const void *)(c + i + 16)), zero);
        __mmask16 m2 = _mm512_cmpneq_epi32_mask(_mm512_loadu_si512((const void *)(c + i + 32)), zero);
        __mmask16 m3 = _mm512_cmpneq_epi32_mask(_mm512_loadu_si512((const void *)(c + i + 48)), zero);
        __m512 r0 = _mm512_mask_blend_ps(m0, _mm512_loadu_ps(y + i),      _mm512_loadu_ps(x + i));
        __m512 r1 = _mm512_mask_blend_ps(m1, _mm512_loadu_ps(y + i + 16), _mm512_loadu_ps(x + i + 16));
        __m512 r2 = _mm512_mask_blend_ps(m2, _mm512_loadu_ps(y + i + 32), _mm512_loadu_ps(x + i + 32));
        __m512 r3 = _mm512_mask_blend_ps(m3, _mm512_loadu_ps(y + i + 48), _mm512_loadu_ps(x + i + 48));
        _mm512_stream_ps(out + i,      r0);
        _mm512_stream_ps(out + i + 16, r1);
        _mm512_stream_ps(out + i + 32, r2);
        _mm512_stream_ps(out + i + 48, r3);
    }
    _mm_sfence();
    for (; i < n; i++) out[i] = c[i] ? x[i] : y[i];
}

/* 同上, 256 位版本, 一次处理 32 个 */
T2_HOT __attribute__((target("avx2")))
static void where_avx2(const float *x, const float *y, const int *c,
                       float *out, size_t n) {
    size_t i = 0;
    size_t head = (size_t)((32u - ((uintptr_t)out & 31u)) & 31u) / sizeof(float);
    if (head > n) head = n;
    for (; i < head; i++) out[i] = c[i] ? x[i] : y[i];

    const __m256i zero = _mm256_setzero_si256();
    for (; i + 32 <= n; i += 32) {
        if (i + 512 < n) {
            _mm_prefetch((const char *)(x + i + 512), _MM_HINT_NTA);
            _mm_prefetch((const char *)(y + i + 512), _MM_HINT_NTA);
            _mm_prefetch((const char *)(c + i + 512), _MM_HINT_NTA);
        }
        __m256 m0 = _mm256_castsi256_ps(_mm256_cmpeq_epi32(_mm256_loadu_si256((const __m256i *)(c + i)), zero));
        __m256 m1 = _mm256_castsi256_ps(_mm256_cmpeq_epi32(_mm256_loadu_si256((const __m256i *)(c + i + 8)), zero));
        __m256 m2 = _mm256_castsi256_ps(_mm256_cmpeq_epi32(_mm256_loadu_si256((const __m256i *)(c + i + 16)), zero));
        __m256 m3 = _mm256_castsi256_ps(_mm256_cmpeq_epi32(_mm256_loadu_si256((const __m256i *)(c + i + 24)), zero));
        __m256 r0 = _mm256_blendv_ps(_mm256_loadu_ps(x + i),      _mm256_loadu_ps(y + i),      m0);
        __m256 r1 = _mm256_blendv_ps(_mm256_loadu_ps(x + i + 8),  _mm256_loadu_ps(y + i + 8),  m1);
        __m256 r2 = _mm256_blendv_ps(_mm256_loadu_ps(x + i + 16), _mm256_loadu_ps(y + i + 16), m2);
        __m256 r3 = _mm256_blendv_ps(_mm256_loadu_ps(x + i + 24), _mm256_loadu_ps(y + i + 24), m3);
        _mm256_stream_ps(out + i,      r0);
        _mm256_stream_ps(out + i + 8,  r1);
        _mm256_stream_ps(out + i + 16, r2);
        _mm256_stream_ps(out + i + 24, r3);
    }
    _mm_sfence();
    for (; i < n; i++) out[i] = c[i] ? x[i] : y[i];
}
#endif

void t2_where(const float *x, const float *y, const int *c, float *out, size_t n) {
    /* 输出和某批是同一块内存时, 非临时存储会绕开缓存, 可能读到尚未落地的旧值,
       退化为逐元素即可 */
    if (out == x || out == y) {
        for (size_t i = 0; i < n; i++) out[i] = c[i] ? x[i] : y[i];
        return;
    }
#if defined(__x86_64__) || defined(__i386__)
    if (n >= ((size_t)1 << 18)) {
        if (__builtin_cpu_supports("avx512f")) { where_avx512(x, y, c, out, n); return; }
        if (__builtin_cpu_supports("avx2"))    { where_avx2(x, y, c, out, n);   return; }
    }
#endif
    /* 条件非零取 x (第一批), 为零取 y (第二批) */
    for (size_t i = 0; i < n; i++) out[i] = c[i] ? x[i] : y[i];
}
