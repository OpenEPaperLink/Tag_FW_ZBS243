#ifndef _STORE_H_
#define _STORE_H_
// OEPL2 data in the infopage, 0x200..0x3FF (OEPL2_Protocol spec/02-security.md, docs/memory.md). 0x000..0x1FF (calibration, MAC) is never changed.
#include <stdbool.h>
#include <stdint.h>

#define CODE_DATA 15  // random letters (the pairing key comes from these)
#define CODE_LEN 16   // + one Luhn mod 24 check letter, shown as 4 groups of 4
extern uint8_t __xdata scratch1k[1024];

struct KeyRec {
    uint8_t magic[4];  // "OP2K"
    uint8_t key[16];
    uint8_t coord[8];
    uint8_t channel;
    uint16_t interval;
    uint16_t epochBase;
    uint8_t rsv[15];
};  // 48 bytes

extern struct KeyRec __xdata keyRec;  // valid when storeHaveKey()

// tag settings: survive an unpair (only a reflash with a cleared infopage removes them)
#define SET_RF_WAKE 0x01
#define SET_SLEPT 0x02  // power-save drew "sleeping" over the screen: redraw it after the restart (main.c)
#define SET_NIMH 0x04   // battery type 1, NiMH cells (BATTERY, spec/06): the icon's threshold is BATT_LOW_NIMH_MV
struct SetRec {
    uint8_t magic[4];  // "OP2S"
    uint8_t mac[8];    // MAC override (all FF: use the factory MAC at infopage 0x10)
    uint8_t flags;     // SET_*
    char name[19];     // the tag's own name (NAME, spec/06): printable ASCII, then 0xFF (as an old record's rsv)
};  // 32 bytes
extern struct SetRec __xdata setRec;  // always valid after storeLoadSettings() (defaults when absent)
#define NAME_MAX 19  // what setRec has room for (identify TLV 16 says so)
extern char __xdata storeNameBuf[NAME_MAX + 1];
uint8_t storeName(void);  // setRec.name into storeNameBuf (NUL-terminated); its length
void storeLoadSettings(void);
bool storeSaveSettings(void);          // page rewrite

bool storeCheck(void);  /* true when it repaired */                           // at boot: finish/repair an interrupted page rewrite
bool storeLoad(void);                             // reads the key record; true when paired
bool storeSaveKey(void);                          // writes keyRec (page rewrite)
bool storeForget(void);                           // erases key and code records (page rewrite)
bool storeLoadCode(char __xdata *code);           // CODE_LEN letters
bool storeSaveCode(const char __xdata *code);
// counts this boot in the epoch log and returns the new epoch, stored and read back; or EPOCH_USED_UP (no epoch
// left under this key: drop it) or EPOCH_FAIL (nothing could be stored: send nothing under the key)
#define EPOCH_USED_UP 0xFFFEu
#define EPOCH_FAIL 0xFFFFu
uint16_t storeBootEpoch(void);
#ifdef STORE_TEST
extern bool storeTestCrash;
#endif
#ifdef STORE_TEST
extern bool storeTestCrash;  // storetest.c: fail the next infopage write, as a power cut would
#endif

#endif
