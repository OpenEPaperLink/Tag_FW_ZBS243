#ifndef _NFC_H_
#define _NFC_H_
#include <stdbool.h>
#include <stdint.h>
extern uint8_t __xdata nfcAddr, nfcHow;
extern uint8_t __xdata nfcBlock0[16];  // NTAG block 0 (capability container in 12..15), valid if nfcBlock0Ok
extern bool __xdata nfcBlock0Ok;
void nfcDetect(void);  // at boot: scans the I2C bus (~50 ms), reads block 0, leaves the NFC chip unpowered

// NDEF area content (TLVs as the coordinator built them) from EEPROM -> NTAG user memory from block 1, verified
#define DATATYPE_NFC 0xE1
#define NFC_OK 0
#define NFC_NO_CHIP 1
#define NFC_IO 2       // the chip did not answer / bus error
#define NFC_VERIFY 3   // read-back differs
#define NFC_TOO_BIG 4  // more than the NDEF area the capability container declares
#define NFC_XFER 5     // the transfer from the AP failed
uint8_t nfcWrite(uint32_t eepromAddr, uint16_t len);
#endif
