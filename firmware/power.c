// Power and pin management for SSD1619 M2 tags (subset of OEPL powermgt.c).
#include "power.h"

#include "asmUtil.h"
#include "cpu.h"
#include "crumb.h"
#include "eeprom.h"
#include "nfc.h"
#include "printf.h"
#include "radio.h"
#include "sleep.h"
#include "spi.h"
#include "screen.h"
#include "timer.h"
#include "uart.h"
#include "wdt.h"

#define OEPL2_PAN 0x4F32

uint8_t __xdata mSelfMac[8];
uint8_t __xdata wakeReason;
bool __xdata rfWakeOn;  // radio in its RF-wake listening state during sleep (OEPL powermgt.c, ~0.9 uA)
bool __xdata eepromOk;
static bool __xdata spiActive, uartActive, eepromActive;
uint8_t __xdata radioChannel = 20;

void setupPortsInitial(void) {
    P0INTEN = 0;
    P1INTEN = 0;
    P2INTEN = 0;
    P0FUNC = 0;
    P1FUNC = 0;
    P2FUNC = 0;
    P0DIR = 0xFF;
    P1DIR = 0xFF;
    P2DIR = 0xFF;
    P0PULL = 0x00;
    P1PULL = 0x00;
    P2PULL = 0x00;
}

void configSPI(bool setup) {
    if (setup == spiActive) return;
    if (setup) {
        P0FUNC |= (1 << 0) | (1 << 1) | (1 << 2);
        P0DIR |= (1 << 2);
        P0DIR &= ~((1 << 0) | (1 << 1));
        P0PULL |= (1 << 2);
        spiInit();
    } else {
        uint8_t bcp;
        P0FUNC &= ~((1 << 0) | (1 << 1) | (1 << 2));
        P0DIR |= (1 << 0) | (1 << 1) | (1 << 2);
        P0PULL &= ~(1 << 2);
        CLKEN &= ~(0x08);
        bcp = CFGPAGE;
        CFGPAGE = 4;
        SPIENA &= ~(0x81);
        CFGPAGE = bcp;
    }
    spiActive = setup;
}

static void configUART(bool setup) {
    if (uartActive == setup) return;
    if (setup) {
        P0FUNC |= (1 << 6);
        P0DIR &= ~(1 << 6);
        uartInit();
    } else {
        uint8_t guard = 0;
        while (!(UARTSTA & (1 << 1)) && --guard);  // holding register empty
        timerDelay(TIMER_TICKS_PER_MS / 4);           // and the last character shifted out
        P0DIR |= (1 << 6);
        P0FUNC &= ~(1 << 6);
        CLKEN &= ~(0x20);
    }
    uartActive = setup;
}

#ifdef SEG_UK  // no external flash and no SSD panel: the SEM9010 is driven by segdisp.c alone
#include "segdisp.h"
static void configEEPROM(bool setup) { (void)setup; }
#else
static void configEEPROM(bool setup) {
    if (setup == eepromActive) return;
    if (setup) {
        P1FUNC &= ~(1 << 1);
        P1DIR &= ~(1 << 1);
        eepromOk = eepromInit();
    } else {
        P1DIR |= (1 << 1);
    }
    eepromActive = setup;
}
#endif

bool __xdata epdOk;  // the last epdSetup() got answers from the panel

void wdtKick(void) { wdt30s(); }

void powerUp(uint8_t parts) {
    if (parts & PWR_BASE) {
        clockingAndIntsInit();
        timerInit();
        irqsOn();
        wdtOn();
        wdt30s();
    }
    if (parts & PWR_UART) configUART(true);
#ifndef SEG_UK
    if (parts & PWR_EPD) {
        configSPI(true);
        epdConfigGPIO(true);
        epdOk = epdSetupChecked();
    }
    if (parts & PWR_EEPROM) {
        configSPI(true);
        configEEPROM(true);
    }
#endif
    if (parts & PWR_RADIO) {
        radioInit();
        radioRxFilterCfg(mSelfMac, 0x10000, OEPL2_PAN);
        radioSetTxPower(10);
        radioSetChannel(radioChannel);
        CRUMB(0x43);
    }
}

