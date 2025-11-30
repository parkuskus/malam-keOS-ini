#include <stdint.h>
#include "header/filesystem/ext2.h"
#include "header/driver/disk.h"
#include "command-shell.h"

int main(void) {
    char line[512];
    user_putln("Welcome to Malam KeOS Shell");

    while (1) {
        user_puts_color("cibai", 0x02);           // green
        user_puts_color("@", 0x08);              // grey
        user_puts_color("malam-keOS-ini", 0x09); // blue
        user_puts_color(cwd, 0x09);              // blue (path)
        user_puts_color("$ ", 0x0F);             // white
        int len = read_line(line, sizeof(line));
        if (len <= 0) continue;

        run_pipeline(line); // implemented in command-shell.c
    }
    return 0;
}
