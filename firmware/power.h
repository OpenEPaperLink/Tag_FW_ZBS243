#ifndef _POWER_H_
#define _POWER_H_
#include <stdbool.h>
#include <stdint.h>

#define PWR_BASE 0x01
#define PWR_UART 0x02
#define PWR_EPD 0x04
#define PWR_EEPROM 0x08
#define PWR_RADIO 0x10

extern uint8_t __xdata mSelfMac[8];
extern uint8_t __xdata wakeReason;  // RADIO_Wake_Reason after the last sleep
extern bool __xdata rfWakeOn;      // RF wake during sleep (tag setting)
extern bool __xdata eepromOk;

void setupPortsInitial(void);
void powerUp(uint8_t parts);
// Pet the watchdog. On the ZBS243 writing WDTPET (the SDK's wdtPet()) does not restart the count: only writing
// the reload value does (wdtSetResetVal, as OEPL's wdt10s()/wdt30s() calls everywhere). With wdtPet() alone the
// watchdog bit after 30 s of AWAKE time summed since boot (it stops in sleep): every few hours in normal use,
// sooner with longer check-ins (retries, identify), and at the start or end of the second or third firmware
// transfer in a row.
void wdtKick(void);
void powerDown(uint8_t parts);
void doSleep(uint32_t ms);
uint16_t readBatteryMv(void);  // via the SSD1619 (powers the EPD briefly)
extern bool __xdata epdOk;
void epdSleepAtBoot(void);  // panel to deep sleep after power-on
#endif
