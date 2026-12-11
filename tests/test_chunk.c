#include <stdio.h>
#include "chunk.h"
int main(void) {
    float x[6] = {1,2,3,4,5,6}, o[6];
    t2_chunk(x, o, 6, 3);
    printf("chunk: %g %g %g %g %g %g (expect 1 2 3 4 5 6)\n",
           o[0],o[1],o[2],o[3],o[4],o[5]);
    if (o[2] != 3.0f) { printf("chunk: FAIL 分块长度算错\n"); return 1; }
    return 0;
}
