#include "header/process/process.h"
#include "header/memory/paging.h"
#include "header/stdlib/string.h"
#include "header/cpu/gdt.h"

// Static process list
struct ProcessControlBlock _process_list[PROCESS_COUNT_MAX] = {0};

// Process manager state
static struct ProcessManagerState process_manager_state = {
    .active_process_list = {NULL},
    .active_process_count = 0,
};

// PID counter for generating unique PIDs
static uint32_t process_id_counter = 0;

/**
 * Helper function: ceil division
 */
static uint32_t ceil_div(uint32_t a, uint32_t b) {
    return (a + b - 1) / b;
}

/**
 * Helper function: Generate new PID
 */
static uint32_t process_generate_new_pid(void) {
    return process_id_counter++;
}

/**
 * Helper function: Get inactive process index in _process_list
 * @return Index of inactive process, or -1 if all processes are active
 */
static int32_t process_list_get_inactive_index(void) {
    for (int32_t i = 0; i < PROCESS_COUNT_MAX; i++) {
        if (_process_list[i].state == PROCESS_STATE_INACTIVE) {
            return i;
        }
    }
    return -1;
}

/**
 * Get currently running process PCB pointer
 */
struct ProcessControlBlock* process_get_current_running_pcb_pointer(void) {
    for (uint32_t i = 0; i < PROCESS_COUNT_MAX; i++) {
        if (_process_list[i].state == PROCESS_STATE_RUNNING) {
            return &_process_list[i];
        }
    }
    return NULL;
}

/**
 * Create new user process and setup the virtual address space
 * @return PID (>= 0) on success, negative error code on failure
 */
int32_t process_create_user_process(struct EXT2DriverRequest request) {
    int32_t retcode = -1;  // Default to error
    
    // Check if we've reached max process count
    if (process_manager_state.active_process_count >= PROCESS_COUNT_MAX) {
        retcode = PROCESS_CREATE_FAIL_MAX_PROCESS_EXCEEDED;
        goto exit_cleanup;
    }

    // Ensure entrypoint is not located at kernel's section at higher half
    if ((uint32_t) request.buf >= KERNEL_VIRTUAL_ADDRESS_BASE) {
        retcode = PROCESS_CREATE_FAIL_INVALID_ENTRYPOINT;
        goto exit_cleanup;
    }

    // Check whether memory is enough for the executable and additional frame for user stack
    uint32_t page_frame_count_needed = ceil_div(request.buffer_size + PAGE_FRAME_SIZE, PAGE_FRAME_SIZE);
    if (!paging_allocate_check(page_frame_count_needed) || page_frame_count_needed > PROCESS_PAGE_FRAME_COUNT_MAX) {
        retcode = PROCESS_CREATE_FAIL_NOT_ENOUGH_MEMORY;
        goto exit_cleanup;
    }

    // Get inactive process index
    int32_t p_index = process_list_get_inactive_index();
    if (p_index == -1) {
        retcode = PROCESS_CREATE_FAIL_MAX_PROCESS_EXCEEDED;
        goto exit_cleanup;
    }

    // Get PCB pointer
    struct ProcessControlBlock *new_pcb = &(_process_list[p_index]);

    // Initialize process metadata
    new_pcb->metadata.pid = process_generate_new_pid();
    memcpy(new_pcb->metadata.process_name, request.name, 
           request.name_len < PROCESS_NAME_LENGTH_MAX ? request.name_len : PROCESS_NAME_LENGTH_MAX - 1);
    new_pcb->metadata.process_name[PROCESS_NAME_LENGTH_MAX - 1] = '\0';

    // Create new page directory for the process
    struct PageDirectory *page_dir = paging_create_new_page_directory();
    if (page_dir == NULL) {
        retcode = PROCESS_CREATE_FAIL_NOT_ENOUGH_MEMORY;
        goto exit_cleanup;
    }
    new_pcb->memory.page_directory_virtual_addr = page_dir;

    // Allocate virtual address space for the process
    // Virtual memory layout (from low to high address):
    // 0x00000000 - Code section (program instructions)
    // 0x???????? - Heap (grows upward)
    // 0x???????? - Unmapped memory
    // 0x???????? - Stack (grows downward from top of last page frame)
    // 
    // Stack is positioned at the end of the last allocated page frame
    // and grows downward toward lower addresses
    for (uint32_t i = 0; i < page_frame_count_needed; i++) {
        void *virtual_addr = (void *) (i * PAGE_FRAME_SIZE);
        if (!paging_allocate_user_page_frame(page_dir, virtual_addr)) {
            // Failed to allocate, cleanup
            for (uint32_t j = 0; j < i; j++) {
                paging_free_user_page_frame(page_dir, new_pcb->memory.virtual_addr_used[j]);
            }
            paging_free_page_directory(page_dir);
            retcode = PROCESS_CREATE_FAIL_NOT_ENOUGH_MEMORY;
            goto exit_cleanup;
        }
        // Track allocated virtual address in PCB for deallocation
        new_pcb->memory.virtual_addr_used[i] = virtual_addr;
    }
    
    // Set page frame count
    new_pcb->memory.page_frame_used_count = page_frame_count_needed;

    // === [4.1.3.3] Context Initialization ===
    // Initialize all general purpose registers to 0
    for (int i = 0; i < 8; i++) {
        new_pcb->context.cpu_register[i] = 0;
    }
    
    // Set instruction pointer to entrypoint
    new_pcb->context.eip = (uint32_t) request.buf;
    
    // Set EFLAGS with base flag and interrupt enabled
    new_pcb->context.eflags = CPU_EFLAGS_BASE_FLAG | CPU_EFLAGS_FLAG_INTERRUPT_ENABLE;
    
    // Set page directory for this process
    new_pcb->context.page_directory_virtual_addr = page_dir;
    
    // Set up user stack at the last allocated page frame
    // ESP and EBP point to top of stack (grows downward)
    new_pcb->context.cpu_register[4] = (uint32_t) new_pcb->memory.virtual_addr_used[page_frame_count_needed - 1] + PAGE_FRAME_SIZE - 4; // ESP
    new_pcb->context.cpu_register[5] = new_pcb->context.cpu_register[4]; // EBP = ESP
    
    // Set segment registers to user mode segments with privilege level 3 (RPL = 3)
    new_pcb->context.cs = GDT_USER_CODE_SEGMENT_SELECTOR | 0x3;  // User code segment, RPL = 3
    new_pcb->context.ds = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;  // User data segment, RPL = 3
    new_pcb->context.es = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;  // Extra segment
    new_pcb->context.fs = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;  // General purpose
    new_pcb->context.gs = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;  // General purpose
    new_pcb->context.ss = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;  // Stack segment, RPL = 3

    extern void fb_put_hex(uint8_t*, uint8_t*, uint32_t, uint8_t);
    // Switch to new process page directory to load executable
    paging_use_page_directory(page_dir);

    // Read executable from filesystem
    int32_t read_status = read(&request);

    // Switch back to kernel page directory
    paging_use_page_directory(&_paging_kernel_page_directory);

    if (read_status != 0) {
        // Failed to read, cleanup allocated resources
        for (uint32_t i = 0; i < page_frame_count_needed; i++) {
            paging_free_user_page_frame(page_dir, new_pcb->memory.virtual_addr_used[i]);
        }
        paging_free_page_directory(page_dir);
        
        // Clear PCB to reset it to clean state
        memset(new_pcb, 0, sizeof(struct ProcessControlBlock));
        new_pcb->state = PROCESS_STATE_INACTIVE;
        
        retcode = PROCESS_CREATE_FAIL_FS_READ_FAILURE;
        goto exit_cleanup;
    }

    // Set process state to READY
    new_pcb->state = PROCESS_STATE_READY;

    // Add to active process list
    process_manager_state.active_process_list[process_manager_state.active_process_count] = new_pcb;
    process_manager_state.active_process_count++;
    
    // Success: return PID
    retcode = new_pcb->metadata.pid;

exit_cleanup:
    // Interrupts will be restored by IRET when returning from syscall
    return retcode;
}

