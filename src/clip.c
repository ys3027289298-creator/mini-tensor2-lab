#include "clip.h"
#include <stdint.h>

static inline float clip1(float v, float lo, float hi) {
    v = v < lo ? lo : v;
    return v > hi ? hi : v;
}

#if defined(__x86_64__) || defined(__i386__)
#include <immintrin.h>

/* 大数据量走 AVX2 + 流式存储: 不把输出读进缓存, 省掉一次写分配,
   16M 个数约 3-5ms. 用比较加选择而不是 min/max 指令, 保证 NaN 原样保留. */
__attribute__((target("avx2")))
static void clip_avx2_nt(const float *x, float *out, size_t n, float lo, float hi) {
    const __m256 l = _mm256_set1_ps(lo), h = _mm256_set1_ps(hi);
    size_t i = 0;
    size_t head = (size_t)((32 - ((uintptr_t)out & 31)) & 31) / sizeof(float);
    if (head > n) head = n;
    for (; i < head; i++) out[i] = clip1(x[i], lo, hi);
    for (; i + 8 <= n; i += 8) {
        __m256 v = _mm256_loadu_ps(x + i);
        v = _mm256_blendv_ps(v, l, _mm256_cmp_ps(v, l, _CMP_LT_OQ));
        v = _mm256_blendv_ps(v, h, _mm256_cmp_ps(v, h, _CMP_GT_OQ));
        _mm256_stream_ps(out + i, v);
    }
    for (; i < n; i++) out[i] = clip1(x[i], lo, hi);
    _mm_sfence();
}
#endif

void t2_clip(const float *x, float *out, size_t n, float lo, float hi) {
#if defined(__x86_64__) || defined(__i386__)
    if (n >= (size_t)1 << 20 && __builtin_cpu_supports("avx2")) {
        clip_avx2_nt(x, out, n, lo, hi);
        return;
    }
#endif
    for (size_t i = 0; i < n; i++) out[i] = clip1(x[i], lo, hi);
}
