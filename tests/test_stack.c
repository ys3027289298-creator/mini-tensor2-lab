#include <stdio.h>
#include "stack.h"
int main(void) {
    float a[3] = {1,2,3}, b[3] = {10,20,30}, o[6];
    t2_stack(a, b, o, 3);
    printf("stack: %g %g %g %g %g %g (expect 1 2 3 10 20 30)\n",
           o[0],o[1],o[2],o[3],o[4],o[5]);
    if (o[1] != 2.0f) { printf("stack: FAIL 交错放置\n"); return 1; }
    return 0;
}
