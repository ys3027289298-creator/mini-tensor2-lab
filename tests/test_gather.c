/*
 * test_gather —— t2_gather 五条验收的进程内权威自检。
 *
 * 覆盖：
 *   A. 仓库原夹具（x[6]={1..6}, n=2, d=3）的合法部分：idx={1,0}
 *      -> 输出行 [4,5,6] / [1,2,3]，o[0]==4（原 smoke 断言）。
 *   B. 范围内下标：各 d（1/2/3/4/5/8）下输出逐元素等于对应源行。
 *   C. 下标重复两次（及三次）：取到同一行。
 *   D. 下标是最后一行 rows-1：边界正确，无 off-by-one。
 *   E. 下标为空 n=0：输出为空、不写任何字节、正常返回。
 *   F. 越界（负 / ==rows / >rows / rows=0 / 空指针）：
 *      t2_gather_check 返回 -1；void 入口 t2_gather 的终止路径由
 *      tests/test_gather_oob.c 作为独立进程验证（期望退出码 1）。
 *   G. 随机对拍 fuzz。
 *   H. Release 下的性能硬门禁：1000 万行 <= 18ms、2000 万行 <= 36ms
 *      （best-of-11；ASan/UBSan 插桩构建自动跳过，性能以 verify.sh 的
 *      release 验收与 bench/gather_bench.c 为准）。
 *
 * 退出码：0 全部通过；1 有失败。
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdint.h>
#include "gather.h"

static int fails = 0;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("gather: FAIL %s (line %d)\n", msg, __LINE__); fails++; } \
} while (0)

static uint64_t rng_state = 0x123456789abcdefULL;
static uint64_t rng_next(void) {
    rng_state = rng_state * 6364136223846793005ULL + 1442695040888963407ULL;
    return rng_state;
}

/* A: 原仓库夹具的合法排列，走原始 void 入口（rows 约定 = n）。 */
static void test_original_fixture(void) {
    float x[6] = {1, 2, 3, 4, 5, 6};
    int idx[2] = {1, 0};
    float o[6] = {0};
    t2_gather(x, idx, o, 2, 3);
    CHECK(o[0] == 4.0f, "原断言 o[0]==4（行1首元素）");
    float want[6] = {4, 5, 6, 1, 2, 3};
    CHECK(memcmp(o, want, sizeof want) == 0, "夹具 idx={1,0} 两行整行正确");
}

/* B/C/D: 显式源表行数的通用行 gather。 */
static void check_rows_general(size_t R, size_t d, const int *idx, size_t n,
                               const char *tag) {
    float *x = malloc(R * d * sizeof(float));
    float *o = malloc(n * d * sizeof(float));
    CHECK(x && o, "alloc");
    for (size_t r = 0; r < R * d; r++) x[r] = (float)((int)(r % 97) - 48) + 0.25f;
    memset(o, 0x5a, n * d * sizeof(float));

    int rc = t2_gather_check(x, idx, o, n, d, R);
    CHECK(rc == 0, tag);
    if (rc != 0) { free(x); free(o); return; }

    for (size_t i = 0; i < n; i++) {
        int row = idx[i];
        for (size_t j = 0; j < d; j++) {
            float want = x[(size_t)row * d + j];
            if (o[i * d + j] != want) {
                printf("gather: FAIL %s i=%zu j=%zu got %g want %g\n",
                       tag, i, j, o[i * d + j], want);
                fails++;
                break;
            }
        }
    }
    free(x);
    free(o);
}

static void test_in_range_widths(void) {
    size_t ds[] = {1, 2, 3, 4, 5, 8};
    for (unsigned k = 0; k < sizeof(ds) / sizeof(ds[0]); k++) {
        size_t d = ds[k], R = 7, n = 10;
        int idx[16];
        for (size_t i = 0; i < n; i++) idx[i] = (int)((rng_next() >> 8) % R);
        char tag[64];
        snprintf(tag, sizeof tag, "in-range d=%zu", d);
        check_rows_general(R, d, idx, n, tag);
    }
}

