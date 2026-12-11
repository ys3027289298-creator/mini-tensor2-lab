#include "one_hot.h"
void t2_one_hot(const int *idx, float *out, size_t n, size_t c) {
    /* 置一的位置写成了行的值，越界 */
    for (size_t i = 0; i < n; i++) out[i * c + (size_t)idx[i]] = (float)i;
}
