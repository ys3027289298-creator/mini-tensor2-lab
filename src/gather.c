#include "gather.h"
void t2_gather(const float *x, const int *idx, float *out, size_t n, size_t d) {
    /* 取行时乘的是行号而不是维度，第二行以后全错 */
    for (size_t i = 0; i < n; i++) out[i] = x[(size_t)idx[i] * i * d];
}
