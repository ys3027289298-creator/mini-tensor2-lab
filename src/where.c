#include "where.h"
void t2_where(const float *x, const float *y, const int *c, float *out, size_t n) {
    /* 条件判反，非零时取 y */
    for (size_t i = 0; i < n; i++) out[i] = c[i] ? y[i] : x[i];
}
