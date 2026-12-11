#include "tile.h"
void t2_tile(const float *x, float *out, size_t n, size_t rep) {
    /* 只复制了一遍，没有重复 rep 次 */
    for (size_t i = 0; i < n; i++) out[i] = x[i];
}
