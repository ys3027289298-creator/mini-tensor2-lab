#include "scatter.h"
void t2_scatter(const float *x, const int *idx, float *out, size_t n, size_t d) {
    /* 写的位置用了源行号，应该用目标行号 */
    for (size_t i = 0; i < n; i++)
        for (size_t j = 0; j < d; j++) out[i * d + j] = x[(size_t)idx[i] * d + j];
}
