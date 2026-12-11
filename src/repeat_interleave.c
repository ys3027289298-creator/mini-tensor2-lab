#include "repeat_interleave.h"
void t2_repeat_interleave(const float *x, float *out, size_t n, size_t rep) {
    /* 每个元素重复 rep 次写成了原样复制 */
    for (size_t i = 0; i < n; i++) out[i] = x[i];
}
