#include "tile.h"
void t2_tile(const float *restrict x, float *restrict out, size_t n, size_t rep) {
    /* 把 x 整体作为一块连续复制 rep 遍，输出长度为 n * rep */
    for (size_t r = 0; r < rep; r++) {
        for (size_t i = 0; i < n; i++) {
            out[r * n + i] = x[i];
        }
    }
}
