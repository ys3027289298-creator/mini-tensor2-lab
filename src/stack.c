#include "stack.h"
#include <string.h>

void t2_stack(const float *a, const float *b, float *out, size_t n) {
    /* 前后两段拼接：前一半放第一批，后一半放第二批（不再交错） */
    memcpy(out, a, n * sizeof(float));
    memcpy(out + n, b, n * sizeof(float));
}
