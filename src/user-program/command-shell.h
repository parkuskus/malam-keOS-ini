#ifndef COMMAND_SHELL_H
#define COMMAND_SHELL_H

#include <stdint.h>

#define MAX_PATH_LEN 256

void syscall(uint32_t eax, uint32_t ebx, uint32_t ecx, uint32_t edx);
/* Updated syscall wrappers */
int8_t syscall_read(struct EXT2DriverRequest *req);
int8_t syscall_readdir(struct EXT2DriverRequest *req);
int8_t syscall_writefile(struct EXT2DriverRequest *req);
int8_t syscall_delete(struct EXT2DriverRequest *req);
void syscall_get_keyboard_buffer(char *buf);
char syscall_getchar(void);
void syscall_putchar(char c, uint32_t color);
void syscall_puts(const char *s, uint32_t len, uint32_t color);
void syscall_clear_screen(void);

/* ======== User I/O utilities ======== */
void user_puts(const char *s);
void user_putln(const char *s);

int strcmp_local(const char *a, const char *b);

int strlen_local(const char *s);

void strcpy_local(char *dst, const char *src) ;

void strcat_local(char *dst, const char *src);

int read_line(char *buf, int maxlen);

extern char cwd[MAX_PATH_LEN];

void run_pipeline(char *line);   // handles pipelines (| split)
int run_command(char **argv, int argc);  // handles single command

// Optionally expose builtins individually
int builtin_ls(char **argv, int argc);
int builtin_cd(char **argv, int argc);
int builtin_cat(char **argv, int argc);
int builtin_grep(char **argv, int argc);
int builtin_mkdir(char **argv, int argc);
int builtin_cp(char **argv, int argc);
int builtin_rm(char **argv, int argc);
int builtin_mv(char **argv, int argc);
int builtin_find(char **argv, int argc);
int builtin_clear(char **argv, int argc);


#endif
