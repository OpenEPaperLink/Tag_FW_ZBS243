// NFC chip detection: I2C bus scan at boot. NFC tags (NTAG I2C) sit at 0x55; power on P1.6, bus on P1.4/P1.5,
// field detect on P1.3 (OEPL powermgt.c / i2cdevices.c). OEPL's interrupt-driven driver waits without a timeout and
// is known to be flaky on some tags, so this does two independent scans, both bounded in time:
//   1. the hardware I2C block, polled (no interrupt), with a timeout per step
//   2. bit-banged I2C on the same pins, both pin orders (measured on a 2.7" with an NTAG at 0x55: SCL = P1.4,
//      SDA = P1.5; both methods found it. A 4.2" UC holds SDA low: every address "answers", which is ignored)
// The result is logged per method; the tag reports cap 0x10 when either finds a device.
#include "nfc.h"

#include "asmUtil.h"
#include "cpu.h"
#include "eeprom.h"
#include "power.h"
#include "printf.h"
#include "timer.h"
#include "wdt.h"

static void pinsFor(uint8_t how);
static bool readBlock(uint8_t blk, uint8_t __xdata *out);

uint8_t __xdata nfcAddr;  // first address found (0 = none)
// No NFC wake: the field-detect line (P1.3) has a pull-up on most boards that back-powers the NFC chip through its
// I2C pull-ups, so arming it costs battery unless the board is modified (OEPL wiki "M2 NFC"). P1.3 is left high-Z
// in sleep (power.c doSleep).
uint8_t __xdata nfcHow;   // 1 hardware, 2 bit-bang P1.4=SCL, 3 bit-bang P1.5=SCL
uint8_t __xdata nfcBlock0[16];  // NTAG block 0 as read at boot: serial, lock bytes, capability container (12..15)
bool __xdata nfcBlock0Ok;

#define NFC_PROG_MS 7  // NTAG I2C EEPROM block programming time (~6 ms) plus margin

static void busPower(bool on) {
    if (on) {
        P1DIR &= ~(1 << 6);
        P1_6 = 1;
        P1FUNC &= ~((1 << 4) | (1 << 5));
        P1PULL |= (1 << 4) | (1 << 5);
        P1DIR |= (1 << 4) | (1 << 5);  // inputs with pull-ups: bus idle high
        timerDelay(TIMER_TICKS_PER_MS * 10);
    } else {
        // a block write may still be programming (~6 ms, and the chip can ACK its address before it's done):
        // cutting the supply then can wipe the block, and block 0 holds the I2C address. Wait it out on every path
        timerDelay(TIMER_TICKS_PER_MS * NFC_PROG_MS);
        P1FUNC &= ~((1 << 4) | (1 << 5));
        P1PULL &= ~((1 << 4) | (1 << 5));
        P1DIR |= (1 << 6);
        P1_6 = 0;  // NFC chip unpowered in sleep
    }
}

// ---- 1: hardware block, polled -----------------------------------------------------------------------------------
static uint8_t hwWait(void) {  // state after the next event, 0xFF on timeout (2 ms)
    uint32_t t0 = timerGet();
    while (!(I2CCTL & 0x08))
        if (timerGet() - t0 > TIMER_TICKS_PER_MS * 2) return 0xFF;
    return I2CSTATE & 0xF8;
}

static uint8_t hwProbe(uint8_t a) {  // 1 ACK, 0 NAK, 0xFF bus error/timeout
    uint8_t st, r;
    I2CCTL = (I2CCTL & ~0x18) | 0x20;  // START
    st = hwWait();
    I2CCTL &= ~0x20;
    if (st != 0x08 && st != 0x10) {
        r = 0xFF;
    } else {
        I2CBUF = a << 1;
        I2CCTL &= ~0x08;
        st = hwWait();
        r = st == 0x18 ? 1 : st == 0x20 ? 0 : 0xFF;
    }
    I2CCTL |= 0x10;  // STOP
    I2CCTL &= ~0x08;
    timerDelay(TIMER_TICKS_PER_MS / 10);
    return r;
}

