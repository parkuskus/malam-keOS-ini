// command-shell.c
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "header/filesystem/ext2.h"
#include "command-shell.h"
#include "header/process/process.h"

#define BLOCK_COUNT 16

// Shared buffer to reduce stack usage
static uint8_t shared_buffer[2048];

// Pipeline output buffer
static char pipeline_output_buffer[8192];
static uint32_t pipeline_output_len = 0;
static bool pipeline_capture_mode = false;

// Pipeline input buffer  
static const char *pipeline_input_buffer = NULL;
static uint32_t pipeline_input_pos = 0;

// Command history (stores last 20 commands)
#define HISTORY_SIZE 20
#define MAX_CMD_LEN 512
static char command_history[HISTORY_SIZE][MAX_CMD_LEN];
static int history_count = 0;  // Total commands added (can exceed HISTORY_SIZE)
static int history_index = 0;  // Current position when navigating

void add_to_history(const char *cmd) {
    if (cmd[0] == '\0') return;  // Don't add empty commands
    
    // Calculate actual slot (circular buffer)
    int slot = history_count % HISTORY_SIZE;
    
    // Copy command to history
    int i = 0;
    while (cmd[i] && i < MAX_CMD_LEN - 1) {
        command_history[slot][i] = cmd[i];
        i++;
    }
    command_history[slot][i] = '\0';
    
    history_count++;
    history_index = history_count;  // Reset to newest
}

const char* get_history_at(int index) {
    if (history_count == 0) return NULL;
    if (index < 0 || index >= history_count) return NULL;
    
    int slot = index % HISTORY_SIZE;
    return command_history[slot];
}

void syscall(uint32_t eax, uint32_t ebx, uint32_t ecx, uint32_t edx) {
    __asm__ volatile("mov %0, %%ebx" : : "r"(ebx));
    __asm__ volatile("mov %0, %%ecx" : : "r"(ecx));
    __asm__ volatile("mov %0, %%edx" : : "r"(edx));
    __asm__ volatile("mov %0, %%eax" : : "r"(eax));
    __asm__ volatile("int $0x30");
}
void syscall_read_cmos(void *buf) {
    syscall(9, (uint32_t)buf, 0, 0);
}

void syscall_draw_text_at(const char *text, uint32_t row, uint32_t col) {
    syscall(14, (uint32_t)text, row, col);
}

void syscall_yield(void) {
    syscall(15, 0, 0, 0);
}

char cwd[MAX_PATH_LEN] = "/";

int8_t syscall_read(struct EXT2DriverRequest *req) {
    int8_t ret;
    syscall(0, (uint32_t)req, (uint32_t)&ret, 0);
    return ret;
}

int8_t syscall_readdir(struct EXT2DriverRequest *req) {
    int8_t ret;
    syscall(1, (uint32_t)req, (uint32_t)&ret, 0);
    return ret;
}

int8_t syscall_writefile(struct EXT2DriverRequest *req) {
    int8_t ret;
    syscall(2, (uint32_t)req, (uint32_t)&ret, 0);
    return ret;
}

int8_t syscall_delete(struct EXT2DriverRequest *req) {
    int8_t ret;
    syscall(3, (uint32_t)req, (uint32_t)&ret, 0);
    return ret;
}

/* Exit syscall wrapper */
void syscall_exit(int exit_code) {
    syscall(10, (uint32_t)exit_code, 0, 0);
}

int32_t syscall_create_process(struct EXT2DriverRequest *req) {
    int32_t ret = -1;
    syscall(11, (uint32_t)req, (uint32_t)&ret, 0);
    return ret;
}

int8_t syscall_kill(uint32_t pid) {
    int8_t ret = -1;
    syscall(12, pid, (uint32_t)&ret, 0);
    return ret;
}

void syscall_get_processes(void *buf, uint32_t buf_size, uint32_t *out_count) {
    syscall(13, (uint32_t)buf, buf_size, (uint32_t)out_count);
}

/* Environment variable syscalls */
bool syscall_env_add_to_path(const char *dir) {
    bool ret = false;
    syscall(20, (uint32_t)dir, (uint32_t)&ret, 0);
    return ret;
}

bool syscall_env_remove_from_path(const char *dir) {
    bool ret = false;
    syscall(21, (uint32_t)dir, (uint32_t)&ret, 0);
    return ret;
}

bool syscall_env_find_in_path(const char *name, char *full_path_out) {
    bool ret = false;
    syscall(22, (uint32_t)name, (uint32_t)full_path_out, (uint32_t)&ret);
    return ret;
}

void syscall_env_get_path_string(char *buffer, uint32_t max_len) {
    syscall(23, (uint32_t)buffer, max_len, 0);
}

uint32_t syscall_resolve_path_to_inode(const char *path) {
    uint32_t inode = 0;
    syscall(24, (uint32_t)path, (uint32_t)&inode, 0);
    return inode;
}

void syscall_putchar(char c, uint32_t color) {
    if (pipeline_capture_mode) {
        // Capture to buffer instead of screen
        if (pipeline_output_len < sizeof(pipeline_output_buffer) - 1) {
            pipeline_output_buffer[pipeline_output_len++] = c;
        }
    } else {
        syscall(5, (uint32_t)(unsigned char)c, color, 0);
    }
}

void syscall_puts(const char *s, uint32_t len, uint32_t color) {
    if (pipeline_capture_mode) {
        // Capture to buffer instead of screen
        for (uint32_t i = 0; i < len && pipeline_output_len < sizeof(pipeline_output_buffer) - 1; i++) {
            pipeline_output_buffer[pipeline_output_len++] = s[i];
        }
    } else {
        syscall(6, (uint32_t)s, len, color);
    }
}

void syscall_puts_slow(const char *s, uint32_t len, uint32_t color) {
    if (pipeline_capture_mode) {
        // Capture to buffer instead of screen
        for (uint32_t i = 0; i < len && pipeline_output_len < sizeof(pipeline_output_buffer) - 1; i++) {
            pipeline_output_buffer[pipeline_output_len++] = s[i];
        }
    } else {
        syscall(6, (uint32_t)s, len, color);
        // Add delay for scrolling effect
        volatile int delay = 0;
        for (volatile int j = 0; j < 10000000; j++) {
            delay++;
        }
    }
}

void syscall_puts_bg(const char *s, uint32_t len, uint32_t fg_color, uint32_t bg_color) {
    // Pack fg and bg colors into edx: low byte = fg, high byte = bg
    uint32_t color_packed = (fg_color & 0xFF) | ((bg_color & 0xFF) << 8);
    syscall(19, (uint32_t)s, len, color_packed);
}

void syscall_clear_screen(void) {
    syscall(8, 0, 0, 0);
}

void syscall_speaker_play(uint32_t frequency) {
    syscall(16, frequency, 0, 0);
}

void syscall_speaker_stop(void) {
    syscall(17, 0, 0, 0);
}

void syscall_speaker_beep(uint32_t frequency, uint32_t duration_ms) {
    syscall(18, frequency, duration_ms, 0);
}

char syscall_getchar(void) {
    static char kb_buffer[256];
    static int kb_index = 0;
    static int kb_len = 0;
    
    if (kb_index >= kb_len) {
        // Clear and read buffer
        for (int i = 0; i < 256; i++) kb_buffer[i] = '\0';
        syscall(4, (uint32_t)kb_buffer, 0, 0);
        kb_index = 0;
        kb_len = 0;
        while (kb_len < 256 && kb_buffer[kb_len] != '\0') kb_len++;
        
        if (kb_len == 0) {
            return '\0'; // No input available
        }
    }
    
    return kb_buffer[kb_index++];
}

char syscall_getchar_nonblock(void) {
    static char kb_buffer[256];
    
    // Clear and read buffer
    for (int i = 0; i < 256; i++) kb_buffer[i] = '\0';
    syscall(4, (uint32_t)kb_buffer, 0, 0);
    
    // Return first character or '\0' if no input
    return kb_buffer[0];
}

