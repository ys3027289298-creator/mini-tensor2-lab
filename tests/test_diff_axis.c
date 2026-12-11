#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "diff_axis.h"

static int fails = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("diff: FAIL %s\n", msg); fails++; } } while (0)

/* 1+2: 输出个数为 n-1，且每一位等于后一个减前一个；写在 n-1 之外即越界 */
static void test_values(void) {
    enum { N = 10 };
    float x[N] = {1, 3, 6, 10, 15, 21, 28, 36, 45, 55};
    /* 多留一格并填哨兵，任何越界写都会破坏它 */
    float o[N + 1];
    for (int i = 0; i <= N; i++) o[i] = 12345.0f;

    t2_diff_axis(x, o, N);

    for (int i = 0; i < N - 1; i++) {
        float want = x[i + 1] - x[i];
        CHECK(o[i] == want, "value mismatch");
    }
    CHECK(o[N - 1] == 12345.0f, "wrote past n-1 (越界)");
    CHECK(o[N] == 12345.0f, "wrote past n-1 (越界)");

    float want[N - 1] = {2, 3, 4, 5, 6, 7, 8, 9, 10};
    CHECK(memcmp(o, want, sizeof want) == 0, "sequence 2 3 4 5 6 7 8 9 10");
}

/* 3: 全部相同 -> 全零 */
static void test_all_equal(void) {
    enum { N = 7 };
    float x[N], o[N];
    for (int i = 0; i < N; i++) x[i] = 4.25f;
    for (int i = 0; i < N; i++) o[i] = 99.0f;
    t2_diff_axis(x, o, N);
    for (int i = 0; i < N - 1; i++) CHECK(o[i] == 0.0f, "all-equal not zero");
}

/* 4: 只有两个数 -> 输出一个值 */
static void test_two_elements(void) {
    float x[2] = {5.0f, 11.0f};
    float o[2] = {77.0f, 77.0f};
    t2_diff_axis(x, o, 2);
    CHECK(o[0] == 6.0f, "two elements wrong");
    CHECK(o[1] == 77.0f, "two elements wrote past one output");
}

/* n < 2 没有输出，不能写 */
static void test_degenerate(void) {
    float o[2] = {77.0f, 77.0f};
    float x1[1] = {3.0f};
    t2_diff_axis(x1, o, 0);
    t2_diff_axis(x1, o, 1);
    CHECK(o[0] == 77.0f && o[1] == 77.0f, "n<2 wrote output");
}

/* 5: 两亿个数 < 47 毫秒（release 构建默认开启；ASan 下因插桩过慢自动跳过） */
#ifndef __SANITIZE_ADDRESS__
static double bench(size_t n) {
    float *x = malloc(n * sizeof *x);
    float *o = malloc(n * sizeof *o);
    if (!x || !o) { free(x); free(o); return -1.0; }
    for (size_t i = 0; i < n; i++) x[i] = (float)(i % 1024);

    t2_diff_axis(x, o, n); /* warm up */

    double best = 1e9;
    for (int r = 0; r < 7; r++) {
        struct timespec a, b;
        clock_gettime(CLOCK_MONOTONIC, &a);
        t2_diff_axis(x, o, n);
        clock_gettime(CLOCK_MONOTONIC, &b);
        double ms = (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6;
        if (ms < best) best = ms;
    }
    /* 防止编译器/分配器把结果当成死代码 */
    volatile float sink = o[n - 2];
    (void)sink;
    free(x);
    free(o);
    return best;
}
#endif

int main(void) {
    test_values();
    test_all_equal();
    test_two_elements();
    test_degenerate();

#ifndef __SANITIZE_ADDRESS__
    /* 插桩构建测不出真实性能，跳过；其余构建都要求满足 47 ms */
    double ms = bench(200000000UL);
    printf("diff: 200M -> %.2f ms (limit 47)\n", ms);
    CHECK(ms >= 0 && ms < 47.0, "200M over 47 ms");
#endif

    if (fails == 0) printf("diff: OK\n");
    return fails ? 1 : 0;
}
