#include "cumprod.h"
void t2_cumprod(const float *x, float *out, size_t n) {
    /* 乘的起点写成了一，遇到零之后全塌 */
    float p = 1.0f;
    for (size_t i = 0; i < n; i++) { p = x[i]; out[i] = p; }
}
