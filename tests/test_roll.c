#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "roll.h"

/* 参考实现：逐元素取模的朴素滚动，支持负位移 */
static void ref_roll(const float *x, const int *shift, float *out,
                     size_t n, size_t c) {
    for (size_t r = 0; r < n; r++) {
        long s = c == 0 ? 0 : (long)shift[r] % (long)c;
        if (s < 0) s += (long)c;
        for (size_t j = 0; j < c; j++)
            out[r * c + (j + (size_t)s) % c] = x[r * c + j];
    }
}

static int check(const float *got, const float *want, size_t total,
                 const char *tag) {
    for (size_t i = 0; i < total; i++) {
        if (got[i] != want[i]) {
            printf("roll: FAIL %s at %zu: got %g want %g\n",
                   tag, i, got[i], want[i]);
            return 1;
        }
    }
    return 0;
}

static int correctness(void) {
    /* 每行位数各不相同：含负数、0、等于行长、超过行长 */
    const size_t n = 5, c = 4;
    float x[20], o[20], want[20];
    int shift[5] = {1, -1, 0, 4, 6};
    for (size_t i = 0; i < n * c; i++) x[i] = (float)(i + 1);
    t2_roll(x, shift, o, n, c);
    ref_roll(x, shift, want, n, c);
    if (check(o, want, n * c, "每行各自位移")) return 1;

    /* 逐行打印，人工核对方向 */
    for (size_t r = 0; r < n; r++) {
        printf("row %zu shift=%d:", r, shift[r]);
        for (size_t j = 0; j < c; j++) printf(" %g", o[r * c + j]);
        putchar('\n');
    }
    /* 期望：
       row0  1 -> 4 1 2 3（右移）
       row1 -1 -> 6 7 5 8... 即 {6,7,8,5}（左移，方向与右移相反）
       row2  0 -> 9 10 11 12（不动）
       row3  4 -> 13 14 15 16（等于行长，不变）
       row4  6 等价右移 2 -> 19 20 17 18
    */
    if (o[0] != 4.0f || o[4] != 6.0f || o[8] != 9.0f ||
        o[12] != 13.0f || o[16] != 19.0f) {
        printf("roll: FAIL 方向/边界不符\n");
        return 1;
    }

    /* 位数全部相同：与整批一起挪的结果相同 */
    int uni[5] = {2, 2, 2, 2, 2};
    float o2[20], w2[20];
    t2_roll(x, uni, o2, n, c);
    ref_roll(x, uni, w2, n, c);
    if (check(o2, w2, n * c, "统一位移")) return 1;

    /* 行数为一 */
    float one[4] = {1, 2, 3, 4}, oo[4], wone[4];
    int s1[1] = {-3};
    t2_roll(one, s1, oo, 1, 4);
    ref_roll(one, s1, wone, 1, 4);
    if (check(oo, wone, 4, "单行")) return 1;

    /* 随机大批量对拍，含大正数与大负数位移 */
    const size_t N = 1000, C = 67;
    float *bx = malloc(N * C * sizeof(float));
    float *bo = malloc(N * C * sizeof(float));
    float *bw = malloc(N * C * sizeof(float));
    int *bs = malloc(N * sizeof(int));
    if (!bx || !bo || !bw || !bs) return 2;
    srand(42);
    for (size_t i = 0; i < N * C; i++) bx[i] = (float)rand();
    for (size_t i = 0; i < N; i++) {
        bs[i] = rand() % (2 * (int)C + 11) - (int)C - 5;
    }
    t2_roll(bx, bs, bo, N, C);
    ref_roll(bx, bs, bw, N, C);
    int bad = check(bo, bw, N * C, "随机对拍");
    free(bx); free(bo); free(bw); free(bs);
    if (bad) return 1;

    /* 流式存储路径：覆盖各种行长（含奇数、非 8 倍数导致的非对齐目标），
     * 逐宽度与参考实现对拍，验证 NT 存储的对齐前缀/尾部处理无误 */
    const size_t widths[] = {1, 2, 3, 7, 8, 9, 15, 16, 17, 31, 32, 33,
                             63, 64, 100, 127, 128, 255, 256, 257};
    const size_t R = 2000;
    for (size_t wi = 0; wi < sizeof(widths) / sizeof(widths[0]); wi++) {
        size_t w = widths[wi];
        float *wx = malloc(R * w * sizeof(float));
        float *wo = malloc(R * w * sizeof(float));
        float *ww = malloc(R * w * sizeof(float));
        int *ws = malloc(R * sizeof(int));
        if (!wx || !wo || !ww || !ws) return 2;
        for (size_t i = 0; i < R * w; i++) wx[i] = (float)(i % 101);
        for (size_t i = 0; i < R; i++)
            ws[i] = (int)(i % (2 * w + 5)) - (int)w - 2;  /* 含负与越界 */
        t2_roll(wx, ws, wo, R, w);
        ref_roll(wx, ws, ww, R, w);
        bad = check(wo, ww, R * w, "流式路径对拍");
        free(wx); free(wo); free(ww); free(ws);
        if (bad) {
            printf("  出错行长 c=%zu\n", w);
            return 1;
        }
    }

    /* 输出缓冲故意偏移一个元素，验证非对齐基址下 NT 路径仍正确 */
    {
        const size_t w = 32, R2 = 500;
        float *base = malloc((R2 * w + 1) * sizeof(float));
        float *wx = malloc(R2 * w * sizeof(float));
        float *ww = malloc(R2 * w * sizeof(float));
        int *ws = malloc(R2 * sizeof(int));
        if (!base || !wx || !ww || !ws) return 2;
        float *wo = base + 1;  /* 4 字节偏移，破坏 32 字节对齐 */
        for (size_t i = 0; i < R2 * w; i++) wx[i] = (float)(i % 97);
        for (size_t i = 0; i < R2; i++) ws[i] = (int)(i % 13) - 6;
        t2_roll(wx, ws, wo, R2, w);
        ref_roll(wx, ws, ww, R2, w);
        bad = check(wo, ww, R2 * w, "非对齐基址");
        free(base); free(wx); free(ww); free(ws);
        if (bad) return 1;
    }

    /* 2 的幂行长的掩码快路径：穷举小行长下的全部正负位移，
     * 重点验证按位与对负位移、0、等于行长及更大值都给出正确余数 */
    {
        const size_t pows[] = {1, 2, 4, 8, 16, 32, 64, 128, 256};
        for (size_t pi = 0; pi < sizeof(pows) / sizeof(pows[0]); pi++) {
            size_t w = pows[pi];
            long lo = -(long)w - 2, hi = (long)w + 2;   /* 含 -w-2 .. w+2 */
            size_t rows = (size_t)(hi - lo + 1);
            float *px = malloc(rows * w * sizeof(float));
            float *po = malloc(rows * w * sizeof(float));
            float *pw = malloc(rows * w * sizeof(float));
            int *ps = malloc(rows * sizeof(int));
            if (!px || !po || !pw || !ps) return 2;
            for (size_t i = 0; i < rows * w; i++) px[i] = (float)(i % 89);
            for (size_t i = 0; i < rows; i++) ps[i] = (int)(lo + (long)i);
            t2_roll(px, ps, po, rows, w);
            ref_roll(px, ps, pw, rows, w);
            bad = check(po, pw, rows * w, "幂二掩码对拍");
            free(px); free(po); free(pw); free(ps);
            if (bad) {
                printf("  出错幂二行长 c=%zu\n", w);
                return 1;
            }
        }
    }

    /* 多行幂二行长：强制走多线程掩码路径，并混入极端正负位移 */
    {
        const size_t w = 32, R3 = 200000;
        float *qx = malloc(R3 * w * sizeof(float));
        float *qo = malloc(R3 * w * sizeof(float));
        float *qw = malloc(R3 * w * sizeof(float));
        int *qs = malloc(R3 * sizeof(int));
        if (!qx || !qo || !qw || !qs) return 2;
        srand(7);
        for (size_t i = 0; i < R3 * w; i++) qx[i] = (float)(rand() % 1000);
        for (size_t i = 0; i < R3; i++) {
            int v = rand() % 2001;
            qs[i] = v - 1000;                 /* -1000..1000，远超行长 */
        }
        t2_roll(qx, qs, qo, R3, w);
        ref_roll(qx, qs, qw, R3, w);
        bad = check(qo, qw, R3 * w, "多线程幂二掩码");
        free(qx); free(qo); free(qw); free(qs);
        if (bad) return 1;
    }

    printf("roll: correctness OK\n");
    return 0;
}

