#include <string.h>
#include "ota.h"
#include "mem.h"

#include "asmUtil.h"
#ifdef SEG_UK
#include "flash.h"
#else
#include "eeprom.h"
#endif
#include "ident.h"
#include "net.h"
#include "power.h"
#include "printf.h"
#include "soc.h"
#include "tagtype.h"
#include "wdt.h"

#define STR2(x) #x
#define STR(x) STR2(x)
const char __code fwMagic[] = "OEPL2-FW/" HW_STRING "/" STR(FW_VERSION);
#define MAGIC_LEN 9  // "OEPL2-FW/"

// otaCheck() reads the new image through awake.otaWindow (mem.h)

#ifdef SEG_UK
// ---- the internal-flash stage (segmented tag): read straight from code memory -----------------------------------
static uint16_t __xdata mCrc;      // CRC-16 of the blocks as they arrived (each block MAC-verified)
static uint16_t __xdata mStaged;   // blocks stored, in order
#define STAGE ((const uint8_t __code *)OTA_STAGE)

static uint16_t crcByte(uint16_t c, uint8_t b) {
    uint8_t i;
    c ^= (uint16_t)b << 8;
    for (i = 0; i < 8; i++) c = (c & 0x8000) ? (c << 1) ^ 0x1021 : c << 1;
    return c;
}

uint32_t otaBase(void) { return OTA_STAGE; }
void otaStageBegin(void) {
    mCrc = 0xFFFF;
    mStaged = 0;
}

bool otaStageBlock(uint16_t block, const uint8_t __xdata *data, uint16_t len) {
    const uint8_t __code *p = STAGE + (block << 10);
    uint16_t o;
    if (block != mStaged || (block << 10) + len > OTA_STAGE_MAX) return false;
    if (!flashWrite(OTA_STAGE + ((uint32_t)block << 10), data, len, true)) return false;  // erases the page first
    for (o = 0; o < len; o++) {
        if (p[o] != data[o]) return false;  // read back
        mCrc = crcByte(mCrc, data[o]);
    }
    mStaged++;
    return true;
}

// The whole stage checked before anything is overwritten: every block stored in this transfer, the CRC of what is in
// flash now equal to that of what arrived, a reset vector (LJMP) into the image, and our marker with our build.
uint8_t otaCheck(uint32_t size32, bool force) {
    uint16_t size = size32, i, c = 0xFFFF;
    uint8_t k;
    if (size32 < 256 || size32 > OTA_STAGE_MAX || mStaged != (size + 1023) >> 10) return OTA_BAD;
    if (STAGE[0] != 0x02 || ((uint16_t)STAGE[1] << 8 | STAGE[2]) >= size) return OTA_BAD;
    for (i = 0; i < size; i++) c = crcByte(c, STAGE[i]);
    if (c != mCrc) return OTA_BAD;
    for (i = 0; i + sizeof(fwMagic) <= size; i++) {
        for (k = 0; k < MAGIC_LEN && STAGE[i + k] == fwMagic[k]; k++)
            ;
        if (k < MAGIC_LEN) continue;
        for (; fwMagic[k] && STAGE[i + k] == fwMagic[k]; k++)
            ;
        if (!fwMagic[k] && !STAGE[i + k]) return OTA_SAME;
        for (k = MAGIC_LEN; fwMagic[k] != '/' && STAGE[i + k] == fwMagic[k]; k++)
            ;
        if (fwMagic[k] == '/' && STAGE[i + k] == '/') return OTA_OK;  // same build, other version
        return force ? OTA_OK : OTA_OTHER_BUILD;
    }
    return OTA_BAD;
}
#else
uint32_t otaBase(void) {
    if (identEepromSize < 2 * OTA_REGION) return 0;
    return identEepromSize - OTA_REGION;
}

static bool isMagicAt(uint8_t i) {
    uint8_t k;
    for (k = 0; k < MAGIC_LEN; k++)
        if (awake.otaWindow[i + k] != fwMagic[k]) return false;
    return true;
}

// The new image must start with LJMP (0x02) and carry our marker. Unless forced, its build string must equal ours
// (an image for another panel/controller would leave the tag without a working display).
uint8_t otaCheck(uint32_t size, bool force) {
    static uint32_t __xdata off, base;
    static uint8_t __xdata i, k;
    base = otaBase();
    if (!base || size < 256 || size > FW_MAX_SIZE) return OTA_BAD;
    eepromRead(base, awake.otaWindow, 1);
    if (awake.otaWindow[0] != 0x02) return OTA_BAD;
    for (off = 0; off < size; off += OTA_WINDOW) {
        eepromRead(base + off, awake.otaWindow, sizeof(awake.otaWindow));  // OTA_OVERLAP: a marker never straddles unseen
        for (i = 0; i < OTA_WINDOW; i++) {
            if (!isMagicAt(i)) continue;
            // compare "<build>/<version>" with ours
            for (k = MAGIC_LEN; fwMagic[k]; k++)
                if (awake.otaWindow[i + k] != fwMagic[k]) break;
            if (!fwMagic[k] && awake.otaWindow[i + k] == 0) return OTA_SAME;
            for (k = MAGIC_LEN; fwMagic[k] && fwMagic[k] != '/'; k++)
                if (awake.otaWindow[i + k] != fwMagic[k]) break;
            if (fwMagic[k] == '/' && awake.otaWindow[i + k] == '/') return OTA_OK;  // same build, other version
            return force ? OTA_OK : OTA_OTHER_BUILD;
        }
    }
    return OTA_BAD;
}
#endif

#ifdef SEG_UK
void otaApply(void) {
    extern void segCopyStart(void);
    pr("ota: applying the new firmware\n");
    wdt60s();
    segCopyStart();  // copier to 0xFC00, which copies the stage over pages 0..30 and resets (segcopy.c)
}
#else
void otaApply(void) {
    pr("ota: applying the new firmware\n");
    powerUp(PWR_EEPROM);
    wdt60s();
    eepromReadStart(otaBase());
    selfUpdate();  // copies the applier to 0xFC00, rewrites pages 0..62 from the EEPROM stream, WDT reset
}
#endif