static uint8_t hwScan(void) {
    uint8_t pg = CFGPAGE, a, r, found = 0, errs = 0, hits = 0;
    CLKEN |= 0x10;
    CFGPAGE = 0;
    IEN1 &= ~4;  // polled: no I2C interrupt
    I2CUNKNOWN |= 4;
    I2CCTL = 0x43;    // master mode
    I2CSPEED = 0x1a;  // 100 kHz
    P1FUNC |= (1 << 4) | (1 << 5);
    hwProbe(0x50);  // OEPL: the first transaction after init fails
    pr("i2c hw:");
    for (a = 0x08; a < 0x78; a++) {
        r = hwProbe(a);
        if (r == 1) {
            if (++hits <= 4) pr(" %02x", a);
            if (!found) found = a;
        } else if (r == 0xFF && ++errs >= 8) {
            pr(" bus errors, giving up");
            break;
        }
    }
    if (hits > 4) {  // a real bus has a device or two: "everything ACKs" means SDA is held low
        pr(" %d answer: SDA stuck low", hits);
        found = 0;
    }
    pr("\n");
    I2CCTL = 0;
    P1FUNC &= ~((1 << 4) | (1 << 5));
    CFGPAGE = pg;
    CLKEN &= ~0x10;
    return found;
}

// ---- 2: bit-bang -------------------------------------------------------------------------------------------------
// open drain: a line is "high" as an input with pull-up, "low" as an output driving 0
static uint8_t __xdata mScl, mSda;  // bit masks in P1
#define REL(m) (P1DIR |= (m))
#define LOW(m) \
    do { P1 &= ~(m); P1DIR &= ~(m); } while (0)
static void q(void) { timerDelay(TIMER_TICKS_PER_MS / 50); }  // ~20 us half period

static bool bbStart(void) {  // false if the bus is not idle (a line held low)
    REL(mSda);
    REL(mScl);
    q();
    if (!(P1 & mSda) || !(P1 & mScl)) return false;
    LOW(mSda);
    q();
    LOW(mScl);
    return true;
}

static void bbStop(void) {
    LOW(mSda);
    q();
    REL(mScl);
    q();
    REL(mSda);
    q();
}

static bool bbTx(uint8_t b) {  // true on ACK
    uint8_t i, ack;
    for (i = 0; i < 8; i++, b <<= 1) {
        if (b & 0x80) REL(mSda);
        else LOW(mSda);
        q();
        REL(mScl);
        q();
        LOW(mScl);
    }
    REL(mSda);  // ACK bit
    q();
    REL(mScl);
    q();
    ack = (P1 & mSda) ? 0 : 1;
    LOW(mScl);
    return ack;
}

static uint8_t bbRx(bool ack) {
    uint8_t i, b = 0;
    REL(mSda);
    for (i = 0; i < 8; i++) {
        q();
        REL(mScl);
        q();
        b = (b << 1) | ((P1 & mSda) ? 1 : 0);
        LOW(mScl);
    }
    if (ack) LOW(mSda);
    q();
    REL(mScl);
    q();
    LOW(mScl);
    REL(mSda);
    return b;
}

static uint8_t bbProbe(uint8_t a) {  // 1 ACK, 0 NAK, 0xFF bus stuck
    uint8_t ack;
    if (!bbStart()) return 0xFF;
    ack = bbTx(a << 1);
    bbStop();
    return ack;
}

static uint8_t bbScan(uint8_t scl, uint8_t sda) {
    uint8_t a, r, found = 0, hits = 0;
    mScl = scl;
    mSda = sda;
    pr("i2c bb scl=P1.%d:", scl == (1 << 4) ? 4 : 5);
    for (a = 0x08; a < 0x78; a++) {
        r = bbProbe(a);
        if (r == 0xFF) {
            pr(" bus stuck");
            break;
        }
        if (r) {
            if (++hits <= 4) pr(" %02x", a);
            if (!found) found = a;
        }
    }
    if (hits > 4) {
        pr(" %d answer: SDA stuck low", hits);
        found = 0;
    }
    pr("\n");
    REL(mScl);
    REL(mSda);
    return found;
}

void nfcDetect(void) {
    uint8_t a;
    nfcAddr = 0;
    nfcHow = 0;
    busPower(true);
    if ((a = hwScan())) {
        nfcAddr = a;
        nfcHow = 1;
    }
    if ((a = bbScan(1 << 4, 1 << 5)) && !nfcAddr) {
        nfcAddr = a;
        nfcHow = 2;
    }
    if ((a = bbScan(1 << 5, 1 << 4)) && !nfcAddr) {
        nfcAddr = a;
        nfcHow = 3;
    }
    nfcBlock0Ok = false;
    if (nfcAddr) {
        pinsFor(nfcHow);
        nfcBlock0Ok = readBlock(0, nfcBlock0);
    }
    busPower(false);
    if (nfcAddr) {
        pr("nfc: device at 0x%02x (method %d)", nfcAddr, nfcHow);
        if (nfcBlock0Ok) pr(", CC %02x %02x %02x %02x", nfcBlock0[12], nfcBlock0[13], nfcBlock0[14], nfcBlock0[15]);
        pr("\n");
    }
}

