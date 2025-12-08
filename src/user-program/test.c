#include "command-shell.h"

int main(void) {
    syscall_puts("=== TEST PROGRAM ===\n", 21, 0x0B);
    syscall_puts("Counting to 5:\n", 15, 0x0F);
    
    for (int i = 1; i <= 5; i++) {
        char num[2];
        num[0] = '0' + i;
        num[1] = '\0';
        syscall_puts(num, 1, 0x0E);
        syscall_puts("\n", 1, 0x00);
        
        // Small delay
        for (volatile uint32_t j = 0; j < 1000000; j++);
    }
    
    syscall_puts("\nDone! Press any key...\n", 23, 0x0A);
    syscall_getchar();
    
    return 0;
}