static void test_duplicates(void) {
    /* 题目原文：下标重复两次时取到同一行 —— 显式一对相同下标。 */
    {
        enum { R = 6, d = 3 };
        float x[R * d];
        for (size_t i = 0; i < R * d; i++) x[i] = (float)(100 + i);
        int idx[2] = {4, 4};
        float o[2 * d];
        CHECK(t2_gather_check(x, idx, o, 2, d, R) == 0, "dup-pair call");
        CHECK(memcmp(o, o + d, d * sizeof(float)) == 0, "重复两次取到同一行");
        CHECK(memcmp(o, x + 4 * d, d * sizeof(float)) == 0, "重复行等于源第4行");
    }
    /* 同一行重复四次同样一致。 */
    enum { R = 8, d = 3, n = 4 };
    float x[R * d];
    for (size_t i = 0; i < R * d; i++) x[i] = (float)(100 + i);
    int idx[n] = {3, 3, 3, 3};
    float o[n * d];
    CHECK(t2_gather_check(x, idx, o, n, d, R) == 0, "dup call");
    for (size_t i = 1; i < n; i++)
        CHECK(memcmp(o + i * d, o, d * sizeof(float)) == 0, "重复下标取到同一行");
    float want[d] = {x[3 * d], x[3 * d + 1], x[3 * d + 2]};
    CHECK(memcmp(o, want, d * sizeof(float)) == 0, "重复行内容等于源第3行");
}

static void test_last_row(void) {
    enum { R = 5, d = 4 };
    float x[R * d];
    for (size_t i = 0; i < R * d; i++) x[i] = (float)i;
    int idx[3] = {0, R - 1, 2};
    float o[3 * d];
    CHECK(t2_gather_check(x, idx, o, 3, d, R) == 0, "last-row call");
    CHECK(memcmp(o + 1 * d, x + (R - 1) * d, d * sizeof(float)) == 0,
          "下标是最后一行时取对（无 off-by-one）");
    CHECK(o[1 * d] == x[(R - 1) * d], "最后一行首元素");
}

static void test_empty(void) {
    float x[6] = {1, 2, 3, 4, 5, 6};
    int idx[1] = {0};
    float o[4] = {111, 222, 333, 444};
    /* n=0：即使传入普通指针也必须直接成功、不写 out（void 入口正常返回） */
    t2_gather(x, idx, o, 0, 3);
    CHECK(o[0] == 111.0f && o[3] == 444.0f, "空下标不得写输出");
    CHECK(t2_gather_check(x, idx, o, 0, 3, 2) == 0, "check n=0 返回0");
    /* d=0 且 n>0：没有行内元素，校验下标后无拷贝 */
    CHECK(t2_gather_check(x, idx, o, 1, 0, 2) == 0, "d=0 no-op");
}

static void test_out_of_range_inprocess(void) {
    float x[6] = {1, 2, 3, 4, 5, 6}; /* R=2,d=3 */
    float o[6];
    int neg[2] = {1, -1};
    int eq[2] = {0, 2};   /* idx == rows 越界 */
    int big[2] = {0, 99};
    CHECK(t2_gather_check(x, neg, o, 2, 3, 2) == -1, "负下标报错");
    CHECK(t2_gather_check(x, eq, o, 2, 3, 2) == -1, "idx==rows 报错");
    CHECK(t2_gather_check(x, big, o, 2, 3, 2) == -1, "idx>rows 报错");
    CHECK(t2_gather_check(x, eq, o, 2, 3, 0) == -1, "rows=0 报错");
    CHECK(t2_gather_check(NULL, eq, o, 2, 3, 2) == -1, "x=NULL 报错");
    CHECK(t2_gather_check(x, NULL, o, 2, 3, 2) == -1, "idx=NULL 报错");
    CHECK(t2_gather_check(x, eq, NULL, 2, 3, 2) == -1, "out=NULL 报错");
    /* 失败后不得留下“取第一行”的结果：o 保持调用前的哨兵 */
    for (size_t i = 0; i < 6; i++) o[i] = -7.0f;
    CHECK(t2_gather_check(x, eq, o, 2, 3, 2) == -1, "OOB 返回-1");
    int untouched = 1;
    for (size_t i = 0; i < 6; i++) if (o[i] != -7.0f) untouched = 0;
    CHECK(untouched, "越界失败时不写 out（不会静默取第一行）");
}

