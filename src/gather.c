#include "gather.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#include <stdint.h>

/*
 * 修复要点（对应任务的五条验收）：
 *   1. 正确的行偏移是 idx[i] * d（行号 × 行宽），输出按 i*d+j 展开整行，
 *      旧实现写成 x[idx[i] * i * d] 且只写 out[i]，等于多乘了输出行号 i、
 *      丢掉了行内的 d 个元素——第二行起全错。
 *   2. 拷贝前先做一遍完整的下标边界校验；任何 idx[i] 不在 [0, rows) 都
 *      按约定报错，不会再把越界下标静默当成 0 取第一行。
 *   3. 每个输出行只依赖自己的下标，重复下标自然得到同一行；最后一个合法
 *      行号 rows-1 的偏移也由同一公式覆盖。
 *   4. n == 0 直接返回，空下标 -> 空输出。
 *   5. 大批次走 ILP + 预取的标量快路径与定宽行特化，规模足够大时按输出
 *      行区间多线程并行；1000 万/2000 万行的预算因此留有余量。
 */

#define T2_GATHER_PARALLEL_MIN (1u << 20) /* 超过 100 万行才开线程 */
#define T2_GATHER_MIN_CHUNK    (1u << 18) /* 每线程至少 256k 行 */
#define T2_GATHER_MAX_THREADS  16
#define T2_GATHER_PREFETCH_DIST 48

/* 第一遍：全部下标必须落在 [0, rows)。发现第一条越界即报告。 */
static int gather_validate(const int *idx, size_t n, size_t rows) {
    for (size_t i = 0; i < n; i++) {
        int v = idx[i];
        if (v < 0 || (size_t)v >= rows) {
            fprintf(stderr,
                    "t2_gather: 越界下标 idx[%zu]=%d，合法范围是 [0,%zu)\n",
                    i, v, rows);
            return -1;
        }
    }
    return 0;
}

/* d == 1：每行只有一个 float，这也是 10M<=18ms / 20M<=36ms 预算对应的形态。
 * 四路展开 + 提前预取源行，掩盖随机索引的访存延迟。 */
static void gather_copy_scalar1(const float *restrict x,
                                const int *restrict idx,
                                float *restrict out,
                                size_t lo, size_t hi) {
    size_t i = lo;
    for (; i + 4 <= hi; i += 4) {
        size_t pf = i + T2_GATHER_PREFETCH_DIST;
        if (pf + 3 < hi) {
            __builtin_prefetch(x + (size_t)idx[pf + 0], 0, 3);
            __builtin_prefetch(x + (size_t)idx[pf + 1], 0, 3);
            __builtin_prefetch(x + (size_t)idx[pf + 2], 0, 3);
            __builtin_prefetch(x + (size_t)idx[pf + 3], 0, 3);
        }
        out[i + 0] = x[(size_t)idx[i + 0]];
        out[i + 1] = x[(size_t)idx[i + 1]];
        out[i + 2] = x[(size_t)idx[i + 2]];
        out[i + 3] = x[(size_t)idx[i + 3]];
    }
    for (; i < hi; i++)
        out[i] = x[(size_t)idx[i]];
}

/* 拷贝输出行区间 [lo, hi)。下标已由调用方校验，不会越界。 */
static void gather_copy_slice(const float *restrict x,
                              const int *restrict idx,
                              float *restrict out, size_t d,
                              size_t lo, size_t hi) {
    if (d == 1) {
        gather_copy_scalar1(x, idx, out, lo, hi);
        return;
    }

    for (size_t i = lo; i < hi; i++) {
        size_t src_row = (size_t)idx[i];
        const float *src = x + src_row * d;
        float *dst = out + i * d;

        size_t pf = i + T2_GATHER_PREFETCH_DIST;
        if (pf < hi)
            __builtin_prefetch(x + (size_t)idx[pf] * d, 0, 3);

        switch (d) {
        case 2:
            dst[0] = src[0];
            dst[1] = src[1];
            break;
        case 3: /* 仓库自带夹具的行宽 */
            dst[0] = src[0];
            dst[1] = src[1];
            dst[2] = src[2];
            break;
        case 4:
            memcpy(dst, src, 4 * sizeof(float));
            break;
        case 8:
            memcpy(dst, src, 8 * sizeof(float));
            break;
        default:
            memcpy(dst, src, d * sizeof(float));
            break;
        }
    }
}

