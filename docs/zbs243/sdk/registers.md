# Register reference (`soc/zbs243/zbs243.h`)

Every definition in the header, grouped by block. "Page" is the CFGPAGE (0xFF) value needed to reach an SFR: "both" means visible on either page. Names and the "header says" notes are from `zbs243.h`. Corrections and additions come from the [SoC notes](../README.md), with a link where it matters. [zbs243_ext.h](../zbs243_ext.h) has the additions as C.

## CPU core

| Name | Address | Page | Notes |
|---|---|---|---|
| R0-R7 | IRAM 0x00-0x07 | | Register bank 0, as IRAM variables for assembly helpers |
| ACC, B | SFR 0xE0, 0xF0 | both | Standard 8051 |
| SP | 0x81 | both | Stack pointer (IRAM) |
| DPL, DPH | 0x82, 0x83 | both | DPTR |
| DPL1, DPH1, DPS | 0x84, 0x85, 0x92 | both | Second DPTR; DPS bit 0 switches. Named, never used by the SDK |
| PCON | 0x87 | | Lower 4 bits as standard 8051. Header: bit 4 set disables XRAM |
| PERFMON0/1/4 | 0xB2, 0xB3, 0xB6 | both | Named, purpose unknown, unused |
| PCH, PCL | 0xB4, 0xB5 | both | Read the current program counter |
| XPAGE | 0xA0 | | The same address as P2: P2 also selects the MOVX @Ri page. The SDK never uses `@Ri` XRAM access for this reason |

## Interrupts

