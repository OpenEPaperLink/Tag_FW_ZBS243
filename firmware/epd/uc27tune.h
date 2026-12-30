// Test hook for the 2.7" UC panel setup (make APP=uctest EXTRA=-DUC27_TUNE): what epdSetupChecked() sends on top of
// OEPL's setup. Used to find the cause of the pink hue (docs/UC27-PINK.md).
#ifndef _UC27TUNE_H_
#define _UC27TUNE_H_
#include <stdint.h>
#define T_PWR 0x01     // 0x01 power setting, pwr[5]
#define T_PLL 0x02     // 0x30 frame rate
#define T_VCOM 0x04    // 0x82 VCOM DC
#define T_LUTREG 0x08  // LUTs from registers 0x20-0x24 (PSR bit 5)
#define T_CDI 0x10     // 0x50 VCOM and data interval (else 0x87)
#define T_TEMP 0x20    // 0xE5 force temperature
struct uc27Tune {
    uint8_t flags;
    uint8_t pwr[5];
    uint8_t pll, vcom, cdi, temp;
    const uint8_t __code *lut[5];  // 0x20 (44 bytes), 0x21-0x24 (42 bytes)
};
extern struct uc27Tune __xdata uc27t;
#endif
