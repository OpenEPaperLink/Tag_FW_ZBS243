# Firmware pitfalls

Things that hang, wedge or silently corrupt a ZBS243 tag. Each one cost real debugging time.

## Never write blindly

- **0xDFF3 / 0xDFF4** (sleep timer settings, radio power): writing them can put the chip to sleep, which looks exactly like a hang. Change them only for their known purposes: OEPL's sleep sequence, `RADIO_RadioPowerCtl |= 0x04` to power the radio, and `&= 0xFB` for RF wake.
- **TRIGGER 0x08** starts a flash operation with whatever the flash DMA registers hold.
- **TX DMA (TRIGGER 0x02) with the radio up** and arbitrary register contents has reset the tag.

## Nothing that must survive a sleep in 0xE000-0xE2FF

The chip copies its registers 0xDD00-0xDFFF into 0xE000-0xE2FF in every sleep ([memory-map.md](memory-map.md)). Link XRAM from 0xE300 (`--xram-loc 0xe300`), as OEPL does, so variables never land there.

The region is still usable while awake: put buffers there whose contents are dead by the next sleep. Count the EPD drivers' busy-wait sleeps during a refresh as sleeps. A variable that has to keep its value from one wake to the next works there only until the first sleep.

## The UART is off after waking: bound your TX waits

After a sleep the UART clock stays off until the firmware powers it up again. OEPL's `uartTx()` waits for the TX-empty flag without a limit, and with the UART clock off that flag never comes. One debug print in the wake path therefore hangs the tag until the watchdog resets it.

This is what made RF wake look as if it rebooted the tag: the wake worked, the log line after it hung, and the watchdog fired about 30 s later.

Fix both sides:

- power the UART up before printing;
- give `uartTx()` a bounded wait (a few thousand polls) so a stray print can't hang the tag.

## The debugger ignores CFGPAGE for SFR reads

Reading SFRs through the programming interface shows the same value whatever CFGPAGE says. Conclusions about which SFRs are paged must come from code running on the chip ([memory-map.md](memory-map.md)).

## XRAM-destination DMA completes through vector 1

The completion arrives on vector 1 even with interrupts off, and `reti` into the interrupted code crashes ([dma.md](dma.md)).

## Low voltage can wedge the chip

There is no clean brown-out reset. A tag on a sagging or slowly ramped supply can sit wedged until it is power-cycled. A programmer that switches tag power without a clean ramp can cause the same thing.

## Supply tests with a programmer attached are suspect

A programmer's 3.3 V I/O lines can back-feed the tag. That made the battery comparator look dead at 1.95-2.45 V, when it actually works ([analog.md](analog.md)). For anything voltage-related, disconnect everything but the supply.

## The UART through a programmer drops bytes

About 1 byte in 5000 from the host to the tag is dropped or garbled. Use a checksummed protocol for anything that matters, such as a debug monitor. **[open]** The tag probably runs from its RC oscillator there.

## The stock firmware runs at a quarter CPU speed

The stock firmware runs CLKSPEED 0x21 (CPU / 4) to save power; OEPL runs at full speed (0x01). **[inferred]** Timing loops copied from stock code run four times faster under OEPL.
