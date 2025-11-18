#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/memory/paging.h"
#include "header/stdlib/string.h"

#define KERNEL_VIRTUAL_ADDRESS_BASE 0xC0000000

__attribute__((aligned(0x1000))) struct PageDirectory _paging_kernel_page_directory = {
    .table = {
        [0] = {
            .flag.present_bit = 1,
            .flag.write_bit = 1,
            .flag.use_pagesize_4_mb = 1,
            .lower_address = 0,
        },
        [0x300] = {
            .flag.present_bit = 1,
            .flag.write_bit = 1,
            .flag.use_pagesize_4_mb = 1,
            .lower_address = 0,
        },
    }};

/* Initialize page manager state:
 * - frame 0 reserved (used) because identity mapping / BIOS area often used
 * - remaining frames are free
 */
static struct PageManagerState page_manager_state = {
    .page_frame_map = {
        [0] = true,
        [1 ... PAGE_FRAME_MAX_COUNT - 1] = false},
    .free_page_frame_count = (PAGE_FRAME_MAX_COUNT > 0) ? (PAGE_FRAME_MAX_COUNT - 1) : 0,
};

void update_page_directory_entry(
    struct PageDirectory *page_dir,
    void *physical_addr,
    void *virtual_addr,
    struct PageDirectoryEntryFlag flag)
{
    uint32_t page_index = ((uint32_t)virtual_addr >> 22) & 0x3FF;
    page_dir->table[page_index].flag = flag;
    page_dir->table[page_index].lower_address = ((uint32_t)physical_addr >> 22) & 0x3FF;
    flush_single_tlb(virtual_addr);
}

void flush_single_tlb(void *virtual_addr)
{
    asm volatile("invlpg (%0)" : /* <Empty> */ : "b"(virtual_addr) : "memory");
}

/* --- Memory Management --- */

/* Check whether `amount` bytes are available (round up to 4 MiB frames) */
bool paging_allocate_check(uint32_t amount)
{
    if (amount == 0)
        return true;

    /* Compute how many 4 MiB frames required (ceiling) */
    uint32_t frames_needed = (amount + PAGE_FRAME_SIZE - 1) / PAGE_FRAME_SIZE;
    return (page_manager_state.free_page_frame_count >= frames_needed);
}

/* Allocate single user page frame (4 MiB) and map it into `page_dir` at `virtual_addr`.
 * Returns true on success, false on failure.
 */
bool paging_allocate_user_page_frame(struct PageDirectory *page_dir, void *virtual_addr)
{
    if (!page_dir)
        return false;

    uint32_t page_index = ((uint32_t)virtual_addr >> 22) & 0x3FF;

    /* If virtual slot already present, do not overwrite */
    if (page_dir->table[page_index].flag.present_bit)
    {
        return false;
    }

    /* Find first free physical frame (skip frame 0 which is reserved) */
    uint32_t free_index = PAGE_FRAME_MAX_COUNT;
    for (uint32_t i = 1; i < PAGE_FRAME_MAX_COUNT; ++i)
    {
        if (!page_manager_state.page_frame_map[i])
        {
            free_index = i;
            break;
        }
    }

    if (free_index == PAGE_FRAME_MAX_COUNT)
    {
        /* No free frame available */
        return false;
    }

    /* Mark frame used */
    page_manager_state.page_frame_map[free_index] = true;
    if (page_manager_state.free_page_frame_count > 0)
    {
        page_manager_state.free_page_frame_count--;
    }

    /* Prepare flags for user 4 MiB page */
    struct PageDirectoryEntryFlag user_flag = {0};
    user_flag.present_bit = 1;
    user_flag.write_bit = 1;
    user_flag.user_bit = 1;
    user_flag.use_pagesize_4_mb = 1;

    /* Compute physical base of frame */
    void *physical_addr = (void *)((uint32_t)free_index * (uint32_t)PAGE_FRAME_SIZE);

    /* Update page directory */
    update_page_directory_entry(page_dir, physical_addr, virtual_addr, user_flag);

    return true;
}

