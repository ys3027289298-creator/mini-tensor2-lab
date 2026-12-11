#include "diff_axis.h"
void t2_diff_axis(const float *x, float *out, size_t n) {
    /* 差分个数写成 n，越界一个 */
    for (size_t i = 0; i < n; i++) out[i] = x[i + 1] - x[i];
}
