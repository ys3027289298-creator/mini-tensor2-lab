/*
 * verify_cumprod.c —— t2_cumprod 五项验收的权威核对程序（随仓库入库）。
 *
 * 编译（与平台验证脚本相同的用法）：
 *   gcc -D_POSIX_C_SOURCE=200809L -std=c11 -Wall -Wextra -Iinclude -O2 \
 *       verify_cumprod.c src/cumprod.c -o build/verify_cumprod
 *   ./build/verify_cumprod
 *
 * 五项要求（题面原文）：
 *   1. 输出是原来的累乘；
 *   2. 含零的位置之后全是零；
 *   3. 全部为一的时候输出全为一；
 *   4. 全部为二的时候到第十个位置（下标 9）是 2^10 = 1024，且整段幂序列精确；
 *   5. 24,000,000 与 48,000,000 两档最佳耗时都不超过 23 ms（墙钟单调时钟）。
 *
 * 任何一项失败都以非零退出码结束。计时打印每一轮原始值，不拼接不同轮次。
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "cumprod.h"

static int g_failures = 0;

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1.0e6;
}

static void fail_msg(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    printf("  [FAIL] ");
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
    g_failures++;
}

static void pass_msg(const char *msg) {
    printf("  [PASS] %s\n", msg);
}

/* 标量参考：严格左到右的 float 累乘。 */
static void ref_cumprod(const float *x, float *y, size_t n) {
    float p = 1.0f;
    for (size_t i = 0; i < n; i++) {
        p *= x[i];
        y[i] = p;
    }
}

/* 第 1 项：普通累乘 + 0..260 所有边界长度（覆盖 8/16/32 向量尾）逐位核对。 */
static int check_basic(void) {
    printf("[1/5] 普通累乘（含向量边界长度扫掠）\n");
    float x[4] = {2.0f, 3.0f, 4.0f, 5.0f};
    float y[4];
    t2_cumprod(x, y, 4);
    const float expect[4] = {2.0f, 6.0f, 24.0f, 120.0f};
    int ok = 1;
    for (int i = 0; i < 4; i++) {
        if (y[i] != expect[i]) {
            fail_msg("小例位置 %d: 得到 %g, 期望 %g", i, y[i], expect[i]);
            ok = 0;
        }
    }
    if (ok) {
        printf("  小例 {2,3,4,5} -> %g %g %g %g（期望 2 6 24 120）\n",
               y[0], y[1], y[2], y[3]);
    }

    for (size_t n = 0; n <= 260 && ok; n++) {
        float *a = malloc((n ? n : 1) * sizeof(float));
        float *r = malloc((n ? n : 1) * sizeof(float));
        float *g = malloc((n ? n : 1) * sizeof(float));
        if (!a || !r || !g) {
            fail_msg("n=%zu 分配失败", n);
            free(a); free(r); free(g);
            return 1;
        }
        /* 只用 1 和 2：乘积恒为 2 的幂，float 下乘法精确，可逐位核对；
         * 在固定位置插入零，顺带覆盖零传播与各种尾部长度。 */
        for (size_t i = 0; i < n; i++) {
            a[i] = ((i & 3u) == 3u) ? 2.0f : 1.0f;
        }
        if (n > 5) a[5] = 0.0f;
        if (n > 17) a[17] = 0.0f;
        ref_cumprod(a, r, n);
        t2_cumprod(a, g, n);
        for (size_t i = 0; i < n; i++) {
            if (g[i] != r[i]) {
                fail_msg("边界扫掠 n=%zu 位置 %zu: 库输出 %g 与标量参考 %g 不一致",
                         n, i, g[i], r[i]);
                ok = 0;
                break;
            }
        }
        free(a); free(r); free(g);
    }
    if (ok) pass_msg("n=0..260 的 1/2/零模式全部与标量链逐位一致");
    return ok ? 0 : 1;
}

