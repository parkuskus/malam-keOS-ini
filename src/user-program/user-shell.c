#include <stdint.h>
#include "header/filesystem/ext2.h"
#include "header/driver/disk.h"
#include "command-shell.h"

int main(void) {
    char line[512];
    user_putln("Welcome to Malam KeOS Shell");

    while (1) {
        user_puts("cibai@malam-keOS-ini");
        user_puts(cwd);
        user_puts("$ ");
        int len = read_line(line, sizeof(line));
        if (len <= 0) continue;

        run_pipeline(line); // implemented in command-shell.c
    }
    return 0;
}
