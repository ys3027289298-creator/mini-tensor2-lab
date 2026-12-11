#include <stdio.h>
#include "unstack.h"
int main(void) {
    float x[6] = {1,2,3,4,5,6}, a[3], b[3];
    t2_unstack(x, a, b, 3);
    printf("unstack: a %g %g %g | b %g %g %g (expect 1 2 3 | 4 5 6)\n",
           a[0],a[1],a[2],b[0],b[1],b[2]);
    if (b[0] != 4.0f) { printf("unstack: FAIL 两段取同一半\n"); return 1; }
    return 0;
}