void powerDown(uint8_t parts) {
    if (parts & PWR_UART) configUART(false);
    if (parts & PWR_RADIO) {
        uint8_t cfgPg;
        radioRxEnable(false, true);
        RADIO_IRQ4_pending = 0;
        UNK_C1 &= ~0x81;
        TCON &= ~0x20;
        cfgPg = CFGPAGE;
        CFGPAGE = 4;
        RADIO_command = 0xCA;
        RADIO_command = 0xC5;
        CFGPAGE = cfgPg;
    }
#ifndef SEG_UK
    if (parts & PWR_EEPROM) {
        eepromDeepPowerDown();
        eepromPrvDeselect();
        configEEPROM(false);
    }
    if (parts & PWR_EPD) {
        epdConfigGPIO(true);
        epdEnterSleep();
        epdConfigGPIO(false);
    }
    if (!eepromActive && !epdGPIOActive) configSPI(false);
#endif
}

// At power-on the panel controller sits in its power-on standby, which on some controllers (2.7" UC: ~25 uA)
// costs far more than deep sleep. Send it to deep sleep once at boot; drawing does it after every refresh anyway.
#ifdef SEG_UK
void epdSleepAtBoot(void) { segPinsSleep(); }  // controller unpowered, its pins low
#else
void epdSleepAtBoot(void) {  // what OEPL's boot splash leaves behind, without drawing: panel set up, then to sleep
    powerUp(PWR_EPD);
    powerDown(PWR_EPD);
}

uint16_t readBatteryMv(void) {
    uint16_t v;
    epdConfigGPIO(true);
    configSPI(true);
    v = epdGetBattery();
    if (!eepromActive) configSPI(false);
    epdConfigGPIO(false);
    return v;
}
#endif

#ifdef RFWAKE_DEBUG
// test build: what the RF-wake write acts on. Read only: CFGPAGE and the byte at 0xDFF4 in the current page and in
// page 4 (the page sleepForMsec() writes it in), printed while the UART still runs
static uint8_t __xdata dbgN, dbgPg, dbgCur, dbgP4;
static uint32_t __xdata dbgMs;
static void rfDebug(void) {
    dbgPg = CFGPAGE;
    dbgCur = RADIO_RadioPowerCtl;
    CFGPAGE = 4;
    dbgP4 = RADIO_RadioPowerCtl;
    CFGPAGE = dbgPg;
    pr("rfdbg %u: sleep %lu ms, CFGPAGE %02x, DFF4 here %02x, page 4 %02x, last wake %02x, P0FUNC %02x P0DIR %02x\n",
       dbgN++, dbgMs, dbgPg, dbgCur, dbgP4, wakeReason, P0FUNC, P0DIR);
}
#endif

