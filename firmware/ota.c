#include "ota.h"
#include "mem.h"

#include "asmUtil.h"
#include "eeprom.h"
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

void otaApply(void) {
    pr("ota: applying the new firmware\n");
    powerUp(PWR_EEPROM);
    wdt60s();
    eepromReadStart(otaBase());
    selfUpdate();  // copies the applier to 0xFC00, rewrites pages 0..62 from the EEPROM stream, WDT reset
}
