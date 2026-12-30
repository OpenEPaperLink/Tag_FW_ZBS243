#ifndef _IMAGE_H_
#define _IMAGE_H_
#include <stdbool.h>
#include <stdint.h>

#define IMG_HDR_ADDR 0x1000UL   // one 4 KB sector
#define IMG_DATA_ADDR 0x2000UL

void imageForget(void);  // erase the stored image header (storage mode)
extern uint32_t __xdata imageId;  // image on screen / stored (0 = none)
void imageInit(void);             // reads the stored header (EEPROM must be up)
#define IMG_FLAG_AUTH_ONLY 0x01  // parts come as MSG_PART_AUTH, one MAC per 1 KB block, no encryption
#define IMG_FLAG_NO_DRAW 0x02    // benchmarks: fetch and verify, but do not refresh the screen
#define IMG_FLAG_FORCE 0x04      // firmware: accept an image built for another board (probe -> real firmware)
struct ImgReq {
    uint32_t id, size;
    uint8_t type, flags;
};
extern struct ImgReq __xdata imgReq;  // fill in, then imageFetch() (keeps 32-bit temporaries out of internal RAM)
bool imageFetch(const uint8_t __xdata *key);
void imageDraw(void);
#endif
