#include "asmUtil.h"
#include "tagtype.h"
#include "eeprom.h"
#include "printf.h"
#include "cpu.h"
#include "timer.h"

// OEPL2 copy of zbs243_shared/eeprom.c (docs/zbs243/sdk/storage.md), changed:
//  - eepromInit() probes the chip (SFDP) once; later calls only wake it from deep power-down. The SDK re-read SFDP
//    on every power-up into a 320-byte heap buffer that leaked on each failure path (NULL was not checked either)
//  - the busy wait gives up after EEPROM_BUSY_MAX_MS instead of hanging on a missing or dead chip
//  - W25Q80DV without SFDP: 1 MB (the SDK said 512 KB)
//  - read/program loops drive the SPI unit directly with CFGPAGE held at 4, instead of a spiByte() call per byte
#define EEPROM_BUSY_MAX_MS 4000UL  // longest operation: a 64 KB block erase (typ. 0.15-1 s, max ~2-3 s)

static uint32_t __xdata mEepromSize;
static uint8_t __xdata tempBufferE[36];  // SFDP JEDEC table: 9 dwords
static uint8_t __xdata mOpcodeErz4K = 0, mOpcodeErz32K = 0, mOpcodeErz64K = 0;

uint32_t eepromGetSize(void) {
    return mEepromSize;
}

void eepromReadStart(uint32_t addr) __reentrant {
    eepromPrvSelect();
    eepromByte(0x03);
    eepromByte(addr >> 16);
    eepromByte(addr >> 8);
    eepromByte(addr & 0xff);
}

void eepromRead(uint32_t addr, void __xdata *dstP, uint16_t len) __reentrant {
    uint8_t __xdata *dst = (uint8_t __xdata *)dstP;
    uint8_t bcp;

    eepromPrvSelect();
    eepromByte(0x03);
    eepromByte(addr >> 16);
    eepromByte(addr >> 8);
    eepromByte(addr & 0xff);

    bcp = CFGPAGE;  // what spiByte() does per byte, once (ISRs save and restore CFGPAGE themselves)
    CFGPAGE = 4;
    while (len--) {
        SPITX = 0;
        SPICFG = 0xa0;
        while (SPICFG & 0x20)
            ;
        *dst++ = SPIRX;
    }
    CFGPAGE = bcp;
    eepromPrvDeselect();
}

static void eepromPrvSimpleCmd(uint8_t cmd) {
    eepromPrvSelect();
    eepromByte(cmd);
    eepromPrvDeselect();
}

static bool eepromPrvBusyWait(void) {
    uint32_t __xdata start = timerGet();
    bool ok = true;

    eepromPrvSelect();
    eepromByte(0x05);
    while (eepromByte(0x00) & 1) {
        if (timerGet() - start > EEPROM_BUSY_MAX_MS * TIMER_TICKS_PER_MS) {
            ok = false;
            break;
        }
    }
    eepromPrvDeselect();

    return ok;
}

static bool eepromWriteLL(uint32_t addr, const void __xdata *srcP, uint16_t len) {
    const uint8_t __xdata *src = (const uint8_t __xdata *)srcP;

    eepromPrvSimpleCmd(0x06);

    eepromPrvSelect();
    eepromByte(0x02);
    eepromByte(addr >> 16);
    eepromByte(addr >> 8);
    eepromByte(addr & 0xff);

    {
        uint8_t bcp = CFGPAGE;
        CFGPAGE = 4;
        while (len--) {
            SPITX = *src++;
            SPICFG = 0xa0;
            while (SPICFG & 0x20)
                ;
        }
        CFGPAGE = bcp;
    }
    eepromPrvDeselect();

    return eepromPrvBusyWait();
}

void eepromDeepPowerDown(void) {
    eepromPrvSimpleCmd(0xb9);
}

static void eepromPrvWakeFromPowerdown(void) {
    eepromPrvSimpleCmd(0xab);
}