static void test_fuzz(void) {
    for (int trial = 0; trial < 300; trial++) {
        size_t R = 1 + (size_t)(rng_next() % 64);
        size_t d = 1 + (size_t)(rng_next() % 8);
        size_t n = 1 + (size_t)(rng_next() % 200);
        float *x = malloc(R * d * sizeof(float));
        int *idx = malloc(n * sizeof(int));
        float *o = malloc(n * d * sizeof(float));
        if (!x || !idx || !o) { printf("gather: FAIL fuzz alloc\n"); return; }
        for (size_t i = 0; i < R * d; i++) x[i] = (float)(rng_next() % 1000) * 0.5f;
        for (size_t i = 0; i < n; i++) idx[i] = (int)(rng_next() % R);
        if (t2_gather_check(x, idx, o, n, d, R) != 0) {
            printf("gather: FAIL fuzz rc trial=%d\n", trial); fails++;
        } else {
            for (size_t i = 0; i < n; i++)
                for (size_t j = 0; j < d; j++)
                    if (o[i * d + j] != x[(size_t)idx[i] * d + j]) {
                        printf("gather: FAIL fuzz mismatch trial=%d i=%zu j=%zu\n",
                               trial, i, j); fails++; goto next_trial;
                    }
        }
        next_trial:
        free(x); free(idx); free(o);
        if (fails > 5) return;
    }
}

#ifndef __SANITIZE_ADDRESS__
/* H: 性能硬门禁，best-of-11。ASan 构建下宏已定义，整段跳过。 */
static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e3 + (double)ts.tv_nsec / 1e6;
}

static double bench_best(size_t n) {
    float *x = aligned_alloc(64, n * sizeof(float));
    int *idx = aligned_alloc(64, n * sizeof(int));
    float *o = aligned_alloc(64, n * sizeof(float));
    if (!x || !idx || !o) { printf("gather: FAIL bench alloc\n"); fails++; return -1; }
    for (size_t i = 0; i < n; i++) x[i] = (float)(i & 0xffffu);
    uint64_t s = 0xabcdef123456789ULL + n;
    for (size_t i = 0; i < n; i++) {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        idx[i] = (int)((s >> 33) % n);
    }
    t2_gather(x, idx, o, n, 1); /* 预热 */
    double best = 1e100;
    for (int r = 0; r < 11; r++) {
        double t0 = now_ms();
        t2_gather(x, idx, o, n, 1);
        double e = now_ms() - t0;
        if (e < best) best = e;
    }
    int ok = 1;
    for (size_t i = 0; i < n; i++) if (o[i] != x[(size_t)idx[i]]) { ok = 0; break; }
    volatile float sink = o[n - 1]; (void)sink;
    free(x); free(idx); free(o);
    if (!ok) { printf("gather: FAIL bench 结果校验 n=%zu\n", n); fails++; }
    return best;
}

static void test_perf_gates(void) {
    double ms10 = bench_best(10000000ULL);
    printf("gather: perf 10M rows best=%.3f ms (limit 18) %s\n",
           ms10, ms10 <= 18.0 ? "PASS" : "FAIL");
    CHECK(ms10 >= 0 && ms10 <= 18.0, "1000万行 <= 18ms");
    double ms20 = bench_best(20000000ULL);
    printf("gather: perf 20M rows best=%.3f ms (limit 36) %s\n",
           ms20, ms20 <= 36.0 ? "PASS" : "FAIL");
    CHECK(ms20 >= 0 && ms20 <= 36.0, "2000万行 <= 36ms");
}
#endif

int main(void) {
    test_original_fixture();
    test_in_range_widths();
    test_duplicates();
    test_last_row();
    test_empty();
    test_out_of_range_inprocess();
    test_fuzz();
#ifndef __SANITIZE_ADDRESS__
    test_perf_gates();
#else
    printf("gather: ASan/UBSan 构建，跳过性能门禁（release 验收见 verify.sh）\n");
#endif
    if (fails == 0) printf("gather: OK —— 五条验收全部通过\n");
    else printf("gather: FAIL —— %d 项检查失败\n", fails);
    return fails ? 1 : 0;
}
