# External flash (`eeprom.c`, `eeprom.h`)

The tags carry an SPI NOR flash. The code calls it "EEPROM" throughout. It sits on the SPI bus (P0.0-P0.2) with chip select on **P1.1**, and is driven through `spiByte()` (`eepromByte`). Select and deselect are macros with NOPs around the pin change.

## Functions

| Function | Does |
|---|---|
| `eepromInit()` | Wakes the chip from deep power-down (0xAB), then identifies it: reads the SFDP header and the JEDEC parameter table for the size and erase opcodes. Without SFDP it tries the ID command 0x90 for a few known chips. Returns false for anything it can't identify |
| `eepromGetSize()` | Size found by `eepromInit()` |
| `eepromRead(addr, dst, len)` | READ (0x03), 24-bit address, `len` bytes into XRAM |
| `eepromReadStart(addr)` | Sends READ and the address, then **leaves chip select asserted** so the caller can stream bytes with `spiByte(0)`. The self-updater relies on this |
| `eepromWrite(addr, src, len)` | Splits into 256-byte page programs (0x06 write-enable, 0x02 program) aligned to page boundaries, waiting for each |
| `eepromErase(addr, nSec)` | Erases `nSec` 4 KB sectors from a 4 KB-aligned address. For each step it uses the 64 KB erase (opcode from SFDP) if at least 16 sectors remain and the address is 64 KB aligned, otherwise 32 KB if possible, otherwise 4 KB |
| `eepromDeepPowerDown()` | 0xB9 |
| `eepromOtpModeEnter()` / `eepromOtpModeExit()` | 0xB1 / 0xC1: the Macronix secured-OTP window |

`EEPROM_WRITE_PAGE_SZ` = 256 and `EEPROM_ERZ_SECTOR_SZ` = 4096.

## Chips recognised without SFDP

| ID (0x90) | Chip | Size used |
|---|---|---|
| C2 05 | Macronix MX25V512 | 64 KB |
| C2 12 | Macronix MX25V4005 | 512 KB |
| EF 13 | Winbond W25Q80DV | 512 KB |

The W25Q80DV is an 8 Mbit (1 MB) part, so the driver uses only half of it **[code]**. With `DEBUGEEPROM`, any unknown chip is assumed to be 512 KB with 4 KB erase 0x20; without it, an unknown chip fails.

## Image header

`struct EepromImageHeader` is the header the application keeps in front of each stored image:

- `version` (64-bit);
- `validMarker`: `EEPROM_IMG_VALID` 0x474D4721, or `EEPROM_IMG_INPROGRESS`;
- `size`, `dataType`, `id`, `argument`.

Images are pre-erased, so download progress can be found by looking for the first byte that isn't 0xFF.

The `CUSTOM_IMAGE_*` constants name the special image slots:

- splash screen, lost connection, AP found, no AP found;
- slideshow;
- button 1/2;
- GPIO;
- NFC wake.

The settings area and the image slot size per board come from `board/tagtype.h` (`EEPROM_SETTINGS_AREA_*`, `EEPROM_IMG_START`, `EEPROM_IMG_EACH`).

## Quirks

- **[code] No timeout:** `eepromPrvBusyWait()` polls the status register forever and always returns true. A missing or dead chip hangs any write or erase.
- **[code] Memory leak:** `eepromInit()` allocates 320 bytes with `malloc()` and doesn't free them on every failure path.
- **No write verification:** `eepromWrite()` doesn't check the write-enable latch or read the data back.
- **Erase granularity:** `eepromErase()` refuses addresses that are not 4 KB aligned. `nSec` is 16-bit, while the header comment says the device has 256 sectors and "cannot erase the whole device".
- **Coupling:** the file includes `settings.h` and `tagtype.h` from the application.
