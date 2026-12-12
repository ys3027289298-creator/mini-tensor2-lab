#include "cumsum.h"

/*
 * 前缀累加（inclusive prefix sum）：out[i] = x[0] + x[1] + ... + x[i]。
 *
 * 原缺陷：累加变量在循环体内每步重新置零，导致 out[i] 只等于 x[i]。
 * 修复：累加器在循环外初始化、跨迭代保持。
 *
 * 性能：数据量达数千万时纯标量受限于浮点 add 的延迟链，跑不满访存带宽。
 * 这里按 SIMD 宽度分块——块内用树型移位做前缀扫描，块间用一个运行中的
 * carry 串联；再以分组（group）方式让多块的扫描彼此独立，把 carry 依赖
 * 链与访存重叠，从而逼近内存带宽上限。carry 始终在寄存器内取末元素，
 * 不回读内存。运行时按 CPU 能力分派 AVX-512 / AVX2 / 标量。
 */

/* 标量参考实现：严格从左到右求和，任意 n（含 0）均正确，也是兜底路径。 */
static void cumsum_scalar(const float *x, float *out, size_t n) {
    float acc = 0.0f;
    for (size_t i = 0; i < n; i++) {
        acc += x[i];
        out[i] = acc;
    }
}

#if defined(__x86_64__) || defined(__i386__)
#include <immintrin.h>

/* ----------------------------- AVX-512 (16 宽) ----------------------------- */
#if defined(__GNUC__)
#define TARGET_AVX512 __attribute__((target("avx512f")))
#define TARGET_AVX2   __attribute__((target("avx2,fma")))
#else
#define TARGET_AVX512
#define TARGET_AVX2
#endif

/* 16 个 float 一组的块内前缀扫描（valign 移位 + 零填充）。 */
TARGET_AVX512
static inline __m512 prefix_scan_zmm(__m512 v) {
    const __m512i zero = _mm512_setzero_si512();
    __m512 p = v;
    p = _mm512_add_ps(p, _mm512_castsi512_ps(
        _mm512_alignr_epi32(_mm512_castps_si512(p), zero, 16 - 1)));
    p = _mm512_add_ps(p, _mm512_castsi512_ps(
        _mm512_alignr_epi32(_mm512_castps_si512(p), zero, 16 - 2)));
    p = _mm512_add_ps(p, _mm512_castsi512_ps(
        _mm512_alignr_epi32(_mm512_castps_si512(p), zero, 16 - 4)));
    p = _mm512_add_ps(p, _mm512_castsi512_ps(
        _mm512_alignr_epi32(_mm512_castps_si512(p), zero, 16 - 8)));
    return p;
}

/* 取一个 zmm 向量的最高元素（lane 15）。 */
TARGET_AVX512
static inline float lane_last_zmm(__m512 p) {
    __m128 hi = _mm512_extractf32x4_ps(p, 3);          /* lanes 12..15 */
    return _mm_cvtss_f32(_mm_shuffle_ps(hi, hi, _MM_SHUFFLE(3, 3, 3, 3)));
}

#define ZGROUP 4   /* 每组处理的 16 元素块数，用于解耦 carry 依赖 */

TARGET_AVX512
static void cumsum_avx512(const float *x, float *out, size_t n) {
    const size_t width = 16;
    const size_t nvec = n / width;                 /* 完整向量块数 */
    const size_t nfull = (nvec / ZGROUP) * ZGROUP; /* 能整组处理的块数 */
    size_t blocks = 0;
    float carry = 0.0f;

    /* 分组：先并行算出组内各块的局部前缀与块总和，再串行串入 carry。 */
    for (; blocks < nfull; blocks += ZGROUP) {
        __m512 p[ZGROUP];
        float total[ZGROUP];
        for (int k = 0; k < ZGROUP; k++) {
            p[k] = prefix_scan_zmm(_mm512_loadu_ps(x + (blocks + (size_t)k) * width));
            total[k] = lane_last_zmm(p[k]);
        }
        for (int k = 0; k < ZGROUP; k++) {
            p[k] = _mm512_add_ps(p[k], _mm512_set1_ps(carry));
            _mm512_storeu_ps(out + (blocks + (size_t)k) * width, p[k]);
            carry += total[k];
        }
    }
    /* 不足一组的零散完整块。 */
    for (; blocks < nvec; blocks++) {
        __m512 p = prefix_scan_zmm(_mm512_loadu_ps(x + blocks * width));
        p = _mm512_add_ps(p, _mm512_set1_ps(carry));
        _mm512_storeu_ps(out + blocks * width, p);
        carry = lane_last_zmm(p);
    }
    /* 标量收尾（n 不是 16 的倍数时）。 */
    for (size_t i = nvec * width; i < n; i++) {
        carry += x[i];
        out[i] = carry;
    }
}

