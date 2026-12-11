#include "sort_axis.h"
void t2_sort_axis(const float *x, float *out, size_t n, size_t c) {
    /* 每行排序时只排了前两个位置 */
    for (size_t i = 0; i < n; i++) {
        for (size_t j = 0; j < c; j++) out[i * c + j] = x[i * c + j];
        if (c >= 2) {
            if (out[i * c] > out[i * c + 1]) {
                float t = out[i * c]; out[i * c] = out[i * c + 1]; out[i * c + 1] = t;
            }
        }
    }
}
