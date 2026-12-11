#include <stdio.h>
#include "sort_axis.h"
int main(void) {
    float x[6] = {3,1,2, 6,5,4}, o[6];
    t2_sort_axis(x, o, 2, 3);
    printf("sort_axis: %g %g %g | %g %g %g (expect 1 2 3 | 4 5 6)\n",
           o[0],o[1],o[2],o[3],o[4],o[5]);
    if (o[2] != 3.0f) { printf("sort_axis: FAIL 只排两个位置\n"); return 1; }
    return 0;
}
