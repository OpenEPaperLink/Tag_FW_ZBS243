#ifndef _SEGDISP_H_
#define _SEGDISP_H_
// SEM9010 segmented e-paper controller of the Solum SLT-EM007 (UK) "segmented" tag. Driver after OEPL's
// zbs243_shared/board/sem9010.c (Tag_AP era), with timeouts on every BUSY wait and the panel powered only while drawing.
//
// Pins: P2.0 BUSY (high = busy), P2.1 nCS, P2.2 controller power (high = on), P1.7 nRESET, P1.6 clock out to the
// controller (pin function), P0.0/P0.1/P0.2 SPI CLK/MOSI/MISO.
//
// The controller takes 96 segment bits in 4 registers (0x0D..0x10, 3 bytes each): segRaw[0..11] below, in the order
// the registers send them (reg 0x0D: segRaw[2], segRaw[1], segRaw[0]; and so on).
#include <stdbool.h>
#include <stdint.h>

#define SEG_DIGITS 10
// logical icons (bit numbers of the icon mask)
#define SEGI_BG 0         // the background electrode
#define SEGI_L_POUND 1    // large row: pound sign
#define SEGI_L_ONE 2      // large row: leading "1"
#define SEGI_L_DOT 3      // large row: decimal point
#define SEGI_L_PENCE 4    // large row: "p"
#define SEGI_S_POUND 5    // small row
#define SEGI_S_ONE 6
#define SEGI_S_DOT 7
#define SEGI_S_PENCE 8
#define SEGI_DIAMOND 9
#define SEGI_ARROW 10
#define SEGI_STAR 11
#define SEGI_CIRCLE 12
#define SEGI_SQUARE 13
#define SEG_ICONS 14

extern uint8_t __xdata segRaw[12];
// digits: SEG_DIGITS bytes, bit0..6 = segments a..g (a top, b upper right, c lower right, d bottom, e lower left,
// f upper left, g middle); icons: bit n = SEGI_n
void segCompose(const uint8_t __xdata *digits, uint16_t icons);
uint8_t segChar(char c);  // 7-segment pattern (a..g) of a character, 0 for none
// one full refresh of segRaw; inverted swaps the waveform (black background with white segments). Powers the
// controller up and down again. 0 = done; else SEGF_* bits
#define SEGF_RESET 0x01   // BUSY never went low after reset
#define SEGF_WRITE 0x02   // a register write found BUSY stuck
#define SEGF_REFRESH 0x04 // the refresh did not end in time
uint8_t segDraw(bool inverted);
void segPinsSleep(void);  // pin states for sleep (controller off, nothing back-powering it)
#endif
