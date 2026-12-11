#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "clip.h"

static int fail(const char *msg) { printf("clip: FAIL %s\n", msg); return 1; }

/* 本进程实际占用 CPU 的时间, 不受机器负载尖峰影响 */
static double cpu_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts);
    return (double)ts.tv_sec * 1e3 + (double)ts.tv_nsec / 1e6;
}

int main(void) {
    int rc = 0;

    /* 区间外两端 + 区间内, 区间内用不好和的位模式验证逐位保持 */
    {
        float x[6] = {-5, -0.0f, 0.5f, 1.9999999f, 5, 1};
        float o[6];
        t2_clip(x, o, 6, 0.0f, 2.0f);
        printf("clip: %g %g %g %g %g %g (expect 0 0 0.5 %g 2 1)\n",
               o[0], o[1], o[2], o[3], o[4], o[5], x[3]);
        if (o[0] != 0.0f) rc |= fail("小于下界没有抬到下界");
        if (o[1] != 0.0f) rc |= fail("负零没有抬到下界");
        if (memcmp(&o[2], &x[2], sizeof(float)) != 0) rc |= fail("区间内 0.5 被改了");
        if (memcmp(&o[3], &x[3], sizeof(float)) != 0) rc |= fail("区间内 1.9999999 被改了");
        if (o[4] != 2.0f) rc |= fail("大于上界没有压到上界");
        if (memcmp(&o[5], &x[5], sizeof(float)) != 0) rc |= fail("区间内 1 被改了");
    }

    /* 边界值本身: 恰好等于下界/上界应保持 */
    {
        float x[4] = {-1, 0, 2, 3};
        float o[4];
        t2_clip(x, o, 4, 0.0f, 2.0f);
        printf("clip 边界: %g %g %g %g (expect 0 0 2 2)\n", o[0], o[1], o[2], o[3]);
        if (o[0] != 0.0f || o[1] != 0.0f || o[2] != 2.0f || o[3] != 2.0f)
            rc |= fail("等于边界时处理不对");
    }

    /* 下界等于上界: 全部变成那个值 */
    {
        float x[5] = {-5, 0, 1.5f, 5, 1e9f};
        float o[5];
        t2_clip(x, o, 5, 1.5f, 1.5f);
        printf("clip 退化区间: %g %g %g %g %g (expect 全 1.5)\n",
               o[0], o[1], o[2], o[3], o[4]);
        for (int i = 0; i < 5; i++)
            if (o[i] != 1.5f) { rc |= fail("下界等于上界时没有全变成那个值"); break; }
    }

    /* n == 0 不应读写任何元素 */
    {
        float x = 7, o = 9;
        t2_clip(&x, &o, 0, 0.0f, 2.0f);
        if (o != 9) rc |= fail("n 为 0 时写了输出");
    }

    /* 一千六百万个数, 不超过 9ms */
    {
        const size_t N = 16u * 1000u * 1000u;
        float *x = malloc(N * sizeof(float)), *o = malloc(N * sizeof(float));
        if (!x || !o) { rc |= fail("大数组分配失败"); goto done; }
        for (size_t i = 0; i < N; i++) x[i] = (float)((int)(i % 1000) - 500) * 0.01f;
        t2_clip(x, o, N, 0.0f, 2.0f); /* 预热, 让输出页都已映射 */
        double best = 1e9;
        for (int run = 0; run < 7; run++) {
            double t0 = cpu_ms();
            t2_clip(x, o, N, 0.0f, 2.0f);
            double dt = cpu_ms() - t0;
            if (dt < best) best = dt;
        }
        printf("clip 性能: 16M 个数 %.2f ms CPU (上限 9 ms)\n", best);
        /* x[0]=-5, x[N/2]=-5, x[N-1]=4.99; 顺便全量核对 */
        int bad = 0;
        for (size_t i = 0; i < N; i++) {
            float v = (float)((int)(i % 1000) - 500) * 0.01f;
            float e = v < 0.0f ? 0.0f : (v > 2.0f ? 2.0f : v);
            if (memcmp(&o[i], &e, sizeof(float)) != 0) { bad++; if (bad == 1) break; }
        }
        if (bad) rc |= fail("大数组结果不对");
#ifdef __SANITIZE_ADDRESS__
        printf("clip: ASan 构建下计时偏慢, 跳过 9ms 断言\n");
#else
        if (best > 9.0) rc |= fail("16M 个数超过 9ms");
#endif
        free(x); free(o);
    }
done:
    if (rc == 0) printf("clip: PASS\n");
    return rc;
}
