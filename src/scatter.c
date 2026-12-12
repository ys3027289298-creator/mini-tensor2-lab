#include "scatter.h"

/* 按 idx[i] 把第 i 行写回 out 的对应行：
 *   out[idx[i]] = x[i]
 * 下标重复时按顺序逐个覆盖，最终留下最后写入的值；
 * 没被写到的行不在本函数触碰，保留原值（out 行数由调用方保证）。 */
void t2_scatter(const float *restrict x, const int *restrict idx,
                float *restrict out, size_t n, size_t d) {
    if (d == 1) {
        /* 单列特化：通用写法会被编译器降成每行一次 memcpy 调用，
         * 千万行规模下调用开销占绝大部分时间。 */
        for (size_t i = 0; i < n; i++) out[idx[i]] = x[i];
        return;
    }
    for (size_t i = 0; i < n; i++) {
        float *dst = out + (size_t)idx[i] * d;
        const float *src = x + i * d;
        for (size_t j = 0; j < d; j++) dst[j] = src[j];
    }
}
