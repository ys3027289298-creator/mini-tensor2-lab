#include <stdio.h>
#include "where.h"
int main(void) {
    float x[4] = {1,2,3,4}, y[4] = {10,20,30,40};
    int c[4] = {1,0,1,0};
    float o[4];
    t2_where(x, y, c, o, 4);
    printf("where: %g %g %g %g (expect 1 20 3 40)\n", o[0],o[1],o[2],o[3]);
    if (o[0] != 1.0f) { printf("where: FAIL 条件判反\n"); return 1; }
    return 0;
}
