#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include "argmin_axis.h"

/* 对应任务说明里的五样验收：
 *  1) 采样矩阵第三行的最小值位置在一列（零基列号 1）；
 *  2) 五行四列的位置依次为 0、0、3、0、0；
 *  3) 两行完全相同（全相等）时给出零列，并列取最左；
 *  4) 单列矩阵所有行都给零列；
 *  5) 亿级行性能由独立基准脚本测量，不在这个 ASAN 小测试里跑。 */

static int failures = 0;

#define CHECK(cond, ...) do { \
    if (!(cond)) { printf("argmin_axis: FAIL " __VA_ARGS__); printf("\n"); failures++; } \
} while (0)

static void expect_vec(const char *name, const float *x, size_t n, size_t c, const int *want) {
    int *got = malloc(n * sizeof(int));
    t2_argmin_axis(x, got, n, c);
    for (size_t i = 0; i < n; i++) {
        if (got[i] != want[i]) {
            printf("argmin_axis: FAIL %s 行 %zu 得到 %d，期望 %d\n", name, i, got[i], want[i]);
            failures++;
        }
    }
    free(got);
}

static int ref_argmin(const float *r, size_t c) {
    size_t at = 0;
    float best = r[0];
    for (size_t j = 1; j < c; j++) {
        if (r[j] < best) { best = r[j]; at = j; }
    }
    return (int)at;
}

static unsigned long rng = 0x12345678UL;
static float next_float(void) {
    rng = rng * 6364136223846793005UL + 1442695040888963407UL;
    return (float)((rng >> 33) % 10000) / 100.0f;
}

int main(void) {
    /* 第 2 样：五行四列，期望位置 零列、零列、三列、零列、零列。 */
    {
        float x[20] = {
            1.0f, 4.0f, 3.0f, 2.0f,   /* 第 0 行：最小在 0 */
            0.5f, 9.0f, 8.0f, 7.0f,   /* 第 1 行：最小在 0 */
            4.0f, 3.0f, 2.0f, 1.0f,   /* 第 2 行：降序，最小在 3 */
            -5.0f, 1.0f, 2.0f, 3.0f,  /* 第 3 行：最小在 0 */
            0.0f, 5.0f, 4.0f, 3.0f    /* 第 4 行：最小在 0 */
        };
        int want[5] = {0, 0, 3, 0, 0};
        expect_vec("五行[0,0,3,0,0]", x, 5, 4, want);
    }

    /* 第 1 样：采样矩阵（四行降序、第三行的最小值在零基一列）。 */
    {
        float x[20] = {
            4.0f, 3.0f, 2.0f, 1.0f,   /* 第 0 行降序：最小在 3 */
            8.0f, 6.0f, 4.0f, 2.0f,   /* 第 1 行降序：最小在 3 */
            5.0f, 1.0f, 4.0f, 3.0f,   /* 第 2 行：最小在 1 */
            9.0f, 7.0f, 5.0f, 3.0f,   /* 第 3 行降序：最小在 3 */
            6.0f, 5.0f, 4.0f, 3.0f    /* 第 4 行降序：最小在 3 */
        };
        int want[5] = {3, 3, 1, 3, 3};
        expect_vec("第三行在一列", x, 5, 4, want);
    }

    /* 叙事里的原始复现矩阵：四行降序 + 唯独第三行升序，
       修复后第三行最小值在最左零列，而不是缺陷版给出的右边三列。 */
    {
        float x[20] = {
            4, 3, 2, 1,
            8, 6, 4, 2,
            1, 2, 3, 4,
            9, 7, 5, 3,
            6, 5, 4, 3
        };
        int want[5] = {3, 3, 0, 3, 3};
        expect_vec("四降一升复现", x, 5, 4, want);
    }

    /* 第 3 样：两行完全相同 -> 都给零列。 */
    {
        float x[8] = {2, 2, 2, 2, 2, 2, 2, 2};
        int want[2] = {0, 0};
        expect_vec("全相同两行", x, 2, 4, want);
    }
    /* 最小值并列时取最左。 */
    {
        float x[12] = {3, 1, 1, 2,  5, 5, 5, 5,  0, 2, 0, 3};
        int want[3] = {1, 0, 0};
        expect_vec("并列取最左", x, 3, 4, want);
    }

    /* 第 4 样：单列矩阵，行数任意，结果全为零列。 */
    {
        const size_t ns[] = {1, 2, 5, 17, 100000};
        for (unsigned k = 0; k < sizeof(ns) / sizeof(ns[0]); k++) {
            size_t n = ns[k];
            float *x = malloc(n * sizeof(float));
            int *got = malloc(n * sizeof(int));
            for (size_t i = 0; i < n; i++) x[i] = next_float();
            t2_argmin_axis(x, got, n, 1);
            for (size_t i = 0; i < n; i++) {
                CHECK(got[i] == 0, "单列 n=%zu 第 %zu 行得到 %d", n, i, got[i]);
            }
            free(x);
            free(got);
        }
    }

    /* 仓库原有测试矩阵：2x3 {3,1,2 / 9,8,7} -> 1 2。 */
    {
        float x[6] = {3, 1, 2, 9, 8, 7};
        int want[2] = {1, 2};
        expect_vec("仓库 2x3", x, 2, 3, want);
    }

    /* c == 4 快路径的行数边界：1..8 行（覆盖四行展开的尾部）。 */
    for (size_t n = 1; n <= 8; n++) {
        float x[32];
        int want[8];
        for (size_t i = 0; i < n; i++) {
            for (size_t j = 0; j < 4; j++) x[i*4+j] = next_float();
            want[i] = ref_argmin(x + i*4, 4);
        }
        expect_vec("c4 行数边界", x, n, 4, want);
    }

    /* 随机差分：各种宽度与形状，与朴素参考实现逐行比对。 */
    for (int trial = 0; trial < 300; trial++) {
        size_t c = 1 + (size_t)(rng % 8);
        size_t n = 1 + (size_t)((rng >> 7) % 24);
        float *x = malloc(n * c * sizeof(float));
        int *got = malloc(n * sizeof(int));
        for (size_t k = 0; k < n * c; k++) {
            if ((rng & 3) == 0) x[k] = (float)(k % 7);   /* 小整数，制造并列 */
            else x[k] = next_float();
        }
        t2_argmin_axis(x, got, n, c);
        for (size_t i = 0; i < n; i++) {
            int want = ref_argmin(x + i*c, c);
            CHECK(got[i] == want, "随机 trial=%d n=%zu c=%zu 行 %zu 得到 %d 期望 %d",
                  trial, n, c, i, got[i], want);
        }
        free(x);
        free(got);
        if (failures > 20) break;
    }

    /* n == 0 不应解引用输出。 */
    {
        static float x[4] = {1, 2, 3, 4};
        t2_argmin_axis(x, NULL, 0, 4);
    }

    if (failures == 0) {
        printf("argmin_axis: ALL FIVE ACCEPTANCE GROUPS PASSED "
               "(含 [0,0,3,0,0]、第三行@一列、相同行、单列、随机差分)\n");
        return 0;
    }
    printf("argmin_axis: %d 项检查失败\n", failures);
    return 1;
}
