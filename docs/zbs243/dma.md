# DMA engine

`zbs243.h` calls these the radio TX/RX DMA. They are in fact two identical general-purpose channels that OEPL only uses to feed and drain the radio FIFO. **[measured]** unless marked.

## Registers (SFRs, CFGPAGE 4: write them with CFGPAGE = 4)

| | Channel 0 ("TX DMA") | Channel 1 ("RX DMA") |
|---|---|---|
| source | 0xC9 (L) / 0xCA (H) | 0xD1 (L) / 0xD2 (H) |
| destination | 0xCB (L) / 0xCC (H) | 0xD3 (L) / 0xD4 (H) |
| length | 0xCD = bytes - 1 (1..256 bytes) | 0xD5 |
| mode | 0xCE | 0xD6 |
| enable | SETTINGS (0xC7) bit 1 | SETTINGS bit 2 |
| start | TRIGGER (0xD7) bit 1 | TRIGGER bit 2 |
| done flag | TCON2 (0xCF) bit 1 | TCON2 bit 2 |

## Modes

The mode register's bit 0 makes the destination increment; bit 1 makes the source increment.

| Mode | Source | Destination | Use |
|---|---|---|---|
| 0 | fixed | fixed | |
| 1 | fixed | increments | memset, draining a FIFO (radio RX) |
| 2 | increments | fixed | feeding a FIFO (radio TX) |
| 3 | increments | increments | memcpy |

Higher mode bits: no effect seen.

## Address map

The DMA sees its own map:

- 0xDD80-0xDDFF = SFR 0x80-0xFF of the current page;
- 0xDE00-0xDEFF = IRAM 0x00-0xFF, which MOVX cannot reach;
- 0xDF00-0xDFFF = radio registers;
- 0xE000-0xFFFF = XRAM;
- 0xDC00-0xDD7F is open bus.

See [memory-map.md](memory-map.md).

## Quirks

- **Completion through vector 1:** a DMA whose destination is ordinary XRAM (memcpy, memset) completes by vectoring the CPU to 0x000B (vector 1, timer 0), even with IEN0 = 0. Returning (`reti`) into the interrupted code crashes. Radio FIFO DMAs (destination SFR 0xFA) complete normally on interrupt #5. Using XRAM-destination DMA needs a trap-and-continue wrapper, or a vector-1 handler that expects it.
- **No pacing:** the DMA does not wait for a peripheral. A DMA into UARTBUF (0x99) only gets its last byte out, because the holding register is overwritten. Only the radio FIFO (SFR 0xFA) behaves as a real FIFO for DMA. SPI pacing is untested.
- **Pointing the destination at a fixed XRAM address** with mode 2 writes every source byte to that one address, as expected.

Neither the stock firmware nor OEPL uses the engine for anything but the radio.
