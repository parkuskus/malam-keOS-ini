#ifndef COMMAND_SHELL_H
#define COMMAND_SHELL_H

#include <stdint.h>
#include "header/filesystem/ext2.h"

#define MAX_PATH_LEN 256

void syscall(uint32_t eax, uint32_t ebx, uint32_t ecx, uint32_t edx);
// CMOS syscall helper: read 6 bytes (sec,min,hour,day,month,year) into user buffer
void syscall_read_cmos(void *buf);
// Draw null-terminated text at absolute framebuffer location (row,col)
void syscall_draw_text_at(const char *text, uint32_t row, uint32_t col);
// Yield the CPU to scheduler (user wrapper)
void syscall_yield(void);
/* Updated syscall wrappers */
int8_t syscall_read(struct EXT2DriverRequest *req);
int8_t syscall_readdir(struct EXT2DriverRequest *req);
int8_t syscall_writefile(struct EXT2DriverRequest *req);
int8_t syscall_delete(struct EXT2DriverRequest *req);
void syscall_get_keyboard_buffer(char *buf);
char syscall_getchar(void);
char syscall_getchar_nonblock(void);
void syscall_putchar(char c, uint32_t color);
void syscall_puts(const char *s, uint32_t len, uint32_t color);
void syscall_puts_bg(const char *s, uint32_t len, uint32_t fg_color, uint32_t bg_color);
void syscall_puts_slow(const char *s, uint32_t len, uint32_t color);
void syscall_clear_screen(void);

/* Speaker syscalls */
void syscall_speaker_play(uint32_t frequency);
void syscall_speaker_stop(void);
void syscall_speaker_beep(uint32_t frequency, uint32_t duration_ms);

/* ======== User I/O utilities ======== */
void user_puts(const char *s);
void user_puts_color(const char *s, uint8_t color);
void user_putln(const char *s);
void println_color(const char *s, uint8_t color);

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
int builtin_write(char **argv, int argc);


#endif
