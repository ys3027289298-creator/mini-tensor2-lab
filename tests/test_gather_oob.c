/*
 * test_gather_oob —— 验证 void 入口 t2_gather 对越界下标的报错约定。
 *
 * 这是仓库原夹具里的那批混合下标：x 为 2 行 × 3 列（n=2,d=3），
 * idx={1,2}，其中 2 超出 [0,2)。按约定 t2_gather 必须报错并以非零
 * 状态退出（实现里向 stderr 打印诊断后 exit(EXIT_FAILURE)，即码 1），
 * 而不是静默把越界下标改成 0、去取第一行。
 *
 * 因此本程序的“成功”就是进程以状态码 1 结束：若实现回归成静默取行，
 * t2_gather 会正常返回，本程序随后 return 2，验收脚本据此判失败。
 * 由 verify.sh 与平台验证脚本以独立进程方式运行并检查退出码。
 */
#include <stdio.h>
#include "gather.h"

int main(void) {
    float x[6] = {1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f};
    int idx[2] = {1, 2}; /* idx[1]=2 越界（合法行号只有 0、1） */
    float o[6] = {0};

    t2_gather(x, idx, o, 2, 3);

    /* 走到这里说明越界没有报错——契约被破坏。 */
    printf("gather_oob: FAIL 越界下标未触发报错，o[0]=%g（不应取到第一行）\n", o[0]);
    return 2;
}
