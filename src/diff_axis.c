#include "diff_axis.h"
#include <pthread.h>
#include <stdint.h>
#include <unistd.h>
#include <immintrin.h>

/*
 * out[i] = x[i+1] - x[i]，共 n-1 个输出；n < 2 时没有输出。
 *
 * 两亿个数时输入输出合计 1.6 GB，远超 L3，瓶颈是内存带宽而不是算力，
 * 于是分两条路：
 *   - 小输入：单线程、普通（可缓存）存储，省线程开销；
 *   - 大输入：多线程 + 非临时存储（NT store），省掉写分配带来的
 *     读带宽浪费，并把流量摊到多个核心上。
 */

typedef struct {
    const float *x;
    float *out;
    size_t lo, hi;          /* 输出区间 [lo, hi) */
    int isa;
} t2_diff_range;

/* ---------------- 标量内核 ---------------- */

static void diff_scalar(const float *restrict x, float *restrict out,
                        size_t lo, size_t hi) {
    size_t i = lo;
    for (; i + 4 <= hi; i += 4) {
        out[i + 0] = x[i + 1] - x[i + 0];
        out[i + 1] = x[i + 2] - x[i + 1];
        out[i + 2] = x[i + 3] - x[i + 2];
        out[i + 3] = x[i + 4] - x[i + 3];
    }
    for (; i < hi; i++) out[i] = x[i + 1] - x[i];
}

/* ---------------- AVX2 内核 ---------------- */

__attribute__((target("avx2")))
static void diff_avx2_cached(const float *restrict x, float *restrict out,
                             size_t lo, size_t hi) {
    size_t i = lo;
    for (; i + 8 <= hi; i += 8) {
        __m256 a = _mm256_loadu_ps(x + i);
        __m256 b = _mm256_loadu_ps(x + i + 1);
        _mm256_storeu_ps(out + i, _mm256_sub_ps(b, a));
    }
    for (; i < hi; i++) out[i] = x[i + 1] - x[i];
}

__attribute__((target("avx2")))
static void diff_avx2_nt(const float *restrict x, float *restrict out,
                         size_t lo, size_t hi) {
    size_t i = lo;
    /* NT store 要求 32 字节对齐，前面几个标量补齐 */
    for (; i < hi && ((uintptr_t)(out + i) & 31u); i++)
        out[i] = x[i + 1] - x[i];
    for (; i + 8 <= hi; i += 8) {
        __m256 a = _mm256_loadu_ps(x + i);
        __m256 b = _mm256_loadu_ps(x + i + 1);
        _mm256_stream_ps(out + i, _mm256_sub_ps(b, a));
    }
    _mm_sfence();
    for (; i < hi; i++) out[i] = x[i + 1] - x[i];
}

/* ---------------- AVX-512 内核 ---------------- */

__attribute__((target("avx512f")))
static void diff_avx512_cached(const float *restrict x, float *restrict out,
                               size_t lo, size_t hi) {
    size_t i = lo;
    for (; i + 16 <= hi; i += 16) {
        __m512 a = _mm512_loadu_ps(x + i);
        __m512 b = _mm512_loadu_ps(x + i + 1);
        _mm512_storeu_ps(out + i, _mm512_sub_ps(b, a));
    }
    for (; i < hi; i++) out[i] = x[i + 1] - x[i];
}

__attribute__((target("avx512f")))
static void diff_avx512_nt(const float *restrict x, float *restrict out,
                           size_t lo, size_t hi) {
    size_t i = lo;
    for (; i < hi && ((uintptr_t)(out + i) & 63u); i++)
        out[i] = x[i + 1] - x[i];
    for (; i + 16 <= hi; i += 16) {
        __m512 a = _mm512_loadu_ps(x + i);
        __m512 b = _mm512_loadu_ps(x + i + 1);
        _mm512_stream_ps(out + i, _mm512_sub_ps(b, a));
    }
    _mm_sfence();
    for (; i < hi; i++) out[i] = x[i + 1] - x[i];
}

