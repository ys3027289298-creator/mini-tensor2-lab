#include <stdio.h>
#include "tile.h"
int main(void) {
    float x[3] = {1,2,3}, o[9];
    t2_tile(x, o, 3, 3);
    printf("tile: %g %g %g %g %g %g (expect 1 2 3 1 2 3)\n",
           o[0],o[1],o[2],o[3],o[4],o[5]);
    if (o[3] != 1.0f) { printf("tile: FAIL 只复制一遍\n"); return 1; }
    return 0;
}
