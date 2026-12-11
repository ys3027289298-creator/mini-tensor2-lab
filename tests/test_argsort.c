#include <stdio.h>
#include "argsort.h"
int main(void) {
    float x[4] = {30,10,40,20};
    int o[4];
    t2_argsort(x, o, 4);
    printf("argsort: %d %d %d %d (expect 1 3 0 2)\n", o[0],o[1],o[2],o[3]);
    if (o[0] != 1) { printf("argsort: FAIL 没排序\n"); return 1; }
    return 0;
}
