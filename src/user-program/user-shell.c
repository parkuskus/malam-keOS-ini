#include <stdint.h>
#include "header/filesystem/ext2.h"
#include "header/driver/disk.h"
#include "command-shell.h"

int main(void) {
    char line[512];
    user_putln("Welcome to Malam KeOS Shell");

    while (1) {
        user_puts_color("chaOS", 0xF);           // white
        user_puts_color("@", 0xF);              // white
        user_puts_color("malam-keOS-ini", 0xF); // white
        user_puts_color(cwd, 0xF);              // white (path)
        user_puts_color("$ ", 0xF);             // white
        int len = read_line(line, sizeof(line));
        if (len <= 0) continue;

        run_pipeline(line); // implemented in command-shell.c
    }
    return 0;
}
