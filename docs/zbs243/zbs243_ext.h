// zbs243_ext.h - additions/corrections to zbs243_shared/soc/zbs243/zbs243.h from probing real tags (Dec 2026).
// The evidence behind every line is in the .md files next to this one. Include after zbs243.h / cpu.h.
#ifndef _ZBS243_EXT_H_
#define _ZBS243_EXT_H_

#include <stdint.h>

// ---- CFGPAGE ---------------------------------------------------------------------------------------------------
// Only bit 0x04 exists: two SFR pages. The radio/DMA SFRs below exist on page 4 only; on page 0 the same addresses
// are other (clock-gated) peripherals. NB: the SPI debug interface ignores CFGPAGE.

// ---- CLKEN (0xB7) bits ------------------------------------------------------------------------------------------
#define CLKEN_TIMERS   0x01  // timer 0/1
#define CLKEN_EVTIMER  0x02  // slow periodic timer, page 0 C1-C7/CB/CF/D4-D6 (unclocked: writes ignored, reads 0)
#define CLKEN_PWM      0x04  // PWM / timer-2 block, page 0 D8-DF/E1-EA
#define CLKEN_SPI      0x08
#define CLKEN_I2C      0x10
#define CLKEN_UART     0x20
#define CLKEN_UNKNOWN  0x40  // gates nothing found
#define CLKEN_TEMP     0x80  // temperature ADC, page 4 E6/E7/F7-FE
// stock firmware writes CLKEN = 0x2F

// ---- CLKSPEED (0x8E) --------------------------------------------------------------------------------------------
// bits 6:4 = CPU clock divider (0x01 full speed, 0x11 = /2, stock 0x21 = /4); bit 7 no visible effect.

// ---- DMA engine (CFGPAGE 4) -------------------------------------------------------------------------------------
// Two identical channels. ch0: src C9(L)/CA(H), dst CB(L)/CC(H), len CD, mode CE, start TRIGGER bit1, done TCON2
// bit1. ch1: src D1/D2, dst D3/D4, len D5, mode D6, start TRIGGER bit2, done TCON2 bit2. Enable: SETTINGS (C7, p4)
// bit1 (ch0) / bit2 (ch1). Transfers len+1 bytes (1..256).
#define DMA_MODE_FIXED   0  // src fixed, dst fixed
#define DMA_MODE_MEMSET  1  // src fixed, dst increments (FIFO drain / memset)
#define DMA_MODE_FIFOFEED 2 // src increments, dst fixed (FIFO feed)
#define DMA_MODE_MEMCPY  3  // both increment
// DMA address map: DD80-DDFF = SFR 0x80-0xFF (current CFGPAGE), DE00-DEFF = IRAM 0x00-0xFF, DF00-DFFF radio regs,
// E000-FFFF XRAM, DC00-DD7F open bus.
#define DMA_ADDR_SFR(a)  (0xDD00u | (uint8_t)(a))
#define DMA_ADDR_IRAM(a) (0xDE00u | (uint8_t)(a))
// QUIRK: a DMA whose destination is ordinary XRAM completes by vectoring the CPU to 0x000B (vector 1) even with
// IEN0 = 0, and resuming the interrupted code crashes. Radio FIFO DMAs (dst SFR 0xFA) complete normally (irq #5).
// Use a trap-and-continue wrapper or avoid XRAM-destination DMA.
// No pacing against peripherals: DMA into UARTBUF only gets the last byte out.

// ---- radio FIFO data register ------------------------------------------------------------------------------------
// SFR 0xFA (OEPL: RADIO_GOTLEN) is the radio FIFO port. TX without DMA: RADIO_command = RADIO_CMD_LOAD_TX_FIFO, then
// write the length byte + frame (no CRC) to 0xFA. RX without DMA: after RADIO_IRQ4_pending & 0x20, the first read of
// 0xFA is the length, then read it `len` more times (frame, RSSI, status; status bit7 = CRC ok).
// Measured: 42 bytes in ~77 us (TX) / ~82 us (RX) at CLKSPEED 0x01.
__sfr __at(0xFA) RADIO_FIFO;

