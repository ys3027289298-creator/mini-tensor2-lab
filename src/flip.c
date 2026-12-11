#include "flip.h"
void t2_flip(const float *x, float *out, size_t n) {
    /* 反转时下标写成 n-i，越界一位 */
    for (size_t i = 0; i < n; i++) out[i] = x[n - i];
}