/**
 * Destroy process and release all resources
 */
bool process_destroy(uint32_t pid) {
    // Find process with matching PID
    struct ProcessControlBlock *pcb = NULL;
    
    for (int32_t i = 0; i < PROCESS_COUNT_MAX; i++) {
        if (_process_list[i].state != PROCESS_STATE_INACTIVE && 
            _process_list[i].metadata.pid == pid) {
            pcb = &_process_list[i];
            break;
        }
    }

    if (pcb == NULL) {
        return false; // Process not found
    }

    // Free all allocated page frames using page_frame_used_count
    for (uint32_t i = 0; i < pcb->memory.page_frame_used_count; i++) {
        if (pcb->memory.virtual_addr_used[i] != NULL) {
            paging_free_user_page_frame(pcb->memory.page_directory_virtual_addr, 
                                       pcb->memory.virtual_addr_used[i]);
            pcb->memory.virtual_addr_used[i] = NULL;
        }
    }

    // Free page directory
    paging_free_page_directory(pcb->memory.page_directory_virtual_addr);

    // Remove from active process list
    for (uint32_t i = 0; i < process_manager_state.active_process_count; i++) {
        if (process_manager_state.active_process_list[i] == pcb) {
            // Shift remaining processes
            for (uint32_t j = i; j < process_manager_state.active_process_count - 1; j++) {
                process_manager_state.active_process_list[j] = process_manager_state.active_process_list[j + 1];
            }
            process_manager_state.active_process_list[process_manager_state.active_process_count - 1] = NULL;
            process_manager_state.active_process_count--;
            break;
        }
    }

    // Clear PCB and mark as inactive
    memset(pcb, 0, sizeof(struct ProcessControlBlock));
    pcb->state = PROCESS_STATE_INACTIVE;

    return true;
}
