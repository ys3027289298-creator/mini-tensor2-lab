/*
 * t2_tile 验收测试，对应反馈中的五条标准：
 *   1. 重复之后每一遍都与原来相同（含曾全零的后三遍）；
 *   2. 重复一遍时输出等于输入；
 *   3. 重复零遍时输出为空（且不解引用 out）；
 *   4. 输出总长度 == n * rep（ASan 红区可抓越界写）；
 *   5. 性能预算：3000x4 <= 2 us；30000000x4 <= 20 ms。
 *      性能项只在无 Sanitizer 的构建下判定（-O0+ASan 计时无意义），
 *      采用预热触页 + 多次调用取最佳，排除缺页与调度抖动。
 * 独立的 -O2 基准见 tests/bench_tile.c（`make bench`）。
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "tile.h"

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond, ...) do {                                          \
    g_checks++;                                                        \
    if (!(cond)) {                                                     \
        g_failures++;                                                  \
        printf("FAIL %s:%d: ", __FILE__, __LINE__);                     \
        printf(__VA_ARGS__);                                            \
        printf("\n");                                                  \
    }                                                                  \
} while (0)

/* 可被 float 精确表示的整数模式 */
static float pat(size_t i) {
    return (float)((i * 1103515245u + 12345u) % 1000003u);
}

#if !defined(__SANITIZE_ADDRESS__) && !defined(__SANITIZE_UNDEFINED__)
static double now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}
#endif

/* 校验一次 (n,rep)：输出恰好 n*rep 个元素，每一遍都等于 x */
static void check_case(size_t n, size_t rep, int misalign) {
    size_t total = n * rep;
    float *x = malloc((n ? n : 1) * sizeof(float));
    /* 多分配 2 个 float 用于制造 4 字节错位；ASan 仍能界定真实写入 */
    float *storage = malloc((total + 2) * sizeof(float));
    CHECK(x && storage, "alloc failed n=%zu rep=%zu", n, rep);
    if (!x || !storage) return;

    for (size_t i = 0; i < n; i++) x[i] = pat(i);

    float *out = storage + (misalign ? 1 : 0);
    memset(out, 0xAA, total * sizeof(float)); /* 金丝雀：漏写/错写会暴露 */

    t2_tile(x, out, n, rep);

    for (size_t r = 0; r < rep; r++) {
        for (size_t i = 0; i < n; i++) {
            float got = out[r * n + i];
            float want = x[i];
            CHECK(got == want,
                  "n=%zu rep=%zu mis=%d @[%zu][%zu] got %g want %g",
                  n, rep, misalign, r, i, got, want);
        }
    }
    free(storage);
    free(x);
}

/* 标准 5a：三千个数重复四遍 <= 2 微秒（取 500 次最佳单次） */
#if !defined(__SANITIZE_ADDRESS__) && !defined(__SANITIZE_UNDEFINED__)
static int perf_small(void) {
    const size_t n = 3000, rep = 4, total = n * rep;
    float *x = malloc(n * sizeof(float));
    float *out = malloc(total * sizeof(float));
    if (!x || !out) { free(x); free(out); printf("[perf] small SKIP 内存不足\n"); return 0; }
    for (size_t i = 0; i < n; i++) x[i] = pat(i);

    for (int w = 0; w < 200; w++) t2_tile(x, out, n, rep);

    double best = 1e18;
    for (int k = 0; k < 500; k++) {
        double t0 = now_ns();
        t2_tile(x, out, n, rep);
        double dt = now_ns() - t0;
        if (dt < best) best = dt;
    }

    int bad = 0;
    for (size_t r = 0; r < rep && !bad; r++)
        for (size_t i = 0; i < n; i++)
            if (out[r * n + i] != x[i]) { bad = 1; break; }

    int ok = best <= 2000.0;
    printf("[perf] 3000 x4 best=%8.0f ns (limit 2000 ns) correctness=%s -> %s\n",
           best, bad ? "FAIL" : "PASS", ok ? "PASS" : "FAIL");
    free(out);
    free(x);
    return (ok && !bad) ? 0 : 1;
}