#pragma callee_saves eepromPrvSfdpRead
static void eepromPrvSfdpRead(uint16_t ofst, uint8_t __xdata *dst, uint8_t len) {
    eepromPrvSelect();
    eepromByte(0x5a);  // cmd
    eepromByte(0);     // addr
    eepromByte(ofst >> 8);
    eepromByte(ofst);
    eepromByte(0x00);  // dummy
    while (len--)
        *dst++ = eepromByte(0);
    eepromPrvDeselect();
}

static __bit eepromPrvProbe(void) {
    uint8_t buf[8];
    uint8_t i, nParamHdrs;

    // process SFDP

    eepromPrvSfdpRead(0, buf, 8);
    if (buf[0] != 0x53 || buf[1] != 0x46 || buf[2] != 0x44 || buf[3] != 0x50 || buf[7] != 0xff) {
#ifdef DEBUGEEPROM
        pr("SFDP: header not found\n");
#endif
        __bit valid = false;

        // try manual ID for chips we know of
        eepromPrvSelect();
        eepromByte(0x90);
        eepromByte(0x00);
        eepromByte(0x00);
        eepromByte(0x00);
        switch (eepromByte(0)) {
            case 0xc2:  // old macronix chips
                valid = true;
                mOpcodeErz4K = 0x20;
                switch (eepromByte(0)) {
                    case 0x05:  // MX25V512
                        mEepromSize = 0x00010000ul;
                        break;

                    case 0x12:  // MX25V4005
                        mEepromSize = 0x00080000ul;
                        break;

                    default:
                        valid = false;
                        break;
                }
                break;
            case 0xEF:  // winbond
                valid = true;
                mOpcodeErz4K = 0x20;
                switch (eepromByte(0)) {
                    case 0x13:  // W25Q80DV without SFDP: 8 Mbit
                        mEepromSize = 0x00100000ul;
                        break;
                    default:
                        valid = false;
                }
                break;
            default:
#ifdef DEBUGEEPROM
                mOpcodeErz4K = 0x20;
                mEepromSize = 0x00080000ul;
                pr("Unsupported non-SFDP eeprom, improvising...\n");
                valid = true;
                break;
#endif
        }
        eepromPrvDeselect();
        return valid;
    }
    if (buf[5] != 0x01) {
#ifdef DEBUGEEPROM
        pr("SFDP: version wrong: %u.%d\n", buf[5], buf[4]);
#endif
        return false;
    }
    nParamHdrs = buf[6];
    if (nParamHdrs == 0xff)  // that case is very unlikely and we just do not care
        nParamHdrs--;

    // now we need to find the JEDEC parameter table header
    for (i = 0; i <= nParamHdrs; i++) {
        eepromPrvSfdpRead(mathPrvMul8x8(i, 8) + 8, (__xdata uint8_t *)buf, 8);
        if (buf[0] == 0x00 && buf[2] == 0x01 && buf[3] >= 9) {
            uint8_t j;

            eepromPrvSfdpRead(*(uint16_t __xdata *)(buf + 4), tempBufferE, 9 * 4);
            if ((tempBufferE[0] & 3) != 1) {
#ifdef DEBUGEEPROM
                pr("SFDP: no 4K ERZ\n");
#endif
                break;
            }
            if (!(tempBufferE[0] & 0x04)) {
#ifdef DEBUGEEPROM
                pr("SFDP: no large write buf\n");
#endif
                break;
            }
            if ((tempBufferE[2] & 0x06)) {
#ifdef DEBUGEEPROM
                pr("SFDP: addr.len != 3\n");
#endif
                break;
            }

            if (!tempBufferE[1] || tempBufferE[1] == 0xff) {
#ifdef DEBUGEEPROM
                pr("SFDP: 4K ERZ opcode invalid\n");
#endif
                break;
            }
            mOpcodeErz4K = tempBufferE[1];

            if (tempBufferE[7] & 0x80) {
#ifdef DEBUGEEPROM
                pr("SFDP: device too big\n");
#endif
                break;
            } else {
                uint8_t __xdata t;

                if (t = tempBufferE[7])
                    mEepromSize = 0x00200000UL;
                else if (t = tempBufferE[6])
                    mEepromSize = 0x00002000UL;
                else if (t = tempBufferE[5])
                    mEepromSize = 0x00000020UL;
                else {
#ifdef DEBUGEEPROM
                    pr("SFDP: device so small?!\n");
#endif
                    break;
                }

                while (t) {
                    mEepromSize <<= 1;
                    t >>= 1;
                }
            }

            // get erase opcodes
            for (j = 0x1c; j < 0x24; j += 2) {
                uint8_t instr = tempBufferE[j + 1];

                if (!instr || instr == 0xff)
                    continue;

                switch (tempBufferE[j]) {
                    case 0x0c:
                        if (mOpcodeErz4K != instr) {
#ifdef DEBUGEEPROM
                            pr("4K ERZ opcode disagreement\n");
#endif
                            return false;
                        }
                        break;

                    case 0x0f:  // 32K erase
                        mOpcodeErz32K = instr;
                        break;

                    case 0x10:  // 64K erase
                        mOpcodeErz64K = instr;
                        break;
                }
            }

            /*
            pr("EEPROM accepted\n");
            pr(" ERZ opcodes: \n");
            if (mOpcodeErz4K)
                    pr(" 4K:  %02xh\n", mOpcodeErz4K);
            if (mOpcodeErz32K)
                    pr(" 32K: %02xh\n", mOpcodeErz32K);
            if (mOpcodeErz64K)
                    pr(" 64K: %02xh\n", mOpcodeErz64K);
            pr(" Size: 0x%*08lx\n", (uint16_t)&mEepromSize);
            */
            return true;
        }
    }
#ifdef DEBUGEEPROM
    pr("SFDP: no JEDEC table of expected version found\n");
#endif
    return false;
}

