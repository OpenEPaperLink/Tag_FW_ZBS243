// symbols the OEPL drivers expect from the OEPL application
#include <stdint.h>
void I2C_IRQ(void) __interrupt(8) {}
// no malloc heap: nothing allocates. Transient buffers share the awake-only RAM instead (mem.h)