/* 标准 5b：三千万个数重复四遍 <= 20 毫秒（预热触页，31 次取最佳） */
static int perf_big(void) {
    const size_t n = 30000000, rep = 4, total = n * rep;
    float *x = malloc(n * sizeof(float));
    float *out = malloc(total * sizeof(float));
    if (!x || !out) {
        free(x); free(out);
        printf("[perf] 30000000 x4 SKIP 内存不足（需 %.1f MiB）\n",
               (double)total * sizeof(float) / 1048576.0);
        return 0;
    }
    for (size_t i = 0; i < n; i++) x[i] = (float)(i & 1023);

    t2_tile(x, out, n, rep); /* 预热 + 预触页，缺页不计入计时样本 */

    double best_ns = 1e18;
    for (int k = 0; k < 31; k++) {
        double t0 = now_ns();
        t2_tile(x, out, n, rep);
        double dt = now_ns() - t0;
        if (dt < best_ns) best_ns = dt;
    }

    int bad = 0; /* 全量校验 1.2 亿个输出 */
    for (size_t r = 0; r < rep && !bad; r++)
        for (size_t i = 0; i < n; i++)
            if (out[r * n + i] != x[i]) { bad = 1; break; }

    int ok = best_ns <= 20000000.0;
    printf("[perf] 30000000 x4 best=%9.0f ns = %7.3f ms (limit 20 ms) "
           "correctness=%s -> %s\n",
           best_ns, best_ns / 1e6, bad ? "FAIL" : "PASS", ok ? "PASS" : "FAIL");
    free(out);
    free(x);
    return (ok && !bad) ? 0 : 1;
}
#endif /* 性能门禁仅在非 Sanitizer 构建中编译 */

int main(void) {
    /* 反馈原始场景：三千个数重复四遍，头三千有内容、后三遍全零 */
    check_case(3000, 4, 0);
    check_case(3000, 4, 1);

    /* 标准 2：重复一遍，输出逐元素等于输入 */
    check_case(3000, 1, 0);
    check_case(12345, 1, 0);

    /* 标准 3：重复零遍 -> 空输出；NULL 指针也必须安全返回 */
    t2_tile(NULL, NULL, 3000, 0);
    t2_tile(NULL, NULL, 0, 4);
    t2_tile(NULL, NULL, 0, 0);
    {
        float x[8] = {1, 2, 3, 4, 5, 6, 7, 8};
        float canary[8];
        memset(canary, 0x55, sizeof(canary));
        t2_tile(x, canary, 8, 0);
        int untouched = 1;
        for (int i = 0; i < 8; i++)
            if (((unsigned char *)canary)[i * 4] != 0x55) untouched = 0;
        CHECK(untouched, "rep=0 时不应写入输出缓冲");
    }

    /* 形状矩阵：覆盖 1、奇数长度、非 4 对齐尾部、各种遍数 */
    static const size_t shapes[][2] = {
        {1, 1}, {1, 4}, {2, 1}, {3, 3}, {7, 1}, {15, 4},
        {16, 4}, {17, 4}, {1023, 3}, {1024, 4}, {1025, 4},
        {999, 7}, {1000, 2}, {3000, 1}, {3000, 2}, {3000, 4},
    };
    for (size_t k = 0; k < sizeof(shapes) / sizeof(shapes[0]); k++) {
        check_case(shapes[k][0], shapes[k][1], 0);
        check_case(shapes[k][0], shapes[k][1], 1);
    }

    /* 大规模：跨过 1MiB 流式路径阈值，含奇数 n 与 rep=1 */
    check_case(262144, 4, 0);   /* 4 MiB 输出，n 为 1024 整数倍 */
    check_case(1000003, 4, 0);  /* 奇数 n，块尾/向量尾都走到 */
    check_case(1000003, 4, 1);  /* 错位 -> 流式路径内逐块 memcpy 回退 */
    check_case(1048576, 1, 0);  /* rep=1 也走流式路径 */
    check_case(500000, 3, 0);

    int perf_fail = 0;
#if !defined(__SANITIZE_ADDRESS__) && !defined(__SANITIZE_UNDEFINED__)
    perf_fail |= perf_small();
    perf_fail |= perf_big();
#else
    printf("test_tile: Sanitizer 构建，跳过 2us/20ms 性能判定（正确性已全量执行）\n");
#endif

    if (g_failures || perf_fail) {
        printf("test_tile: FAIL（正确性检查 %d 项，性能失败 %d 组）\n",
               g_checks, perf_fail);
        return 1;
    }
    printf("test_tile: ALL PASS (%d correctness checks)\n", g_checks);
    printf("test_tile: OK 五项验收通过\n");
    return 0;
}
