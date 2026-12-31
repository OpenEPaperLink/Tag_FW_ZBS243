#include "store.h"

#include <string.h>

#include "asmUtil.h"
#include "flash.h"
#include "printf.h"

#define IP_KEY 0x200
#define IP_CODE 0x240
#define IP_SET 0x260      // settings record (32 bytes): kept on unpair
#define IP_LOG 0x280      // epoch log: one bit per boot, 384 bytes = 3072 boots per page rewrite
#define LOG_LEN 384
#define KEEP_LEN 0x280    // what a rewrite must preserve: OEPL data, MAC, calibration, our records
#define BACKUP_ADDR 0xF800UL  // free main-flash page (code ends below 0xF800): copy of the page during rewrites

struct KeyRec __xdata keyRec;
uint8_t __xdata scratch1k[1024];  // shared 1 KB scratch: infopage image here, block buffer in image.c
#define mPage scratch1k

static const uint8_t __code kKeyMagic[4] = {'O', 'P', '2', 'K'};
static const uint8_t __code kCodeMagic[4] = {'O', 'P', '2', 'C'};
static const uint8_t __code kBakMagic[4] = {'O', 'P', '2', 'B'};
static const uint8_t __code kSetMagic[4] = {'O', 'P', '2', 'S'};
struct SetRec __xdata setRec;

static bool magicIs(const uint8_t __xdata *p, const uint8_t __code *m) {
    uint8_t i;
    for (i = 0; i < 4; i++)
        if (p[i] != m[i]) return false;
    return true;
}

static uint16_t crc16(const uint8_t __xdata *p, uint16_t n) {
    uint16_t c = 0xFFFF;
    uint8_t i;
    while (n--) {
        c ^= (uint16_t)(*p++) << 8;
        for (i = 0; i < 8; i++) c = (c & 0x8000) ? (c << 1) ^ 0x1021 : c << 1;
    }
    return c;
}

static uint8_t zeroBits(uint8_t b) {
    uint8_t n = 0, i;
    for (i = 0; i < 8; i++)
        if (!(b & (1 << i))) n++;
    return n;
}

static uint16_t logCount(const uint8_t __xdata *log) {
    uint16_t n = 0, i;
    for (i = 0; i < LOG_LEN; i++) n += zeroBits(log[i]);
    return n;
}

static bool infopageWrite(void) {
    uint8_t __xdata chk[64];
    uint16_t o;
    if (!flashWrite(FLASH_INFOPAGE_ADDR, mPage, 1024, true)) return false;
    for (o = 0; o < 1024; o += 64) {
        flashRead(FLASH_INFOPAGE_ADDR + o, chk, 64);
        if (memcmp(chk, mPage + o, 64)) {
            pr("store: verify failed at %x\n", o);
            return false;
        }
    }
    return true;
}

static void backupInvalidate(void) {
    uint8_t __xdata z = 0;
    flashWrite(BACKUP_ADDR + 3, &z, 1, false);  // 'B' -> 0: no erase needed
}

// Rewrite the whole infopage from mPage. The part that must survive (0x000..0x27F) is first copied to the backup
// page, so a power failure during the erase+write can be repaired by storeCheck() at the next boot.
static bool macBlank(const uint8_t __xdata *m) {
    uint8_t i;
    for (i = 0; i < 8; i++)
        if (m[i] != 0xFF) return false;
    return true;
}

static uint32_t pageEpoch(void);

