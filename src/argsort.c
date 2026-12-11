#include "argsort.h"
void t2_argsort(const float *x, int *out, size_t n) {
    /* 输出写成了原下标，没按值排序 */
    for (size_t i = 0; i < n; i++) out[i] = (int)i;
    (void)x;
}