void syscall_draw_char_at(char c, uint32_t row, uint32_t col, uint32_t color) {
    // Syscall 16: Draw single character at position
    syscall(16, (uint32_t)(unsigned char)c, (row << 16) | col, color);
}

void user_puts(const char *s) {
    syscall_puts(s, strlen_local(s), 0xF);
}

void user_puts_color(const char *s, uint8_t color) {
    syscall_puts(s, strlen_local(s), color);
}

void println_color(const char *s, uint8_t color) {
    syscall_puts(s, strlen_local(s), color);
    syscall_puts("\n", 1, color);
}

void user_putln(const char *s) {
    user_puts(s);
    syscall_puts("\n", 1, 0xF);
}

int read_line(char *buf, int maxlen) {
    int i = 0;
    int temp_history_index = history_count;  // Start at newest (after all history)
    
    while (i < maxlen - 1) {
        char c = syscall_getchar();
        
        // No input available - yield to other processes
        if (c == '\0') {
            syscall_yield();  // Give CPU to game
            volatile uint32_t dummy = 0;
            for (volatile uint32_t j = 0; j < 500000; j++) {  // Longer delay
                dummy += j;
            }
            syscall_yield();  // Yield again
            continue;
        }
        
        if (c == '\r') continue;
        if (c == '\n') break;
        
        // Handle Tab - autocomplete
        if (c == '\t') {
            buf[i] = '\0';  // Null terminate for processing
            
            // Find last word (command or filename)
            int word_start = i;
            while (word_start > 0 && buf[word_start - 1] != ' ') {
                word_start--;
            }
            
            char partial[256];
            int partial_len = 0;
            for (int j = word_start; j < i; j++) {
                partial[partial_len++] = buf[j];
            }
            partial[partial_len] = '\0';
            
            // If this is the first word, try to autocomplete command
            if (word_start == 0) {
                const char *commands[] = {"ls", "cd", "cat", "mkdir", "rm", "touch", "cp", "mv", "exec", "ps", "kill", "clear", "find", "grep", "echo", "pwd", "exit", "quit", "clock", "meow", "dog", "bear", "bunny", "fish", "heart", "penguin", "buddha", "slowcat", NULL};
                const char *match = NULL;
                int match_count = 0;
                
                for (int j = 0; commands[j]; j++) {
                    // Check if command starts with partial
                    int matches = 1;
                    for (int k = 0; k < partial_len; k++) {
                        if (commands[j][k] == '\0' || commands[j][k] != partial[k]) {
                            matches = 0;
                            break;
                        }
                    }
                    if (matches) {
                        match = commands[j];
                        match_count++;
                        if (match_count > 1) break;  // Multiple matches
                    }
                }
                
                // Auto-complete if exactly one match
                if (match_count == 1) {
                    // Complete the command
                    int match_len = 0;
                    while (match[match_len]) match_len++;
                    
                    for (int j = partial_len; j < match_len && i < maxlen - 1; j++) {
                        buf[i] = match[j];
                        syscall_putchar(match[j], 0xF);
                        i++;
                    }
                } else if (match_count > 1) {
                    // Multiple matches - show all possibilities
                    syscall_putchar('\n', 0xF);
                    for (int j = 0; commands[j]; j++) {
                        int matches = 1;
                        for (int k = 0; k < partial_len; k++) {
                            if (commands[j][k] == '\0' || commands[j][k] != partial[k]) {
                                matches = 0;
                                break;
                            }
                        }
                        if (matches) {
                            syscall_puts(commands[j], strlen_local(commands[j]), 0x0B);
                            syscall_puts("  ", 2, 0xF);
                        }
                    }
                    syscall_putchar('\n', 0xF);
                    // Re-print prompt and partial input
                    syscall_puts(cwd, strlen_local(cwd), 0x0A);
                    syscall_puts(" $ ", 3, 0x0F);
                    for (int j = 0; j < i; j++) {
                        syscall_putchar(buf[j], 0xF);
                    }
                }
            } else {
                // Try to autocomplete file/directory name in current directory
                // Need to use a different buffer since shared_buffer will hold the results
                static uint8_t autocomplete_result_buf[2048];
                static char autocomplete_path[256];
                
                int len = strlen_local(cwd);
                for (int j = 0; j < len && j < 255; j++)
                    autocomplete_path[j] = cwd[j];
                autocomplete_path[len] = '\0';
                
                struct EXT2DriverRequest req = {
                    .buf = autocomplete_result_buf,
                    .name = autocomplete_path,
                    .name_len = len,
                    .buffer_size = sizeof(autocomplete_result_buf)
                };
                
                int8_t ret = syscall_readdir(&req);
                
                if (ret == 0) {
                    struct Ext2DirEntry *entries = (struct Ext2DirEntry *)autocomplete_result_buf;
                    const char *match = NULL;
                    int match_count = 0;
                    int match_idx = -1;
                    
                    // First pass: count matches
                    for (int j = 0; j < 31; j++) {
                        if (entries[j].inode == 0) continue;
                        if (entries[j].name_len == 0) continue;
                        
                        // Skip . and ..
                        if (entries[j].name[0] == '.' && 
                            (entries[j].name_len == 1 || 
                             (entries[j].name_len == 2 && entries[j].name[1] == '.')))
                            continue;
                        
                        // Check if name starts with partial
                        int matches = 1;
                        for (int k = 0; k < partial_len && k < (int)entries[j].name_len; k++) {
                            if (entries[j].name[k] != partial[k]) {
                                matches = 0;
                                break;
                            }
                        }
                        
                        if (matches) {
                            match = entries[j].name;
                            match_idx = j;
                            match_count++;
                        }
                    }
                    
                    // Auto-complete if exactly one match
                    if (match_count == 1 && match != NULL && match_idx >= 0) {
                        int match_len = entries[match_idx].name_len;
                        if (match_len > FS_MAX_FILENAME) match_len = FS_MAX_FILENAME;
                        
                        for (int j = partial_len; j < match_len && i < maxlen - 1; j++) {
                            buf[i] = match[j];
                            syscall_putchar(match[j], 0xF);
                            i++;
                        }
                    } else if (match_count > 1) {
                        // Multiple matches - show all possibilities
                        syscall_putchar('\n', 0xF);
                        for (int j = 0; j < 31; j++) {
                            if (entries[j].inode == 0) continue;
                            if (entries[j].name_len == 0) continue;
                            
                            // Skip . and ..
                            if (entries[j].name[0] == '.' && 
                                (entries[j].name_len == 1 || 
                                 (entries[j].name_len == 2 && entries[j].name[1] == '.')))
                                continue;
                            
                            // Check if name starts with partial
                            int matches = 1;
                            for (int k = 0; k < partial_len && k < (int)entries[j].name_len; k++) {
                                if (entries[j].name[k] != partial[k]) {
                                    matches = 0;
                                    break;
                                }
                            }
                            
                            if (matches) {
                                // Color: directories in blue, files in white
                                uint8_t color = (entries[j].file_type == 2) ? 0x09 : 0x0F;
                                syscall_puts(entries[j].name, entries[j].name_len, color);
                                syscall_puts("  ", 2, 0xF);
                            }
                        }
                        syscall_putchar('\n', 0xF);
                        // Re-print prompt and partial input
                        syscall_puts(cwd, strlen_local(cwd), 0x0A);
                        syscall_puts(" $ ", 3, 0xF);
                        for (int j = 0; j < i; j++) {
                            syscall_putchar(buf[j], 0xF);
                        }
                    }
                }
            }
            continue;
        }
        
        // Handle arrow up (0x10) - previous command
        if (c == 0x10) {
            if (temp_history_index > 0 && history_count > 0) {
                // Calculate the oldest available command
                int oldest = (history_count > HISTORY_SIZE) ? (history_count - HISTORY_SIZE) : 0;
                
                if (temp_history_index > oldest) {
                    temp_history_index--;
                    const char *cmd = get_history_at(temp_history_index);
                    
                    if (cmd) {
                        // Clear current line
                        while (i > 0) {
                            syscall_putchar('\b', 0xF);
                            syscall_putchar(' ', 0xF);
                            syscall_putchar('\b', 0xF);
                            i--;
                        }
                        
                        // Copy and display history command
                        i = 0;
                        while (cmd[i] && i < maxlen - 1) {
                            buf[i] = cmd[i];
                            syscall_putchar(cmd[i], 0xF);
                            i++;
                        }
                    }
                }
            }
            continue;
        }
        
        // Handle arrow down (0x11) - next command
        if (c == 0x11) {
            if (temp_history_index < history_count) {
                temp_history_index++;
                
                // Clear current line
                while (i > 0) {
                    syscall_putchar('\b', 0xF);
                    syscall_putchar(' ', 0xF);
                    syscall_putchar('\b', 0xF);
                    i--;
                }
                
                if (temp_history_index < history_count) {
                    // Show next command from history
                    const char *cmd = get_history_at(temp_history_index);
                    if (cmd) {
                        i = 0;
                        while (cmd[i] && i < maxlen - 1) {
                            buf[i] = cmd[i];
                            syscall_putchar(cmd[i], 0xF);
                            i++;
                        }
                    }
                } else {
                    // At newest - clear line
                    i = 0;
                }
            }
            continue;
        }
        
        if (c == '\b') {
            // Only allow backspace if we have characters to delete
            if (i > 0) {
                i--;
                syscall_putchar('\b', 0xF);  // Send backspace to screen
                syscall_putchar(' ', 0xF);   // Clear the character on screen
                syscall_putchar('\b', 0xF);  // Move cursor back again
            }
            // If i == 0, ignore the backspace (can't delete prompt)
        } else {
            buf[i] = c;
            i++;
            syscall_putchar(c, 0xF);
        }
    }
    buf[i] = '\0';
    syscall_putchar('\n', 0xF);
    
    // Add to history if not empty
    if (i > 0) {
        add_to_history(buf);
    }
    
    return i;
}