static bool pageWrite(void) {
    uint8_t __xdata hdr[8], mac[8];
    uint16_t c;
    bool ok;
    // fold the epoch log into the key's base first: the backup (which keeps 0x000..0x27F, not the log) then holds the
    // current epoch, so a repaired rewrite can't take the epoch back (OEPL2_Protocol spec/02 "Tag counters")
    if (magicIs(mPage + IP_KEY, kKeyMagic)) {
        uint32_t e = pageEpoch();
        struct KeyRec __xdata *k = (struct KeyRec __xdata *)(mPage + IP_KEY);
        k->epochBase = e > 0xFFFF ? 0xFFFF : (uint16_t)e;
        memset(mPage + IP_LOG, 0xFF, LOG_LEN);
    }
    // guard: never write a page image whose MAC differs from the one in flash (a bad page image would erase the
    // MAC and calibration; this once happened with a firmware whose XRAM was misplaced)
    flashRead(FLASH_INFOPAGE_ADDR + 0x10, mac, 8);
    if (macBlank(mPage + 0x10)) {  // a real tag always has a MAC: a blank one means a bad read, never write it back
        pr("store: page has no MAC, not rewritten\n");
        return false;
    }
    if (!macBlank(mac) && memcmp(mac, mPage + 0x10, 8)) {
        pr("store: page MAC mismatch, not rewritten\n");
        return false;
    }
    c = crc16(mPage, KEEP_LEN);
    hdr[0] = kBakMagic[0];
    hdr[1] = kBakMagic[1];
    hdr[2] = kBakMagic[2];
    hdr[3] = kBakMagic[3];
    hdr[4] = c;
    hdr[5] = c >> 8;
    hdr[6] = KEEP_LEN & 0xFF;
    hdr[7] = KEEP_LEN >> 8;
    flashWrite(BACKUP_ADDR, hdr, 8, true);  // erases the page, header first: data missing => CRC fails
    flashWrite(BACKUP_ADDR + 8, mPage, KEEP_LEN, false);
#ifdef STORE_TEST
    if (storeTestCrash) return false;  // simulate a power failure before/while the infopage is written
#endif
    ok = infopageWrite();
    if (ok) backupInvalidate();
    return ok;
}

#ifdef STORE_TEST
bool storeTestCrash;
#endif

bool storeCheck(void) {
    uint8_t __xdata hdr[8], chk[64];
    uint16_t o;
    bool same = true;
    flashRead(BACKUP_ADDR, hdr, 8);
    if (!magicIs(hdr, kBakMagic) || (hdr[6] | (hdr[7] << 8)) != KEEP_LEN) return false;
    flashRead(BACKUP_ADDR + 8, mPage, KEEP_LEN);
    if (crc16(mPage, KEEP_LEN) != (hdr[4] | (hdr[5] << 8))) {
        backupInvalidate();  // the backup itself was interrupted: the infopage was never touched
        return false;
    }
    for (o = 0; o < KEEP_LEN; o += 64) {
        flashRead(FLASH_INFOPAGE_ADDR + o, chk, 64);
        if (memcmp(chk, mPage + o, 64)) same = false;
    }
    if (!same && macBlank(mPage + 0x10)) {  // a backup without a MAC is never right
        backupInvalidate();
        return false;
    }
    if (!same) {
        pr("store: interrupted rewrite, restoring\n");
        memset(mPage + KEEP_LEN, 0xFF, 1024 - KEEP_LEN);
        if (!infopageWrite()) return false;  // keep the backup for the next attempt
    }
    backupInvalidate();
    return !same;
}

bool storeLoad(void) {
    flashRead(FLASH_INFOPAGE_ADDR + IP_KEY, &keyRec, sizeof(keyRec));
    return magicIs(keyRec.magic, kKeyMagic);
}

// current epoch base + log count of the page image in mPage (32 bits: it must not wrap)
static uint32_t pageEpoch(void) {
    uint16_t base = magicIs(mPage + IP_KEY, kKeyMagic) ? ((struct KeyRec __xdata *)(mPage + IP_KEY))->epochBase : 0;
    return (uint32_t)base + logCount(mPage + IP_LOG);
}

bool storeSaveKey(void) {
    uint8_t i;
    uint32_t e;
    for (i = 0; i < 4; i++) keyRec.magic[i] = kKeyMagic[i];
    flashRead(FLASH_INFOPAGE_ADDR, mPage, 1024);
    e = pageEpoch();  // fold the log into the base: the epoch keeps running (a new key may also start low)
    if (e >= EPOCH_USED_UP) e = 0;  // used up under the old key: the new key starts again
    if (e > keyRec.epochBase) keyRec.epochBase = (uint16_t)e;
    memcpy(mPage + IP_KEY, &keyRec, sizeof(keyRec));
    memset(mPage + IP_CODE, 0xFF, 32);  // the pairing code is used up
    memset(mPage + IP_LOG, 0xFF, LOG_LEN);
    return pageWrite();
}

