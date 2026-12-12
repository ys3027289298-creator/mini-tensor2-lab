#include <stdio.h>
#include "cumprod.h"

/* 与 verify_cumprod.c 的五项要求保持一致的仓库内自测；规模刻意取小，
 * 使默认的 ASan/UBSan 构建（make run）也能快速跑完。 */
static int failures = 0;

static void check_int(const char *name, int cond) {
    if (!cond) {
        printf("cumprod: FAIL %s\n", name);
        failures++;
    }
}

int main(void) {
    /* 1. 普通累乘：{2,3,4,5} -> {2,6,24,120} */
    float x[4] = {2, 3, 4, 5}, o[4];
    t2_cumprod(x, o, 4);
    printf("cumprod: %g %g %g %g (expect 2 6 24 120)\n", o[0], o[1], o[2], o[3]);
    check_int("普通累乘末值", o[3] == 120.0f);
    check_int("普通累乘逐项", o[0] == 2.0f && o[1] == 6.0f && o[2] == 24.0f);

    /* 2. 含零：零位置及之后全为零，之前保持累乘 */
    float z[6] = {2, 3, 0, 4, 5, 6}, zo[6];
    t2_cumprod(z, zo, 6);
    printf("cumprod zero: %g %g %g %g %g %g (expect 2 6 0 0 0 0)\n",
           zo[0], zo[1], zo[2], zo[3], zo[4], zo[5]);
    check_int("含零传播", zo[0] == 2.0f && zo[1] == 6.0f &&
                        zo[2] == 0.0f && zo[3] == 0.0f &&
                        zo[4] == 0.0f && zo[5] == 0.0f);

    /* 3. 全一：输出全一（64 个，跨过 16/32 向量块） */
    float ones[64], oo[64];
    for (int i = 0; i < 64; i++) ones[i] = 1.0f;
    t2_cumprod(ones, oo, 64);
    for (int i = 0; i < 64; i++) check_int("全一", oo[i] == 1.0f);

    /* 4. 全二：前 16 项为 2^(i+1)，第十个位置（下标 9）必须是 1024 */
    float twos[16], to[16];
    for (int i = 0; i < 16; i++) twos[i] = 2.0f;
    t2_cumprod(twos, to, 16);
    printf("cumprod twos:");
    for (int i = 0; i < 12; i++) printf(" %g", to[i]);
    printf(" (第10个位置=%g, expect 1024)\n", to[9]);
    for (int i = 0; i < 16; i++) {
        float expect = (float)(1U << (i + 1));
        check_int("全二幂序列", to[i] == expect);
    }
    check_int("第十个位置=1024", to[9] == 1024.0f);

    /* 5. 边界长度扫掠：1/2 模式（乘积恒为 2 的幂，可逐位核对），含 n=0 */
    for (size_t n = 0; n <= 80; n++) {
        float a[84], r[84], g[84];
        for (size_t i = 0; i < n; i++) a[i] = ((i & 3u) == 3u) ? 2.0f : 1.0f;
        if (n > 5) a[5] = 0.0f;
        float p = 1.0f;
        for (size_t i = 0; i < n; i++) { p *= a[i]; r[i] = p; }
        t2_cumprod(a, g, n);
        for (size_t i = 0; i < n; i++) check_int("边界长度逐位一致", g[i] == r[i]);
    }

    if (failures) {
        printf("cumprod: FAIL %d 处断言\n", failures);
        return 1;
    }
    printf("cumprod: ALL CHECKS PASS\n");
    return 0;
}
