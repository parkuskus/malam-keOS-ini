#include "command-shell.h"

int main(void) {
    syscall_puts("Hello, World!\n", 14, 0x0A);
    syscall_puts("This is a test program.\n", 24, 0x0E);
    syscall_puts("Press any key to exit...\n", 25, 0x07);
    
    syscall_getchar();
    
    return 0;
}
