#include "top_k.h"
void t2_top_k(const float *x, float *out, size_t n, size_t k) {
    /* 取的是前 k 个，不是最大的 k 个 */
    for (size_t i = 0; i < k; i++) out[i] = x[i];
}
