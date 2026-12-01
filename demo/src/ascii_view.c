#include "ascii_view.h"

#include <math.h>
#include <string.h>

#define COLS ASCII_VIEW_COLS
#define ROWS ASCII_VIEW_ROWS
#define TRACK_ROW (ROWS - 3)
#define X_SCALE 8.0   /* columns per metre */
#define POLE_LEN 7.0  /* rows-equivalent length of the drawn pole */

static void put(char g[ROWS][COLS + 1], int r, int c, char ch)
{
    if (r >= 0 && r < ROWS && c >= 0 && c < COLS) g[r][c] = ch;
}

void ascii_view_render(char *out, double p, double theta, const char *status)
{
    char g[ROWS][COLS + 1];
    int r, c, i, cart_c;
    double tip_dx, tip_dy;
    char ch;

    for (r = 0; r < ROWS; r++) {
        memset(g[r], ' ', COLS);
        g[r][COLS] = '\0';
    }
    for (c = 0; c < COLS; c++) put(g, TRACK_ROW + 1, c, '=');

    cart_c = (int)lround(COLS / 2.0 + p * X_SCALE);
    for (c = cart_c - 3; c <= cart_c + 3; c++) put(g, TRACK_ROW, c, '#');
    put(g, TRACK_ROW + 2, cart_c - 2, 'o');
    put(g, TRACK_ROW + 2, cart_c + 2, 'o');

    /* pole from the cart top; screen rows grow downwards, a character cell
     * is about twice as tall as wide, hence the factor 2 on columns */
    tip_dx = sin(theta);
    tip_dy = cos(theta);
    if (fabs(tip_dx) < 0.38) ch = '|';
    else if (tip_dx * tip_dy > 0) ch = '/';
    else ch = '\\';
    if (fabs(tip_dy) < 0.38) ch = '-';
    for (i = 1; i <= (int)POLE_LEN; i++) {
        double f = i / POLE_LEN;
        int rr = (int)lround(TRACK_ROW - 1 - f * POLE_LEN * tip_dy);
        int cc = (int)lround(cart_c + 2.0 * f * POLE_LEN * tip_dx);
        put(g, rr, cc, i == (int)POLE_LEN ? 'O' : ch);
    }

    out[0] = '\0';
    for (r = 0; r < ROWS; r++) {
        strcat(out, g[r]);
        strcat(out, "\n");
    }
    if (status) {
        strncat(out, status, 400);
        strcat(out, "\n");
    }
}

void ascii_view_show(FILE *fp, const char *frame)
{
    fputs("\033[H\033[2J", fp);
    fputs(frame, fp);
    fflush(fp);
}
