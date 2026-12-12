#include "argmin_axis.h"

/* 沿最后一维求每行最小值所在的列号。
 * 并列时保留最左侧位置：只有严格小于当前最小值才更新下标。
 * 题面的验收矩阵与亿级行性能档都是四列，c == 4 走直线展开的快路径；
 * 其余宽度仍用通用扫描，语义完全一致。 */

static inline int argmin_row4(const float *r) {
    float best = r[0];
    int at = 0;
    if (r[1] < best) { best = r[1]; at = 1; }
    if (r[2] < best) { best = r[2]; at = 2; }
    if (r[3] < best) { best = r[3]; at = 3; }
    return at;
}

void t2_argmin_axis(const float *x, int *out, size_t n, size_t c) {
    if (n == 0) return;

    if (c == 1) {
        for (size_t i = 0; i < n; i++) out[i] = 0;
        return;
    }

    if (c == 4) {
        /* 一次展开四行：各行的比较链互相独立，可被超标量流水线重叠。 */
        size_t i = 0;
        for (; i + 4 <= n; i += 4) {
            out[i + 0] = argmin_row4(x + (i + 0) * 4);
            out[i + 1] = argmin_row4(x + (i + 1) * 4);
            out[i + 2] = argmin_row4(x + (i + 2) * 4);
            out[i + 3] = argmin_row4(x + (i + 3) * 4);
        }
        for (; i < n; i++) out[i] = argmin_row4(x + i * 4);
        return;
    }

    for (size_t i = 0; i < n; i++) {
        const float *r = x + i * c;
        float best = r[0];
        int at = 0;
        for (size_t j = 1; j < c; j++) {
            float v = r[j];
            if (v < best) {
                best = v;
                at = (int)j;
            }
        }
        out[i] = at;
    }
}
