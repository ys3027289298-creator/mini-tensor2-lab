#include <stdio.h>
#include "argmin_axis.h"
int main(void) {
    float x[6] = {3,1,2, 9,8,7};
    int o[2];
    t2_argmin_axis(x, o, 2, 3);
    printf("argmin_axis: %d %d (expect 1 2)\n", o[0], o[1]);
    if (o[0] != 1) { printf("argmin_axis: FAIL 找成了最大\n"); return 1; }
    return 0;
}
