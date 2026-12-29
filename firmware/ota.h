#ifndef _OTA_H_
#define _OTA_H_
#include <stdbool.h>
#include <stdint.h>
// Firmware update: the image arrives as an authenticated IMAGE of type DATATYPE_FW into the last 64 KB of EEPROM,
// is checked (reset vector, "OEPL2-FW/<build>/<version>" marker), then OEPL's applier rewrites flash pages 0..62.
#define DATATYPE_FW 0xF1
#define FW_MAX_SIZE 0xFC00UL  // pages 0..62; page 63 (0xFC00) holds the applier while it runs
#define OTA_REGION 0x10000UL
enum { OTA_OK = 0, OTA_SAME = 1, OTA_BAD = 2, OTA_OTHER_BUILD = 3 };
extern const char __code fwMagic[];  // "OEPL2-FW/" HW_STRING "/" FW_VERSION
uint32_t otaBase(void);              // EEPROM address of the OTA region (0 when the EEPROM is too small)
uint8_t otaCheck(uint32_t size, bool force);  // EEPROM must be up
void otaApply(void);                          // does not return (WDT reset into the new firmware)
#endif
