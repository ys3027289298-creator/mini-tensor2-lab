#include <stdio.h>
#include <string.h>
#include "one_hot.h"
int main(void) {
    int idx[2] = {1, 2};
    float o[6];
    memset(o, 0, sizeof o);
    t2_one_hot(idx, o, 2, 3);
    printf("one_hot: row0 %g %g %g (expect 0 1 0)\n", o[0],o[1],o[2]);
    if (o[1] != 1.0f) { printf("one_hot: FAIL 置的不是一\n"); return 1; }
    return 0;
}
