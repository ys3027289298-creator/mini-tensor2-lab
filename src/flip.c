#include "flip.h"

#if defined(__x86_64__) || defined(__i386__)
#include <stdint.h>
#include <immintrin.h>

/* 说明：正向流式读取、非临时（streaming）存储反向写出，绕过缓存的
 * 读-改-写，使大数组只占一遍写带宽。流存储要求目标地址按向量宽度
 * 对齐，写入位置从尾部按向量宽度步长回落，因此需同时校验首、尾落点，
 * 任一不满足则整条退到下一档，最终兜底为可移植标量循环。 */

__attribute__((target("avx512f")))
static void t2_flip_avx512(const float *x, float *out, size_t n) {
    const __m512i idx =
        _mm512_set_epi32(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15);
    size_t i = 0;
    if (n >= 16 && ((uintptr_t)out & 63u) == 0 &&
        ((uintptr_t)(out + n) & 63u) == 0) {
        for (; i + 16 <= n; i += 16) {
            __m512 v = _mm512_loadu_ps(x + i);
            v = _mm512_permutexvar_ps(idx, v);          /* 16 个 float 整体反序 */
            _mm512_stream_ps(out + (n - 16 - i), v);
        }
        _mm_sfence();
    }
    for (; i < n; i++) out[n - 1 - i] = x[i];
}

__attribute__((target("avx")))
static void t2_flip_avx(const float *x, float *out, size_t n) {
    size_t i = 0;
    if (n >= 8 && ((uintptr_t)out & 31u) == 0 &&
        ((uintptr_t)(out + n) & 31u) == 0) {
        for (; i + 8 <= n; i += 8) {
            __m256 v = _mm256_loadu_ps(x + i);
            v = _mm256_permute2f128_ps(v, v, 1);             /* 交换两个 128 位通道 */
            v = _mm256_permute_ps(v, _MM_SHUFFLE(0, 1, 2, 3)); /* 通道内反序 */
            _mm256_stream_ps(out + (n - 8 - i), v);
        }
        _mm_sfence();
    }
    for (; i < n; i++) out[n - 1 - i] = x[i];
}

/* SSE2 是 x86_64 的基线指令集，无需额外编译参数 */
static void t2_flip_sse2(const float *x, float *out, size_t n) {
    size_t i = 0;
    if (n >= 4 && ((uintptr_t)out & 15u) == 0 &&
        ((uintptr_t)(out + n) & 15u) == 0) {
        for (; i + 4 <= n; i += 4) {
            __m128 v = _mm_loadu_ps(x + i);
            v = _mm_shuffle_ps(v, v, _MM_SHUFFLE(0, 1, 2, 3));
            _mm_stream_ps(out + (n - 4 - i), v);
        }
        _mm_sfence();
    }
    for (; i < n; i++) out[n - 1 - i] = x[i];
}
#endif

void t2_flip(const float *x, float *out, size_t n) {
    /* out[i] = x[n-1-i]，首尾对称位置互换 */
#if defined(__x86_64__) || defined(__i386__)
    if (__builtin_cpu_supports("avx512f"))
        t2_flip_avx512(x, out, n);
    else if (__builtin_cpu_supports("avx"))
        t2_flip_avx(x, out, n);
    else
        t2_flip_sse2(x, out, n);
#else
    for (size_t i = 0; i < n; i++) out[i] = x[n - 1 - i];
#endif
}