/* Free user page frame mapped at `virtual_addr` in `page_dir`. */
bool paging_free_user_page_frame(struct PageDirectory *page_dir, void *virtual_addr)
{
    if (!page_dir)
        return false;

    uint32_t page_index = ((uint32_t)virtual_addr >> 22) & 0x3FF;
    volatile struct PageDirectoryEntry *entry = &page_dir->table[page_index];

    if (!entry->flag.present_bit)
    {
        /* Nothing mapped here */
        return false;
    }

    uint32_t frame_index = entry->lower_address & 0x3FF;

    /* Clear PDE */
    entry->flag.present_bit = 0;
    entry->flag.write_bit = 0;
    entry->flag.user_bit = 0;
    entry->flag.write_through = 0;
    entry->flag.cache_disabled = 0;
    entry->flag.accessed = 0;
    entry->flag.dirty = 0;
    entry->flag.use_pagesize_4_mb = 0;
    entry->lower_address = 0;

    /* Flush TLB for this virtual page */
    flush_single_tlb(virtual_addr);

    /* Mark frame free if valid */
    if (frame_index < PAGE_FRAME_MAX_COUNT)
    {
        if (page_manager_state.page_frame_map[frame_index])
        {
            page_manager_state.page_frame_map[frame_index] = false;
            page_manager_state.free_page_frame_count++;
        }
    }

    return true;
}

/* --- Process-related Memory Management --- */

__attribute__((aligned(0x1000))) static struct PageDirectory page_directory_list[PAGING_DIRECTORY_TABLE_MAX_COUNT] = {0};

static struct {
    bool page_directory_used[PAGING_DIRECTORY_TABLE_MAX_COUNT];
} page_directory_manager = {
    .page_directory_used = {false},
};

struct PageDirectory* paging_create_new_page_directory(void) {
    // Iterate page_directory_list[] & get unused page directory
    for (uint32_t i = 0; i < PAGING_DIRECTORY_TABLE_MAX_COUNT; i++) {
        if (!page_directory_manager.page_directory_used[i]) {
            // Mark selected page directory as used
            page_directory_manager.page_directory_used[i] = true;
            
            // Clear the page directory
            memset(&page_directory_list[i], 0, sizeof(struct PageDirectory));
            
            // Create new page directory entry for kernel higher half
            struct PageDirectoryEntryFlag kernel_flag = {0};
            kernel_flag.present_bit = 1;
            kernel_flag.write_bit = 1;
            kernel_flag.use_pagesize_4_mb = 1;
            
            page_directory_list[i].table[0x300].flag = kernel_flag;
            page_directory_list[i].table[0x300].lower_address = 0;
            
            // Return the page directory address
            return &page_directory_list[i];
        }
    }
    
    return NULL;
}

bool paging_free_page_directory(struct PageDirectory *page_dir) {
    // Iterate page_directory_list[] & check &page_directory_list[] == page_dir
    for (uint32_t i = 0; i < PAGING_DIRECTORY_TABLE_MAX_COUNT; i++) {
        if (&page_directory_list[i] == page_dir) {
            // Mark the page directory as unused
            page_directory_manager.page_directory_used[i] = false;
            
            // Clear all page directory entries
            memset(&page_directory_list[i], 0, sizeof(struct PageDirectory));
            
            return true;
        }
    }
    
    return false;
}

struct PageDirectory* paging_get_current_page_directory_addr(void) {
    uint32_t current_page_directory_phys_addr;
    __asm__ volatile("mov %%cr3, %0" : "=r"(current_page_directory_phys_addr): /* <Empty> */);
    uint32_t virtual_addr_page_dir = current_page_directory_phys_addr + KERNEL_VIRTUAL_ADDRESS_BASE;
    return (struct PageDirectory*) virtual_addr_page_dir;
}

void paging_use_page_directory(struct PageDirectory *page_dir_virtual_addr) {
    uint32_t physical_addr_page_dir = (uint32_t) page_dir_virtual_addr;
    // Additional layer of check & mistake safety net
    if ((uint32_t) page_dir_virtual_addr > KERNEL_VIRTUAL_ADDRESS_BASE)
        physical_addr_page_dir -= KERNEL_VIRTUAL_ADDRESS_BASE;
    __asm__  volatile("mov %0, %%cr3" : /* <Empty> */ : "r"(physical_addr_page_dir): "memory");
}
