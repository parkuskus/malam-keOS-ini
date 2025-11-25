#include "command-shell.h"
#include "header/driver/cmos.h"
#include <stdint.h>

int main(void) {
    struct CMOSDateTime dt;
    char buf[32];

    // Determine where to print (bottom right)
    const uint32_t row = 24; // last text row (0-based)
    const uint32_t len = 8; // HH:MM:SS
    const uint32_t col = 80 - len;

    // Initial read
    syscall_read_cmos(&dt);
    uint8_t last = dt.seconds;

    user_putln("starting clock loop...");

    while (1) {
        // Wait until seconds change; yield between reads so other processes run
        do {
            syscall_read_cmos(&dt);
            if (dt.seconds == last) syscall_yield();
        } while (dt.seconds == last);
        last = dt.seconds;
        
        // Format HH:MM:SS
        buf[0] = '0' + (dt.hours / 10);
        buf[1] = '0' + (dt.hours % 10);
        buf[2] = ':';
        buf[3] = '0' + (dt.minutes / 10);
        buf[4] = '0' + (dt.minutes % 10);
        buf[5] = ':';
        buf[6] = '0' + (dt.seconds / 10);
        buf[7] = '0' + (dt.seconds % 10);
        buf[8] = '\0';

        // Draw at absolute position
        syscall_draw_text_at(buf, row, col);
    }
    return 0;
}
