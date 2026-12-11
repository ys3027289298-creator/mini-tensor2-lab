#include "sort_axis.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* 逐行排序是纯运算，强制开优化，避免构建未带 -O 时达不到吞吐要求 */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("O3")
#endif

/* 交换-比较：升序，a <= b */
#define CE(a, b) do {                          \
    float _a = (a), _b = (b);                  \
    (a) = _a < _b ? _a : _b;                   \
    (b) = _a < _b ? _b : _a;                   \
} while (0)

/* 8 路最优比较网络（19 个比较器），已用 0-1 原理穷举验证 */
static inline void sort8(float *r) {
    CE(r[0], r[1]); CE(r[2], r[3]);
    CE(r[4], r[5]); CE(r[6], r[7]);
    CE(r[0], r[2]); CE(r[1], r[3]);
    CE(r[4], r[6]); CE(r[5], r[7]);
    CE(r[1], r[2]); CE(r[5], r[6]);
    CE(r[0], r[4]); CE(r[3], r[7]);
    CE(r[1], r[5]); CE(r[2], r[6]);
    CE(r[1], r[4]); CE(r[3], r[6]);
    CE(r[2], r[4]); CE(r[3], r[5]);
    CE(r[3], r[4]);
}

static int cmp_float(const void *pa, const void *pb) {
    float a = *(const float *)pa, b = *(const float *)pb;
    return (a > b) - (a < b);
}

static inline void sort_row(float *r, size_t c) {
    if (c < 2) return;
    if (c == 8) { sort8(r); return; }
    /* 小行用插入排序，大行用 qsort，避免 O(c^2) 退化 */
    if (c <= 32) {
        for (size_t i = 1; i < c; i++) {
            float v = r[i];
            size_t j = i;
            while (j > 0 && r[j - 1] > v) {
                r[j] = r[j - 1];
                j--;
            }
            r[j] = v;
        }
        return;
    }
    qsort(r, c, sizeof(float), cmp_float);
}

/* ---- 8 列批量路径：一次排 8 行，每个比较器处理一条 AVX 向量 ---- */
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__)) && \
    (defined(__linux__) || defined(__FreeBSD__))
#define T2_SORT_AXIS_X86 1
#include <immintrin.h>

/* 8x8 转置（自逆）：转置后每条向量是同一列在 8 行上的取值 */
#define TR8(a) do {                                          \
    __m256 u0 = _mm256_unpacklo_ps(a[0], a[1]);              \
    __m256 u1 = _mm256_unpackhi_ps(a[0], a[1]);              \
    __m256 u2 = _mm256_unpacklo_ps(a[2], a[3]);              \
    __m256 u3 = _mm256_unpackhi_ps(a[2], a[3]);              \
    __m256 u4 = _mm256_unpacklo_ps(a[4], a[5]);              \
    __m256 u5 = _mm256_unpackhi_ps(a[4], a[5]);              \
    __m256 u6 = _mm256_unpacklo_ps(a[6], a[7]);              \
    __m256 u7 = _mm256_unpackhi_ps(a[6], a[7]);              \
    __m256 t0 = _mm256_shuffle_ps(u0, u2, 0x44);             \
    __m256 t1 = _mm256_shuffle_ps(u0, u2, 0xEE);             \
    __m256 t2 = _mm256_shuffle_ps(u1, u3, 0x44);             \
    __m256 t3 = _mm256_shuffle_ps(u1, u3, 0xEE);             \
    __m256 t4 = _mm256_shuffle_ps(u4, u6, 0x44);             \
    __m256 t5 = _mm256_shuffle_ps(u4, u6, 0xEE);             \
    __m256 t6 = _mm256_shuffle_ps(u5, u7, 0x44);             \
    __m256 t7 = _mm256_shuffle_ps(u5, u7, 0xEE);             \
    a[0] = _mm256_permute2f128_ps(t0, t4, 0x20);             \
    a[1] = _mm256_permute2f128_ps(t1, t5, 0x20);             \
    a[2] = _mm256_permute2f128_ps(t2, t6, 0x20);             \
    a[3] = _mm256_permute2f128_ps(t3, t7, 0x20);             \
    a[4] = _mm256_permute2f128_ps(t0, t4, 0x31);             \
    a[5] = _mm256_permute2f128_ps(t1, t5, 0x31);             \
    a[6] = _mm256_permute2f128_ps(t2, t6, 0x31);             \
    a[7] = _mm256_permute2f128_ps(t3, t7, 0x31);             \
} while (0)