// ---- NTAG I2C access (bit-bang; the hardware block is the flaky one) -----------------------------------------------
// Memory over I2C in 16-byte blocks: block 0 = I2C address (write) / serial, static lock, capability container;
// user memory (the NDEF area) from block 1. We never write past the NDEF area the CC declares, so the lock and
// configuration blocks behind it are out of reach.
static void pinsFor(uint8_t how) {
    if (how == 3) {
        mScl = 1 << 5;
        mSda = 1 << 4;
    } else {  // 2, or found by the hardware block only: the pin order measured on the 2.7"
        mScl = 1 << 4;
        mSda = 1 << 5;
    }
}

static bool readBlock(uint8_t blk, uint8_t __xdata *out) {
    uint8_t i;
    if (!bbStart()) return false;
    if (!bbTx(nfcAddr << 1) || !bbTx(blk)) {
        bbStop();
        return false;
    }
    bbStop();
    if (!bbStart()) return false;
    if (!bbTx((nfcAddr << 1) | 1)) {
        bbStop();
        return false;
    }
    for (i = 0; i < 16; i++) out[i] = bbRx(i < 15);
    bbStop();
    return true;
}

static bool writeBlock(uint8_t blk, const uint8_t __xdata *d) {
    uint8_t i, tries;
    if (!bbStart()) return false;
    if (!bbTx(nfcAddr << 1) || !bbTx(blk)) {
        bbStop();
        return false;
    }
    for (i = 0; i < 16; i++)
        if (!bbTx(d[i])) {
            bbStop();
            return false;
        }
    bbStop();
    // EEPROM programming takes ~6 ms. The chip may ACK its address ~0.2 ms after the write (seen on an NTAG I2C on
    // another tag), so an ACK is no proof that it's done: wait the programming time first, then poll as a check
    timerDelay(TIMER_TICKS_PER_MS * NFC_PROG_MS);
    for (tries = 0; tries < 20; tries++) {
        timerDelay(TIMER_TICKS_PER_MS);
        if (bbProbe(nfcAddr) == 1) return true;
    }
    return false;
}

uint8_t nfcWrite(uint32_t ee, uint16_t len) {
    static uint8_t __xdata buf[16], chk[16];
    uint8_t blk, n, i, maxBlocks, st = NFC_OK;
    if (!nfcAddr) return NFC_NO_CHIP;
    busPower(true);
    pinsFor(nfcHow);
    if (!readBlock(0, nfcBlock0)) {
        st = NFC_IO;
        goto out;
    }
    nfcBlock0Ok = true;
    if (nfcBlock0[12] != 0xE1) {  // no capability container yet: declare the 1k NDEF area (as from the factory)
        xMemCopyShort(buf, nfcBlock0, 16);
        buf[0] = nfcAddr << 1;  // byte 0 of block 0 sets the I2C address when written: keep ours
        buf[12] = 0xE1;
        buf[13] = 0x10;
        buf[14] = 0x6D;
        buf[15] = 0x00;
        if (!writeBlock(0, buf) || !readBlock(0, nfcBlock0) || nfcBlock0[12] != 0xE1) {
            st = NFC_IO;
            goto out;
        }
    }
    maxBlocks = nfcBlock0[14] / 2;  // CC byte 2 = NDEF area / 8 bytes
    n = (len + 15) >> 4;
    if (!len || n > maxBlocks) {
        st = NFC_TOO_BIG;
        goto out;
    }
    powerUp(PWR_EEPROM);
    for (blk = 0; blk < n; blk++) {
        wdtKick();
        eepromRead(ee + ((uint16_t)blk << 4), buf, 16);
        if ((uint16_t)blk * 16 + 16 > len)
            for (i = len - (uint16_t)blk * 16; i < 16; i++) buf[i] = 0;
        if (!writeBlock(1 + blk, buf)) {
            st = NFC_IO;
            break;
        }
        if (!readBlock(1 + blk, chk)) {
            st = NFC_IO;
            break;
        }
        for (i = 0; i < 16; i++)
            if (chk[i] != buf[i]) st = NFC_VERIFY;
        if (st) break;
    }
    powerDown(PWR_EEPROM);
out:
    busPower(false);
    pr("nfc: wrote %u bytes, status %d\n", len, st);
    return st;
}
