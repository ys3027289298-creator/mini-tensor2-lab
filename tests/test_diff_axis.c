#include <stdio.h>
#include "diff_axis.h"
int main(void) {
    float x[4] = {1,3,6,10}, o[3];
    t2_diff_axis(x, o, 3);
    printf("diff: %g %g %g (expect 2 3 4)\n", o[0],o[1],o[2]);
    if (o[0] != 2.0f) { printf("diff: FAIL 越界\n"); return 1; }
    return 0;
}
