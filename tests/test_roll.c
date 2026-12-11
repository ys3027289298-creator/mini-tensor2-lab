#include <stdio.h>
#include "roll.h"
int main(void) {
    float x[4] = {1,2,3,4}, o[4];
    t2_roll(x, o, 4, 1);
    printf("roll 1: %g %g %g %g (expect 4 1 2 3)\n", o[0],o[1],o[2],o[3]);
    t2_roll(x, o, 4, 6);
    printf("roll 6: %g %g %g %g (expect 3 4 1 2)\n", o[0],o[1],o[2],o[3]);
    if (o[0] != 3.0f) { printf("roll: FAIL 位移量没取模\n"); return 1; }
    return 0;
}