/* 第 2 项：含零位置及其后全部为零，零之前保持正常累乘。 */
static int check_zero(void) {
    printf("[2/5] 含零传播\n");
    float x[6] = {2.0f, 3.0f, 0.0f, 4.0f, 5.0f, 6.0f};
    float y[6];
    t2_cumprod(x, y, 6);
    const float expect[6] = {2.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    int ok = 1;
    for (int i = 0; i < 6; i++) {
        if (y[i] != expect[i]) {
            fail_msg("含零例位置 %d: 得到 %g, 期望 %g", i, y[i], expect[i]);
            ok = 0;
        }
    }
    printf("  输出: %g %g %g %g %g %g（期望 2 6 0 0 0 0）\n",
           y[0], y[1], y[2], y[3], y[4], y[5]);

    /* 大规模稀疏零：零之前保持累乘，零位置及其后整段为零。 */
    const size_t n = 1000003;
    float *a = malloc(n * sizeof(float));
    float *g = malloc(n * sizeof(float));
    if (!a || !g) {
        fail_msg("大零例分配失败");
        free(a); free(g);
        return 1;
    }
    for (size_t i = 0; i < n; i++) a[i] = 1.0001f;
    a[99991] = 0.0f;
    t2_cumprod(a, g, n);
    if (g[99990] == 0.0f) {
        fail_msg("零前一位置被误清零: %g", g[99990]);
        ok = 0;
    }
    for (size_t i = 99991; i < n; i++) {
        if (g[i] != 0.0f) {
            fail_msg("稀疏零之后位置 %zu 非零: %g", i, g[i]);
            ok = 0;
            break;
        }
    }
    free(a); free(g);
    if (ok) pass_msg("6 元素例与 1,000,003 稀疏零例的零传播均正确");
    return ok ? 0 : 1;
}

/* 第 3 项：全一输出全一（取 1024 个，跨过多个向量块）。 */
static int check_ones(void) {
    printf("[3/5] 全一\n");
    const size_t n = 1024;
    float *x = malloc(n * sizeof(float));
    float *y = malloc(n * sizeof(float));
    if (!x || !y) {
        fail_msg("全一分配失败");
        free(x); free(y);
        return 1;
    }
    for (size_t i = 0; i < n; i++) x[i] = 1.0f;
    t2_cumprod(x, y, n);
    int ok = 1;
    for (size_t i = 0; i < n; i++) {
        if (y[i] != 1.0f) {
            fail_msg("全一位置 %zu 得到 %g", i, y[i]);
            ok = 0;
            break;
        }
    }
    free(x); free(y);
    if (ok) pass_msg("1024 个全一输入输出全部严格等于 1");
    return ok ? 0 : 1;
}

/* 第 4 项：全二。第十个位置（下标 9）必须精确等于 2^10 = 1024，
 * 前 32 项必须与 2^(i+1) 逐位一致（2 的幂在 float 中精确表示）。 */
static int check_twos(void) {
    printf("[4/5] 全二（第十个位置 = 2^10 = 1024）\n");
    const size_t n = 32;
    float x[32], y[32];
    for (size_t i = 0; i < n; i++) x[i] = 2.0f;
    t2_cumprod(x, y, n);
    int ok = 1;
    for (size_t i = 0; i < n; i++) {
        float expect = (float)(1ULL << (i + 1));
        if (y[i] != expect) {
            fail_msg("全二位置 %zu（第 %zu 个）: 得到 %g, 期望 %g",
                     i, i + 1, y[i], expect);
            ok = 0;
        }
    }
    printf("  前 12 项:");
    for (int i = 0; i < 12; i++) printf(" %g", y[i]);
    printf("\n");
    printf("  第十个位置 out[9] = %.0f，精确等于 1024: %s\n",
           y[9], y[9] == 1024.0f ? "是" : "否");
    if (y[9] != 1024.0f) ok = 0;
    if (ok) pass_msg("全二前 32 项为精确幂序列，第十位为 1024");
    return ok ? 0 : 1;
}

/* 第 5 项：两档规模的墙钟最佳耗时。预热一次消除缺页/调频影响，
 * 随后测 RUNS 轮并打印每一轮原始值；以最小值对照 23 ms 门限。 */
/* 共享机器上的耗时测量有调度噪声，多采几轮取最佳值（题面门限是延迟上限）。 */
enum { RUNS = 11, LIMIT_MS = 23 };

static int check_perf_size(size_t n) {
    float *x = malloc(n * sizeof(float));
    float *y = malloc(n * sizeof(float));
    if (!x || !y) {
        fail_msg("性能档 n=%zu 分配失败", n);
        free(x); free(y);
        return 1;
    }
    for (size_t i = 0; i < n; i++) x[i] = 1.0f;

    t2_cumprod(x, y, n); /* 预热：触发输出页缺页与频率爬升，不计入 */

    double raw[RUNS];
    double best = 1.0e9, sum = 0.0;
    for (int r = 0; r < RUNS; r++) {
        double t0 = now_ms();
        t2_cumprod(x, y, n);
        double dt = now_ms() - t0;
        raw[r] = dt;
        if (dt < best) best = dt;
        sum += dt;
    }

    double sorted[RUNS];
    memcpy(sorted, raw, sizeof(raw));
    for (int i = 1; i < RUNS; i++) {
        double v = sorted[i];
        int j = i;
        while (j > 0 && sorted[j - 1] > v) {
            sorted[j] = sorted[j - 1];
            j--;
        }
        sorted[j] = v;
    }
    double med = sorted[RUNS / 2];
    int numeric_ok = (y[0] == 1.0f && y[n - 1] == 1.0f);

    printf("  n=%zu 原始各轮(ms):", n);
    for (int r = 0; r < RUNS; r++) printf(" %.2f", raw[r]);
    printf("\n");
    printf("  n=%zu best=%.3f  median=%.3f  mean=%.3f  门限<=%dms: %s；端点数值 %s\n",
           n, best, med, sum / RUNS, LIMIT_MS,
           best <= (double)LIMIT_MS ? "PASS" : "FAIL",
           numeric_ok ? "OK" : "BAD");

    free(x); free(y);
    int ok = (best <= (double)LIMIT_MS) && numeric_ok;
    if (!ok) fail_msg("性能档 n=%zu 未达标（best=%.3f ms, numeric=%d）",
                      n, best, numeric_ok);
    return ok ? 0 : 1;
}

static int check_perf(void) {
    printf("[5/5] 规模与性能（24,000,000 / 48,000,000，最佳 <= 23 ms）\n");
    __builtin_cpu_init();
    long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
    printf("  在线 CPU 数=%ld；avx512f=%d avx2=%d（库内部按运行时特性分派）\n",
           ncpu, (int)__builtin_cpu_supports("avx512f"),
           (int)__builtin_cpu_supports("avx2"));
    int rc = 0;
    rc |= check_perf_size(24000000);
    rc |= check_perf_size(48000000);
    if (rc == 0) pass_msg("两档规模最佳耗时均不超过 23 ms，端点数值正确");
    return rc;
}

int main(void) {
    int rc = 0;
    rc |= check_basic();
    rc |= check_zero();
    rc |= check_ones();
    rc |= check_twos();
    rc |= check_perf();

    if (g_failures == 0 && rc == 0) {
        printf("\nALL FIVE CRITERIA PASS\n");
        return 0;
    }
    printf("\nVERIFY CUMPROD FAIL（%d 处失败）\n", g_failures);
    return 1;
}
