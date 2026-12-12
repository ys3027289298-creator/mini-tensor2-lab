/* 题面五条验收的可复现验证程序（不属于 Makefile 的 tests/test_*.c 通配）。
 *
 * 编译并运行（在仓库根目录）：
 *   gcc -O2 -std=c11 -Wall -Wextra -Iinclude \
 *       verify_argmin.c src/argmin_axis.c -lm -o /tmp/verify_argmin && /tmp/verify_argmin
 *
 * 前五组正确性对应题面逐条描述；最后两组是题面给出的性能门：
 *   1) 1.2 亿行四列，最优一次不超过 550 毫秒；
 *   2) 2.4 亿行四列，最优一次不超过 1.1 亿微秒（即 110 秒）。
 * 计时前预热并触页，取多次计时的最优值，排除分配/缺页与调度噪声。
 */
#define _POSIX_C_SOURCE 200809L
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "argmin_axis.h"

static int g_fail = 0;

#define CHECK(cond, ...) do { \
    if (!(cond)) { printf("FAIL: " __VA_ARGS__); printf("\n"); g_fail++; } \
} while (0)

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1.0e6;
}

static int ref_argmin(const float *r, size_t c) {
    size_t at = 0;
    float best = r[0];
    for (size_t j = 1; j < c; j++)
        if (r[j] < best) { best = r[j]; at = j; }
    return (int)at;
}

static void expect_vec(const char *name, const float *x, size_t n, size_t c, const int *want) {
    int *got = malloc(n * sizeof(int));
    t2_argmin_axis(x, got, n, c);
    for (size_t i = 0; i < n; i++)
        if (got[i] != want[i]) {
            printf("FAIL %s 行 %zu: got %d want %d\n", name, i, got[i], want[i]);
            g_fail++;
        }
    free(got);
    printf("correctness %-22s n=%zu c=%zu %s\n", name, n, c, g_fail ? "FAIL" : "ok");
}

static uint64_t rng = 0x9e3779b97f4a7c15ULL;
static float rand_float(void) {
    uint64_t x = rng;
    x ^= x << 13; x ^= x >> 7; x ^= x << 17;
    rng = x;
    return (float)(x % 100000) / 100.0f;
}

static void correctness(void) {
    /* 第 2 样：五行四列 -> 零列、零列、三列、零列、零列。 */
    float m20[20] = {
        1, 4, 3, 2,
        0.5f, 9, 8, 7,
        4, 3, 2, 1,
        -5, 1, 2, 3,
        0, 5, 4, 3
    };
    int want5[5] = {0, 0, 3, 0, 0};
    expect_vec("five-rows-[0,0,3,0,0]", m20, 5, 4, want5);

    /* 第 1 样：采样矩阵第三行最小值在零基一列。 */
    float m1[20] = {
        4, 3, 2, 1,
        8, 6, 4, 2,
        5, 1, 4, 3,
        9, 7, 5, 3,
        6, 5, 4, 3
    };
    int want1[5] = {3, 3, 1, 3, 3};
    expect_vec("third-row-at-col1", m1, 5, 4, want1);

    /* 叙事复现矩阵：四行降序、第三行升序；修复后第三行应在零列。 */
    float mnarr[20] = {
        4, 3, 2, 1,
        8, 6, 4, 2,
        1, 2, 3, 4,
        9, 7, 5, 3,
        6, 5, 4, 3
    };
    int wantn[5] = {3, 3, 0, 3, 3};
    expect_vec("four-desc-one-asc", mnarr, 5, 4, wantn);

    /* 第 3 样：两行全相同 -> 零列；并列最小值取最左。 */
    float eq[8] = {2, 2, 2, 2, 2, 2, 2, 2};
    int wanteq[2] = {0, 0};
    expect_vec("identical-two-rows", eq, 2, 4, wanteq);
    float tie[12] = {3, 1, 1, 2, 5, 5, 5, 5, 0, 2, 0, 3};
    int wanttie[3] = {1, 0, 0};
    expect_vec("tie-first-index", tie, 3, 4, wanttie);

    /* 第 4 样：单列矩阵任意行数 -> 全零。 */
    const size_t ns[] = {1, 2, 5, 1000, 100000};
    for (unsigned k = 0; k < sizeof(ns) / sizeof(ns[0]); k++) {
        size_t n = ns[k];
        float *x = malloc(n * sizeof(float));
        int *o = malloc(n * sizeof(int));
        for (size_t i = 0; i < n; i++) x[i] = rand_float();
        t2_argmin_axis(x, o, n, 1);
        int bad = 0;
        for (size_t i = 0; i < n; i++) if (o[i] != 0) { bad = 1; break; }
        CHECK(!bad, "single-column n=%zu", n);
        printf("correctness %-22s n=%-7zu c=1 %s\n", "single-column", n, bad ? "FAIL" : "ok");
        free(x); free(o);
    }

    /* 仓库原测试矩阵。 */
    float repo[6] = {3, 1, 2, 9, 8, 7};
    int wantrepo[2] = {1, 2};
    expect_vec("repo-2x3", repo, 2, 3, wantrepo);

    /* 随机差分 + c==4 行数尾部边界。 */
    for (int trial = 0; trial < 500; trial++) {
        size_t c = 1 + (size_t)(rng % 10);
        size_t n = 1 + (size_t)((rng >> 7) % 40);
        float *x = malloc(n * c * sizeof(float));
        int *o = malloc(n * sizeof(int));
        for (size_t k = 0; k < n * c; k++)
            x[k] = ((rng & 3) == 0) ? (float)(k % 7) : rand_float();
        t2_argmin_axis(x, o, n, c);
        for (size_t i = 0; i < n; i++)
            CHECK(o[i] == ref_argmin(x + i*c, c), "fuzz trial=%d n=%zu c=%zu row=%zu",
                  trial, n, c, i);
        free(x); free(o);
        if (g_fail > 10) break;
    }
    printf("correctness %-22s -> %s\n", "random-differential", g_fail ? "FAIL" : "ok");
}