int strcmp_local(const char *a, const char *b) {
    while (*a && (*a == *b)) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

int strlen_local(const char *s) {
    int n = 0;
    while (s && *s++) n++;
    return n;
}

void strcpy_local(char *dst, const char *src) {
    while ((*dst++ = *src++));
}

void strcat_local(char *dst, const char *src) {
    while (*dst) dst++;
    while ((*dst++ = *src++));
}

void print(const char *s) {
    syscall_puts(s, strlen_local(s), 0xF);
}

void println(const char *s) {
    syscall_puts(s, strlen_local(s), 0xF);
    syscall_puts("\n", 1, 0xF);
}

static void make_path(const char *name, char *out) {
    if (name[0] == '/') {
        strcpy_local(out, name);
    } else {
        strcpy_local(out, cwd);
        if (cwd[strlen_local(cwd) - 1] != '/')
            strcat_local(out, "/");
        strcat_local(out, name);
    }
}

int builtin_ls(char **argv, int argc) {
    struct Ext2DirEntry entries[96];  // Max: 12 blocks × 8 entries/block
    static char name_buf[256];
    
    // Use provided argument as path, otherwise use cwd
    char target[MAX_PATH_LEN];
    if (argc >= 2) {
        make_path(argv[1], target);
    } else {
        strcpy_local(target, cwd);
    }

    int len = strlen_local(target);
    if (len > 255) len = 255;
    for (int i = 0; i < len; i++) name_buf[i] = target[i];
    
    struct EXT2DriverRequest req = {
        .name = name_buf,  // Point to buffer!
        .name_len = len,
        .buffer_size = sizeof(entries),
        .buf = (uint8_t*)entries,
    };

    int8_t ret = syscall_readdir(&req);
    if (ret == 2) {
        println("ls: directory too large for buffer");
        return -1;
    } else if (ret != 0) {
        // If readdir failed, maybe target is a file — try reading it
        struct EXT2DriverRequest read_check = {
            .name = name_buf,
            .name_len = len,
            .buf = shared_buffer,
            .buffer_size = 1,
        };
        int8_t r2 = syscall_read(&read_check);
        if (r2 == 0) {
            // It's a file — print its name
            syscall_puts(name_buf, len, 0x0F);
            println("");
            return 0;
        }

        println("ls: failed to read directory");
        return -1;
    }

    for (int i = 0; i < 96; i++) {
        if (entries[i].inode != 0) {
            // Directory: black text on blue background, File: blue text on black background
            uint8_t fg = (entries[i].file_type == 2) ? 0x00 : 0x09;
            uint8_t bg = (entries[i].file_type == 2) ? 0x09 : 0x00;
            
            for (int j = 0; j < entries[i].name_len; j++) {
                name_buf[j] = entries[i].name[j];
            }
            
            syscall_puts_bg(name_buf, entries[i].name_len, fg, bg);
            
            print("  ");
        }
    }
    println("");
    return 0;
}

int builtin_cd(char **argv, int argc) {
    if (argc < 2) {
        println_color("Usage: cd <dir>", 0x0E);
        return -1;
    }

    if (strcmp_local(argv[1], ".") == 0) {
        return 0;
    }

    if (strcmp_local(argv[1], "..") == 0) {
        int len = strlen_local(cwd);
        if (len > 1) {
            for (int i = len - 2; i >= 0; i--) {
                if (cwd[i] == '/') {
                    if (i == 0) {
                        cwd[1] = '\0';
                    } else {
                        cwd[i] = '\0';
                    }
                    break;
                }
            }
        }
        return 0;
    }

    char path[MAX_PATH_LEN];
    make_path(argv[1], path);

    struct Ext2DirEntry entries[96];  // Max: 12 blocks × 8 entries/block
    static char name_buf[256];
    
    int len = strlen_local(path);
    for (int i = 0; i < len && i < 255; i++)
        name_buf[i] = path[i];
    
    struct EXT2DriverRequest req = {
        .name = name_buf,  // Point to buffer!
        .name_len = len,
        .buffer_size = sizeof(entries),
        .buf = (uint8_t*)entries,
    };

    int8_t ret = syscall_readdir(&req);
    
    if (ret == 0) {
        strcpy_local(cwd, path);
        return 0;
    } else {
        println("cd: directory not found");
        return -1;
    }
}

int builtin_pwd(char **argv, int argc) {
    println(cwd);
    return 0;
}

int builtin_mkdir(char **argv, int argc) {
    if (argc < 2) {
        println_color("Usage: mkdir <name>", 0x0E);
        return -1;
    }

    static char name_buf[256];
    char path[MAX_PATH_LEN];
    
    // Build full path
    make_path(argv[1], path);
    
    int len = strlen_local(path);
    for (int i = 0; i < len && i < 255; i++)
        name_buf[i] = path[i];

    struct EXT2DriverRequest req = {
        .parent_inode = 0,  // Let kernel parse the path
        .name = name_buf,
        .name_len = len,
        .is_directory = true,
    };

    int8_t res = syscall_writefile(&req);
    
    if (res == 0) return 0;
    else if (res == 1) println("mkdir: directory already exists");
    else println("mkdir: failed to create directory");
    return -1;
}

int builtin_touch(char **argv, int argc) {
    if (argc < 2) {
        println_color("Usage: touch <path>", 0x0E);
        return -1;
    }

    char path[MAX_PATH_LEN];
    make_path(argv[1], path);

    static char name_buf[256];
    int len = strlen_local(path);
    if (len > 255) len = 255;
    for (int i = 0; i < len; i++) name_buf[i] = path[i];

    struct EXT2DriverRequest req = {
        .parent_inode = 0, // let kernel resolve path
        .name = name_buf,
        .name_len = len,
        .is_directory = false,
        .buf = (uint8_t*)0,
        .buffer_size = 0, // create empty file
    };

    int8_t res = syscall_writefile(&req);
    if (res == 0) return 0;

    // If write failed, check if file already exists (readable)
    struct EXT2DriverRequest check_req = {
        .name = name_buf,
        .name_len = len,
        .buf = shared_buffer,
        .buffer_size = 1,
    };
    int8_t r2 = syscall_read(&check_req);
    if (r2 == 0) {
        // File exists (touch should succeed)
        return 0;
    }

    println("touch: failed to create file");
    return -1;
}


int builtin_cat(char **argv, int argc) {
    if (argc < 2) {
        println_color("Usage: cat <file>", 0x0E);
        return -1;
    }

    char path[MAX_PATH_LEN];
    make_path(argv[1], path);

    static char name_buf[256];
    int len = strlen_local(path);
    for (int i = 0; i < len && i < 255; i++)
        name_buf[i] = path[i];

    struct EXT2DriverRequest req = {
        .name = name_buf,  // Point to buffer!
        .name_len = len,
        .buf = shared_buffer,
        .buffer_size = sizeof(shared_buffer),
    };

    int8_t res = syscall_read(&req);
    
    if (res == 0) {
        for (uint32_t i = 0; i < req.buffer_size; i++) {
            syscall_putchar((char)shared_buffer[i], 0x0F);
        }
        println("");
        return 0;
    } else if (res == 3) println("cat: file not found");
    else if (res == 1) println("cat: target is a directory");
    else println("cat: cannot read file");
    return -1;
}

int builtin_rm(char **argv, int argc) {
    if (argc < 2) {
        println_color("Usage: rm <name>", 0x0E);
        return -1;
    }

    char path[MAX_PATH_LEN];
    make_path(argv[1], path);

    static char name_buf[256];
    int len = strlen_local(path);
    for (int i = 0; i < len && i < 255; i++)
        name_buf[i] = path[i];

    struct EXT2DriverRequest req = {
        .parent_inode = 0,  // Let kernel parse path
        .name = name_buf,
        .name_len = len,
    };

    int8_t res = syscall_delete(&req);
    
    if (res == 0) return 0;
    else if (res == 2) println("rm: directory not empty");
    else if (res == 3) println("rm: file not found");
    else println("rm: failed to remove");
    return -1;
}

int builtin_echo(char **argv, int argc) {
    for (int i = 1; i < argc; i++) {
        print(argv[i]);
        if (i < argc - 1) print(" ");
    }
    println("");
    return 0;
}

int builtin_write(char **argv, int argc) {
    if (argc < 3) {
        println_color("Usage: write <path> <text>", 0x0E);
        return -1;
    }

    char path[MAX_PATH_LEN];
    make_path(argv[1], path);

    // If user didn't supply an extension, append ".txt" for convenience.
    int path_len = strlen_local(path);
    bool has_ext = false;
    for (int i = path_len - 1; i >= 0; i--) {
        if (path[i] == '/') break; // stop at directory boundary
        if (path[i] == '.') { has_ext = true; break; }
    }

    static char path_with_ext[MAX_PATH_LEN];
    if (!has_ext) {
        // Append .txt if space allows
        int add = 4; // ".txt"
        if (path_len + add < (int)sizeof(path_with_ext)) {
            for (int i = 0; i < path_len; i++) path_with_ext[i] = path[i];
            path_with_ext[path_len++] = '.';
            path_with_ext[path_len++] = 't';
            path_with_ext[path_len++] = 'x';
            path_with_ext[path_len++] = 't';
            path_with_ext[path_len] = '\0';
        } else {
            // fallback to original path if not enough space
            for (int i = 0; i < path_len && i < (int)sizeof(path_with_ext) - 1; i++) path_with_ext[i] = path[i];
            path_with_ext[path_len < (int)sizeof(path_with_ext) ? path_len : (int)sizeof(path_with_ext)-1] = '\0';
        }
    } else {
        for (int i = 0; i < path_len && i < (int)sizeof(path_with_ext) - 1; i++) path_with_ext[i] = path[i];
        path_with_ext[path_len < (int)sizeof(path_with_ext) ? path_len : (int)sizeof(path_with_ext)-1] = '\0';
    }

    static char name_buf[256];
    int name_len = strlen_local(path_with_ext);
    if (name_len > 255) name_len = 255;
    for (int i = 0; i < name_len; i++) name_buf[i] = path_with_ext[i];

    // Build content from argv[2..]
    static uint8_t content_buf[4096];
    int pos = 0;
    for (int i = 2; i < argc; i++) {
        int j = 0;
        while (argv[i][j] && pos < (int)sizeof(content_buf)) {
            content_buf[pos++] = argv[i][j++];
        }
        if (i < argc - 1 && pos < (int)sizeof(content_buf)) {
            content_buf[pos++] = ' ';
        }
    }

    struct EXT2DriverRequest req = {
        .parent_inode = 0,
        .name = name_buf,
        .name_len = name_len,
        .is_directory = false,
        .buf = content_buf,
        .buffer_size = pos,
    };

    int8_t res = syscall_writefile(&req);
    if (res == 0) return 0;
    println("write: failed to write file");
    return -1;
}

int builtin_cp(char **argv, int argc) {
    if (argc < 3) {
        println_color("Usage: cp <source> <dest>", 0x0E);
        return -1;
    }

    char src_path[MAX_PATH_LEN];
    char dst_path[MAX_PATH_LEN];
    make_path(argv[1], src_path);
    make_path(argv[2], dst_path);

    // Allocate name buffer for source
    static char src_name_buf[256];
    int src_len = strlen_local(src_path);
    for (int i = 0; i < src_len && i < 255; i++)
        src_name_buf[i] = src_path[i];

    struct EXT2DriverRequest read_req = {
        .name = src_name_buf,  // Point to buffer!
        .name_len = src_len,
        .buf = shared_buffer,
        .buffer_size = sizeof(shared_buffer),
    };

    int8_t res = syscall_read(&read_req);
    if (res != 0) {
        println("cp: cannot read source file");
        return -1;
    }

    // Allocate name buffer for destination
    static char dst_name_buf[256];
    int dst_len = strlen_local(dst_path);
    for (int i = 0; i < dst_len && i < 255; i++)
        dst_name_buf[i] = dst_path[i];

    struct EXT2DriverRequest write_req = {
        .name = dst_name_buf,  // Point to buffer!
        .name_len = dst_len,
        .is_directory = false,
        .buf = shared_buffer,
        .buffer_size = read_req.buffer_size,
    };

    res = syscall_writefile(&write_req);
    if (res != 0) {
        println("cp: cannot write destination file");
        return -1;
    }

    return 0;
}

int builtin_mv(char **argv, int argc) {
    if (argc < 3) {
        println_color("Usage: mv <source> <dest>", 0x0E);
        return -1;
    }

    // Strategy: copy then delete
    char src_path[MAX_PATH_LEN];
    char dst_path[MAX_PATH_LEN];
    make_path(argv[1], src_path);
    make_path(argv[2], dst_path);

    // Read source file
    static char src_name_buf[256];
    int src_len = strlen_local(src_path);
    for (int i = 0; i < src_len && i < 255; i++)
        src_name_buf[i] = src_path[i];

    struct EXT2DriverRequest read_req = {
        .name = src_name_buf,
        .name_len = src_len,
        .buf = shared_buffer,
        .buffer_size = sizeof(shared_buffer),
    };

    int8_t res = syscall_read(&read_req);
    if (res != 0) {
        println("mv: cannot read source");
        return -1;
    }

    // Write to destination
    static char dst_name_buf[256];
    int dst_len = strlen_local(dst_path);
    for (int i = 0; i < dst_len && i < 255; i++)
        dst_name_buf[i] = dst_path[i];

    struct EXT2DriverRequest write_req = {
        .name = dst_name_buf,
        .name_len = dst_len,
        .is_directory = false,
        .buf = shared_buffer,
        .buffer_size = read_req.buffer_size,
    };

    res = syscall_writefile(&write_req);
    if (res != 0) {
        println("mv: cannot write destination");
        return -1;
    }

    // Delete source
    struct EXT2DriverRequest del_req = {
        .name = src_name_buf,
        .name_len = src_len,
    };

    res = syscall_delete(&del_req);
    if (res != 0) {
        println("mv: cannot delete source");
        return -1;
    }

    return 0;
}


// Recursive find helper
static void find_recursive(const char *dir_path, const char *target, int target_len) {
    static char name_buf[256];
    int len = strlen_local(dir_path);
    for (int i = 0; i < len && i < 255; i++)
        name_buf[i] = dir_path[i];

    struct Ext2DirEntry entries[96];  // Max: 12 blocks × 8 entries/block
    struct EXT2DriverRequest req = {
        .name = name_buf,
        .name_len = len,
        .buffer_size = sizeof(entries),
        .buf = (uint8_t*)entries,
    };

    // Zero buffer
    for (int i = 0; i < 96; i++)
        entries[i].inode = 0;

    int8_t ret = syscall_readdir(&req);
    if (ret != 0) return;

    for (int i = 0; i < 96; i++) {
        if (entries[i].inode == 0) continue;
        
        // Skip . and ..
        if (entries[i].name[0] == '.' && 
            (entries[i].name_len == 1 || 
             (entries[i].name_len == 2 && entries[i].name[1] == '.')))
            continue;

        // Build full path
        char fullpath[MAX_PATH_LEN];
        int pos = 0;
        for (int j = 0; j < len && pos < MAX_PATH_LEN - 1; j++)
            fullpath[pos++] = dir_path[j];
        if (fullpath[pos - 1] != '/' && pos < MAX_PATH_LEN - 1)
            fullpath[pos++] = '/';
        for (int j = 0; j < entries[i].name_len && pos < MAX_PATH_LEN - 1; j++)
            fullpath[pos++] = entries[i].name[j];
        fullpath[pos] = '\0';

        // Check if name matches target (or print all if target is NULL/empty)
        bool should_print = false;
        if (target == NULL || target_len == 0) {
            // List all mode
            should_print = true;
        } else {
            // Search mode - check if target is substring of name
            bool match = false;
            if (target_len <= entries[i].name_len) {
                // Try to find target as substring
                for (int start = 0; start <= entries[i].name_len - target_len; start++) {
                    bool found = true;
                    for (int j = 0; j < target_len; j++) {
                        if (entries[i].name[start + j] != target[j]) {
                            found = false;
                            break;
                        }
                    }
                    if (found) {
                        match = true;
                        break;
                    }
                }
            }
            should_print = match;
        }
        
        if (should_print) {
            // Print full path
            print(dir_path);
            if (dir_path[len - 1] != '/') print("/");
            for (int j = 0; j < entries[i].name_len; j++)
                syscall_putchar(entries[i].name[j], 0x0F);
            println("");
        }

        // Recurse into directories
        if (entries[i].file_type == 2) {
            find_recursive(fullpath, target, target_len);
        }
    }
}

int builtin_find(char **argv, int argc) {
    const char *search_path = "/";
    const char *target = NULL;
    int target_len = 0;
    
    if (argc == 2) {
        // find <name> - search from root
        target = argv[1];
        target_len = strlen_local(target);
    } else if (argc >= 3) {
        // find <path> <name>
        search_path = argv[1];
        target = argv[2];
        target_len = strlen_local(target);
    }
    // If argc == 1, just "find" - list all from root
    
    find_recursive(search_path, target, target_len);
    return 0;
}

int builtin_clear(char **argv, int argc) {
    syscall_clear_screen();
    return 0;
}

int builtin_exit(char **argv, int argc) {
    int code = 0;
    if (argc >= 2) {
        // simple atoi implementation
        char *s = argv[1];
        int sign = 1;
        if (*s == '-') { sign = -1; s++; }
        int v = 0;
        while (*s) {
            if (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; }
            else break;
        }
        code = v * sign;
    }
    syscall_exit(code);
    return 0; /* not reached */
}

int builtin_grep(char **argv, int argc) {
    if (argc < 2) {
        println_color("Usage: grep <pattern> [file]", 0x0E);
        return -1;
    }

    char *pattern = argv[1];
    int pattern_len = strlen_local(pattern);
    
    const char *input_data;
    uint32_t input_size;
    
    // Check if we have pipeline input or file argument
    if (pipeline_input_buffer != NULL) {
        // Read from pipeline
        input_data = pipeline_input_buffer;
        input_size = strlen_local(pipeline_input_buffer);
    } else if (argc >= 3) {
        // Read from file
        char path[MAX_PATH_LEN];
        make_path(argv[2], path);

        static char name_buf[256];
        int len = strlen_local(path);
        for (int i = 0; i < len && i < 255; i++)
            name_buf[i] = path[i];

        struct EXT2DriverRequest req = {
            .name = name_buf,
            .name_len = len,
            .buf = shared_buffer,
            .buffer_size = sizeof(shared_buffer),
        };

        int8_t res = syscall_read(&req);
        if (res != 0) {
            println("grep: cannot read file");
            return -1;
        }
        
        input_data = (const char *)shared_buffer;
        input_size = req.buffer_size;
    } else {
        println("grep: no input (use: grep pattern file OR cmd | grep pattern)");
        return -1;
    }

    // Split by space or newline and search each token
    uint32_t token_start = 0;
    bool in_token = false;
    
    for (uint32_t i = 0; i <= input_size; i++) {
        char c = (i < input_size) ? input_data[i] : '\0';
        
        if (c == ' ' || c == '\n' || c == '\t' || c == '\0') {
            // End of token
            if (in_token) {
                uint32_t token_len = i - token_start;
                
                // Check if pattern is in this token
                bool found = false;
                for (uint32_t j = token_start; j <= i - pattern_len && j < input_size; j++) {
                    bool match = true;
                    for (int k = 0; k < pattern_len; k++) {
                        if (input_data[j + k] != pattern[k]) {
                            match = false;
                            break;
                        }
                    }
                    if (match) {
                        found = true;
                        break;
                    }
                }
                
                // Print token if pattern found
                if (found) {
                    for (uint32_t j = token_start; j < i; j++) {
                        syscall_putchar(input_data[j], 0x0F);
                    }
                    println("");
                }
                
                in_token = false;
            }
        } else {
            // Start of new token
            if (!in_token) {
                token_start = i;
                in_token = true;
            }
        }
    }

    return 0;
}

int builtin_exec(char **argv, int argc) {
    if (argc < 2) {
        println_color("Usage: exec <path>", 0x0E);
        return -1;
    }

    // Make path absolute using cwd if relative
    char full_path[256];
    if (argv[1][0] == '/') {
        // Already absolute
        int i;
        for (i = 0; argv[1][i] != '\0' && i < 255; i++) {
            full_path[i] = argv[1][i];
        }
        full_path[i] = '\0';
    } else {
        // Relative path: combine cwd + argv[1]
        int pos = 0;
        
        // Copy cwd
        for (int i = 0; cwd[i] != '\0' && pos < 254; i++) {
            full_path[pos++] = cwd[i];
        }
        
        // Add slash if cwd doesn't end with one
        if (pos > 0 && full_path[pos-1] != '/') {
            full_path[pos++] = '/';
        }
        
        // Add relative path
        for (int i = 0; argv[1][i] != '\0' && pos < 255; i++) {
            full_path[pos++] = argv[1][i];
        }
        full_path[pos] = '\0';
    }
    
    // Split path into parent and basename
    uint32_t parent_inode = 0;
    static char basename_buffer[256];
    
    int last_slash = -1;
    for (int i = 0; full_path[i] != '\0'; i++) {
        if (full_path[i] == '/') last_slash = i;
    }
    
    if (last_slash == 0) {
        // File in root: /shell
        parent_inode = FS_ROOT_INO;
        int j = 0;
        for (int i = 1; full_path[i] != '\0' && j < 255; i++, j++) {
            basename_buffer[j] = full_path[i];
        }
        basename_buffer[j] = '\0';
    } else {
        // File in subdirectory: /bin/clock
        char parent_path[256];
        for (int i = 0; i < last_slash; i++) {
            parent_path[i] = full_path[i];
        }
        parent_path[last_slash] = '\0';
        
        // Resolve parent path to inode
        parent_inode = syscall_resolve_path_to_inode(parent_path);
        
        if (parent_inode == 0) {
            println("exec: parent directory not found");
            return -1;
        }
        
        // Extract basename
        int j = 0;
        for (int i = last_slash + 1; full_path[i] != '\0' && j < 255; i++, j++) {
            basename_buffer[j] = full_path[i];
        }
        basename_buffer[j] = '\0';
    }
    
    // Create request with parent_inode + name
    struct EXT2DriverRequest req = {
        .name = basename_buffer,
        .name_len = strlen_local(basename_buffer),
        .parent_inode = parent_inode,
        .buffer_size = 0x100000,
        .buf = (uint8_t*)0,
    };

    int32_t pid = syscall_create_process(&req);
    if (pid < 0) {
        println("exec: failed to create process");
        return -1;
    }

    // Check if this should run in foreground (interactive programs)
    // Use basename instead of full path for comparison
    bool is_foreground = (strcmp_local(basename_buffer, "game") == 0 || 
                          strcmp_local(basename_buffer, "music-player") == 0 ||
                          strcmp_local(basename_buffer, "snake") == 0);

    if (is_foreground) {
        // Wait for process to exit
        struct {
            uint32_t pid;
            char name[PROCESS_NAME_LENGTH_MAX];
        } proc_buf[PROCESS_COUNT_MAX];
        
        bool child_running = true;
        while (child_running) {
            // Long delay before checking to give program extended CPU time
            for (volatile uint32_t i = 0; i < 500000; i++);
            
            // Yield once after long delay
            syscall_yield();
            
            // Check if child process still exists
            uint32_t count = 0;
            syscall_get_processes(proc_buf, sizeof(proc_buf), &count);
            
            child_running = false;
            for (uint32_t i = 0; i < count; i++) {
                if (proc_buf[i].pid == (uint32_t)pid) {
                    child_running = true;
                    break;
                }
            }
        }
    } else {
        // Background mode: print PID and return immediately
        char numbuf[16];
        int n = 0;
        if (pid == 0) { numbuf[n++] = '0'; }
        else {
            int32_t v = pid;
            char rev[16]; int rn = 0;
            while (v > 0 && rn < (int)sizeof(rev)) { rev[rn++] = '0' + (v % 10); v /= 10; }
            for (int i = rn - 1; i >= 0; i--) numbuf[n++] = rev[i];
        }
        numbuf[n] = '\0';
        syscall_puts("Started process PID=", 20, 0x0F);
        syscall_puts(numbuf, strlen_local(numbuf), 0x0F);
        syscall_puts("\n", 1, 0x0F);
    }
    return 0;
}

int builtin_ps(char **argv, int argc) {
    struct {
        uint32_t pid;
        char name[PROCESS_NAME_LENGTH_MAX];
    } user_buf[PROCESS_COUNT_MAX];

    uint32_t count = 0;
    syscall_get_processes(user_buf, sizeof(user_buf), &count);

    syscall_puts("PID\tNAME\n", 9, 0x0F);
    for (uint32_t i = 0; i < count; i++) {
        // pid -> string
        char pidbuf[16]; int n = 0;
        uint32_t v = user_buf[i].pid;
        if (v == 0) { pidbuf[n++] = '0'; }
        else {
            char rev[16]; int rn = 0;
            while (v > 0 && rn < (int)sizeof(rev)) { rev[rn++] = '0' + (v % 10); v /= 10; }
            for (int j = rn - 1; j >= 0; j--) pidbuf[n++] = rev[j];
        }
        pidbuf[n] = '\0';

        syscall_puts(pidbuf, strlen_local(pidbuf), 0x0F);
        syscall_puts("\t", 1, 0x0F);
        syscall_puts(user_buf[i].name, strlen_local(user_buf[i].name), 0x0F);
        syscall_puts("\n", 1, 0x0F);
    }
    return 0;
}

int builtin_kill(char **argv, int argc) {
    if (argc < 2) {
        println_color("Usage: kill <pid>", 0x0E);
        return -1;
    }

    // parse pid (simple atoi)
    char *s = argv[1];
    int sign = 1;
    if (*s == '-') { sign = -1; s++; }
    int v = 0;
    while (*s) {
        if (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; }
        else break;
    }
    int32_t pid = v * sign;

    int8_t res = syscall_kill((uint32_t)pid);
    if (res == 0) println("kill: success");
    else println("kill: failed");
    return (res == 0) ? 0 : -1;
}

int builtin_export(char **argv, int argc) {
    // export PATH=/bin:/usr/bin
    // export PATH+=/home/user/bin  (append)
    // export PATH-=/bin             (remove)
    // export PATH                    (show PATH)
    
    if (argc < 2) {
        // Just show current PATH
        char path_str[1024];
        syscall_env_get_path_string(path_str, sizeof(path_str));
        syscall_puts("PATH=", 5, 0x0F);
        syscall_puts(path_str, strlen_local(path_str), 0x0A);
        syscall_puts("\n", 1, 0x0F);
        return 0;
    }
    
    // Parse argument: VAR=value or VAR+=value or VAR-=value
    char *arg = argv[1];
    
    // Find '='
    char *eq = arg;
    while (*eq && *eq != '=') eq++;
    
    if (*eq != '=') {
        println_color("export: invalid syntax. Use: export PATH=/dir or PATH+=/dir or PATH-=/dir", 0x0C);
        return -1;
    }
    
    // Check variable name
    char varname[32];
    int varlen = 0;
    char *p = arg;
    while (p < eq && varlen < 31) {
        if (*p == '+' || *p == '-') {
            varname[varlen] = '\0';
            break;
        }
        varname[varlen++] = *p++;
    }
    varname[varlen] = '\0';
    
    // Only support PATH for now
    if (strcmp_local(varname, "PATH") != 0) {
        println_color("export: only PATH variable is supported", 0x0C);
        return -1;
    }
    
    // Determine operation
    char op = '=';  // default: set
    if (p < eq && (*p == '+' || *p == '-')) {
        op = *p;
        p++;
    }
    
    // Get value (after '=')
    char *value = eq + 1;
    
    if (op == '=') {
        // Set PATH (replace all)
        // First, get current PATH and remove all entries
        char path_str[1024];
        syscall_env_get_path_string(path_str, sizeof(path_str));
        
        // Parse current PATH and remove each directory
        char temp_dir[256];
        int temp_idx = 0;
        for (int i = 0; path_str[i]; i++) {
            if (path_str[i] == ':') {
                temp_dir[temp_idx] = '\0';
                if (temp_idx > 0) {
                    syscall_env_remove_from_path(temp_dir);
                }
                temp_idx = 0;
            } else {
                if (temp_idx < 255) {
                    temp_dir[temp_idx++] = path_str[i];
                }
            }
        }
        // Last directory
        if (temp_idx > 0) {
            temp_dir[temp_idx] = '\0';
            syscall_env_remove_from_path(temp_dir);
        }
        
        // Now add new directories from value
        temp_idx = 0;
        for (int i = 0; value[i]; i++) {
            if (value[i] == ':') {
                temp_dir[temp_idx] = '\0';
                if (temp_idx > 0) {
                    if (!syscall_env_add_to_path(temp_dir)) {
                        println_color("export: failed to add directory to PATH", 0x0C);
                    }
                }
                temp_idx = 0;
            } else {
                if (temp_idx < 255) {
                    temp_dir[temp_idx++] = value[i];
                }
            }
        }
        // Last directory
        if (temp_idx > 0) {
            temp_dir[temp_idx] = '\0';
            if (!syscall_env_add_to_path(temp_dir)) {
                println_color("export: failed to add directory to PATH", 0x0C);
            }
        }
        
        println_color("PATH updated", 0x0A);
    } else if (op == '+') {
        // Append to PATH
        if (syscall_env_add_to_path(value)) {
            println_color("Directory added to PATH", 0x0A);
        } else {
            println_color("export: failed to add directory (already exists or PATH full)", 0x0C);
            return -1;
        }
    } else if (op == '-') {
        // Remove from PATH
        if (syscall_env_remove_from_path(value)) {
            println_color("Directory removed from PATH", 0x0A);
        } else {
            println_color("export: directory not found in PATH", 0x0C);
            return -1;
        }
    }
    
    return 0;
}

// Execute a shell script (.sh file)
int builtin_exec_script(char **argv, int argc) {
    if (argc < 1) {
        println("exec_script: no script file specified");
        return -1;
    }
    
    // Read the script file
    char full_path[MAX_PATH_LEN];
    make_path(argv[0], full_path);
    
    struct EXT2DriverRequest req = {
        .buf = &shared_buffer,
        .name = "\0",
        .buffer_size = sizeof(shared_buffer)
    };
    strcpy_local(req.name, full_path);
    
    int8_t ret = syscall_read(&req);
    if (ret != 0) {
        syscall_puts("exec_script: cannot read file '", 31, 0x0C);
        syscall_puts(argv[0], strlen_local(argv[0]), 0x0C);
        syscall_puts("'\n", 2, 0x0C);
        return -1;
    }
    
    // Execute each line as a command
    char *script = (char *)&shared_buffer;
    char line_buf[512];
    int line_pos = 0;
    int script_pos = 0;
    
    while (script_pos < (int)sizeof(shared_buffer) && script[script_pos] != '\0') {
        char ch = script[script_pos++];
        
        if (ch == '\n' || ch == '\r') {
            if (line_pos > 0) {
                line_buf[line_pos] = '\0';
                
                // Skip empty lines and comments
                if (line_buf[0] != '\0' && line_buf[0] != '#') {
                    // Parse and execute the line
                    char *line_argv[16];
                    int line_argc = 0;
                    
                    // Simple tokenization by spaces
                    int token_start = 0;
                    int token_len = 0;
                    static char token_buf[16][128];
                    
                    for (int i = 0; i <= line_pos; i++) {
                        if (i == line_pos || line_buf[i] == ' ' || line_buf[i] == '\t') {
                            if (token_len > 0) {
                                for (int j = 0; j < token_len; j++) {
                                    token_buf[line_argc][j] = line_buf[token_start + j];
                                }
                                token_buf[line_argc][token_len] = '\0';
                                line_argv[line_argc] = token_buf[line_argc];
                                line_argc++;
                                if (line_argc >= 16) break;
                                token_len = 0;
                            }
                            token_start = i + 1;
                        } else {
                            token_len++;
                        }
                    }
                    
                    // Execute the command
                    if (line_argc > 0) {
                        run_command(line_argv, line_argc);
                    }
                }
                line_pos = 0;
            }
        } else {
            if (line_pos < 511) {
                line_buf[line_pos++] = ch;
            }
        }
    }
    
    // Execute last line if it doesn't end with newline
    if (line_pos > 0) {
        line_buf[line_pos] = '\0';
        if (line_buf[0] != '\0' && line_buf[0] != '#') {
            char *line_argv[16];
            int line_argc = 0;
            
            int token_start = 0;
            int token_len = 0;
            static char token_buf2[16][128];
            
            for (int i = 0; i <= line_pos; i++) {
                if (i == line_pos || line_buf[i] == ' ' || line_buf[i] == '\t') {
                    if (token_len > 0) {
                        for (int j = 0; j < token_len; j++) {
                            token_buf2[line_argc][j] = line_buf[token_start + j];
                        }
                        token_buf2[line_argc][token_len] = '\0';
                        line_argv[line_argc] = token_buf2[line_argc];
                        line_argc++;
                        if (line_argc >= 16) break;
                        token_len = 0;
                    }
                    token_start = i + 1;
                } else {
                    token_len++;
                }
            }
            
            if (line_argc > 0) {
                run_command(line_argv, line_argc);
            }
        }
    }
    
    return 0;
}


int run_command(char **argv, int argc) {
    if (argc == 0) return 0;
    
    // Check if command is a .sh file to execute as script
    int cmd_len = strlen_local(argv[0]);
    if (cmd_len > 3 && argv[0][cmd_len-3] == '.' && argv[0][cmd_len-2] == 's' && argv[0][cmd_len-1] == 'h') {
        return builtin_exec_script(argv, argc);
    }

    if (strcmp_local(argv[0], "ls") == 0) return builtin_ls(argv, argc);
    if (strcmp_local(argv[0], "cd") == 0) return builtin_cd(argv, argc);
    if (strcmp_local(argv[0], "pwd") == 0) return builtin_pwd(argv, argc);
    if (strcmp_local(argv[0], "cat") == 0) return builtin_cat(argv, argc);
    if (strcmp_local(argv[0], "mkdir") == 0) return builtin_mkdir(argv, argc);
    if (strcmp_local(argv[0], "rm") == 0) return builtin_rm(argv, argc);
    if (strcmp_local(argv[0], "touch") == 0) return builtin_touch(argv, argc);
    if (strcmp_local(argv[0], "write") == 0) return builtin_write(argv, argc);
    if (strcmp_local(argv[0], "exit") == 0) return builtin_exit(argv, argc);
    if (strcmp_local(argv[0], "quit") == 0) return builtin_exit(argv, argc);
    if (strcmp_local(argv[0], "exec") == 0) return builtin_exec(argv, argc);
    if (strcmp_local(argv[0], "ps") == 0) return builtin_ps(argv, argc);
    if (strcmp_local(argv[0], "kill") == 0) return builtin_kill(argv, argc);
    if (strcmp_local(argv[0], "echo") == 0) return builtin_echo(argv, argc);
    if (strcmp_local(argv[0], "cp") == 0) return builtin_cp(argv, argc);
    if (strcmp_local(argv[0], "mv") == 0) return builtin_mv(argv, argc);
    if (strcmp_local(argv[0], "find") == 0) return builtin_find(argv, argc);
    if (strcmp_local(argv[0], "grep") == 0) return builtin_grep(argv, argc);
    if (strcmp_local(argv[0], "clear") == 0) return builtin_clear(argv, argc);
    if (strcmp_local(argv[0], "export") == 0) return builtin_export(argv, argc);    
    if (strcmp_local(argv[0], "meow") == 0) {
        // Print cute cat ASCII art in pink
        syscall_puts("  /\\_/\\  \n", 10, 0x0D);
        syscall_puts(" ( o.o ) \n", 10, 0x0D);
        syscall_puts("  > ^ <  \n", 10, 0x0D);
        return 0;
    }
    
    if (strcmp_local(argv[0], "dog") == 0) {
        // Print cute dog ASCII art in yellow
        syscall_puts("  / \\__\n", 10, 0x0E);
        syscall_puts(" (    @\\___\n", 14, 0x0E);
        syscall_puts(" /         O\n", 14, 0x0E);
        syscall_puts("/   (_____/\n", 13, 0x0E);
        syscall_puts("/_____/   U\n", 13, 0x0E);
        return 0;
    }
    
    if (strcmp_local(argv[0], "bear") == 0) {
        // Print cute bear ASCII art in brown/yellow
        syscall_puts("    (c\\ __ /d)\n", 16, 0x06);
        syscall_puts("    \\( o_o)/\n", 14, 0x06);
        syscall_puts("    /(   )\\\n", 13, 0x06);
        syscall_puts("      w w\n", 11, 0x06);
        return 0;
    }
    
    if (strcmp_local(argv[0], "bunny") == 0) {
        // Print cute bunny ASCII art in white
        syscall_puts("   (\\(\\  \n", 10, 0x0F);
        syscall_puts("  ( -.-)  \n", 11, 0x0F);
        syscall_puts("  o_(\")(\")\n", 11, 0x0F);
        return 0;
    }
    
    if (strcmp_local(argv[0], "fish") == 0) {
        // Print cute fish ASCII art in cyan
        syscall_puts("  ><(((*>\n", 11, 0x0B);
        return 0;
    }
    
    if (strcmp_local(argv[0], "heart") == 0) {
        // Print heart ASCII art in red
        syscall_puts("   _   _\n", 10, 0x0C);
        syscall_puts(" / \\_/ \\\n", 10, 0x0C);
        syscall_puts(" \\     /\n", 10, 0x0C);
        syscall_puts("  \\   /\n", 9, 0x0C);
        syscall_puts("   \\_/\n", 8, 0x0C);
        return 0;
    }
    
    if (strcmp_local(argv[0], "penguin") == 0) {
        // Print cute penguin ASCII art
        syscall_puts("    _~_\n", 9, 0x0F);
        syscall_puts("  (o o)\n", 9, 0x0F);
        syscall_puts(" /  V  \\\n", 10, 0x0F);
        syscall_puts("/(  _  )\\\n", 11, 0x0F);
        syscall_puts("  ^^ ^^\n", 9, 0x0F);
        return 0;
    }
    
    if (strcmp_local(argv[0], "buddha") == 0) {
        // Print Buddha ASCII art in yellow/gold with scrolling effect
        syscall_clear_screen();
        syscall_puts_slow("\n", 1, 0x0E);
        syscall_puts_slow("\n", 1, 0x0E);
        syscall_puts_slow("\n", 1, 0x0E);
        syscall_puts_slow("                                      _\n", 40, 0x0E);
        syscall_puts_slow("                                   _ooOoo_\n", 43, 0x0E);
        syscall_puts_slow("                                  o8888888o\n", 44, 0x0E);
        syscall_puts_slow("                                  88\" . \"88\n", 44, 0x0E);
        syscall_puts_slow("                                  (| -_- |)\n", 44, 0x0E);
        syscall_puts_slow("                                  O\\  =  /O\n", 44, 0x0E);
        syscall_puts_slow("                               ____/`---'\\____\n", 49, 0x0E);
        syscall_puts_slow("                           .'  \\\\|     |//  `.\n", 49, 0x0E);
        syscall_puts_slow("                          /  \\\\|||  :  |||//  \\\n", 50, 0x0E);
        syscall_puts_slow("                         /  _||||| -:- |||||_  \\\n", 51, 0x0E);
        syscall_puts_slow("                         |   | \\\\\\  -  /'| |   |\n", 51, 0x0E);
        syscall_puts_slow("                         | \\_|  `\\`---'//  |_/ |\n", 51, 0x0E);
        syscall_puts_slow("                         \\  .-\\__ `-. -'__/-.  /\n", 51, 0x0E);
        syscall_puts_slow("                       ___`. .'  /--.--\\  `. .'___\n", 55, 0x0E);
        syscall_puts_slow("                  .\"\" '<  `.___\\_<|>_/___.' _> \\\"\".\n", 56, 0x0E);
        syscall_puts_slow("                 | | :  `- \\`. ;`. _/; .'/ /  .' ; |\n", 57, 0x0E);
        syscall_puts_slow("                 \\  \\ `-.   \\_\\_`. _.'_/_/  -' _.' /\n", 57, 0x0E);
        syscall_puts_slow("       ===========`-.`___`-.__ \\ \\___  /__.-'_.'_.-'================\n", 70, 0x0E);
        syscall_puts_slow("                                                                      \n", 72, 0x00);
        return 0;
    }

    if (strcmp_local(argv[0], "slowcat") == 0) {
        // Slow-cat: read file and print with small delays (like `cat` but slow)
        if (argc < 2) {
            println_color("Usage: slowcat <file>", 0x0E);
            return -1;
        }

        char path[MAX_PATH_LEN];
        make_path(argv[1], path);

        static char name_buf[256];
        int len = strlen_local(path);
        if (len > 255) len = 255;
        for (int i = 0; i < len; i++) name_buf[i] = path[i];

        struct EXT2DriverRequest req = {
            .name = name_buf,
            .name_len = len,
            .buf = shared_buffer,
            .buffer_size = sizeof(shared_buffer),
        };

        int8_t res = syscall_read(&req);
        if (res == 0) {
            // Print the buffer slowly, character-by-character, with a busy-wait delay
            // Default delay is large to make slowcat visibly slow; user can override with argv[2]
            long delay_iters = 10000000; // slower default
            if (argc >= 3) {
                // parse numeric override (simple positive integer parser)
                long val = 0;
                const char *p = argv[2];
                if (p && p[0] != '\0') {
                    while (*p >= '0' && *p <= '9') {
                        val = val * 10 + (*p - '0');
                        p++;
                    }
                    if (val > 0) delay_iters = val;
                }
            }

            int print_len = 0;
            while (print_len < (int)req.buffer_size && shared_buffer[print_len] != 0) print_len++;
            if (print_len == 0) return 0;

            for (int i = 0; i < print_len; i++) {
                syscall_putchar(shared_buffer[i], 0x0F);
                for (volatile long j = 0; j < delay_iters; j++) { }
            }
            syscall_putchar('\n', 0x0F);
            return 0;
        } else if (res == 3) {
            println("slowcat: file not found");
            return -1;
        } else if (res == 1) {
            println("slowcat: target is a directory");
            return -1;
        } else {
            println("slowcat: cannot read file");
            return -1;
        }
    }

    // If not a builtin or special command, try to find in PATH
    char full_path[512];
    if (syscall_env_find_in_path(argv[0], full_path)) {
        // Found in PATH! Execute it
        char *exec_argv[3];
        exec_argv[0] = "exec";
        exec_argv[1] = full_path;
        exec_argv[2] = NULL;
        
        // Pass additional arguments if any
        if (argc > 1) {
            // For now, just exec the program (arguments not yet supported in exec)
            // In a full implementation, you'd pass argv[1..argc-1] to the program
        }
        
        return builtin_exec(exec_argv, 2);
    }

    println("Unknown command");
    return -1;
}

void run_pipeline(char *line) {
    // Split by '|' first
    char *commands[8];
    int cmd_count = 0;
    char *start = line;
    
    // Parse pipe-separated commands
    while (*line && cmd_count < 8) {
        if (*line == '|') {
            *line = '\0';
            commands[cmd_count++] = start;
            line++;
            while (*line == ' ') line++; // Skip leading spaces
            start = line;
        } else {
            line++;
        }
    }
    if (*start && cmd_count < 8) {
        commands[cmd_count++] = start;
    }
    
    // For 2-stage pipeline, need double buffer
    static char stage1_buffer[8192];
    
    // Execute pipeline
    for (int i = 0; i < cmd_count; i++) {
        // Parse argv for this command
        char *argv[8];
        int argc = 0;
        char *tok = commands[i];
        
        while (*tok && argc < 8) {
            while (*tok == ' ') tok++;
            if (!*tok) break;
            argv[argc++] = tok;
            while (*tok && *tok != ' ') tok++;
            if (*tok) *tok++ = '\0';
        }
        
        if (argc == 0) continue;
        
        // Setup for this stage
        if (i < cmd_count - 1) {
            // Not last command: capture output
            pipeline_capture_mode = true;
            pipeline_output_len = 0;
            pipeline_input_buffer = NULL;
        } else {
            // Last command: use input from previous, output to screen
            pipeline_capture_mode = false;
            if (i > 0) {
                // Copy from pipeline buffer to stage1 buffer
                for (uint32_t j = 0; j < pipeline_output_len && j < sizeof(stage1_buffer) - 1; j++) {
                    stage1_buffer[j] = pipeline_output_buffer[j];
                }
                stage1_buffer[pipeline_output_len] = '\0';
                pipeline_input_buffer = stage1_buffer;
            } else {
                pipeline_input_buffer = NULL;
            }
        }
        
        // Run command
        run_command(argv, argc);
    }
    
    // Reset pipeline state
    pipeline_capture_mode = false;
    pipeline_input_buffer = NULL;
    pipeline_input_pos = 0;
}
