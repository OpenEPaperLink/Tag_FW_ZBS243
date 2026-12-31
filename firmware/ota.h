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
#ifdef SEG_UK
// No external flash: the new image is staged in internal flash pages 31..61 (0x7C00-0xF7FF), behind the running one
// (pages 0..30); page 62 (0xF800) is the store's backup page, page 63 (0xFC00) holds the copier while it runs
// (segcopy.c). So both images are at most 0x7C00 bytes (the Makefile refuses a bigger build).
#define OTA_STAGE 0x7C00UL
#define OTA_STAGE_MAX 0x7C00UL
void otaStageBegin(void);
bool otaStageBlock(uint16_t block, const uint8_t __xdata *data, uint16_t len);  // erase + write + read back one page
#endif
extern const char __code fwMagic[];  // "OEPL2-FW/" HW_STRING "/" FW_VERSION
uint32_t otaBase(void);              // EEPROM address of the OTA region (0 when the EEPROM is too small)
uint8_t otaCheck(uint32_t size, bool force);  // EEPROM must be up
void otaApply(void);                          // does not return (WDT reset into the new firmware)
#endif