#ifdef RFWAKE_DEBUG
// RAM retention check: 0xE000-0xE2FF (unused by the build) filled with A5, a sum per 256-byte page of 0xE000-0xFFFF
// before the sleep, compared after it. Results printed by rfDebugWoke() once the UART is up again.
static uint16_t __xdata dbgSum[32];
static uint8_t __xdata dbgFd[16];   // a sum per 16-byte block of page 0xFD
uint16_t __xdata dbgFdDiff;
uint32_t __xdata dbgDiff;   // bit n: page 0xE0 + n changed during the sleep
uint8_t __xdata dbgFirst[8];  // first 8 bytes at 0xE000 after the wake
uint16_t __xdata dbgA5;     // bytes in 0xE000-0xE2FF that are no longer A5
static uint8_t __xdata dbgI, dbgPgN;
static uint16_t __xdata dbgA, dbgB, dbgJ;
static uint8_t __xdata *__xdata dbgP;
static uint16_t pageSum(void) {  // page dbgPgN
    dbgP = (uint8_t __xdata *)((uint16_t)dbgPgN << 8);
    dbgA = 0;
    dbgB = 0;
    dbgI = 0;
    do {
        dbgA += dbgP[dbgI];
        dbgB += dbgA;
    } while (++dbgI);
    return dbgA ^ (dbgB << 3) ^ (dbgB >> 5);
}
static void ramBefore(void) {
    for (dbgJ = 0; dbgJ < 0x300; dbgJ++) ((uint8_t __xdata *)0xE000)[dbgJ] = 0xA5;
    for (dbgPgN = 0xE0; dbgPgN; dbgPgN++) dbgSum[dbgPgN - 0xE0] = pageSum();
    for (dbgJ = 0; dbgJ < 256; dbgJ++) {
        if (!(dbgJ & 15)) dbgFd[dbgJ >> 4] = 0;
        dbgFd[dbgJ >> 4] += ((uint8_t __xdata *)0xFD00)[dbgJ] ^ (uint8_t)dbgJ;
    }
}
static void ramAfter(void) {
    // the pages holding dbgSum and these work variables change by themselves: skipped
    dbgDiff = 0;
    for (dbgPgN = 0xE0; dbgPgN; dbgPgN++)
        if (dbgPgN != (uint8_t)(((uint16_t)dbgSum) >> 8) && dbgPgN != (uint8_t)((((uint16_t)dbgSum) + 63) >> 8) &&
            dbgPgN != (uint8_t)(((uint16_t)&dbgJ) >> 8) && pageSum() != dbgSum[dbgPgN - 0xE0])
            dbgDiff |= 1UL << (dbgPgN - 0xE0);
    dbgA5 = 0;
    for (dbgJ = 0; dbgJ < 0x300; dbgJ++)
        if (((uint8_t __xdata *)0xE000)[dbgJ] != 0xA5) dbgA5++;
    for (dbgJ = 0; dbgJ < 8; dbgJ++) dbgFirst[dbgJ] = ((uint8_t __xdata *)0xE000)[dbgJ];
    dbgFdDiff = 0;
    for (dbgI = 0; dbgI < 16; dbgI++) {
        uint8_t __xdata sum = 0;
        for (dbgJ = 0; dbgJ < 16; dbgJ++) sum += ((uint8_t __xdata *)0xFD00)[dbgI * 16 + dbgJ] ^ (uint8_t)(dbgI * 16 + dbgJ);
        if (sum != dbgFd[dbgI]) dbgFdDiff |= 1 << dbgI;
    }
}
void rfDebugWoke(void) {
    pr("rfdbg ram: pages changed %08lx (bit0 = E0xx), E000-E2FF not A5: %u, E000:", dbgDiff, dbgA5);
    for (dbgJ = 0; dbgJ < 8; dbgJ++) pr(" %02x", dbgFirst[dbgJ]);
    pr("\nrfdbg FDxx 16-byte blocks changed: %04x\n", dbgFdDiff);
    if (0) {  // the whole area (done: a copy of 0xDD00-0xDFFF)
        for (dbgJ = 0; dbgJ < 0x300; dbgJ++) {
            if (!(dbgJ & 15)) pr("\nE%03x:", dbgJ);
            pr(" %02x", ((uint8_t __xdata *)0xE000)[dbgJ]);
        }
        pr("\n");
    }
}
#endif

void doSleep(uint32_t ms) {
#ifdef RFWAKE_DEBUG
    dbgMs = ms;
    rfDebug();
#endif
    configUART(false);
    P0FUNC = 0;
    P1FUNC = 0;
    P2FUNC = 0;
    P0DIR = 1;
    P0 = 0;
    P0PULL = 1;
    P1DIR = 0x86;
    P1PULL = 0x86;
#ifdef SEG_UK
    // segmented tag: P0.0-P0.2 (SPI), P1.6 (clock), P1.7 (reset) and P2.0-P2.2 (BUSY, nCS, controller power) go
    // to the SEM9010, which is unpowered in sleep: all driven low, no pulls, so nothing feeds it through its pins
    P0DIR = 0;
    P0PULL = 0;
    P1DIR = 0x06;
    P1PULL = 0x06;
    P1 = 0;
    P2DIR = 0;
    P2 = 0;
    P2PULL = 0;
#else
    P2DIR = 7;
    P2 = 0;
    P2PULL = 5;
#endif
    spiActive = false;
    uartActive = false;
    eepromActive = false;
    if (rfWakeOn) RADIO_RadioPowerCtl &= 0xFB;  // OEPL's RF wake: exactly what powermgt.c doSleep() does
    if (nfcAddr) {  // NFC boards: the field-detect line high-Z (an input, no pull): driven, it could feed the NFC chip
        P1DIR |= (1 << 3);
        P1PULL &= ~(1 << 3);
    }
#ifdef RFWAKE_DEBUG
    ramBefore();
#endif
    CRUMB(0x40);
    sleepForMsec(ms);
    CRUMB(0x41);
#ifdef RFWAKE_DEBUG
    ramAfter();
#endif
    P1INTEN = 0;
    P0INTEN = 0;
    wakeReason = RADIO_Wake_Reason;
}