| Name | Address | Notes |
|---|---|---|
| IEN0 | SFR 0xA8 (both pages) | Bits: IEN_UART0 (0xA8.0), IEN_TMR0 (.1), IEN_TMR1 (.3), IEN_RF1 (.4, interrupt #4), IEN_RF2 (.5, interrupt #5), IEN_EA (.7, global). The header calls IEN_RF1 "irq #2"; the handler `RF_IRQ1` is `__interrupt(4)` |
| IEN1 | SFR 0xA1 (both pages) | Bits 1-7 enable interrupts 7-13. Known: bit 0 = interrupt #6 (event timer, [timers-pwm.md](../timers-pwm.md)), bit 2 = #8 (I2C), bit 4 = #10 (temperature) |

Interrupt numbers used by the SDK (vector = 0x03 + 8n):

| # | Vector | Source | Handler |
|---|---|---|---|
| 0 | 0x03 | UART | `UART_IRQ1` (AP build only) |
| 1 | 0x0B | timer 0 overflow | `T0_ISR`. Also where an XRAM-destination DMA completes ([dma.md](../dma.md)) |
| 4 | 0x23 | radio events (`RADIO_IRQ4_pending`) | `RF_IRQ1` |
| 5 | 0x2B | radio DMA / init done (`TCON2`) | `RF_IRQ2` |
| 6 | 0x33 | event timer | none in the SDK |
| 8 | 0x43 | I2C | `I2C_IRQ` |
| 10 | 0x53 | temperature ADC | `TEMP_ISR` |
| 11 | 0x5B | GPIO pin change | application |

## Clocks, reset, watchdog

| Name | Address | Page | Notes |
|---|---|---|---|
| CLKSPEED | 0x8E | | Bits 6:4 = CPU divider (0x01 full speed, 0x21 = /4). The header guesses bit 7 = crystal. Flash operations need 0x21 ([soc.md](soc.md)) |
| CLKEN | 0xB7 | | Peripheral clocks. Header: 0x01 timers, 0x08 SPI, 0x10 I2C, 0x20 UART, 0x80 temperature. Also found: 0x02 event timer, 0x04 PWM ([clocks-power-sleep.md](../clocks-power-sleep.md)) |
| RESET | 0x8F | | Bit 0x01 = last reset was the watchdog; 0x04 = radio reset (active high); 0x02 = CPU core reset |
| WDTENA | 0xBA | 4 | Bit 0 enables. On page 0 this address is P1DIR |
| WDTPET | 0xBB | 4 | Write 0 to pet; 0xFF resets immediately. On page 0: P2DIR |
| WDTRSTVALL/M/H | 0xBC-0xBE | 4 | 24-bit reload value; the counter counts up from it, at about 62 kHz, and resets the chip on overflow |
| WDTCONF | 0xBF | 4 | Bit 7 = enable; 0x08 = hang instead of reset |

## GPIO (page 0)

| Name | Address | Notes |
|---|---|---|
| P0, P1, P2 | 0x80, 0x90, 0xA0 | Reading gives input pins; writing sets output pins. The written state of an output does not read back. Bit-addressable as P0_0 ... P2_7 |
| PnLVLSEL | 0xA3-0xA5 | Pin-change edge: 0 rising, 1 falling |
| PnINTEN | 0xA6, 0xA7, 0xA9 | Pin-change interrupt enable (wakes from sleep) |
| PnCHSTA | 0xAA-0xAC | Pin-change status, 1 = changed. Clear it in the ISR and before enabling |
| PnFUNC | 0xAD-0xAF | 1 = peripheral function, 0 = GPIO |
| PnDIR | 0xB9-0xBB | 1 = input, 0 = output |
| PnPULL | 0xBC-0xBE | 1 = pull-up |

Note the overlap: on page 4, 0xBA-0xBF are watchdog registers.

## UART

| Name | Address | Notes |
|---|---|---|
| UARTSTA | 0x98 | Bit 0x10 must be set. 0x02 = TX space, 0x01 = RX byte; both can interrupt and must be cleared by software. The flags don't work with `jbc`. UART_RXF / UART_TXE are its bits 0 and 1 |
| UARTBUF | 0x99 | Data |
| UARTBRGL / UARTBRGH | 0x9A / 0x9B | Baud divisor: 16 MHz / (BRGH:BRGL + 1); only 4 bits of BRGH. 0x008A = 115,107 baud |

## SPI (page 4)

| Name | Address | Notes |
|---|---|---|
| SPICFG | 0xEC | 0x80 must be 1, 0x40 must be 0; 0x20 = start (clears when done); 0x18 = clock 4/2/1/0.5 MHz; 0x04 CPHA; 0x02 CPOL; 0x01 breaks RX |
| SPIENA | 0xED | 0x81 = enabled |
| SPITX / SPIRX | 0xEE / 0xEF | Data |
| SPIUNKNOWN | 0xEB | Stock code writes 0x08 after each byte; not needed |

## I2C (page 0)

| Name | Address | Notes |
|---|---|---|
| I2CSTATE | 0x91 | Top 5 bits = state, using the classic 8051 I2C status codes (0x08 start, 0x10 restart, 0x18/0x20 address write ACK/NAK, 0x28/0x30 data write ACK/NAK, 0x40/0x48 address read ACK/NAK, 0x50/0x58 data received ACK/NAK) |
| I2CBUF | 0x94 | Data |
| I2CCTL | 0x95 | 0x80 interrupt on (#8), 0x40 master, 0x20 start/restart, 0x10 stop, 0x08 interrupt pending (clear to continue), 0x04 ACK received bytes |
| I2CSPEED | 0x96 | Clock = 16 MHz / ((B ? 10 × (1 + B) : 12) << A), with A = bits 2:0 and B = bits 6:3. 0x1A = 100 kHz |
| I2CUNKNOWN | 0xA2 | Bit 2 must be set or the unit doesn't work. 0x93 is written 0xE0 by stock, not needed |

The header says that polling without interrupts seems unreliable, so the SDK's driver is interrupt-driven.

## Timers

| Name | Address | Notes |
|---|---|---|
| TCON, TMOD | 0x88, 0x89 | Standard 8051. Timer 0 runs at 16 MHz / 12 |
| TL0/TH0, TL1/TH1 | 0x8A/0x8C, 0x8B/0x8D | T0 and T1 as `__sfr16` |

## Internal flash (page 4)

| Name | Address | Notes |
|---|---|---|
| FPGNO | 0xD8 | Page 0x00-0x3F, or 0x80 for the infopage. On page 0 this address is the PWM control |
| FWRSRCL/H | 0xD9 / 0xDA | Write: XRAM source. Read: offset in page |
| FWRDSTL/H | 0xDB / 0xDC | Write: offset in page. Read: XRAM destination |
| FWRLENL/H | 0xDD / 0xDE | Byte count - 1 |
| FWRTHREE | 0xDF | Always written 3 |
| SETTINGS | 0xC7 | 0x08 flash read, 0x18 write, |0x38 erase + write. Bits 1/2 also enable the DMA channels ([dma.md](../dma.md)) |
| TRIGGER | 0xD7 (both) | 0x08 starts the flash operation; 0x02 / 0x04 start DMA channel 0 / 1 |
| TCON2 | 0xCF | 0x08 = flash done (clear with 0x48), 0x02 / 0x04 = DMA done |

## Temperature ADC (page 4, CLKEN 0x80)

TEMPCFG (0xF7), TEMPCAL1-6 (0xE6, 0xE7, 0xFB-0xFE), TEMPRETH / TEMPRETL (0xF8 / 0xF9).

The result is 10 bits, bit-swapped: TEMPRETH holds the high 8 bits and TEMPRETL bits 1:0 the low 2. The header guesses at the purpose of most registers. Measured effects are in [analog.md](../analog.md) and `temperature.c`'s comments ([soc.md](soc.md)).

## Radio SFRs (page 4 unless noted)

| Name | Address | What it really is |
|---|---|---|
| RADIO_TXPTRL/H | 0xC9 / 0xCA | DMA channel 0 source |
| RADIO_INITSEQ1/2 | 0xCB / 0xCC | DMA channel 0 destination (radioInit writes 0xDDFA: SFR 0xFA as the DMA sees it) |
| RADIO_TXLEN | 0xCD | DMA channel 0 length - 1 |
| RADIO_INITSEQ0 | 0xCE | DMA channel 0 mode (2 = feed a FIFO) |
| RADIO_INITSEQ4/5 | 0xD1 / 0xD2 | DMA channel 1 source (0xDDFA) |
| RADIO_RXPTRL/H | 0xD3 / 0xD4 | DMA channel 1 destination |
| RADIO_RXLEN | 0xD5 | DMA channel 1 length - 1 |
| RADIO_INITSEQ3 | 0xD6 | DMA channel 1 mode (1 = drain a FIFO) |
| RADIO_GOTLEN | 0xFA (both) | The radio FIFO data port. The first read after a received frame gives its length ([radio.md](../radio.md)) |
| UNK_C1 | 0xC1 | The event timer's control. The header says page 4; it was found working on page 0 ([timers-pwm.md](../timers-pwm.md)). `sleepForMsec()` clears and sets its bits 0x81 |

The "INITSEQ" names come from before the DMA engine was understood; [dma.md](../dma.md) has the full channel description.

The header's own list of SFRs visible on both pages, swapped between them, or unknown is in its closing comment. The page map measured on chip is in [memory-map.md](../memory-map.md); the header's list predates it.

## Radio MMIO (XDATA 0xDF00-0xDFFF)

| Name | Address | Notes |
|---|---|---|
| RADIO_command | 0xDF48 | Command strobes: 0xC2 receive, 0xC6 flush RX, 0xC7 flush TX, 0xCB load the TX FIFO. radioInit also uses 0xC1 and 0xC8; sleep uses 0xCA and 0xC5 ([radio.md](../radio.md)) |
| RADIO_calibration_70/71, _81, _86, _94-96, _9D, _A1, _C2-C7, _CF, _D0-D5 | | Values written once by `radioInit()`, copied from stock firmware. Comments in `radio.c` note which bits break RX/TX |
| RADIO_unk_83, _A6, _AF, _C1, _C8, _CA, _CD, _CE, _D7, _D8, _E2, _F0 | | Also set by `radioInit()`. _AF = interrupt enables (0x60 needed, plus 0x10); _F0 bit 7 is set before the radio reset; stock writes _A6 = 0xC0 where the SDK writes 0x00 |
| RADIO_FLAGS | 0xDF80 | Bit 0x08 set by radioInit |
| RADIO_currentRSSI | 0xDF84 | Sampled while a frame comes in; signed, offset by 56 |
| RADIO_ownMac_7..0 | 0xDF88-0xDF8F | Own long address, least significant byte at 0xDF88 |
| RADIO_PANID_Hi/Lo | 0xDF90 / 0xDF91 | PAN id |
| RADIO_ownShortAddress_Hi/Lo | 0xDF92 / 0xDF93 | Short address (0xFFFF = none) |
| RADIO_rxFirstByte | 0xDF98 | First byte of the frame being received (its length) |
| RADIO_curRfState | 0xDF9B | Bit 0x80 = transmitting, 0x20 = receiving, 0x01 = channel clear (CCA) |
| RADIO_unk_rxAckSta | 0xDFA5 | After an ACK-time event: 0x04 ACK received, 0x02 not |
| RADIO_IRQ4_pending | 0xDFAD | Event flags for interrupt #4: 0x40 ACK time over, 0x20 frame received, 0x10 preamble / ACK received |
| RADIO_channel | 0xDFC0 | 11..26 (and 27, see [soc.md](soc.md)) |
| RADIO_txPower | 0xDFC9 | 0..7; the mapping to dBm is uncertain ([soc.md](soc.md)) |
| RADIO_perChannelSetting1 / 2 | 0xDFFD / 0xDFCB | Per-channel RX / TX settings from a table |
| RADIO_SleepTimerHi/Mid/Lo | 0xDFD9-0xDFDB | 20-bit sleep countdown (4 bits in Hi) |
| RADIO_SleepTimerSettings | 0xDFF3 | 0x56 = 1/32768 s tick, 0x16 = 1 s tick, |0x80 start |
| RADIO_RadioPowerCtl | 0xDFF4 | Bit 2 = radio power; writing 0x44 enters sleep; clearing bit 2 before sleep enables RF wake |
| RADIO_Wake_Reason | 0xDFFB | 0x02 RF wake, 0x04 GPIO, 0x08 timer (RADIO_WAKE_REASON_*) |

Registers the header doesn't name are listed in [radio.md](../radio.md) and [analog.md](../analog.md): 0xDF00-0xDF47 (unexplained RAM), 0xDFA3 (RNG), 0xDFE6 (battery gauge).