/* ------------------------------- AVX2 (8 宽) ------------------------------- */

/* 8 个 float 一组的右移 s  lane，低端补零（permutexvar 跨 128 位 lane）。 */
TARGET_AVX2
static inline __m256 shift_ymm(__m256 v, int s) {
    __m256i idx;
    switch (s) {
        case 1: idx = _mm256_setr_epi32(0, 0, 1, 2, 3, 4, 5, 6); break;
        case 2: idx = _mm256_setr_epi32(0, 0, 0, 1, 2, 3, 4, 5); break;
        default: idx = _mm256_setr_epi32(0, 0, 0, 0, 0, 1, 2, 3); break; /* s = 4 */
    }
    __m256i mask;
    switch (s) {
        case 1: mask = _mm256_setr_epi32(0, -1, -1, -1, -1, -1, -1, -1); break;
        case 2: mask = _mm256_setr_epi32(0, 0, -1, -1, -1, -1, -1, -1); break;
        default: mask = _mm256_setr_epi32(0, 0, 0, 0, -1, -1, -1, -1); break;
    }
    return _mm256_and_ps(_mm256_permutevar8x32_ps(v, idx),
                         _mm256_castsi256_ps(mask));
}

TARGET_AVX2
static inline __m256 prefix_scan_ymm(__m256 v) {
    __m256 p = v;
    p = _mm256_add_ps(p, shift_ymm(p, 1));
    p = _mm256_add_ps(p, shift_ymm(p, 2));
    p = _mm256_add_ps(p, shift_ymm(p, 4));
    return p;
}

TARGET_AVX2
static inline float lane_last_ymm(__m256 p) {
    __m128 hi = _mm256_extractf128_ps(p, 1);           /* lanes 4..7 */
    return _mm_cvtss_f32(_mm_shuffle_ps(hi, hi, _MM_SHUFFLE(3, 3, 3, 3)));
}

#define YGROUP 4

TARGET_AVX2
static void cumsum_avx2(const float *x, float *out, size_t n) {
    const size_t width = 8;
    const size_t nvec = n / width;
    const size_t nfull = (nvec / YGROUP) * YGROUP;
    size_t blocks = 0;
    float carry = 0.0f;

    for (; blocks < nfull; blocks += YGROUP) {
        __m256 p[YGROUP];
        float total[YGROUP];
        for (int k = 0; k < YGROUP; k++) {
            p[k] = prefix_scan_ymm(_mm256_loadu_ps(x + (blocks + (size_t)k) * width));
            total[k] = lane_last_ymm(p[k]);
        }
        for (int k = 0; k < YGROUP; k++) {
            p[k] = _mm256_add_ps(p[k], _mm256_set1_ps(carry));
            _mm256_storeu_ps(out + (blocks + (size_t)k) * width, p[k]);
            carry += total[k];
        }
    }
    for (; blocks < nvec; blocks++) {
        __m256 p = prefix_scan_ymm(_mm256_loadu_ps(x + blocks * width));
        p = _mm256_add_ps(p, _mm256_set1_ps(carry));
        _mm256_storeu_ps(out + blocks * width, p);
        carry = lane_last_ymm(p);
    }
    for (size_t i = nvec * width; i < n; i++) {
        carry += x[i];
        out[i] = carry;
    }
}
#endif /* x86 */

void t2_cumsum(const float *x, float *out, size_t n) {
    if (n == 0) return;
#if defined(__x86_64__) || defined(__i386__)
    __builtin_cpu_init();
    if (__builtin_cpu_supports("avx512f")) {
        cumsum_avx512(x, out, n);
        return;
    }
    if (__builtin_cpu_supports("avx2")) {
        cumsum_avx2(x, out, n);
        return;
    }
#endif
    cumsum_scalar(x, out, n);
}
