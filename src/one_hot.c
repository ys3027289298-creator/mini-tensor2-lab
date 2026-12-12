#include <stddef.h>
#include <stdint.h>
#if defined(__SSE2__)
#include <emmintrin.h>
#endif
#include "one_hot.h"

/*
 * one-hot：每行只在 idx[i] 列写 1.0f，其余位置为 0。
 * 输出缓冲区由本函数负责清零，不依赖调用方预先 memset。
 * 按行顺序、单趟写满整块输出，可被硬件预取，避免散列写
 * 每行都触发一次读独占（RFO）；列比较用 SIMD 无分支完成。
 */
void t2_one_hot(const int *idx, float *out, size_t n, size_t c) {
    /* 1.0f 的整数位模式；与全 1 掩码按位与即得到 1.0f，否则为 0.0f */
    const uint32_t ONE_BITS = 0x3f800000u;
    uint32_t *p = (uint32_t *)out;

#if defined(__SSE2__)
    const __m128i vone = _mm_set1_epi32((int)ONE_BITS);
    for (size_t i = 0; i < n; i++) {
        int j = idx[i];
        __m128i vj = _mm_set1_epi32(j);
        size_t k = 0;
        for (; k + 4 <= c; k += 4) {
            __m128i cols = _mm_setr_epi32((int)k, (int)k + 1,
                                          (int)k + 2, (int)k + 3);
            /* 相等列得到全 1 位掩码，按位与后只有该列是 1.0f */
            __m128i eq = _mm_cmpeq_epi32(vj, cols);
            _mm_storeu_si128((__m128i *)(p + k), _mm_and_si128(eq, vone));
        }
        for (; k < c; k++)
            p[k] = (j >= 0 && (size_t)j == k) ? ONE_BITS : 0u;
        p += c;
    }
#else
    /* 可移植标量回退：逐行清零，再在合法下标处置一 */
    for (size_t i = 0; i < n; i++) {
        int j = idx[i];
        for (size_t k = 0; k < c; k++) p[k] = 0u;
        if (j >= 0 && (size_t)j < c) p[j] = ONE_BITS;
        p += c;
    }
#endif
}