__bit eepromInit(void) {
    eepromPrvWakeFromPowerdown();
    timerDelay(TIMER_TICKS_PER_MS / 20);  // tRES1: the chip takes 3-30 us to leave deep power-down
    if (mEepromSize)
        return true;  // identified at an earlier power-up
    if (eepromPrvProbe())
        return true;
    mEepromSize = 0;  // a failed probe may have set it: probe again next time
    return false;
}

bool eepromWrite(uint32_t addr, const void __xdata *srcP, uint16_t len) __reentrant {
    const uint8_t __xdata *src = (const uint8_t __xdata *)srcP;

    while (len) {
        uint16_t lenNow = EEPROM_WRITE_PAGE_SZ - (addr & (EEPROM_WRITE_PAGE_SZ - 1));

        if (lenNow > len)
            lenNow = len;

        if (!eepromWriteLL(addr, src, lenNow))
            return false;

        addr += lenNow;
        src += lenNow;
        len -= lenNow;
    }
    return true;
}

bool eepromErase(uint32_t addr, uint16_t nSec) __reentrant {
    uint8_t now;

    if (((uint16_t)addr) & 0x0fff)
        return false;

    for (; nSec; nSec -= now) {
        eepromPrvSimpleCmd(0x06);
        eepromPrvSelect();

        if (nSec >= 16 && !(uint16_t)addr && mOpcodeErz64K) {  // erase 64K

            eepromByte(mOpcodeErz64K);
            now = 16;
        } else if (nSec >= 8 && !(((uint16_t)addr) & 0x7fff) && mOpcodeErz32K) {  // erase 32K

            eepromByte(mOpcodeErz32K);
            now = 8;
        } else {  // erase 4K

            eepromByte(mOpcodeErz4K);
            now = 1;
        }

        eepromByte(addr >> 16);
        eepromByte(addr >> 8);
        eepromByte(addr);
        eepromPrvDeselect();

        if (!eepromPrvBusyWait())
            return false;

        addr += mathPrvMul16x8(EEPROM_ERZ_SECTOR_SZ, now);
    }

    return true;
}

void eepromOtpModeEnter(void) {
    eepromPrvSimpleCmd(0xb1);
}

void eepromOtpModeExit(void) {
    eepromPrvSimpleCmd(0xc1);
}
