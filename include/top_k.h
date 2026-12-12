#include <stddef.h>
/* x: rows 行 n 列；out: rows 行 k 列。每行取最大的 k 个，按降序写出。
   k >= n 时整行原样复制（结果与原来相同），out 最后一维为 n。 */
void t2_top_k(const float *x, float *out, size_t rows, size_t n, size_t k);
