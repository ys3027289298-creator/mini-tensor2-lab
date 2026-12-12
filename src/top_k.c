#include "top_k.h"
#include <string.h>

void t2_top_k(const float *x, float *out, size_t rows, size_t n, size_t k) {
    if (rows == 0 || n == 0) return;
    if (k >= n) {
        /* 请求个数不小于原来维度：结果与原来相同，一次性拷贝 */
        if (out != x) memcpy(out, x, rows * n * sizeof *x);
        return;
    }
    for (size_t r = 0; r < rows; r++) {
        const float *row = x + r * n;
        float *o = out + r * k;
        /* 先放前 k 个并就地降序 */
        for (size_t j = 0; j < k; j++) {
            float v = row[j];
            size_t i = j;
            while (i > 0 && o[i - 1] < v) { o[i] = o[i - 1]; i--; }
            o[i] = v;
        }
        /* 其余元素只有大于当前第 k 大才插入 */
        for (size_t j = k; j < n; j++) {
            float v = row[j];
            if (v <= o[k - 1]) continue;
            size_t i = k - 1;
            while (i > 0 && o[i - 1] < v) { o[i] = o[i - 1]; i--; }
            o[i] = v;
        }
    }
}
