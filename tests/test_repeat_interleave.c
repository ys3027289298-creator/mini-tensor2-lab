#include <stdio.h>
#include "repeat_interleave.h"
int main(void) {
    float x[2] = {7,8}, o[4];
    t2_repeat_interleave(x, o, 2, 2);
    printf("repeat: %g %g %g %g (expect 7 7 8 8)\n", o[0],o[1],o[2],o[3]);
    if (o[1] != 7.0f) { printf("repeat: FAIL 没重复\n"); return 1; }
    return 0;
}
