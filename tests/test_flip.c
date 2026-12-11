#include <stdio.h>
#include "flip.h"
int main(void) {
    float x[4] = {1,2,3,4}, o[4];
    t2_flip(x, o, 4);
    printf("flip: %g %g %g %g (expect 4 3 2 1)\n", o[0],o[1],o[2],o[3]);
    if (o[0] != 4.0f) { printf("flip: FAIL 下标越界一位\n"); return 1; }
    return 0;
}
