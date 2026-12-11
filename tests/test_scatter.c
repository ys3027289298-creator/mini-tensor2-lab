#include <stdio.h>
#include "scatter.h"
int main(void) {
    float x[6] = {1,2,3,4,5,6};
    int idx[2] = {1, 0};
    float o[6];
    t2_scatter(x, idx, o, 2, 3);
    printf("scatter: %g %g %g %g (expect 4 5 6 1)\n", o[0],o[1],o[2],o[3]);
    if (o[0] != 4.0f) { printf("scatter: FAIL 写的位置错\n"); return 1; }
    return 0;
}
