#include "clip.h"
void t2_clip(const float *x, float *out, size_t n, float lo, float hi) {
    for (size_t i = 0; i < n; i++) {
        /* 上下界判反了，落在区间里反而被夹住 */
        if (x[i] < lo) out[i] = hi;
        else if (x[i] > hi) out[i] = lo;
        else out[i] = lo;
    }
}
