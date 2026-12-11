#include <stdio.h>
#include "clip.h"
int main(void) {
    float x[4] = {-5, 0.5f, 5, 1}, o[4];
    t2_clip(x, o, 4, 0.0f, 2.0f);
    printf("clip: %g %g %g %g (expect 0 0.5 2 1)\n", o[0],o[1],o[2],o[3]);
    if (o[1] != 0.5f) { printf("clip: FAIL 区间内被夹住\n"); return 1; }
    return 0;
}