#define VCE(a, b) do {                                       \
    __m256 _lo = _mm256_min_ps(a, b);                        \
    __m256 _hi = _mm256_max_ps(a, b);                        \
    (a) = _lo; (b) = _hi;                                    \
} while (0)

__attribute__((target("avx2")))
static inline void sort8x8(float *out, const float *in, int stream) {
    __m256 a[8];
    for (int i = 0; i < 8; i++) a[i] = _mm256_loadu_ps(in + i * 8);
    TR8(a);
    VCE(a[0], a[1]); VCE(a[2], a[3]); VCE(a[4], a[5]); VCE(a[6], a[7]);
    VCE(a[0], a[2]); VCE(a[1], a[3]); VCE(a[4], a[6]); VCE(a[5], a[7]);
    VCE(a[1], a[2]); VCE(a[5], a[6]);
    VCE(a[0], a[4]); VCE(a[3], a[7]);
    VCE(a[1], a[5]); VCE(a[2], a[6]);
    VCE(a[1], a[4]); VCE(a[3], a[6]);
    VCE(a[2], a[4]); VCE(a[3], a[5]);
    VCE(a[3], a[4]);
    TR8(a);
    if (stream)
        for (int i = 0; i < 8; i++) _mm256_stream_ps(out + i * 8, a[i]);
    else
        for (int i = 0; i < 8; i++) _mm256_storeu_ps(out + i * 8, a[i]);
}

/* 预取距离约 4 个块（32 行）之前 */
#define PF_BYTES 1024

static void sort8_bulk(const float *x, float *out, size_t n, int stream) {
    size_t i = 0;
    if (stream) {
        for (; i + 8 <= n; i += 8) {
            __builtin_prefetch((const char *)(x + i * 8) + PF_BYTES, 0, 3);
            sort8x8(out + i * 8, x + i * 8, 1);
        }
        _mm_sfence();
    } else {
        for (; i + 8 <= n; i += 8) {
            __builtin_prefetch((const char *)(x + i * 8) + PF_BYTES, 0, 3);
            sort8x8(out + i * 8, x + i * 8, 0);
        }
    }
    for (; i < n; i++) {
        float *r = out + i * 8;
        memmove(r, x + i * 8, 8 * sizeof(float));
        sort8(r);
    }
}
#endif

void t2_sort_axis(const float *x, float *out, size_t n, size_t c) {
    if (n == 0 || c == 0) return;
    if (c == 1) {
        /* 单元素行无需比较，整块搬运即可 */
        memmove(out, x, n * sizeof(float));
        return;
    }
#if defined(T2_SORT_AXIS_X86)
    if (c == 8 && __builtin_cpu_supports("avx2")) {
        /* 输出需 32 字节对齐才能用非临时存储；与输入重叠时不走流式，
           数据分散在各缓存层时也不划算 */
        uintptr_t addr = (uintptr_t)out;
        int stream = (addr % 32 == 0) && (out != x) &&
                     n * sizeof(float) >= (size_t)4 << 20;
        sort8_bulk(x, out, n, stream);
        return;
    }
#endif
    for (size_t i = 0; i < n; i++) {
        float *r = out + i * c;
        memmove(r, x + i * c, c * sizeof(float));
        sort_row(r, c);
    }
}

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
