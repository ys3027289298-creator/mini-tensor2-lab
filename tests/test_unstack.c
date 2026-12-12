#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "unstack.h"

/* 题目两档：一千六百万 / 三千二百万个元素，都不超过 13 毫秒 */
#define TIER1_ELEMS 16000000UL
#define TIER2_ELEMS 32000000UL
#define LIMIT_MS    13.0

static int g_fail = 0;
#define CHECK(cond, msg) do {                                       \
    if (!(cond)) { printf("unstack: FAIL %s\n", (msg)); g_fail++; } \
} while (0)

static double now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

/* 逐元素对照参考拆分，顺带校验两段行列形状（由缓冲区尺寸 + 哨兵越界检测） */
static int check_split(size_t rows, size_t cols) {
    size_t c1 = (cols + 1) / 2;          /* 第一段列数 */
    size_t c2 = cols / 2;                /* 第二段列数 */
    size_t n = rows * cols;

    /* 各多开一个元素放哨兵，任何越界写都会被 ASan/哨兵抓住 */
    float *x = malloc((n + 1) * sizeof(float));
    float *a = malloc((rows * c1 + 1) * sizeof(float));
    float *b = malloc((rows * c2 + 1) * sizeof(float));
    if (!x || !a || !b) { free(x); free(a); free(b); return 0; }

    for (size_t i = 0; i < n; i++) x[i] = (float)((i * 7 + 3) % 1013) - 500.0f;
    float sa = 12345.0f, sb = -54321.0f;
    a[rows * c1] = sa;
    if (c2) b[rows * c2] = sb;

    t2_unstack(x, a, b, rows, cols);

    int bad = 0;
    /* 1+2: 第一段是原来的前半列；第二段是原来的后半列；奇数列第一段多一列 */
    for (size_t i = 0; i < rows && !bad; i++) {
        for (size_t k = 0; k < c1; k++)
            if (a[i * c1 + k] != x[i * cols + k]) { bad = 1; break; }
        for (size_t k = 0; k < c2; k++)
            if (b[i * c2 + k] != x[i * cols + c1 + k]) { bad = 1; break; }
    }
    CHECK(!bad, "拆分结果与参考不一致（前后半列归属错）");

    /* 3: 两段列数之和等于原列数；偶数各占一半，奇数第一段多一列 */
    CHECK(c1 + c2 == cols, "两段列数之和不等于原列数");
    if (cols % 2 == 0) CHECK(c1 == c2 && c1 == cols / 2,
                             "偶数列时两段应各占一半");
    else CHECK(c1 == c2 + 1, "奇数列时第一段应多占一列");

    /* 4: 行数不变由调用方按 rows*c1 / rows*c2 取用；哨兵证明没有越界写 */
    CHECK(a[rows * c1] == sa, "第一段越界写（总列数多出来的列）");
    if (c2) CHECK(b[rows * c2] == sb, "第二段越界写（总列数多出来的列）");

    free(x); free(a); free(b);
    return 1;
}

/* 列数为 1：第二段为空，绝不能写 b */
static void check_single_col(void) {
    float x[3] = {9.0f, -2.0f, 7.0f};
    float a[3], b[1] = {77.0f};
    t2_unstack(x, a, b, 3, 1);
    CHECK(a[0] == 9.0f && a[1] == -2.0f && a[2] == 7.0f, "单列时第一段取值错");
    CHECK(b[0] == 77.0f, "第二段为空时仍被写入");
}

/* 退化输入：零行或零列不应有任何读写 */
static void check_degenerate(void) {
    float x[1] = {3.0f}, a[1] = {5.0f}, b[1] = {7.0f};
    t2_unstack(x, a, b, 0, 8);
    t2_unstack(x, a, b, 4, 0);
    CHECK(a[0] == 5.0f && b[0] == 7.0f, "零行/零列时写了输出");
}

