// ORIG_EPD=1 builds: OEPL's unmodified driver, with the OEPL2 checked API mapped onto it (no checks).
#include <stdbool.h>
#include <stdint.h>
#include "epdsafe.h"
void epdSetup();
void drawWithSleep();
uint8_t __xdata epdFault;
bool epdSetupChecked(void) {
    epdSetup();
    return true;
}
bool drawChecked(void) {
    drawWithSleep();
    return true;
}
