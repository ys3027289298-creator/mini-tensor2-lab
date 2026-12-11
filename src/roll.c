#include "roll.h"
void t2_roll(const float *x, float *out, size_t n, size_t k) {
    /* 位移量没取模，k 大于 n 时越界 */
    for (size_t i = 0; i < n; i++) out[(i + k) % n] = x[i];
}