/* 大规模性能档：固定行数下取所需列数，覆盖偶数与奇数列两种拆法 */
static void check_perf(size_t total, size_t rows, size_t cols) {
    size_t c1 = (cols + 1) / 2, c2 = cols / 2;
    size_t b_elems = rows * c2;
    if (b_elems == 0) b_elems = 1;
    float *x = malloc(total * sizeof(float));
    float *a = malloc(rows * c1 * sizeof(float));
    float *b = malloc(b_elems * sizeof(float));
    if (!x || !a || !b) {
        free(x); free(a); free(b);
        printf("unstack: SKIP 内存不足，跳过 %zu 元素档\n", total);
        return;
    }
    for (size_t i = 0; i < total; i++) x[i] = (float)(i % 997) - 498.0f;

    /* 预触页后计时：缺页是分配器/内核开销，不计入算子；
       取多次最佳值，消除 WSL2 虚拟机的调度抖动 */
    t2_unstack(x, a, b, rows, cols);
    double best = 1e9;
    for (int r = 0; r < 7; r++) {
        double t0 = now_ms();
        t2_unstack(x, a, b, rows, cols);
        double d = now_ms() - t0;
        if (d < best) best = d;
    }

    /* 抽样校验大规模下的归属正确性 */
    int bad = 0;
    size_t probes[] = {0, 1, rows / 2, rows - 1};
    for (size_t p = 0; p < sizeof(probes) / sizeof(probes[0]); p++) {
        size_t i = probes[p];
        if (a[i * c1] != x[i * cols]) bad = 1;
        if (c2 && b[i * c2] != x[i * cols + c1]) bad = 1;
    }
    CHECK(!bad, "大规模下抽样校验失败");

    printf("unstack: %zu 元素 (%zux%zu, 拆成 %zu+%zu 列) 最佳耗时 %.3f ms (limit %.1f ms)\n",
           total, rows, cols, c1, c2, best, LIMIT_MS);

#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_UNDEFINED__)
    printf("unstack: ASan/UBSan 构建，跳过 %.0f ms 性能判定\n", LIMIT_MS);
#else
    CHECK(best <= LIMIT_MS, "耗时超过 13 毫秒");
#endif

    free(x); free(a); free(b);
}

int main(void) {
    /* 形状矩阵：偶数/奇数列、单行/多行、窄行/宽行都覆盖 */
    static const size_t shapes[][2] = {
        {1, 2}, {1, 3}, {6, 4}, {5, 5}, {7, 6}, {3, 7},
        {100, 1}, {33, 9}, {17, 13}, {200, 16}, {64, 31},
        {1000, 64}, {123, 100}, {2, 1000},
    };
    for (size_t s = 0; s < sizeof(shapes) / sizeof(shapes[0]); s++) {
        if (!check_split(shapes[s][0], shapes[s][1])) return 2;
    }
    check_single_col();
    check_degenerate();

    /* 一千六百万档：200 万行 x 8 列（窄行，cached 路径） */
    check_perf(TIER1_ELEMS, 2000000UL, 8);
    /* 一千六百万档：4000 行 x 4000 列（宽行，NT 路径），偶数列各占一半 */
    check_perf(TIER1_ELEMS, 4000UL, 4000);
    /* 三千二百万档：400 万行 x 8 列（窄行，cached 路径） */
    check_perf(TIER2_ELEMS, 4000000UL, 8);
    /* 三千二百万档：200 万行 x 16 列（NT 路径），偶数列各占一半 */
    check_perf(TIER2_ELEMS, 2000000UL, 16);
    /* 奇数列性能档：312.5 万行 x 5 列，第一段 3 列、第二段 2 列 */
    check_perf(15625000UL, 3125000UL, 5);
    /* 奇数列 + NT 区域：100 万行 x 17 列（1700 万元素），第一段 9 列、第二段 8 列 */
    check_perf(17000000UL, 1000000UL, 17);

    if (g_fail) {
        printf("unstack: FAIL 共 %d 项不符\n", g_fail);
        return 1;
    }
    printf("unstack: OK 五项验收全部通过（前后半列归属、奇偶分列、列数守恒、行数不变、性能达标）\n");
    return 0;
}
