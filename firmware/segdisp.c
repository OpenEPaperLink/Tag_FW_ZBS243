// SEM9010 segmented e-paper (Solum SLT-EM007 UK): see segdisp.h. Register values and the segment map come from OEPL's
// sem9010.c (zbs243_shared/board), which drove this tag as the OEPL1 "Tag AP".
#include "segdisp.h"

#include <string.h>

#include "asmUtil.h"
#include "cpu.h"
#include "spi.h"
#include "timer.h"
#include "wdt.h"

uint8_t __xdata segRaw[12];

static bool waitReady(uint16_t ms) {  // BUSY low
    uint32_t t = timerGet();
    while (P2_0) {
        if (timerGet() - t >= (uint32_t)ms * TIMER_TICKS_PER_MS) return false;
    }
    return true;
}

static bool reg(uint8_t r, uint8_t a, uint8_t b, uint8_t c) {
    if (!waitReady(5)) return false;
    P2_1 = 0;
    spiByte(0x80 + (r << 1));
    spiByte(a);
    spiByte(b);
    spiByte(c);
    P2_1 = 1;
    return true;
}

void segPinsSleep(void) {
    P1FUNC &= ~(1 << 6);                          // clock output off
    P0FUNC &= ~((1 << 0) | (1 << 1) | (1 << 2));  // SPI off
    P2_2 = 0;                                     // controller power off
    P2_1 = 0;
    P1_7 = 0;
    P1_6 = 0;
    P2_0 = 0;
    P0_0 = 0;
    P0_1 = 0;
    P0_2 = 0;
    P2PULL &= ~0x07;
    P0PULL &= ~0x07;
    P1PULL &= ~0xC0;
    P2DIR &= ~0x07;  // all driven low: an unpowered controller gets nothing through its pins
    P1DIR &= ~0xC0;
    P0DIR &= ~0x07;
}

static void pinsOn(void) {
    P2FUNC &= ~0x07;
    P2_1 = 1;                    // nCS high
    P2_2 = 0;
    P1_7 = 0;                    // reset held
    P2DIR = (P2DIR & ~0x06) | 0x01;  // BUSY in; nCS, power out
    P1FUNC = (P1FUNC & ~(1 << 7)) | (1 << 6);  // reset GPIO, clock out
    P1DIR &= ~0xC0;
    P0FUNC |= 0x07;
    P0DIR = (P0DIR & ~0x03) | 0x04;
    P0PULL = (P0PULL & ~0x03) | 0x04;
    spiInit();
}

uint8_t segDraw(bool inverted) {
    uint8_t f = 0;
    pinsOn();
    P2_2 = 1;  // power
    timerDelay(TIMER_TICKS_PER_MS);
    P1_7 = 0;
    timerDelay(TIMER_TICKS_PER_MS * 10);
    P1_7 = 1;
    timerDelay(TIMER_TICKS_PER_MS);
    if (!waitReady(1000)) {
        f = SEGF_RESET;
        goto out;
    }
    if (!reg(0x01, 0x07, 0x00, 0x00) || !reg(0x03, 0x40, 0x00, 0x00) || !reg(0x04, 0xFC, 0x00, 0x00) ||
        !reg(0x14, 0x44, 0x00, 0x00) || !(inverted ? reg(0x15, 0x68, 0x00, 0x01) : reg(0x15, 0x86, 0x00, 0x00)) ||
        !reg(0x16, inverted ? 0x24 : 0x04, 0x00, 0x00) || !reg(0x19, 0x08, 0x25, 0x14) || !reg(0x1A, 0xA0, 0x20, 0x00) ||
        !reg(0x0D, segRaw[2], segRaw[1], segRaw[0]) || !reg(0x0E, segRaw[5], segRaw[4], segRaw[3]) ||
        !reg(0x0F, segRaw[8], segRaw[7], segRaw[6]) || !reg(0x10, segRaw[11], segRaw[10], segRaw[9]) ||
        !reg(0x00, inverted ? 0xA0 : 0x80, 0x00, 0x1C)) {
        f = SEGF_WRITE;
        goto out;
    }
    timerDelay(TIMER_TICKS_PER_MS / 8);
    if (!waitReady(4000)) f = SEGF_REFRESH;
out:
    P1_7 = 0;
    timerDelay(TIMER_TICKS_PER_MS);
    segPinsSleep();
    return f;
}

