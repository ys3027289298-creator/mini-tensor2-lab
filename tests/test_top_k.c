#include <stdio.h>
#include "top_k.h"
int main(void) {
    float x[6] = {3,1,4,1,5,9}, o[3];
    t2_top_k(x, o, 6, 3);
    printf("top_k: %g %g %g (expect 9 5 4)\n", o[0],o[1],o[2]);
    if (o[0] != 9.0f) { printf("top_k: FAIL 取的是前 k 个\n"); return 1; }
    return 0;
}
