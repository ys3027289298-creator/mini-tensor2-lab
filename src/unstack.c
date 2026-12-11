#include "unstack.h"
void t2_unstack(const float *x, float *a, float *b, size_t n) {
    /* 拆的时候两段都取了前一半 */
    for (size_t i = 0; i < n; i++) { a[i] = x[i]; b[i] = x[i]; }
}