// 7-segment patterns, bit0..6 = a..g
static const uint8_t __code kDigits[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
// letters as OEPL's sem9010.c draws them (lower case where it has no upper-case shape)
static const uint8_t __code kLetters[26] = {
    0x77, 0x7C, 0x39, 0x5E, 0x79, 0x71, 0x3D, 0x76, 0x06, 0x1E, 0x70, 0x38, 0x15,
    0x37, 0x3F, 0x73, 0x67, 0x50, 0x6D, 0x78, 0x3E, 0x1C, 0x2A, 0x76, 0x6E, 0x5B};

uint8_t segChar(char c) {
    if (c >= '0' && c <= '9') return kDigits[c - '0'];
    if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
    if (c >= 'A' && c <= 'Z') return kLetters[c - 'A'];
    if (c == '-') return 0x40;
    if (c == '_') return 0x08;
    if (c == '=') return 0x48;
    return 0;
}

// a..g -> the controller's bits for an upright digit (bit0 belongs to an icon)
static uint8_t upright(uint8_t s) {
    uint8_t r = 0;
    if (s & 0x01) r |= 1 << 5;  // a
    if (s & 0x02) r |= 1 << 6;  // b
    if (s & 0x04) r |= 1 << 7;  // c
    if (s & 0x08) r |= 1 << 1;  // d
    if (s & 0x10) r |= 1 << 2;  // e
    if (s & 0x20) r |= 1 << 4;  // f
    if (s & 0x40) r |= 1 << 3;  // g
    return r;
}
// the digits wired the other way round (sem9010.c segmentBitSwap): a<->d, b<->e, c<->f
static uint8_t turned(uint8_t s) {
    uint8_t r = 0;
    if (s & 0x01) r |= 1 << 1;
    if (s & 0x02) r |= 1 << 2;
    if (s & 0x04) r |= 1 << 4;
    if (s & 0x08) r |= 1 << 5;
    if (s & 0x10) r |= 1 << 6;
    if (s & 0x20) r |= 1 << 7;
    if (s & 0x40) r |= 1 << 3;
    return r;
}

// digit position -> segRaw byte; bit 7 set: wired turned
static const uint8_t __code kPos[SEG_DIGITS] = {0, 1, 0x83, 0x82, 4, 5, 6, 0x89, 0x88, 0x87};
// icon -> segRaw byte << 3 | bit
static const uint8_t __code kIcon[SEG_ICONS] = {
    (0 << 3) | 0, (2 << 3) | 0, (1 << 3) | 0, (3 << 3) | 0, (4 << 3) | 0, (6 << 3) | 0, (7 << 3) | 0,
    (9 << 3) | 0, (8 << 3) | 0, (10 << 3) | 0, (10 << 3) | 1, (10 << 3) | 2, (10 << 3) | 3, (10 << 3) | 4};

void segCompose(const uint8_t __xdata *digits, uint16_t icons) {
    uint8_t i, p;
    memset(segRaw, 0, sizeof(segRaw));
    for (i = 0; i < SEG_DIGITS; i++) {
        p = kPos[i];
        segRaw[p & 0x0F] |= (p & 0x80) ? turned(digits[i]) : upright(digits[i]);
    }
    for (i = 0; i < SEG_ICONS; i++)
        if (icons & (1u << i)) segRaw[kIcon[i] >> 3] |= 1 << (kIcon[i] & 7);
}
