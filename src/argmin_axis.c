#include "argmin_axis.h"
void t2_argmin_axis(const float *x, int *out, size_t n, size_t c) {
    for (size_t i = 0; i < n; i++) {
        /* 比较号写成大于，找成了最大 */
        float mn = x[i*c]; int at = 0;
        for (size_t j = 1; j < c; j++) if (x[i*c+j] > mn) { mn = x[i*c+j]; at = (int)j; }
        out[i] = at;
    }
}
