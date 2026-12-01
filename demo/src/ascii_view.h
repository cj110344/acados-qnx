/* Draw the cart-pole as ASCII art in a terminal (for the demo video). */
#ifndef ASCII_VIEW_H
#define ASCII_VIEW_H

#include <stdio.h>

/* Render into out (at least ASCII_VIEW_BYTES). p: cart position [m],
 * theta: pole angle [rad], 0 = upright. status: one line shown below. */
#define ASCII_VIEW_COLS 61
#define ASCII_VIEW_ROWS 14
#define ASCII_VIEW_BYTES ((ASCII_VIEW_COLS + 1) * ASCII_VIEW_ROWS + 512)

void ascii_view_render(char *out, double p, double theta, const char *status);

/* Clear screen + home cursor, then print the frame. */
void ascii_view_show(FILE *fp, const char *frame);

#endif
