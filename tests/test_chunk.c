#include <stdio.h>
#include <stddef.h>
#include "chunk.h"

/* 期望分块长度：ceil(n/parts)，与 src/chunk.c 的边界规则一致。
   返回实际非空块数，块长写入 sizes（调用方保证容量足够）。 */
static size_t expected_sizes(size_t n, size_t parts, size_t *sizes) {
    size_t p = (parts == 0) ? 0 : (parts < n ? parts : n);
    if (p == 0) return 0;
    size_t sz = (n + p - 1) / p;
    size_t start = 0, k = 0;
    while (start < n) {
        size_t end = start + sz;
        if (end > n) end = n;
        sizes[k++] = end - start;
        start = end;
    }
    return k;
}

static int run_case(size_t n, size_t parts) {
    float x[64], o[64];
    if (n > 64) { printf("case too large for static buffer\n"); return 1; }
    for (size_t i = 0; i < n; i++) x[i] = (float)(i + 1);

    t2_chunk(x, o, n, parts);

    size_t sizes[64];
    size_t k = expected_sizes(n, parts, sizes);
    int fail = 0;

    /* 标准 3：按顺序接起来等于原来 */
    for (size_t i = 0; i < n; i++)
        if (o[i] != (float)(i + 1)) { printf("  还原失败 @%zu\n", i); fail = 1; }

    /* 块数不超过请求数，且每块非空 */
    if (k > parts) { printf("  块数 %zu 超过请求 %zu\n", k, parts); fail = 1; }
    for (size_t b = 0; b < k; b++)
        if (sizes[b] == 0) { printf("  出现空块\n"); fail = 1; }

    /* 标准 1：前 k-1 块等长 */
    for (size_t b = 1; b + 1 < k; b++)
        if (sizes[b] != sizes[0]) { printf("  前块不等长\n"); fail = 1; }

    /* 标准 2：最后一块不长于前面任何一块 */
    for (size_t b = 0; b + 1 < k; b++)
        if (sizes[k - 1] > sizes[b]) { printf("  末块长于前块\n"); fail = 1; }

    /* 块长之和等于 n */
    size_t sum = 0;
    for (size_t b = 0; b < k; b++) sum += sizes[b];
    if (sum != n) { printf("  块长之和 %zu != %zu\n", sum, n); fail = 1; }

    printf("  n=%zu parts=%zu -> %zu 块, 长度:", n, parts, k);
    for (size_t b = 0; b < k; b++) printf(" %zu", sizes[b]);
    printf(" %s\n", fail ? "FAIL" : "ok");
    return fail;
}

int main(void) {
    int fails = 0;
    /* 原始回归用例：n 是 parts 的倍数，三块等长 */
    fails += run_case(6, 3);
    /* 题目采样：n 比 3 的倍数多 2，末块应更短而非长一倍 */
    fails += run_case(8, 3);   /* 期望 3 3 2 */
    fails += run_case(5, 3);   /* 期望 2 2 1 */
    fails += run_case(11, 3);  /* 期望 4 4 3 */
    /* 题目采样：n 比块数还少，末块也不得偏长 */
    fails += run_case(2, 3);   /* 期望 1 1 */
    fails += run_case(1, 3);
    /* 边界与一般情形 */
    fails += run_case(3, 3);
    fails += run_case(7, 3);
    fails += run_case(9, 3);
    fails += run_case(10, 4);

    if (fails) { printf("chunk: FAIL %d 组\n", fails); return 1; }
    printf("chunk: all cases pass\n");
    return 0;
}
