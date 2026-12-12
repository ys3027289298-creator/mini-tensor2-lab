#ifndef T2_GATHER_H
#define T2_GATHER_H

#include <stddef.h>

/*
 * t2_gather —— 按行索引取值（row gather）。
 *
 * 行优先布局：x 是一张每行 d 个 float 的源表；idx[i] 是第 i 个输出行
 * 要取的源行号；out 至少有 n*d 个 float，语义为
 *
 *     out[i*d + j] = x[(size_t)idx[i]*d + j],  0 <= i < n, 0 <= j < d
 *
 * n 同时是下标个数与输出行数；n == 0（下标为空）时不做任何写操作，
 * 输出为空。
 *
 * 越界约定：合法下标必须满足 0 <= idx[i] < rows。原始签名没有单独的
 * 源表行数参数，因此 t2_gather 沿用本实验库 (x, idx, out, n, d) 的
 * 既有约定——源表与下标批共用外层维 n（仓库自带夹具正是
 * x[6]={1..6}、n=2、d=3、idx={1,2}，其中 2 即越界下标）。
 * 一旦发现越界，t2_gather 会向 stderr 打印诊断并以状态码 1 终止进程，
 * 绝不把越界下标静默改成 0 去取第一行。
 *
 * 需要显式给出源表行数、或希望在进程内拿到错误码而不是终止进程时，
 * 使用 t2_gather_check：成功返回 0；参数非法或存在越界下标返回 -1
 * （并打印第一条越界信息），且校验阶段先于一切拷贝，失败时不会触碰
 * out 的内容。
 */
int t2_gather_check(const float *x, const int *idx, float *out,
                    size_t n, size_t d, size_t rows);

/* 实验室原始入口：源表行数按 n 处理；越界即报错（进程退出码 1）。 */
void t2_gather(const float *x, const int *idx, float *out,
               size_t n, size_t d);

#endif /* T2_GATHER_H */
