// The tag's XRAM plan (docs/memory.md).
//
//   0xE000-0xE2FF  awake-only RAM. In every sleep the chip copies its registers 0xDD00-0xDFFF over it, so nothing
//                  here survives a sleepForMsec() (the EPD drivers' busy sleeps during a refresh included). It holds
//                  `awake`: one union, a member per task. A member is valid only while its task runs; a task never
//                  sleeps and never runs inside another task that uses `awake`.
//   0xE300-0xFFFF  everything the linker places (--xram-loc 0xe300): kept across sleeps.
//
// To add a buffer here: give it a member below, name the one function that owns it, and check that function neither
// sleeps nor calls another owner. The static assert keeps the union inside the region.
#ifndef _MEM_H_
#define _MEM_H_

#include <stdint.h>

#include "g5dec.h"
#include "tagtype.h"

#define XRAM_AWAKE      0xE000
#define XRAM_AWAKE_SIZE 0x0300

#define IDENT_BLOB_MAX  255  // identify TLVs (ident.c): ~200 with a full name (inside the union: no more RAM)
#define OTA_WINDOW      128  // otaCheck() scans the new image in 128-byte steps...
#define OTA_OVERLAP     48   // ...with this much overlap, so a marker never straddles unseen
#define UPDATER_MAX     192  // the self-updater's code (sdk/boardcommon.c; the segmented tag's copier, segcopy.c), on its way to page 63
#define LUT_MAX         150  // an SSD panel's waveform, read, modified and written back (epd/ssd-var.c)

union AwakeRam {
#ifndef SEG_UK  // the segmented tag has no pictures
    struct {                                     // image.c drawG5(): decoding a G5 image to the panel
        G5DECIMAGE dec;
        uint8_t line[SCREEN_WIDTH / 8 + 1];
    } g5;
#endif
    uint8_t identBlob[IDENT_BLOB_MAX];           // ident.c identSend(): built, then sent in parts
    uint8_t otaWindow[OTA_WINDOW + OTA_OVERLAP]; // ota.c otaCheck(): looking for the firmware marker
    uint8_t updater[UPDATER_MAX];                // sdk/boardcommon.c selfUpdate(): right before the reset
    uint8_t lut[LUT_MAX];                        // epd/ssd-var.c selectLUT()
};

_Static_assert(sizeof(union AwakeRam) <= XRAM_AWAKE_SIZE, "union AwakeRam no longer fits in 0xE000-0xE2FF");

// placed by address, like the registers in zbs243.h: each file that includes this names the same RAM, and the
// linker, which only allocates from 0xE300 up, never puts anything else there
static __xdata __at(XRAM_AWAKE) union AwakeRam awake;

#endif
