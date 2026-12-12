#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "top_k.h"

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

int main(void) {
    /* 行数为 1：形状 (1, k)，取最大的 k 个 */
    float x[6] = {3,1,4,1,5,9}, o[3];
    t2_top_k(x, o, 1, 6, 3);
    printf("top_k: %g %g %g (expect 9 5 4)\n", o[0],o[1],o[2]);
    if (o[0] != 9.0f || o[1] != 5.0f || o[2] != 4.0f) {
        printf("top_k: FAIL 取的不是最大的 k 个\n"); return 1;
    }

    /* 多行：行数不变，每行独立取 top-k */
    float m[2][4] = {{1,7,3,2},{9,0,8,4}}, mo[2][2];
    t2_top_k(&m[0][0], &mo[0][0], 2, 4, 2);
    if (mo[0][0]!=7||mo[0][1]!=3||mo[1][0]!=9||mo[1][1]!=8) {
        printf("top_k: FAIL 多行结果不对\n"); return 1;
    }

    /* k == n：结果与原来相同 */
    float e[4] = {2,9,1,7}, eo[4];
    t2_top_k(e, eo, 1, 4, 4);
    for (int i = 0; i < 4; i++)
        if (eo[i] != e[i]) { printf("top_k: FAIL k==n 应与原来相同\n"); return 1; }

    /* k > n：形状保持原来维度 */
    float co[4];
    t2_top_k(e, co, 1, 4, 6);
    for (int i = 0; i < 4; i++)
        if (co[i] != e[i]) { printf("top_k: FAIL k>n 应保持原样\n"); return 1; }

    /* 性能：三千万行 <= 26ms，六千万行 <= 52ms（n=1, k=1 走拷贝路径） */
    for (size_t rows = 30000000; ; rows *= 2) {
        float *bx = malloc(rows * sizeof *bx);
        float *bo = malloc(rows * sizeof *bo);
        if (!bx || !bo) { printf("top_k: 内存不足，跳过性能项\n"); free(bx); free(bo); break; }
        for (size_t i = 0; i < rows; i++) bx[i] = (float)i;
        memset(bo, 0, rows * sizeof *bo); /* 预热输出页，只算算子本身 */
        double t0 = now_ms();
        t2_top_k(bx, bo, rows, 1, 1);
        double dt = now_ms() - t0;
        double limit = rows / 30000000.0 * 26.0;
        printf("top_k: %zu 行 %.2f ms (限 %.0f ms)\n", rows, dt, limit);
        int bad = dt > limit;
        free(bx); free(bo);
        if (bad) { printf("top_k: FAIL 超时\n"); return 1; }
        if (rows >= 60000000) break;
    }
    printf("top_k: OK\n");
    return 0;
}