bool storeForget(void) {
    flashRead(FLASH_INFOPAGE_ADDR, mPage, 1024);
    memset(mPage + IP_KEY, 0xFF, IP_SET - IP_KEY);  // key + code records; the settings stay
    memset(keyRec.magic, 0, 4);
    return pageWrite();
}

bool storeLoadCode(char __xdata *code) {
    uint8_t __xdata rec[4 + CODE_LEN];
    uint8_t i;
    flashRead(FLASH_INFOPAGE_ADDR + IP_CODE, rec, sizeof(rec));
    if (!magicIs(rec, kCodeMagic)) return false;
    for (i = 0; i < CODE_LEN; i++) {
#ifdef SEG_UK
        if (rec[4 + i] < '0' || rec[4 + i] > '9') return false;  // digits on the segmented tag
#else
        if (rec[4 + i] < 'a' || rec[4 + i] > 'z') return false;
#endif
        code[i] = rec[4 + i];
    }
    return true;
}

bool storeSaveCode(const char __xdata *code) {
    uint8_t i;
    flashRead(FLASH_INFOPAGE_ADDR, mPage, 1024);
    memset(mPage + IP_CODE, 0xFF, 32);
    for (i = 0; i < 4; i++) mPage[IP_CODE + i] = kCodeMagic[i];
    memcpy(mPage + IP_CODE + 4, code, CODE_LEN);
    return pageWrite();
}

uint16_t storeBootEpoch(void) {
    uint16_t i;
    uint8_t __xdata v, rb;
    uint32_t e;
    flashRead(FLASH_INFOPAGE_ADDR, mPage, 1024);
    if (pageEpoch() >= EPOCH_USED_UP - 1) return EPOCH_USED_UP;  // no new epoch left under this key
    for (i = 0; i < LOG_LEN && mPage[IP_LOG + i] == 0x00; i++);
    if (i == LOG_LEN) {
        // log full (every 3072 boots): a page rewrite folds it into the key's epochBase (pageWrite). Unpaired, the
        // epoch restarts from 0, so the pairing code's key goes too: the next pairing shows a new code
        if (!magicIs(mPage + IP_KEY, kKeyMagic)) memset(mPage + IP_CODE, 0xFF, 32);
        memset(mPage + IP_LOG, 0xFF, LOG_LEN);
        if (!pageWrite()) return EPOCH_FAIL;
        storeLoad();
        flashRead(FLASH_INFOPAGE_ADDR, mPage, 1024);
        i = 0;
    }
    v = mPage[IP_LOG + i];
    v &= v - 1;  // clear the lowest set bit: one more boot
    flashWrite(FLASH_INFOPAGE_ADDR + IP_LOG + i, &v, 1, false);
    flashRead(FLASH_INFOPAGE_ADDR + IP_LOG + i, &rb, 1);
    if (rb != v) return EPOCH_FAIL;  // not stored: this epoch must not be used
    mPage[IP_LOG + i] = v;
    e = pageEpoch();
    return e >= EPOCH_USED_UP ? EPOCH_USED_UP : (uint16_t)e;
}

#ifndef NO_DIAG  // the name (and DIAG) are left out of the log builds: no room
char __xdata storeNameBuf[NAME_MAX + 1];
uint8_t storeName(void) {
    uint8_t n = 0;
    while (n < NAME_MAX && setRec.name[n] >= 0x20 && setRec.name[n] < 0x7F) {
        storeNameBuf[n] = setRec.name[n];
        n++;
    }
    storeNameBuf[n] = 0;
    return n;
}
#endif

void storeLoadSettings(void) {
    flashRead(FLASH_INFOPAGE_ADDR + IP_SET, (uint8_t __xdata *)&setRec, sizeof(setRec));
    if (!magicIs(setRec.magic, kSetMagic)) {
        memset(&setRec, 0xFF, sizeof(setRec));
        setRec.flags = 0;
    }
}

bool storeSaveSettings(void) {
    flashRead(FLASH_INFOPAGE_ADDR, mPage, 1024);
    setRec.magic[0] = kSetMagic[0];
    setRec.magic[1] = kSetMagic[1];
    setRec.magic[2] = kSetMagic[2];
    setRec.magic[3] = kSetMagic[3];
    memcpy(mPage + IP_SET, &setRec, sizeof(setRec));
    return pageWrite();
}
