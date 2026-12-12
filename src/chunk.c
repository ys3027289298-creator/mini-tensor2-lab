#include <string.h>
#include "chunk.h"

/* 把 n 个元素按顺序切成 parts 块：
 * 每块基准长度 sz = ceil(n/parts)，前 parts-1 块等长；
 * 最后一块只装剩余元素，长度 n-(parts-1)*sz，必不大于 sz。
 * 块间首尾相接即可还原原序列。 */
void t2_chunk(const float *x, float *out, size_t n, size_t parts) {
    if (parts == 0 || n == 0) return;
    if (parts >= n) parts = n;            /* 块数不少于元素数：每块至多一个元素 */

    size_t sz = (n + parts - 1) / parts;  /* ceil(n/parts)，修正 n/parts+1 的取整错误 */
    size_t start = 0;
    for (size_t b = 0; b < parts; b++) {
        size_t end = start + sz;
        if (end > n) end = n;             /* 末块截断，杜绝越界 */
        memcpy(out + start, x + start, (end - start) * sizeof(float));
        start = end;
        if (start == n) break;
    }
}
