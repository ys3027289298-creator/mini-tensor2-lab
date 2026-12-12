#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "scatter.h"

/* 参考语义：逐个覆盖，重复下标留最后写入的值 */
static void ref_scatter(const float *x, const int *idx, float *out,
                        size_t n, size_t d) {
    for (size_t i = 0; i < n; i++)
        for (size_t j = 0; j < d; j++)
            out[(size_t)idx[i] * d + j] = x[i * d + j];
}

static int eq_rows(const float *a, const float *b, size_t m, size_t d) {
    for (size_t k = 0; k < m * d; k++)
        if (a[k] != b[k]) return 0;
    return 1;
}

/* 条件 2/3/4：重复下标、未命中行保留、与逐个覆盖一致 */
static int test_correctness(void) {
    const size_t M = 5, D = 3, N = 6;
    float x[18];
    for (size_t i = 0; i < N; i++)
        for (size_t j = 0; j < D; j++) x[i * D + j] = (float)(i * 10 + j);

    /* 下标有重复（1 出现三次，4 没出现）*/
    int idx[6] = {3, 1, 1, 0, 1, 2};

    float got[15], want[15];
    for (size_t k = 0; k < M * D; k++) { got[k] = -1.0f; want[k] = -1.0f; }

    t2_scatter(x, idx, got, N, D);
    ref_scatter(x, idx, want, N, D);

    if (!eq_rows(got, want, M, D)) {
        printf("scatter: FAIL 与逐个覆盖结果不一致\n");
        return 1;
    }
    /* 未命中的第 4 行保留原值 */
    for (size_t j = 0; j < D; j++)
        if (got[4 * D + j] != -1.0f) {
            printf("scatter: FAIL 未命中行被改动\n");
            return 1;
        }
    /* 重复下标处留下的是最后写入（i=4 的那行）*/
    if (got[1 * D] != 40.0f) {
        printf("scatter: FAIL 重复下标未保留最后写入，got %g want 40\n",
               got[1 * D]);
        return 1;
    }

    /* 下标全不同：输出行数与输入相同，逐行对应 */
    int idx2[5] = {4, 2, 0, 3, 1};
    float x2[15], got2[15], want2[15];
    for (size_t k = 0; k < M * D; k++) {
        x2[k] = (float)k + 1.0f;
        got2[k] = -9.0f;
        want2[k] = -9.0f;
    }
    t2_scatter(x2, idx2, got2, M, D);
    ref_scatter(x2, idx2, want2, M, D);
    if (!eq_rows(got2, want2, M, D)) {
        printf("scatter: FAIL 全不同下标结果与逐个覆盖不一致\n");
        return 1;
    }

    /* 条件 1：写回前后行数相同 —— 写回只覆盖既有行，不增删行。
     * 用哨兵把缓冲两端围住，确认只动 M 行、不越界、不少行。 */
    size_t cap = M * D + 2;
    float *guard = malloc(cap * sizeof(float));
    guard[0] = 12345.0f;
    guard[cap - 1] = 12345.0f;
    float *o3 = guard + 1;
    for (size_t k = 0; k < M * D; k++) o3[k] = 7.0f;
    t2_scatter(x2, idx2, o3, M, D);
    if (guard[0] != 12345.0f || guard[cap - 1] != 12345.0f) {
        printf("scatter: FAIL 越界写，行数对不上\n");
        free(guard);
        return 1;
    }
    free(guard);

    printf("scatter: 正确性通过（行数不变/重复留后写/未命中保留/与逐个覆盖一致）\n");
    return 0;
}

/* 随机 fuzz：多种行宽（含特化的 d=1 与通用路径），下标刻意制造重复，
 * 每次都与逐个覆盖的参考实现逐元素比对 */
static int test_fuzz(void) {
    srand(20261212);
    const size_t dims[] = {1, 2, 3, 4, 7};
    for (size_t t = 0; t < sizeof(dims) / sizeof(dims[0]); t++) {
        size_t d = dims[t];
        for (int round = 0; round < 50; round++) {
            size_t m = 1 + (size_t)(rand() % 64);
            size_t n = 1 + (size_t)(rand() % (m * 3));
            float *x = malloc(n * d * sizeof(float));
            int *idx = malloc(n * sizeof(int));
            float *got = malloc(m * d * sizeof(float));
            float *want = malloc(m * d * sizeof(float));
            if (!x || !idx || !got || !want) {
                free(x); free(idx); free(got); free(want);
                printf("scatter: FAIL fuzz 内存不足\n");
                return 1;
            }
            for (size_t k = 0; k < n * d; k++)
                x[k] = (float)((rand() % 2000) - 1000);
            for (size_t i = 0; i < n; i++) idx[i] = rand() % (int)m;
            for (size_t k = 0; k < m * d; k++) { got[k] = -777.0f; want[k] = -777.0f; }

            t2_scatter(x, idx, got, n, d);
            ref_scatter(x, idx, want, n, d);
            if (!eq_rows(got, want, m, d)) {
                printf("scatter: FAIL fuzz d=%zu m=%zu n=%zu round=%d\n",
                       d, m, n, round);
                free(x); free(idx); free(got); free(want);
                return 1;
            }
            free(x); free(idx); free(got); free(want);
        }
    }
    printf("scatter: fuzz 通过（d=1/2/3/4/7，含重复下标）\n");
    return 0;
}

/* 条件 5：2000 万行 <= 34ms，4000 万行 <= 68ms（d=1，热路径取多次最优） */
static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static int bench(size_t n, double limit_ms) {
    float *x = malloc(n * sizeof(float));
    int *idx = malloc(n * sizeof(int));
    float *out = malloc(n * sizeof(float));
    if (!x || !idx || !out) {
        free(x); free(idx); free(out);
        printf("scatter: 跳过 %zu 行基准（内存不足）\n", n);
        return 0;
    }
    for (size_t i = 0; i < n; i++) { x[i] = (float)i; idx[i] = (int)i; }

    double best = 1e9;
    for (int r = 0; r < 5; r++) {
        memset(out, 0, n * sizeof(float));
        double t0 = now_ms();
        t2_scatter(x, idx, out, n, 1);
        double e = now_ms() - t0;
        if (e < best) best = e;
    }

    int ok = 1;
    for (size_t i = 0; i < n; i++)
        if (out[i] != (float)i) { ok = 0; break; }
    (void)limit_ms; /* sanitizer 构建不使用门槛 */

#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_UNDEFINED__)
    /* 插桩构建只看正确性与内存安全，耗时不代表真实性能，不卡门槛 */
    printf("scatter: %10zu 行 %7.2f ms（sanitizer 构建，跳过性能门槛）%s\n",
           n, best, ok ? "" : " 数值FAIL");
    free(x); free(idx); free(out);
    return ok ? 0 : 1;
#else
    printf("scatter: %10zu 行 %7.2f ms（上限 %.0f ms）%s%s\n",
           n, best, limit_ms, best <= limit_ms ? "性能OK" : "性能FAIL",
           ok ? "" : " 数值FAIL");
    free(x); free(idx); free(out);
    return (best <= limit_ms && ok) ? 0 : 1;
#endif
}

int main(void) {
    if (test_correctness() != 0) return 1;
    if (test_fuzz() != 0) return 1;
    int rc = 0;
    rc |= bench(20000000, 34.0);
    rc |= bench(40000000, 68.0);
    if (rc == 0) printf("scatter: ALL PASS\n");
    return rc;
}
