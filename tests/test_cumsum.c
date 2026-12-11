#include <stdio.h>
#include "cumsum.h"
int main(void) {
    float x[4] = {1,2,3,4}, o[4];
    t2_cumsum(x, o, 4);
    printf("cumsum: %g %g %g %g (expect 1 3 6 10)\n", o[0],o[1],o[2],o[3]);
    if (o[3] != 10.0f) { printf("cumsum: FAIL 每步从零开始\n"); return 1; }
    return 0;
}
