#include "repeat_interleave.h"
void t2_repeat_interleave(const float *restrict x, float *restrict out, size_t n, size_t rep) {
    /* 每个元素连续重复 rep 次，输出长度为 n * rep */
    size_t k = 0;
    for (size_t i = 0; i < n; i++) {
        for (size_t r = 0; r < rep; r++) {
            out[k++] = x[i];
        }
    }
}
