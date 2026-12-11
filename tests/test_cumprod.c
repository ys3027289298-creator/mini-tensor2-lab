#include <stdio.h>
#include "cumprod.h"
int main(void) {
    float x[4] = {2,3,4,5}, o[4];
    t2_cumprod(x, o, 4);
    printf("cumprod: %g %g %g %g (expect 2 6 24 120)\n", o[0],o[1],o[2],o[3]);
    if (o[3] != 120.0f) { printf("cumprod: FAIL 没有累乘\n"); return 1; }
    return 0;
}
