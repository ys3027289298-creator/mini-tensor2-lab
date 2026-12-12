#include <stdio.h>
#include "argmax_axis.h"

#define ROWS 7
#define COLS 16

static int check(const char *what, const int *out, const int *want, int n) {
    for (int i = 0; i < n; i++) {
        if (out[i] != want[i]) {
            printf("argmax_axis: FAIL %s row %d: got %d want %d\n",
                   what, i, out[i], want[i]);
            return 0;
        }
    }
    return 1;
}

int main(void) {
    /* every row is positive */
    float pos[] = {
        1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
        16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1,
        1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    };
    int want_pos[] = {15, 0, 0};
    int o[ROWS];

    /* every row is negative: the whole point of the report */
    float neg[] = {
        -9, -8, -7, -6, -5, -4, -3, -2, -1, -10, -11, -12, -13, -14, -15, -16,
        -16, -15, -14, -13, -12, -11, -10, -9, -8, -7, -6, -5, -4, -3, -2, -1,
        -3, -1, -4, -1, -5, -9, -2, -6, -5, -3, -5, -8, -9, -7, -9, -3,
        -5, -5, -5, -5, -5, -5, -5, -5, -5, -5, -5, -5, -5, -5, -5, -5,
        -7, -7, -7, -7, -7, -7, -7, -7, -7, -7, -7, -7, -7, -7, -7, -2,
        -2, -7, -7, -7, -7, -7, -7, -7, -7, -7, -7, -7, -7, -7, -7, -7,
        -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -0.5f,
    };
    int want_neg[] = {
        8,  /* -1 near the end */
        15, /* -1 at the end */
        1,  /* -1 appears twice, first one wins */
        0,  /* all equal -> 0 */
        15, /* -2 last */
        0,  /* -2 first */
        15, /* -0.5 is the largest */
    };

    t2_argmax_axis(pos, o, 3, COLS);
    if (!check("all-positive", o, want_pos, 3)) return 1;

    t2_argmax_axis(neg, o, ROWS, COLS);
    if (!check("all-negative", o, want_neg, ROWS)) return 1;

    /* ties keep the first occurrence */
    float tie[] = {
        5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5,
        -2, -2, -2, -2, -2, -2, -2, -2, -2, -2, -2, -2, -2, -2, -2, -2,
        -1, -4, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9,
    };
    int want_tie[] = {0, 0, 2};
    t2_argmax_axis(tie, o, 3, COLS);
    if (!check("ties", o, want_tie, 3)) return 1;

    /* c == 1: the only element must be index 0 */
    float one[] = {7, -7, 0};
    int want_one[] = {0, 0, 0};
    t2_argmax_axis(one, o, 3, 1);
    if (!check("single-column", o, want_one, 3)) return 1;

    /* narrow and wide widths go through the scalar path */
    float narrow[] = {3, 1, 2, -5, -1, -9, 4, 4, 4};
    int want_narrow[] = {0, 1, 0};
    t2_argmax_axis(narrow, o, 3, 3);
    if (!check("narrow", o, want_narrow, 3)) return 1;

    float odd[3 * 17];
    int want_odd[] = {0, 16, 2};
    for (int i = 0; i < 3 * 17; i++) odd[i] = -50.0f - (float)(i % 13);
    odd[1 * 17 + 16] = -49.0f;      /* row 1: lone max at the end */
    odd[2 * 17 + 2] = -49.0f;       /* row 2: same max twice */
    odd[2 * 17 + 5] = -49.0f;       /*        earliest one wins */
    t2_argmax_axis(odd, o, 3, 17);
    if (!check("odd-width", o, want_odd, 3)) return 1;

    printf("argmax_axis: all cases pass\n");
    return 0;
}
