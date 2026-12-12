#include "cumprod.h"

#include <stddef.h>

#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
#include <immintrin.h>
#define T2_CUMPROD_X86 1
#endif

/* 标量参考路径：严格按从左到右的顺序做累乘，也是没有 SIMD 时的兜底实现。 */
static void t2_cumprod_scalar(const float *x, float *out, size_t n) {
    float p = 1.0f;
    for (size_t i = 0; i < n; i++) {
        p *= x[i];
        out[i] = p;
    }
}

#if defined(T2_CUMPROD_X86)
/*
 * 块内 Hillis-Steele 前缀积（宽度 8，AVX2）。
 * 每一档把向量右移 d 个 lane；越界 lane 用混合指令填乘法单位元 1.0，
 * 不能把越界源指向 lane0——lane0 自己是首元素的前缀，会被重复乘。
 * 块间用一个广播的 carry（上一块末值）衔接，依赖链每 8 个元素只跨一块。
 */
__attribute__((target("avx2")))
static void t2_cumprod_avx2(const float *x, float *out, size_t n) {
    const __m256 ones = _mm256_set1_ps(1.0f);
    const __m256i idx1 = _mm256_setr_epi32(0, 0, 1, 2, 3, 4, 5, 6);
    const __m256i idx2 = _mm256_setr_epi32(0, 0, 0, 1, 2, 3, 4, 5);
    const __m256i idx4 = _mm256_setr_epi32(0, 0, 0, 0, 0, 1, 2, 3);
    const __m256i last = _mm256_set1_epi32(7);

    __m256 carry = _mm256_set1_ps(1.0f);
    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        __m256 a = _mm256_loadu_ps(x + i);
        __m256 s;

        s = _mm256_permutevar8x32_ps(a, idx1);
        s = _mm256_blend_ps(ones, s, 0xfe);
        a = _mm256_mul_ps(a, s);

        s = _mm256_permutevar8x32_ps(a, idx2);
        s = _mm256_blend_ps(ones, s, 0xfc);
        a = _mm256_mul_ps(a, s);

        s = _mm256_permutevar8x32_ps(a, idx4);
        s = _mm256_blend_ps(ones, s, 0xf0);
        a = _mm256_mul_ps(a, s);

        a = _mm256_mul_ps(a, carry);
        _mm256_storeu_ps(out + i, a);
        carry = _mm256_permutevar8x32_ps(a, last);
    }

    float tail = (i != 0) ? out[i - 1] : 1.0f;
    for (; i < n; i++) {
        tail *= x[i];
        out[i] = tail;
    }
}

/* 宽度 16 的 AVX-512 版本，索引与掩码规则和 AVX2 完全相同。
 * 每次交错处理两个 16-lane 块：两块的块内前缀互相独立，可以填满向量流水线；
 * 第二块的种子取第一块末值，块间依赖每 32 个元素才跨一次。 */
__attribute__((target("avx512f")))
static void t2_cumprod_avx512(const float *x, float *out, size_t n) {
    const __m512 ones = _mm512_set1_ps(1.0f);
    const __m512i idx1 = _mm512_setr_epi32(0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14);
    const __m512i idx2 = _mm512_setr_epi32(0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13);
    const __m512i idx4 = _mm512_setr_epi32(0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11);
    const __m512i idx8 = _mm512_setr_epi32(0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7);
    const __m512i last = _mm512_set1_epi32(15);

    __m512 carry = _mm512_set1_ps(1.0f);
    size_t i = 0;

    for (; i + 32 <= n; i += 32) {
        _mm_prefetch((const char *)(x + i + 512), _MM_HINT_T0);
        __m512 a = _mm512_loadu_ps(x + i);
        __m512 b = _mm512_loadu_ps(x + i + 16);
        __m512 s;

        s = _mm512_permutexvar_ps(idx1, a);
        a = _mm512_mul_ps(a, _mm512_mask_blend_ps((__mmask16)0xfffeu, ones, s));
        s = _mm512_permutexvar_ps(idx2, a);
        a = _mm512_mul_ps(a, _mm512_mask_blend_ps((__mmask16)0xfffcu, ones, s));
        s = _mm512_permutexvar_ps(idx4, a);
        a = _mm512_mul_ps(a, _mm512_mask_blend_ps((__mmask16)0xfff0u, ones, s));
        s = _mm512_permutexvar_ps(idx8, a);
        a = _mm512_mul_ps(a, _mm512_mask_blend_ps((__mmask16)0xff00u, ones, s));

        s = _mm512_permutexvar_ps(idx1, b);
        b = _mm512_mul_ps(b, _mm512_mask_blend_ps((__mmask16)0xfffeu, ones, s));
        s = _mm512_permutexvar_ps(idx2, b);
        b = _mm512_mul_ps(b, _mm512_mask_blend_ps((__mmask16)0xfffcu, ones, s));
        s = _mm512_permutexvar_ps(idx4, b);
        b = _mm512_mul_ps(b, _mm512_mask_blend_ps((__mmask16)0xfff0u, ones, s));
        s = _mm512_permutexvar_ps(idx8, b);
        b = _mm512_mul_ps(b, _mm512_mask_blend_ps((__mmask16)0xff00u, ones, s));

        a = _mm512_mul_ps(a, carry);
        __m512 seed = _mm512_permutexvar_ps(last, a);
        b = _mm512_mul_ps(b, seed);

        _mm512_storeu_ps(out + i, a);
        _mm512_storeu_ps(out + i + 16, b);
        carry = _mm512_permutexvar_ps(last, b);
    }

    for (; i + 16 <= n; i += 16) {
        __m512 a = _mm512_loadu_ps(x + i);
        __m512 s;

        s = _mm512_permutexvar_ps(idx1, a);
        a = _mm512_mul_ps(a, _mm512_mask_blend_ps((__mmask16)0xfffeu, ones, s));
        s = _mm512_permutexvar_ps(idx2, a);
        a = _mm512_mul_ps(a, _mm512_mask_blend_ps((__mmask16)0xfffcu, ones, s));
        s = _mm512_permutexvar_ps(idx4, a);
        a = _mm512_mul_ps(a, _mm512_mask_blend_ps((__mmask16)0xfff0u, ones, s));
        s = _mm512_permutexvar_ps(idx8, a);
        a = _mm512_mul_ps(a, _mm512_mask_blend_ps((__mmask16)0xff00u, ones, s));

        a = _mm512_mul_ps(a, carry);
        _mm512_storeu_ps(out + i, a);
        carry = _mm512_permutexvar_ps(last, a);
    }

    float tail = (i != 0) ? out[i - 1] : 1.0f;
    for (; i < n; i++) {
        tail *= x[i];
        out[i] = tail;
    }
}
#endif

void t2_cumprod(const float *x, float *out, size_t n) {
    if (n == 0) {
        return;
    }
#if defined(T2_CUMPROD_X86)
    __builtin_cpu_init();
    if (__builtin_cpu_supports("avx512f")) {
        t2_cumprod_avx512(x, out, n);
        return;
    }
    if (__builtin_cpu_supports("avx2")) {
        t2_cumprod_avx2(x, out, n);
        return;
    }
#endif
    t2_cumprod_scalar(x, out, n);
}
