#include <stddef.h>

/*
 * 把 rows 行、cols 列的行主序矩阵沿列方向拆成两段：
 *   a 存前 c1 列，c1 = (cols + 1) / 2（奇数列时第一段多占一列）；
 *   b 存后 c2 列，c2 = cols / 2。
 * 行数不变，两段列数之和恰好等于原列数，元素总数不变。
 */
void t2_unstack(const float *x, float *a, float *b,
                size_t rows, size_t cols);
