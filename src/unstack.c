#include "unstack.h"

#include <stdint.h>
#include <unistd.h>
#include <pthread.h>

/*
 * 按列把一个行主序矩阵拆成前后两段：
 *   c1 = (cols + 1) / 2 列进 a（奇数列时第一段多占一列），
 *   c2 = cols - c1      列进 b。
 * 行数不变，c1 + c2 == cols，元素一个不多一个不少。
 *
 * 纯内存搬运，瓶颈是带宽而不是算力，按数据形态分三条路：
 *   - 小输入：单线程，省掉线程启停开销；
 *   - 大行 / 超大输入：AVX2 非临时存储（stream store），跳过写分配，
 *     不把输出读进缓存，省一倍读带宽，再用多线程摊到多个核上；
 *   - 窄行：非临时存储在对齐前导上得不偿失，走可缓存的向量化内核。
 * AVX2 在运行时检测，不支持时整体退回可缓存标量内核。
 */

#if defined(__GNUC__)
#pragma GCC push_options
#pragma GCC optimize("O3", "unroll-loops")
#endif

/* ---------------- 可缓存标量内核（编译器自动向量化） ---------------- */

static void unstack_cached(const float *restrict x, float *restrict a,
                           float *restrict b, size_t r0, size_t r1,
                           size_t cols, size_t c1) {
    size_t c2 = cols - c1;
    for (size_t i = r0; i < r1; i++) {
        const float *restrict s = x + i * cols;
        float *restrict aa = a + i * c1;
        float *restrict bb = b + i * c2;
        for (size_t k = 0; k < c1; k++) aa[k] = s[k];
        if (c2) {
            for (size_t k = 0; k < c2; k++) bb[k] = s[c1 + k];
        }
    }
}

#if defined(__GNUC__)
#pragma GCC pop_options
#endif

/* ---------------- AVX2 非临时存储内核 ---------------- */

#if defined(__x86_64__) || defined(__i386__)
#include <immintrin.h>

/*
 * stream 存储要求 32 字节对齐。每个目标段只在首地址恰好对齐时走
 * NT 路径，整段都不对齐时退回普通存储，保证任何分配器给出的
 * 缓冲区都能正确工作。
 */
__attribute__((target("avx2")))
static void unstack_nt(const float *restrict x, float *restrict a,
                       float *restrict b, size_t r0, size_t r1,
                       size_t cols, size_t c1) {
    size_t c2 = cols - c1;
    for (size_t i = r0; i < r1; i++) {
        const float *restrict s = x + i * cols;
        float *restrict aa = a + i * c1;
        float *restrict bb = b + i * c2;

        size_t k = 0;
        if (((uintptr_t)aa & 31u) == 0) {
            for (; k + 8 <= c1; k += 8)
                _mm256_stream_ps(aa + k, _mm256_loadu_ps(s + k));
        }
        for (; k < c1; k++) aa[k] = s[k];

        if (c2) {
            k = 0;
            if (((uintptr_t)bb & 31u) == 0) {
                for (; k + 8 <= c2; k += 8)
                    _mm256_stream_ps(bb + k,
                                     _mm256_loadu_ps(s + c1 + k));
            }
            for (; k < c2; k++) bb[k] = s[c1 + k];
        }
    }
    _mm_sfence();
}

static int t2_has_avx2(void) {
    static int cached = -1;                 /* -1 = 尚未检测 */
    if (cached < 0) {
        __builtin_cpu_init();
        cached = __builtin_cpu_supports("avx2") ? 1 : 0;
    }
    return cached;
}
#else
static int t2_has_avx2(void) { return 0; }
#endif

/* ---------------- 多线程调度 ---------------- */

#define T2_MIN_PARALLEL_ELEMS (1u << 18)    /* 26 万元素以下不值得起线程 */
#define T2_NT_MIN_ELEMS       (4u << 20)    /* 约 1600 万元素才上 NT */
#define T2_NT_MIN_COLS        16            /* 窄行 NT 的对齐前导不划算 */
#define T2_MAX_THREADS        8

typedef struct {
    const float *x;
    float *a, *b;
    size_t r0, r1, cols, c1;
    int use_nt;
} t2_unstack_job;

static void *t2_unstack_worker(void *p) {
    t2_unstack_job *j = (t2_unstack_job *)p;
#if defined(__x86_64__) || defined(__i386__)
    if (j->use_nt) {
        unstack_nt(j->x, j->a, j->b, j->r0, j->r1, j->cols, j->c1);
        return NULL;
    }
#else
    (void)j->use_nt;
#endif
    unstack_cached(j->x, j->a, j->b, j->r0, j->r1, j->cols, j->c1);
    return NULL;
}

void t2_unstack(const float *x, float *a, float *b,
                size_t rows, size_t cols) {
    if (rows == 0 || cols == 0) return;

    size_t n = rows * cols;
    size_t c1 = (cols + 1) / 2;
    int use_nt = t2_has_avx2() &&
                 n >= T2_NT_MIN_ELEMS && cols >= T2_NT_MIN_COLS;

    if (n < T2_MIN_PARALLEL_ELEMS) {
        t2_unstack_worker(&(t2_unstack_job){x, a, b, 0, rows, cols, c1,
                                            use_nt});
        return;
    }

    long online = sysconf(_SC_NPROCESSORS_ONLN);
    unsigned threads = online > 0 ? (unsigned)online : 1;
    if (threads > T2_MAX_THREADS) threads = T2_MAX_THREADS;
    if (threads > rows) threads = (unsigned)rows;
    if (threads < 2) {
        t2_unstack_worker(&(t2_unstack_job){x, a, b, 0, rows, cols, c1,
                                            use_nt});
        return;
    }

    pthread_t tid[T2_MAX_THREADS];
    t2_unstack_job jobs[T2_MAX_THREADS];
    unsigned char live[T2_MAX_THREADS];
    size_t rows_per = (rows + threads - 1) / threads;
    unsigned slots = 0;

    for (unsigned t = 0; t < threads; t++) {
        size_t r0 = t * rows_per;
        if (r0 >= rows) break;
        size_t r1 = r0 + rows_per;
        if (r1 > rows) r1 = rows;
        jobs[t] = (t2_unstack_job){x, a, b, r0, r1, cols, c1, use_nt};
        if (pthread_create(&tid[t], NULL, t2_unstack_worker,
                           &jobs[t]) != 0) {
            /* 线程起不来就就地算这一段，不参与后面的 join */
            t2_unstack_worker(&jobs[t]);
            live[t] = 0;
        } else {
            live[t] = 1;
        }
        slots++;
    }
    for (unsigned t = 0; t < slots; t++) {
        if (live[t]) pthread_join(tid[t], NULL);
    }
}
