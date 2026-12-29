# Tag memory map (ZBS243)

Where the tag firmware keeps everything: internal flash, infopage, XRAM, IRAM and the external SPI flash. The numbers are for firmware 001E. The chip-side facts behind them (the RAM lost during sleep, page sizes) are in the SoC notes ([zbs243/memory-map.md](zbs243/memory-map.md)).

## Internal flash (64 KB, 1 KB pages)

| Range | Content |
|---|---|
| 0x0000-0xF7FF | Firmware. The linker limit is `--code-size 0xF800`, and the Makefile refuses a binary that reaches 0xF800. Builds are 58-60 KB |
| 0xF800-0xFBFF | Backup page: a copy of the infopage while `store.c` rewrites it, so a power cut mid-rewrite can be recovered |
| 0xFC00-0xFFFF | Page 63: the self-updater copies itself here while it applies an OTA image (`sdk/boardcommon.c`). That is why an OTA image may be at most 0xFC00 bytes (`FW_MAX_SIZE`) |

## Infopage (1 KB at flash address 0x800000)

| Offset | Size | Content |
|---|---|---|
| 0x000-0x1FF | 512 | Factory and OEPL data, kept on every rewrite. Known: 0x0B-0x0E temperature calibration (readings at 30 and 45 °C), 0x10-0x17 the MAC address (least significant byte first) |
| 0x200 | 48 | Key record (OEPL2_Protocol spec/02-security.md) |
| 0x240 | 32 | Pairing code record |
| 0x260 | 32 | Settings record (MAC override, RF wake) |
| 0x280 | 384 | Epoch log: one bit per boot |

A rewrite preserves the first 0x280 bytes (`KEEP_LEN`) through the backup page.

## XRAM (8 KB, 0xE000-0xFFFF)

```
0xE000 +------------------------------+
       | awake-only (768 B)           |  union AwakeRam awake (mem.h): lost in every sleep
0xE300 +------------------------------+
       | linker-placed variables      |  --xram-loc 0xe300 --xram-size 0x1D00: kept across sleeps
       |   ~5.4-5.6 KB used           |
       |   ~1.8-2.0 KB free           |
0xFFFF +------------------------------+
```

### 0xE000-0xE2FF: awake-only

During every sleep the chip copies its registers 0xDD00-0xDFFF over this region. While awake it is ordinary RAM. `mem.h` puts one union here, with a member per task:

| Member | Bytes | Owner | Valid while |
|---|---|---|---|
| `awake.g5` | 690 + one line (≤ 51) | `image.c drawG5()` | a G5 image is decoded to the panel |
| `awake.identBlob` | 220 | `ident.c identSend()` | the identify TLVs are built and sent |
| `awake.otaWindow` | 176 | `ota.c otaCheck()` | a new firmware image is checked |
| `awake.updater` | 160 | `sdk/boardcommon.c selfUpdate()` | the updater is staged for flash page 63, right before the reset |
| `awake.lut` | 150 | `epd/ssd-var.c selectLUT()` | an SSD waveform is read, changed and written back |

The union is 741 bytes on the 4.2" (the G5 line is the widest there) and smaller on the other boards. A static assert in `mem.h` fails the build if it outgrows 768 bytes.

**The rule:** a member is valid only inside its owner function. The owner must not sleep: every `sleepForMsec()` counts, including the EPD drivers' busy sleeps during a refresh. It must not call another owner either. The firmware only sleeps in the main loop between check-ins and in the EPD refresh waits, and none of the owners above reaches either.

To add a buffer: add a member with its owner in the comment, and check those two conditions.

### 0xE300-0xFFFF: linker-placed

The largest items (4.2" build):

| Variable | Bytes | Module | Notes |
|---|---|---|---|
| `mRxBufs` | 2048 | radio.c | 16 RX buffers of 128 bytes. A transfer burst is up to 13 frames |
| `scratch1k` | 1024 | store.c | The shared 1 KB scratch buffer: infopage rewrites, image blocks, text lines, the G5 input window |
| `mAesKeySchedule` | 176 | cpu/8051/aes.c | Expanded AES key |
| `mTx`, `mRx` | 128 each | net.c | Frame being sent / received |
| `customLUT` | 128 | epd/ssd-var.c | SSD builds only |
| `netBody` | 100 | net.c | Decrypted body of the last frame |
| `identSend` body | 82 | ident.c | One identify part |
| `storeCheck` / `infopageWrite` scratch | 64 each | store.c | |
| `checkin` body | 64 | main.c | The CHECKIN being built |

Total in use: 5,417 bytes (4.2") to 5,601 bytes (2.9"), of 7,424.

**There is no malloc heap.** Nothing allocates since 001E, so SDCC's `malloc` isn't linked. The SDK's allocations (the self-updater, the SSD LUT, the old external-flash probe) use `awake` members instead.

## IRAM (256 bytes)

- **0x00-0x1F:** register banks.
- **0x20 up to 0x75-0x7E** (depending on the build): bits and data, with SDCC's overlay segment.
- **The rest, up to 0xFF:** the stack, 129-138 bytes.

`--model-large` puts ordinary variables in XRAM. IRAM holds only what SDCC puts there itself, plus a few `__idata` items.

## External SPI flash

| Range | Content |
|---|---|
| 0x0000-0x0FFF | Not used by OEPL2 (OEPL keeps its settings here) |
| 0x1000-0x1FFF | Image header: the stored image's id, type and size (one 4 KB sector) |
| 0x2000-... | Image data: up to two planes, raw or G5. Raw is 2 × width × height / 8 bytes, 30,000 on the 4.2" |
| last 64 KB | OTA region (`OTA_REGION`): a downloaded firmware image, or NFC content waiting to be written to the NTAG. Needs a chip of at least 128 KB |

The chip is detected once, at the first power-up (SFDP, or an ID check for a few older chips); `sdk/eeprom.c`.
