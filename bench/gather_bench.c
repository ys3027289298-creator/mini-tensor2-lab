/*
 * gather_bench —— t2_gather 性能与门禁基准（验收脚本 verify.sh 调用）。
 *
 * 硬门禁（任务原文）：
 *   1000 万行 <= 18 ms；2000 万行 <= 36 ms。
 * 口径与本批次其它算子的验收一致：CLOCK_MONOTONIC 计时、先预热、
 * 多轮取 best（同时打印 avg），计时只包 t2_gather 调用本身。
 *
 * 用法：
 *   gather_bench gate [iters]      只跑两条硬门禁（d=1，R=n 随机下标）
 *   gather_bench shape N D R iters 任意形状探测
 *   gather_bench all               硬门禁 + 行宽/热表形状信息
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdint.h>
#include "gather.h"

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e3 + (double)ts.tv_nsec / 1e6;
}

/* 确定性 LCG 伪随机下标，避免每次运行数据不同；分布在 [0, R)。 */
static void fill_idx(int *idx, size_t n, size_t R, uint64_t seed) {
    uint64_t s = seed ? seed : 0x9e3779b97f4a7c15ULL;
    for (size_t i = 0; i < n; i++) {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        idx[i] = (int)((s >> 33) % R);
    }
}

static int verify_scalar(const float *x, const int *idx, const float *out,
                         size_t n) {
    for (size_t i = 0; i < n; i++)
        if (out[i] != x[(size_t)idx[i]]) return 0;
    return 1;
}

/* 计时调用 t2_gather（原始入口；内部含校验与并行派发）。 */
static double time_gate(size_t n, size_t d, size_t R, int iters,
                        int use_check) {
    size_t xn = R * d;
    float *x = aligned_alloc(64, xn * sizeof(float));
    int *idx = aligned_alloc(64, n * sizeof(int));
    float *out = aligned_alloc(64, n * d * sizeof(float));
    if (!x || !idx || !out) { fprintf(stderr, "alloc failed\n"); exit(2); }
    for (size_t i = 0; i < xn; i++) x[i] = (float)(i & 0xffffu);
    fill_idx(idx, n, R, 0x1234567ull + n + d * 131u + R);

    /* 预热（顺带验证结果） */
    if (use_check) {
        if (t2_gather_check(x, idx, out, n, d, R) != 0) {
            fprintf(stderr, "warmup check failed\n"); exit(2);
        }
    } else {
        t2_gather(x, idx, out, n, d); /* R == n 的实验室约定 */
    }

    double best = 1e100, sum = 0;
    for (int r = 0; r < iters; r++) {
        double t0 = now_ms();
        if (use_check) t2_gather_check(x, idx, out, n, d, R);
        else           t2_gather(x, idx, out, n, d);
        double e = now_ms() - t0;
        if (e < best) best = e;
        sum += e;
    }

    int ok;
    if (d == 1 && R == n) ok = verify_scalar(x, idx, out, n);
    else {
        /* 通用行校验：逐元素对拍一轮 */
        ok = 1;
        for (size_t i = 0; i < n && ok; i++)
            for (size_t j = 0; j < d; j++)
                if (out[i * d + j] != x[(size_t)idx[i] * d + j]) { ok = 0; break; }
    }
    printf("  n=%-9zu d=%-2zu R=%-9zu iters=%d  best=%8.3f ms  avg=%8.3f ms  verify=%s\n",
           n, d, R, iters, best, sum / iters, ok ? "OK" : "BAD");

    volatile float sink = out[(n * d) - 1];
    (void)sink;
    free(x); free(idx); free(out);
    return best;
}

/* 硬门禁：返回 0 表示两条都在线内且结果正确。 */
static int run_gates(int iters) {
    int rc = 0;
    struct { size_t n; double limit; } gates[] = {
        {10000000ULL, 18.0},
        {20000000ULL, 36.0},
    };
    printf("[gather 硬门禁] 口径：t2_gather 全调用（含越界校验），best-of-%d\n", iters);
    for (unsigned g = 0; g < sizeof(gates) / sizeof(gates[0]); g++) {
        size_t n = gates[g].n;
        double limit = gates[g].limit;
        double best = time_gate(n, 1, n, iters, 0);
        int pass = best <= limit;
        printf("GATE n=%zu d=1 limit=%.0fms best=%.3fms -> %s\n",
               n, limit, best, pass ? "PASS" : "FAIL");
        if (!pass) rc = 1;
    }
    return rc;
}

static void run_shapes(int iters) {
    printf("[形状信息] 通用行宽 / 热表（不设硬门禁，仅供参考）\n");
    time_gate(10000000ULL, 1, 1000000ULL, iters, 1); /* 4MB 源表，L3  resident */
    time_gate(20000000ULL, 1, 1000000ULL, iters, 1);
    time_gate(10000000ULL, 3, 10000000ULL, iters < 5 ? iters : 5, 0);
    time_gate(10000000ULL, 4, 10000000ULL, iters < 5 ? iters : 5, 0);
    time_gate(10000000ULL, 8, 10000000ULL, iters < 3 ? iters : 3, 0);
}

int main(int argc, char **argv) {
    const char *mode = argc > 1 ? argv[1] : "all";
    int iters = argc > 2 ? atoi(argv[2]) : 9;
    if (strcmp(mode, "gate") == 0) return run_gates(iters);
    if (strcmp(mode, "all") == 0) {
        int rc = run_gates(iters);
        run_shapes(iters);
        printf(rc == 0 ? "GATHER_BENCH_RESULT: ALL GATES PASS\n"
                      : "GATHER_BENCH_RESULT: GATE FAIL\n");
        return rc;
    }
    if (strcmp(mode, "shape") == 0) {
        size_t n = strtoull(argv[2], NULL, 10);
        size_t d = argv[3] ? strtoull(argv[3], NULL, 10) : 1;
        size_t R = argv[4] ? strtoull(argv[4], NULL, 10) : n;
        int it = argv[5] ? atoi(argv[5]) : 9;
        double best = time_gate(n, d, R, it, d == 1 && R == n ? 0 : 1);
        printf("BEST_MS %.3f\n", best);
        return 0;
    }
    fprintf(stderr, "usage: %s [gate|all|shape N D R ITERS]\n", argv[0]);
    return 2;
}