#ifndef __SANITIZE_ADDRESS__
static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

static int cmp_double(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static int bench(size_t elems, double limit_ms) {
    /* 固定 8 列：列最少、行数最多、每次搬运段最短，是最吃紧的形状 */
    const size_t c = 8, n = elems / c;
    float *x = malloc(elems * sizeof(float));
    float *o = malloc(elems * sizeof(float));
    int *s = malloc(n * sizeof(int));
    if (!x || !o || !s) return 2;
    for (size_t i = 0; i < elems; i++) x[i] = (float)i;
    for (size_t i = 0; i < n; i++) s[i] = (int)(i % 7) - 3;

    /* 预热一次，随后跑 5 次取中位数，平掉系统调度噪声 */
    t2_roll(x, s, o, n, c);
    const int REPS = 5;
    double t[REPS];
    for (int rep = 0; rep < REPS; rep++) {
        double t0 = now_ms();
        t2_roll(x, s, o, n, c);
        t[rep] = now_ms() - t0;
    }
    qsort(t, REPS, sizeof(double), cmp_double);
    double med = t[REPS / 2];
    printf("roll: %zu 元素中位耗时 %.3f ms（上限 %.0f ms，区间 %.2f~%.2f）%s\n",
           elems, med, limit_ms, t[0], t[REPS - 1],
           med <= limit_ms ? "OK" : "FAIL");
    free(x); free(o); free(s);
    return med <= limit_ms ? 0 : 1;
}
#endif

int main(void) {
    int rc = correctness();
    if (rc) return rc;
#ifndef __SANITIZE_ADDRESS__
    rc = bench(22000000, 13.0);
    if (rc) return rc;
    rc = bench(44000000, 26.0);
    if (rc) return rc;
#else
    printf("roll: ASan 构建，跳过性能计时\n");
#endif
    return 0;
}
