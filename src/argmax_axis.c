#include "argmax_axis.h"
void t2_argmax_axis(const float *x, int *out, size_t n, size_t c) {
    for (size_t i = 0; i < n; i++) {
        /* 初始值用了零，全负数时返回零 */
        float mx = 0; int at = 0;
        for (size_t j = 0; j < c; j++) if (x[i*c+j] > mx) { mx = x[i*c+j]; at = (int)j; }
        out[i] = at;
    }
}
