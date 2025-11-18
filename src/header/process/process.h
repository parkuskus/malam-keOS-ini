#ifndef _PROCESS_H
#define _PROCESS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include "header/interrupt.h"
#include "header/memory/paging.h"
#include "header/filesystem/ext2.h"

#define PROCESS_NAME_LENGTH_MAX          32
#define PROCESS_PAGE_FRAME_COUNT_MAX     8
#define PROCESS_COUNT_MAX                16

#define KERNEL_RESERVED_PAGE_FRAME_COUNT 4
#define KERNEL_VIRTUAL_ADDRESS_BASE      0xC0000000

#define CPU_EFLAGS_BASE_FLAG               0x2
#define CPU_EFLAGS_FLAG_CARRY              0x1
#define CPU_EFLAGS_FLAG_PARITY             0x4
#define CPU_EFLAGS_FLAG_AUX_CARRY          0x10
#define CPU_EFLAGS_FLAG_ZERO               0x40
#define CPU_EFLAGS_FLAG_SIGN               0x80
#define CPU_EFLAGS_FLAG_TRAP               0x100
#define CPU_EFLAGS_FLAG_INTERRUPT_ENABLE   0x200
#define CPU_EFLAGS_FLAG_DIRECTION          0x400
#define CPU_EFLAGS_FLAG_OVERFLOW           0x800
#define CPU_EFLAGS_FLAG_IO_PRIVILEGE       0x3000
#define CPU_EFLAGS_FLAG_NESTED_TASK        0x4000
#define CPU_EFLAGS_FLAG_MODE               0x8000
#define CPU_EFLAGS_FLAG_RESUME             0x10000
#define CPU_EFLAGS_FLAG_VIRTUAL_8086       0x20000
#define CPU_EFLAGS_FLAG_ALIGNMENT_CHECK    0x40000
#define CPU_EFLAGS_FLAG_VINTERRUPT_FLAG    0x80000
#define CPU_EFLAGS_FLAG_VINTERRUPT_PENDING 0x100000
#define CPU_EFLAGS_FLAG_CPUID_INSTRUCTION  0x200000
#define CPU_EFLAGS_FLAG_AES_SCHEDULE_LOAD  0x40000000
#define CPU_EFLAGS_FLAG_ALTER_INSTRUCTION  0x80000000

// Return code constant for process_create_user_process()
// Positive values = PID (success), Negative values = error codes
#define PROCESS_CREATE_FAIL_MAX_PROCESS_EXCEEDED -1
#define PROCESS_CREATE_FAIL_INVALID_ENTRYPOINT   -2
#define PROCESS_CREATE_FAIL_NOT_ENOUGH_MEMORY    -3
#define PROCESS_CREATE_FAIL_FS_READ_FAILURE      -4

/**
 * Process State - used by scheduler to determine process status
 * Each process will be in exactly one state at any given time
 */
typedef enum ProcessState {
    PROCESS_STATE_INACTIVE,  // Process slot is not being used
    PROCESS_STATE_READY,     // Process is ready to run, waiting for CPU
    PROCESS_STATE_RUNNING,   // Process is currently executing
    PROCESS_STATE_BLOCKED,   // Process is waiting for I/O or other event
} ProcessState;

/**
 * Process Context - stores CPU register state for context switching
 * Contains information needed for task to be able to get interrupted and resumed later
 */
struct Context {
    uint32_t cpu_register[8]; // GPR: EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI
    uint32_t eip;              // CPU instruction counter to resume execution
    uint32_t eflags;           // Flag register to load before resuming execution
    struct PageDirectory *page_directory_virtual_addr; // CPU register CR3, containing pointer to active page directory
    
    // Segment registers - used for user mode execution
    uint16_t cs;  // Code segment
    uint16_t ds;  // Data segment
    uint16_t es;  // Extra segment
    uint16_t fs;  // General purpose segment
    uint16_t gs;  // General purpose segment
    uint16_t ss;  // Stack segment
};

/**
 * Process Metadata - Contains various information about the process
 */
struct ProcessMetadata {
    uint32_t pid;                                // Process ID
    char process_name[PROCESS_NAME_LENGTH_MAX];  // Process name
};

/**
 * Process Memory Info - Virtual memory used by the process
 * Used to track memory allocation for easy deallocation
 */
struct ProcessMemory {
    struct PageDirectory *page_directory_virtual_addr;     // Page directory for this process
    void *virtual_addr_used[PROCESS_PAGE_FRAME_COUNT_MAX]; // List of virtual addresses allocated
    uint32_t page_frame_used_count;                        // Number of page frames used
};

/**
 * Process Control Block (PCB)
 * Structure data containing information about a process
 * One PCB represents one process
 * 
 * @param state    Process state for scheduler
 * @param context  Process context used for context saving & switching
 * @param metadata Process metadata, contain various information about process
 * @param memory   Memory used for the process
 */
struct ProcessControlBlock {
    ProcessState state;
    struct Context context;
    struct ProcessMetadata metadata;
    struct ProcessMemory memory;
};

/**
 * Process Manager State - keeps track of all processes
 */
struct ProcessManagerState {
    struct ProcessControlBlock *active_process_list[PROCESS_COUNT_MAX];
    uint32_t active_process_count;
};

/**
 * Get currently running process PCB pointer
 * 
 * @return Will return NULL if there's no running process
 */
struct ProcessControlBlock* process_get_current_running_pcb_pointer(void);

/**
 * Create new user process and setup the virtual address space.
 * All available return code is defined with macro "PROCESS_CREATE_*"
 * 
 * @note          This procedure assumes no reentrancy in ISR
 * @param request Appropriate read request for the executable
 * @return        Process creation return code
 */
int32_t process_create_user_process(struct EXT2DriverRequest request);

/**
 * Destroy process then release page directory and process control block
 * 
 * @param pid Process ID to delete
 * @return    True if process destruction success
 */
bool process_destroy(uint32_t pid);

#endif