/* ---------------- 运行时派发 ---------------- */

typedef void (*t2_diff_fn)(const float *, float *, size_t, size_t);

enum { T2_USE_SCALAR = 1, T2_USE_AVX2 = 2, T2_USE_AVX512 = 3 };

static int t2_isa(void) {
    static int cached;                  /* 0 = 未检测，只写一次 */
    int v = __atomic_load_n(&cached, __ATOMIC_RELAXED);
    if (v) return v;
    __builtin_cpu_init();
    if (__builtin_cpu_supports("avx512f")) v = T2_USE_AVX512;
    else if (__builtin_cpu_supports("avx2")) v = T2_USE_AVX2;
    else v = T2_USE_SCALAR;
    __atomic_store_n(&cached, v, __ATOMIC_RELAXED);
    return v;
}

static void diff_single_isa(int isa, const float *restrict x,
                            float *restrict out, size_t lo, size_t hi) {
    switch (isa) {
    case T2_USE_AVX512: diff_avx512_cached(x, out, lo, hi); break;
    case T2_USE_AVX2:   diff_avx2_cached(x, out, lo, hi);   break;
    default:            diff_scalar(x, out, lo, hi);        break;
    }
}

static void diff_nt_isa(int isa, const float *restrict x,
                        float *restrict out, size_t lo, size_t hi) {
    switch (isa) {
    case T2_USE_AVX512: diff_avx512_nt(x, out, lo, hi); break;
    case T2_USE_AVX2:   diff_avx2_nt(x, out, lo, hi);   break;
    default:            diff_scalar(x, out, lo, hi);    break;
    }
}

static void *range_worker(void *p) {
    t2_diff_range *r = (t2_diff_range *)p;
    diff_nt_isa(r->isa, r->x, r->out, r->lo, r->hi);
    return NULL;
}

/* 超过这个元素数才值得上 NT store + 多线程（约 32 MB） */
#define T2_NT_THRESHOLD   (8u << 20)
/* 每个线程至少分到这么多元素 */
#define T2_MIN_PER_THREAD (1u << 19)
#define T2_MAX_THREADS    16
#define T2_MAX_JOBS       64

void t2_diff_axis(const float *restrict x, float *restrict out, size_t n) {
    if (n < 2) return;
    size_t m = n - 1;
    int isa = t2_isa();

    if (m < T2_NT_THRESHOLD) {
        diff_single_isa(isa, x, out, 0, m);
        return;
    }

    long online = sysconf(_SC_NPROCESSORS_ONLN);
    unsigned hw = online > 1 ? (unsigned)online : 1;
    unsigned want = (unsigned)(m / T2_MIN_PER_THREAD);
    if (want > hw)          want = hw;
    if (want > T2_MAX_THREADS) want = T2_MAX_THREADS;
    if (want < 2) {
        diff_nt_isa(isa, x, out, 0, m);
        return;
    }

    pthread_t tid[T2_MAX_JOBS];
    t2_diff_range jobs[T2_MAX_JOBS];
    unsigned char live[T2_MAX_JOBS];
    size_t chunk = (m + want - 1) / want;
    unsigned started = 0;

    for (unsigned t = 0; t < want; t++) {
        size_t lo = (size_t)t * chunk;
        if (lo >= m) break;
        size_t hi = lo + chunk;
        if (hi > m) hi = m;
        jobs[t] = (t2_diff_range){x, out, lo, hi, isa};
        live[t] = 0;
        if (pthread_create(&tid[t], NULL, range_worker, &jobs[t]) != 0) {
            diff_nt_isa(isa, x, out, lo, hi);   /* 线程起不来就就地算 */
            continue;
        }
        live[t] = 1;
        started++;
    }
    if (started == 0) return;          /* 全部就地算完了 */
    for (unsigned t = 0; t < want; t++) {
        if ((size_t)t * chunk >= m) break;
        if (!live[t]) continue;
        pthread_join(tid[t], NULL);
    }
}
