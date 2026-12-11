#include <stdio.h>
#include "gather.h"
int main(void) {
    float x[6] = {1,2,3,4,5,6};
    int idx[2] = {1, 2};
    float o[2];
    t2_gather(x, idx, o, 2, 3);
    printf("gather: %g %g (expect 4 7?)\n", o[0], o[1]);
    printf("gather: row0 first is %g (expect 4)\n", o[0]);
    if (o[0] != 4.0f) { printf("gather: FAIL 行号算错\n"); return 1; }
    return 0;
}
