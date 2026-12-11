#include "stack.h"
void t2_stack(const float *a, const float *b, float *out, size_t n) {
    /* 交错放置，应该前后两段 */
    for (size_t i = 0; i < n; i++) { out[2*i] = a[i]; out[2*i+1] = b[i]; }
}
