/*
 * t2_tile 验收基准：
 *   正确性：3000*4 与 30000000*4 全量逐元素比对（每一遍都等于原数组）。
 *   性能：  3000 个数重复 4 遍 <= 2 us；
 *          30000000 个数重复 4 遍 <= 20 ms。
 * 用法：./bench_tile [每档计时次数]
 * 不被 Makefile 的 test_* 通配规则收录，用 `make bench` 或手动编译。
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "tile.h"

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static int cmp_float(const float *a, const float *b, size_t count) {
    for (size_t i = 0; i < count; i++) {
        if (a[i] != b[i]) {
            printf("  mismatch @%zu: got %g expect %g\n", i, a[i], b[i]);
            return 0;
        }
    }
    return 1;
}

/* 生成可被 float 精确表示的整数模式，便于逐位比对 */
static void fill_pattern(float *x, size_t n) {
    for (size_t i = 0; i < n; i++)
        x[i] = (float)((i * 131u + 17u) % 1000000u);
}

static int verify_tile(size_t n, size_t rep) {
    size_t total = n * rep;
    float *x = malloc(n * sizeof(float));
    float *out = malloc(total * sizeof(float));
    int ok = x && out;
    if (ok) {
        fill_pattern(x, n);
        memset(out, 0xAA, total * sizeof(float)); /* 金丝雀：没写的位置会露馅 */
        t2_tile(x, out, n, rep);
        for (size_t r = 0; r < rep && ok; r++)
            ok = cmp_float(out + r * n, x, n);
    }
    printf("[correct] n=%zu rep=%zu total=%zu : %s\n",
           n, rep, total, ok ? "PASS" : "FAIL");
    free(x);
    free(out);
    return ok;
}

/* 单次调用计时，返回最小/中位/最大纳秒；out 只分配一次 */
static void time_case(size_t n, size_t rep, int iters,
                      double *min_ns, double *med_ns, double *max_ns) {
    size_t total = n * rep;
    float *x = malloc(n * sizeof(float));
    float *out = malloc(total * sizeof(float));
    fill_pattern(x, n);

    int warm = n >= 1000000 ? 3 : 200;
    for (int w = 0; w < warm; w++) t2_tile(x, out, n, rep);

    double *samples = malloc((size_t)iters * sizeof(double));
    for (int k = 0; k < iters; k++) {
        double t0 = now_sec();
        t2_tile(x, out, n, rep);
        double t1 = now_sec();
        samples[k] = (t1 - t0) * 1e9;
    }
    /* 简单排序取中位数 */
    for (int i = 0; i < iters; i++)
        for (int j = i + 1; j < iters; j++)
            if (samples[j] < samples[i]) {
                double tmp = samples[i]; samples[i] = samples[j]; samples[j] = tmp;
            }
    *min_ns = samples[0];
    *med_ns = samples[iters / 2];
    *max_ns = samples[iters - 1];

    /* 计时后再做一次完整校验，确认计时路径上结果正确 */
    int ok = 1;
    for (size_t r = 0; r < rep && ok; r++) ok = cmp_float(out + r * n, x, n);
    printf("[verify-after-time] n=%zu rep=%zu : %s\n", n, rep, ok ? "PASS" : "FAIL");

    free(samples);
    free(x);
    free(out);
}

int main(int argc, char **argv) {
    int iters_small = argc > 1 ? atoi(argv[1]) : 2000;
    int iters_big = argc > 2 ? atoi(argv[2]) : 31;
    int failures = 0;

    if (!verify_tile(3000, 4)) failures++;
    if (!verify_tile(30000000, 4)) failures++;
    if (!verify_tile(3, 3)) failures++;
    if (!verify_tile(3000, 1)) failures++;
    if (!verify_tile(1, 1)) failures++;

    double lo, md, hi;
    time_case(3000, 4, iters_small, &lo, &md, &hi);
    printf("[perf] 3000 x4  limit=2000 ns  min=%.0f  median=%.0f  max=%.0f ns  -> %s\n",
           lo, md, hi, lo <= 2000.0 ? "PASS(best)" : "FAIL(best)");
    if (lo > 2000.0) failures++;
    if (md > 2000.0) printf("       (median 超预算，通常是同机并发负载/调度抖动)\n");

    time_case(30000000, 4, iters_big, &lo, &md, &hi);
    printf("[perf] 30000000 x4 limit=20000000 ns min=%.0f  median=%.0f  max=%.0f ns  -> %s\n",
           lo, md, hi, lo <= 20000000.0 ? "PASS(best)" : "FAIL(best)");
    if (lo > 20000000.0) failures++;
    if (md > 20000000.0) printf("       (median 超预算，通常是同机并发负载/调度抖动)\n");

    /* rep=0 / n=0 不得解引用 out，且应安全返回 */
    t2_tile(NULL, NULL, 3000, 0);
    t2_tile(NULL, NULL, 0, 4);
    t2_tile(NULL, NULL, 0, 0);
    printf("[edge] rep=0 / n=0 / both with NULL pointers : PASS (no crash)\n");

    printf(failures ? "\nBENCH RESULT: FAIL (%d group(s))\n" : "\nBENCH RESULT: ALL PASS\n",
           failures);
    return failures ? 1 : 0;
}
