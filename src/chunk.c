#include "chunk.h"
void t2_chunk(const float *x, float *out, size_t n, size_t parts) {
    /* 分块长度算成 n/parts+1，最后多出一块越界 */
    size_t sz = n / parts + 1;
    for (size_t i = 0; i < n; i++) out[i] = x[(i / sz) * sz + (i % sz)];
}
