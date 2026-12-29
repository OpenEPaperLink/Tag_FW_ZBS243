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
void powerDown(uint8_t parts);
void doSleep(uint32_t ms);
uint16_t readBatteryMv(void);  // via the SSD1619 (powers the EPD briefly)
extern bool __xdata epdOk;
void epdSleepAtBoot(void);  // panel to deep sleep after power-on
#endif