/* 填充一个确定性的混合模式：行内顺序各异，避免性能只在单一数据分布上成立。 */
static void fill_data(float *x, size_t n, size_t c) {
    size_t total = n * c;
    for (size_t k = 0; k < total; k++)
        x[k] = (float)((k * 7u + (k >> 3) * 13u + (unsigned)(k % 97)) % 1000u);
}

static int verify_big(const float *x, int *o, size_t n, size_t c) {
    t2_argmin_axis(x, o, n, c);
    size_t bad = 0;
    for (size_t i = 0; i < n; i++)
        if (o[i] != ref_argmin(x + i*c, c)) {
            if (bad < 3) printf("  big verify row %zu got %d want %d\n", i, o[i],
                                ref_argmin(x + i*c, c));
            bad++;
        }
    return bad == 0;
}

static void perf_gate(size_t n, size_t c, int runs, double limit_ms, const char *label) {
    size_t total = n * c;
    float *x = aligned_alloc(64, ((total * sizeof(float) + 63) / 64) * 64);
    int *o = aligned_alloc(64, ((n * sizeof(int) + 63) / 64) * 64);
    if (!x || !o) { printf("perf %s: alloc failed\n", label); g_fail++; free(x); free(o); return; }
    fill_data(x, n, c);
    if (!verify_big(x, o, n, c)) { printf("perf %s: data mismatch\n", label); g_fail++; }

    t2_argmin_axis(x, o, n, c);                 /* 预热 + 触页 */
    volatile int sink = 0;
    double best = 1.0e100, first = 0;
    for (int r = 0; r < runs; r++) {
        double t0 = now_ms();
        t2_argmin_axis(x, o, n, c);
        double d = now_ms() - t0;
        if (r == 0) first = d;
        if (d < best) best = d;
        sink += o[(size_t)r % n];
    }
    double best_us = best * 1000.0;
    int ok = best <= limit_ms;
    printf("perf %-10s n=%-10zu c=%zu runs=%d first=%8.3f ms best=%8.3f ms (%12.0f us) "
           "limit=%.0f ms -> %s (sink=%d)\n",
           label, n, c, runs, first, best, best_us, limit_ms, ok ? "PASS" : "FAIL", (int)sink);
    if (!ok) g_fail++;
    free(x); free(o);
}

int main(void) {
    correctness();
    if (g_fail == 0) {
        /* 第 5 样，第一档：1.2 亿行 <= 550 毫秒（取 5 次最优）。 */
        perf_gate(120000000UL, 4, 5, 550.0, "120M/550ms");
        /* 第 5 样，第二档：2.4 亿行 <= 1.1 亿微秒 = 110000 ms（取 3 次最优）。 */
        perf_gate(240000000UL, 4, 3, 110000.0, "240M/110M-us");
    }
    printf("\nverify_argmin: %s (failures=%d)\n", g_fail ? "FAILED" : "ALL GATES PASSED", g_fail);
    return g_fail ? 1 : 0;
}
