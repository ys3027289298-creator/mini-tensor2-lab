#include <stdio.h>
#include "argmax_axis.h"
int main(void) {
    float x[6] = {-1,-2,-3, 1,5,3};
    int o[2];
    t2_argmax_axis(x, o, 2, 3);
    printf("argmax_axis: %d %d (expect 0 1)\n", o[0], o[1]);
    if (o[1] != 1) { printf("argmax_axis: FAIL 第二行错\n"); return 1; }
    return 0;
}
