// command-shell.c
#include "header/filesystem/ext2.h"
#include "command-shell.h"
#include <stdbool.h>
#include <stdint.h>

#define BLOCK_COUNT 16

// Shared buffer to reduce stack usage
static uint8_t shared_buffer[2048];

void syscall(uint32_t eax, uint32_t ebx, uint32_t ecx, uint32_t edx) {
    __asm__ volatile("mov %0, %%ebx" : : "r"(ebx));
    __asm__ volatile("mov %0, %%ecx" : : "r"(ecx));
    __asm__ volatile("mov %0, %%edx" : : "r"(edx));
    __asm__ volatile("mov %0, %%eax" : : "r"(eax));
    __asm__ volatile("int $0x30");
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

void syscall_putchar(char c, uint32_t color) {
    syscall(5, (uint32_t)(unsigned char)c, color, 0);
}

void syscall_puts(const char *s, uint32_t len, uint32_t color) {
    syscall(6, (uint32_t)s, len, color);
}

void syscall_clear_screen(void) {
    syscall(8, 0, 0, 0);
}

char syscall_getchar(void) {
    static char kb_buffer[256];
    static int kb_index = 0;
    static int kb_len = 0;
    
    if (kb_index >= kb_len) {
        syscall(4, (uint32_t)kb_buffer, 0, 0);
        kb_index = 0;
        kb_len = 0;
        while (kb_len < 256 && kb_buffer[kb_len] != '\0') kb_len++;
        if (kb_len == 0) return '\0';
    }
    
    return kb_buffer[kb_index++];
}

void user_puts(const char *s) {
    syscall_puts(s, strlen_local(s), 0xF);
}

void user_putln(const char *s) {
    user_puts(s);
    syscall_puts("\n", 1, 0xF);
}

int read_line(char *buf, int maxlen) {
    int i = 0;
    while (i < maxlen - 1) {
        char c = syscall_getchar();
        if (c == '\r') continue;
        if (c == '\n') break;
        if (c == '\t') continue;  // Ignore tab for now
        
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
    struct Ext2DirEntry entries[16];
    static char name_buf[256];
    
    int len = strlen_local(cwd);
    for (int i = 0; i < len && i < 255; i++)
        name_buf[i] = cwd[i];
    
    struct EXT2DriverRequest req = {
        .name = name_buf,  // Point to buffer!
        .name_len = len,
        .buffer_size = sizeof(entries),
        .buf = (uint8_t*)entries,
    };

    int8_t ret = syscall_readdir(&req);
    if (ret != 0) {
        println("ls: failed to read directory");
        return -1;
    }

    for (int i = 0; i < 16; i++) {
        if (entries[i].inode != 0) {
            for (int j = 0; j < entries[i].name_len; j++) {
                syscall_putchar(entries[i].name[j], 0x0F);
            }

            if (entries[i].file_type == 2) {
                syscall_putchar('/', 0x0E);
            }

            print("  ");
        }
    }
    println("");
    return 0;
}

int builtin_cd(char **argv, int argc) {
    if (argc < 2) {
        println("Usage: cd <dir>");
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

    struct Ext2DirEntry entries[4];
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
        println("Usage: mkdir <name>");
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


int builtin_cat(char **argv, int argc) {
    if (argc < 2) {
        println("Usage: cat <file>");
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
        println("Usage: rm <name>");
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

int builtin_cp(char **argv, int argc) {
    if (argc < 3) {
        println("Usage: cp <source> <dest>");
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
        println("Usage: mv <source> <dest>");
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

    struct Ext2DirEntry entries[32];
    struct EXT2DriverRequest req = {
        .name = name_buf,
        .name_len = len,
        .buffer_size = sizeof(entries),
        .buf = (uint8_t*)entries,
    };

    // Zero buffer
    for (int i = 0; i < 32; i++)
        entries[i].inode = 0;

    int8_t ret = syscall_readdir(&req);
    if (ret != 0) return;

    for (int i = 0; i < 32; i++) {
        if (entries[i].inode == 0) continue;
        
        // Skip . and ..
        if (entries[i].name[0] == '.' && 
            (entries[i].name_len == 1 || 
             (entries[i].name_len == 2 && entries[i].name[1] == '.')))
            continue;

        // Check if name matches target
        if (entries[i].name_len == target_len) {
            bool match = true;
            for (int j = 0; j < target_len; j++) {
                if (entries[i].name[j] != target[j]) {
                    match = false;
                    break;
                }
            }
            
            if (match) {
                // Print full path
                print(dir_path);
                if (dir_path[len - 1] != '/') print("/");
                for (int j = 0; j < entries[i].name_len; j++)
                    syscall_putchar(entries[i].name[j], 0x0F);
                println("");
            }
        }

        // Recurse into directories
        if (entries[i].file_type == 2) {
            char subdir[MAX_PATH_LEN];
            int pos = 0;
            for (int j = 0; j < len && pos < MAX_PATH_LEN - 1; j++)
                subdir[pos++] = dir_path[j];
            if (subdir[pos - 1] != '/' && pos < MAX_PATH_LEN - 1)
                subdir[pos++] = '/';
            for (int j = 0; j < entries[i].name_len && pos < MAX_PATH_LEN - 1; j++)
                subdir[pos++] = entries[i].name[j];
            subdir[pos] = '\0';
            
            find_recursive(subdir, target, target_len);
        }
    }
}

int builtin_find(char **argv, int argc) {
    if (argc < 2) {
        println("Usage: find <name>");
        return -1;
    }

    char *target = argv[1];
    int target_len = strlen_local(target);
    
    find_recursive("/", target, target_len);
    return 0;
}

int builtin_clear(char **argv, int argc) {
    syscall_clear_screen();
    return 0;
}

int builtin_grep(char **argv, int argc) {
    if (argc < 3) {
        println("Usage: grep <pattern> <file>");
        return -1;
    }

    char *pattern = argv[1];
    int pattern_len = strlen_local(pattern);
    
    char path[MAX_PATH_LEN];
    make_path(argv[2], path);

    // Read file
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

    // Search line by line
    uint32_t line_start = 0;
    for (uint32_t i = 0; i < req.buffer_size; i++) {
        if (shared_buffer[i] == '\n' || i == req.buffer_size - 1) {
            // Check if pattern is in this line
            uint32_t line_len = i - line_start;
            bool found = false;
            
            for (uint32_t j = line_start; j <= i - pattern_len + 1; j++) {
                bool match = true;
                for (int k = 0; k < pattern_len; k++) {
                    if (shared_buffer[j + k] != pattern[k]) {
                        match = false;
                        break;
                    }
                }
                if (match) {
                    found = true;
                    break;
                }
            }

            // Print line if pattern found
            if (found) {
                for (uint32_t j = line_start; j <= i; j++)
                    syscall_putchar(shared_buffer[j], 0x0F);
                if (shared_buffer[i] != '\n')
                    println("");
            }
            
            line_start = i + 1;
        }
    }

    return 0;
}


int run_command(char **argv, int argc) {
    if (argc == 0) return 0;

    if (strcmp_local(argv[0], "ls") == 0) return builtin_ls(argv, argc);
    if (strcmp_local(argv[0], "cd") == 0) return builtin_cd(argv, argc);
    if (strcmp_local(argv[0], "pwd") == 0) return builtin_pwd(argv, argc);
    if (strcmp_local(argv[0], "cat") == 0) return builtin_cat(argv, argc);
    if (strcmp_local(argv[0], "mkdir") == 0) return builtin_mkdir(argv, argc);
    if (strcmp_local(argv[0], "rm") == 0) return builtin_rm(argv, argc);
    if (strcmp_local(argv[0], "echo") == 0) return builtin_echo(argv, argc);
    if (strcmp_local(argv[0], "cp") == 0) return builtin_cp(argv, argc);
    if (strcmp_local(argv[0], "mv") == 0) return builtin_mv(argv, argc);
    if (strcmp_local(argv[0], "find") == 0) return builtin_find(argv, argc);
    if (strcmp_local(argv[0], "grep") == 0) return builtin_grep(argv, argc);
    if (strcmp_local(argv[0], "clear") == 0) return builtin_clear(argv, argc);
    
    if (strcmp_local(argv[0], "exit") == 0) {
        println("bye!");
        return 0;  // Fixed: added return
    }

    println("Unknown command");
    return -1;
}

void run_pipeline(char *line) {
    char *argv[8];
    int argc = 0;
    char *tok = line;

    while (*tok && argc < 8) {
        while (*tok == ' ') tok++;
        if (!*tok) break;
        argv[argc++] = tok;
        while (*tok && *tok != ' ') tok++;
        if (*tok) *tok++ = '\0';
    }

    run_command(argv, argc);
}