// ---- slow periodic timer ("event timer"), CFGPAGE 0, needs CLKEN_EVTIMER ---------------------------------------
// Interrupt #6 (vector 0x33), enable IEN1 bit0. (zbs243.h's UNK_C1 comment says page 4: it works on page 0.) Run: C3 = 0x49 (bits 6+3 required, bit0 = start), C1 = 0x20 then
// 0x60. Flags: C1 bits 0x80|0x01 set every period, clear with C1 &= 0x7E (software can also set them = pend irq 6).
// Period from C2 on a ~32 kHz-class clock: ~2^(C2/2 - 4) s for even C2 (4: 0.5 s, 8: 1.07 s, A: 2.15 s, C: 4.05 s,
// E/F: 7.6 s). Separate from the radio-block sleep timer (DFD9-DFDB / DFF3 / DFF4 / DFFB).
__sfr __at(0xC1) EVT_CTRL;
__sfr __at(0xC2) EVT_PERIOD;
__sfr __at(0xC3) EVT_CFG;

static inline void evtTimerStart(uint8_t periodCode) {
    CLKEN |= CLKEN_EVTIMER;
    EVT_CFG = 0x48;
    EVT_CTRL = 0x00;
    EVT_PERIOD = periodCode;
    EVT_CTRL = 0x20;
    EVT_CFG = 0x49;
    EVT_CTRL = 0x60;
}
static inline uint8_t evtTimerPoll(void) {  // returns nonzero (and clears) when a period elapsed
    uint8_t f = EVT_CTRL & 0x81;
    if (f) EVT_CTRL &= 0x7E;
    return f;
}

// ---- PWM / timer-2 block, CFGPAGE 0, needs CLKEN_PWM ------------------------------------------------------------
// D8 = control (bit5 or bit6 = run, two clock/mode selects; bit7 alone = stopped), DF = period/top, EA = counter
// (fast, up/down), D9-DE / E1-E9 = compare/config (duty, prescaler - not decoded), output pin not identified.
__sfr __at(0xD8) PWM_CTRL;   // page 0 (page 4: FPGNO)
__sfr __at(0xDF) PWM_TOP;    // page 0 (page 4: FWRTHREE)
__sfr __at(0xEA) PWM_COUNT;

// ---- RNG -------------------------------------------------------------------------------------------------------
// XDATA 0xDFA3 changes on every read: inherited MG2470 RNG output (use as entropy, whiten before use).
static __xdata __at(0xDFA3) volatile uint8_t RADIO_RNG;

// ---- battery gauge (XDATA 0xDFE6) -----------------------------------------------------------------------------
// Write threshold (0..31) | 0x20 (enable), settle ~0.5 ms, read bit6: 1 = supply below the threshold.
// Two-chip fit (idle, radio off, nothing but the supply attached): supply ~= 2109 + 34 * threshold mV (+-2 steps).
static __xdata __at(0xDFE6) volatile uint8_t BATT_CMP;
#define BATT_CMP_EN    0x20
#define BATT_CMP_BELOW 0x40
#define BATT_MV0       2109
#define BATT_MV_STEP   34

// ---- memory lost in sleep --------------------------------------------------------------------------------------
// Every sleep copies registers 0xDD00-0xDFFF to XRAM 0xE000-0xE2FF: link XRAM from 0xE300 (--xram-loc 0xe300).
// While awake the region is ordinary RAM: usable for buffers that are dead by the next sleepForMsec() (EPD busy
// sleeps included), placed there explicitly.
#define XRAM_SLEEP_SAFE_START 0xE300u
#define XRAM_AWAKE_ONLY_START 0xE000u
#define XRAM_AWAKE_ONLY_SIZE  0x0300u

// ---- never write blindly ---------------------------------------------------------------------------------------
// DFF3 = sleep timer settings and DFF4 = radio power control: writing them can put the chip to sleep (looks like a
// hang). Known safe uses: OEPL's sleep sequence, DFF4 |= 0x04 (radio power), DFF4 &= 0xFB before sleep (RF wake).
// TRIGGER 0x08 starts a flash operation.
// Unknown writable SFRs: page 0 9D (b7:6), 9E (8b), 9F (b3:0); page 4 E8/E9 (MG2470 has EIE1/EIE2 there).

#endif