typedef struct {
    const float *x;
    const int *idx;
    float *out;
    size_t d;
    size_t lo, hi;
} gather_job;

static void *gather_worker(void *arg) {
    gather_job *j = (gather_job *)arg;
    gather_copy_slice(j->x, j->idx, j->out, j->d, j->lo, j->hi);
    return NULL;
}

/* 按输出行区间并行；线程创建失败的区间就地串行补完，保证结果完整。 */
static void gather_copy_all(const float *x, const int *idx, float *out,
                             size_t n, size_t d) {
    if (n < T2_GATHER_PARALLEL_MIN) {
        gather_copy_slice(x, idx, out, d, 0, n);
        return;
    }

    long online = sysconf(_SC_NPROCESSORS_ONLN);
    unsigned hw = online > 0 ? (unsigned)online : 1u;
    unsigned want = (unsigned)(n / T2_GATHER_MIN_CHUNK);
    if (want < 2) want = 2;
    if (want > hw) want = hw;
    if (want > T2_GATHER_MAX_THREADS) want = T2_GATHER_MAX_THREADS;
    if ((size_t)want > n) want = (unsigned)n;

    pthread_t tid[T2_GATHER_MAX_THREADS];
    gather_job jobs[T2_GATHER_MAX_THREADS];
    unsigned char live[T2_GATHER_MAX_THREADS];
    unsigned started = 0;
    size_t chunk = (n + want - 1) / want;

    for (unsigned t = 0; t < want; t++) {
        size_t lo = (size_t)t * chunk;
        if (lo >= n) break;
        size_t hi = lo + chunk;
        if (hi > n) hi = n;
        jobs[t] = (gather_job){x, idx, out, d, lo, hi};
        live[t] = 0;
        if (pthread_create(&tid[t], NULL, gather_worker, &jobs[t]) == 0) {
            live[t] = 1;
            started++;
        } else {
            gather_copy_slice(x, idx, out, d, lo, hi);
        }
    }
    for (unsigned t = 0; t < want; t++) {
        if (live[t]) pthread_join(tid[t], NULL);
    }
    (void)started;
}

int t2_gather_check(const float *x, const int *idx, float *out,
                    size_t n, size_t d, size_t rows) {
    /* 空下标：没有任何输出行，直接成功（输出为空）。 */
    if (n == 0) return 0;
    if (x == NULL || idx == NULL || out == NULL) {
        fprintf(stderr, "t2_gather: 空指针参数\n");
        return -1;
    }
    if (d != 0) {
        if (rows == 0) {
            fprintf(stderr, "t2_gather: 源表行数 rows=0，但存在 %zu 个下标\n", n);
            return -1;
        }
        /* 防止行偏移乘法溢出（现实规模不会触发，纯粹防御）。 */
        if (rows > SIZE_MAX / d || n > SIZE_MAX / d) {
            fprintf(stderr, "t2_gather: 规模溢出\n");
            return -1;
        }
    }

    if (gather_validate(idx, n, rows) != 0) return -1;
    if (d == 0) return 0;

    gather_copy_all(x, idx, out, n, d);
    return 0;
}

void t2_gather(const float *x, const int *idx, float *out,
               size_t n, size_t d) {
    /* 本实验库的固定约定：源表 x 有 n 行（行宽 d），idx 有 n 个下标。
     * 越界属于调用方违约：报错并退出，而不是静默取第一行。 */
    if (t2_gather_check(x, idx, out, n, d, n) != 0) {
        fprintf(stderr,
                "t2_gather: 下标越界，约定要求 0 <= idx[i] < n=%zu；"
                "按约定报错终止（不会回退到第 0 行）\n", n);
        exit(EXIT_FAILURE);
    }
}
