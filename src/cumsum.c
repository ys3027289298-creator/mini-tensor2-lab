#include "cumsum.h"
void t2_cumsum(const float *x, float *out, size_t n) {
    /* 累加变量没在循环外初始化，每步都从零开始 */
    for (size_t i = 0; i < n; i++) { float s = 0; s += x[i]; out[i] = s; }
}
