/* 验证 tile / repeat_interleave 的正确性与性能，不参与 Makefile 的通配测试 */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "tile.h"
#include "repeat_interleave.h"

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1.0e6;
}

static volatile float g_sink;  /* 防止输出被整体优化掉 */

/* 正确性：tile 每一遍都与原数组一致，总数 = n * rep */
static int check_tile_correct(size_t n, size_t rep) {
    float *x = malloc(n * sizeof(float));
    float *o = malloc(n * rep * sizeof(float));
    for (size_t i = 0; i < n; i++) x[i] = (float)(i % 1000);
    t2_tile(x, o, n, rep);
    int bad = 0;
    for (size_t r = 0; r < rep && !bad; r++)
        for (size_t i = 0; i < n; i++)
            if (o[r * n + i] != x[i]) { bad = 1; break; }
    printf("tile       n=%-6zu rep=%zu total=%-7zu %s\n",
           n, rep, n * rep, bad ? "FAIL" : "ok");
    g_sink = o[n * rep - 1];
    free(x); free(o);
    return bad;
}

/* 正确性：repeat_interleave 每个元素重复 rep 次，rep=5 时每 5 个相邻相同 */
static int check_ri_correct(size_t n, size_t rep) {
    float *x = malloc(n * sizeof(float));
    float *o = malloc(n * rep * sizeof(float));
    for (size_t i = 0; i < n; i++) x[i] = (float)(i % 1000);
    t2_repeat_interleave(x, o, n, rep);
    int bad = 0;
    for (size_t i = 0; i < n && !bad; i++)
        for (size_t r = 0; r < rep; r++)
            if (o[i * rep + r] != x[i]) { bad = 1; break; }
    printf("repeat_ilv n=%-6zu rep=%zu total=%-7zu %s\n",
           n, rep, n * rep, bad ? "FAIL" : "ok");
    g_sink = o[n * rep - 1];
    free(x); free(o);
    return bad;
}

/* 性能：同一缓冲预热后多次计时取最优，排除 malloc/冷页噪声 */
static double bench_tile(size_t n, size_t rep, int iters) {
    float *x = malloc(n * sizeof(float));
    float *o = malloc(n * rep * sizeof(float));
    for (size_t i = 0; i < n; i++) x[i] = (float)i;
    t2_tile(x, o, n, rep);              /* 预热 + 触页 */
    double best = 1e9;
    for (int k = 0; k < iters; k++) {
        double t0 = now_ms();
        t2_tile(x, o, n, rep);
        double d = now_ms() - t0;
        if (d < best) best = d;
    }
    g_sink = o[n * rep - 1];
    free(x); free(o);
    return best;
}

static double bench_ri(size_t n, size_t rep, int iters) {
    float *x = malloc(n * sizeof(float));
    float *o = malloc(n * rep * sizeof(float));
    for (size_t i = 0; i < n; i++) x[i] = (float)i;
    t2_repeat_interleave(x, o, n, rep);
    double best = 1e9;
    for (int k = 0; k < iters; k++) {
        double t0 = now_ms();
        t2_repeat_interleave(x, o, n, rep);
        double d = now_ms() - t0;
        if (d < best) best = d;
    }
    g_sink = o[n * rep - 1];
    free(x); free(o);
    return best;
}

int main(void) {
    int rc = 0;

    /* 正确性：rep=1 不变；rep=2/4 总数对照；每遍内容相同 */
    rc |= check_tile_correct(1000, 1) != 0;
    rc |= check_tile_correct(1000, 2) != 0;
    rc |= check_tile_correct(1000, 4) != 0;
    rc |= check_tile_correct(1000, 5) != 0;
    rc |= check_ri_correct(1000, 1) != 0;
    rc |= check_ri_correct(1000, 2) != 0;
    rc |= check_ri_correct(1000, 4) != 0;
    rc |= check_ri_correct(1000, 5) != 0;

    /* 性能（输出元素计数）：3000 万 <= 20ms，6000 万 <= 40ms */
    struct { size_t n, rep; double limit; } perf[] = {
        { 10000000u, 3, 20.0 },   /* 3e7 */
        { 20000000u, 3, 40.0 },   /* 6e7 */
    };
    for (size_t c = 0; c < sizeof(perf) / sizeof(perf[0]); c++) {
        size_t total = perf[c].n * perf[c].rep;
        double tt = bench_tile(perf[c].n, perf[c].rep, 6);
        double tr = bench_ri(perf[c].n, perf[c].rep, 6);
        int ok = tt <= perf[c].limit && tr <= perf[c].limit;
        printf("perf total=%-9zu tile=%7.2f ms (lim %g)  repeat=%7.2f ms  %s\n",
               total, tt, perf[c].limit, tr, ok ? "ok" : "FAIL");
        rc |= !ok;
    }

    puts(rc ? "RESULT: FAIL" : "RESULT: PASS");
    return rc;
}
