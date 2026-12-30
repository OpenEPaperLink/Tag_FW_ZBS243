// Host preview of screens.c + text.c: a stand-in loadRawBitmap() writes into two simulated SSD planes (bytes along
// panel x, MSB = lowest x), then each screen is written as a PPM in picture orientation.
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include "../../screens.h"
uint8_t scratch1k[1024];
static uint8_t plane[2][SCREEN_HEIGHT][(SCREEN_WIDTH + 7) / 8];
static int writes, bad;
void loadRawBitmap(uint8_t *bmp, uint16_t x, uint16_t y, bool color) {
    int xs = (bmp[0] + 7) / 8, lines = bmp[1];
    writes++;
    if (x % 8) bad++;
    for (int l = 0; l < lines; l++)
        for (int b = 0; b < xs; b++) {
            int px = x / 8 + b, py = y + l;
            if (px < 0 || px >= (SCREEN_WIDTH + 7) / 8 || py < 0 || py >= SCREEN_HEIGHT) { bad++; continue; }
            plane[color ? 1 : 0][py][px] = bmp[2 + l * xs + b];
        }
}
static int pix(int pl, int x, int y) { return (plane[pl][y][x / 8] >> (7 - x % 8)) & 1; }
static void dump(const char *name) {
#if SCREEN_WIDTH < SCREEN_HEIGHT
    int W = SCREEN_HEIGHT, H = SCREEN_WIDTH;
#else
    int W = SCREEN_WIDTH, H = SCREEN_HEIGHT;
#endif
    char fn[64];
    snprintf(fn, sizeof fn, "%s.ppm", name);
    FILE *f = fopen(fn, "wb");
    fprintf(f, "P6 %d %d 255\n", W, H);
    for (int r = 0; r < H; r++)
        for (int c = 0; c < W; c++) {
#if SCREEN_WIDTH < SCREEN_HEIGHT
            int x = r, y = SCREEN_HEIGHT - 1 - c;  // coordinator: buffer (x, y) = picture (w - 1 - y, x)
#else
            int x = c, y = r;
#endif
            int red = pix(1, x, y), blk = pix(0, x, y);
            unsigned char rgb[3] = {245, 245, 240};
            if (blk) rgb[0] = rgb[1] = rgb[2] = 25;
            if (red) { rgb[0] = 200; rgb[1] = 30; rgb[2] = 30; }
            fwrite(rgb, 1, 3, f);
        }
    fclose(f);
    printf("%s: %d writes, %d bad\n", fn, writes, bad);
    memset(plane, 0, sizeof plane);
    writes = bad = 0;
}
int main(void) {
    const char code[] = "chbscvqkxawjghcj";
    const uint8_t mac[8] = {0x18, 0x3e, 0xd9, 0xbc, 0x72, 0x02, 0x00, 0x00};
    screenCode(code, mac);
    dump("code");
    screenPaired(20, mac);
    dump("paired");
    screenSleeping(0);
    dump("sleep0");
    screenSleeping(4);
    dump("sleep4");
    return 0;
}
