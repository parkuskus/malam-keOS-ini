#include "command-shell.h"
#include <stdint.h>
#include <stdbool.h>

#define GRID_WIDTH 40
#define GRID_HEIGHT 15
#define MAX_SNAKE_LENGTH 100
#define INITIAL_LENGTH 4

#define DIR_UP 0
#define DIR_RIGHT 1
#define DIR_DOWN 2
#define DIR_LEFT 3

#define COLOR_SNAKE_HEAD 0x0A
#define COLOR_SNAKE_BODY 0x02
#define COLOR_FOOD 0x0C
#define COLOR_BORDER 0x09
#define COLOR_BG 0x00

typedef struct {
    uint8_t x;
    uint8_t y;
} Point;

static Point snake[MAX_SNAKE_LENGTH];
static uint16_t snake_length;
static uint8_t direction;
static uint8_t next_direction;
static Point food;
static bool game_over;
static uint32_t score;
static uint32_t tick_counter;
static uint32_t game_speed;
static uint32_t rand_seed = 12345;

static uint32_t rand(void) {
    rand_seed = rand_seed * 1103515245 + 12345;
    return (rand_seed / 65536) % 32768;
}

static void convert_score_to_string(char *str, uint32_t value, uint8_t *len) {
    uint8_t digits = 0;
    if (value == 0) {
        str[0] = '0';
        digits = 1;
    } else {
        uint32_t temp = value;
        while (temp > 0) {
            str[digits++] = '0' + (temp % 10);
            temp /= 10;
        }
        for (uint8_t i = 0; i < digits / 2; i++) {
            char t = str[i];
            str[i] = str[digits - 1 - i];
            str[digits - 1 - i] = t;
        }
    }
    *len = digits;
}

static void spawn_food(void) {
    bool valid;
    do {
        valid = true;
        food.x = rand() % GRID_WIDTH;
        food.y = rand() % GRID_HEIGHT;
        for (uint16_t i = 0; i < snake_length; i++) {
            if (snake[i].x == food.x && snake[i].y == food.y) {
                valid = false;
                break;
            }
        }
    } while (!valid);
}

static void init_game(void) {
    snake_length = INITIAL_LENGTH;
    direction = DIR_RIGHT;
    next_direction = DIR_RIGHT;
    game_over = false;
    score = 0;
    tick_counter = 0;
    game_speed = 500;
    
    uint8_t start_x = GRID_WIDTH / 2;
    uint8_t start_y = GRID_HEIGHT / 2;
    
    for (uint16_t i = 0; i < snake_length; i++) {
        snake[i].x = start_x - i;
        snake[i].y = start_y;
    }
    
    spawn_food();
}

static void draw_game(void) {
    syscall_clear_screen();
    
    syscall_puts("\n=== SNAKE ===  Score: ", 23, 0x0E);
    
    char score_str[10];
    uint8_t score_len;
    convert_score_to_string(score_str, score, &score_len);
    syscall_puts(score_str, score_len, 0x0F);
    syscall_puts("\n\n", 2, 0x00);
    
    syscall_putchar('+', COLOR_BORDER);
    for (uint8_t i = 0; i < GRID_WIDTH; i++) {
        syscall_putchar('-', COLOR_BORDER);
    }
    syscall_puts("+\n", 2, COLOR_BORDER);
    
    for (uint8_t y = 0; y < GRID_HEIGHT; y++) {
        syscall_putchar('|', COLOR_BORDER);
        
        for (uint8_t x = 0; x < GRID_WIDTH; x++) {
            char c = ' ';
            uint8_t color = COLOR_BG;
            
            if (x == food.x && y == food.y) {
                c = '*';
                color = COLOR_FOOD;
            } else {
                for (uint16_t i = 0; i < snake_length; i++) {
                    if (snake[i].x == x && snake[i].y == y) {
                        c = (i == 0) ? '@' : 'o';
                        color = (i == 0) ? COLOR_SNAKE_HEAD : COLOR_SNAKE_BODY;
                        break;
                    }
                }
            }
            
            syscall_putchar(c, color);
        }
        
        syscall_puts("|\n", 2, COLOR_BORDER);
    }
    
    syscall_putchar('+', COLOR_BORDER);
    for (uint8_t i = 0; i < GRID_WIDTH; i++) {
        syscall_putchar('-', COLOR_BORDER);
    }
    syscall_puts("+\n", 2, COLOR_BORDER);
    
    syscall_puts("\nWASD=move  Q=quit\n", 19, 0x07);
}

static void update_game(void) {
    if (game_over) return;
    
    if ((direction == DIR_UP && next_direction != DIR_DOWN) ||
        (direction == DIR_DOWN && next_direction != DIR_UP) ||
        (direction == DIR_LEFT && next_direction != DIR_RIGHT) ||
        (direction == DIR_RIGHT && next_direction != DIR_LEFT)) {
        direction = next_direction;
    }
    
    Point new_head = snake[0];
    
    switch (direction) {
        case DIR_UP:
            new_head.y = (new_head.y == 0) ? GRID_HEIGHT - 1 : new_head.y - 1;
            break;
        case DIR_DOWN:
            new_head.y = (new_head.y == GRID_HEIGHT - 1) ? 0 : new_head.y + 1;
            break;
        case DIR_LEFT:
            new_head.x = (new_head.x == 0) ? GRID_WIDTH - 1 : new_head.x - 1;
            break;
        case DIR_RIGHT:
            new_head.x = (new_head.x == GRID_WIDTH - 1) ? 0 : new_head.x + 1;
            break;
    }
    
    for (uint16_t i = 0; i < snake_length; i++) {
        if (snake[i].x == new_head.x && snake[i].y == new_head.y) {
            game_over = true;
            return;
        }
    }
    
    bool ate_food = (new_head.x == food.x && new_head.y == food.y);
    
    if (ate_food) {
        score += 10;
        if (snake_length < MAX_SNAKE_LENGTH) {
            snake_length++;
        }
        spawn_food();
        if (game_speed > 100) {
            game_speed -= 50;
        }
    }
    
    for (uint16_t i = snake_length - 1; i > 0; i--) {
        snake[i] = snake[i - 1];
    }
    snake[0] = new_head;
}

int main(void) {
    init_game();
    draw_game();
    
    while (!game_over) {
        for (volatile uint32_t i = 0; i < 1000; i++);
        
        char c = syscall_getchar_nonblock();
        
        if (c != 0) {
            if (c == 'w' || c == 'W') {
                next_direction = DIR_UP;
            } else if (c == 's' || c == 'S') {
                next_direction = DIR_DOWN;
            } else if (c == 'a' || c == 'A') {
                next_direction = DIR_LEFT;
            } else if (c == 'd' || c == 'D') {
                next_direction = DIR_RIGHT;
            } else if (c == 'q' || c == 'Q') {
                game_over = true;
                break;
            }
        }
        
        tick_counter++;
        if (tick_counter >= game_speed) {
            tick_counter = 0;
            update_game();
            draw_game();
        }
        
        syscall_yield();
    }
    
    syscall_clear_screen();
    syscall_puts("\n\nGAME OVER!\n", 13, 0x0C);
    syscall_puts("Final Score: ", 13, 0x0F);
    
    char score_str[10];
    uint8_t score_len;
    convert_score_to_string(score_str, score, &score_len);
    syscall_puts(score_str, score_len, 0x0F);
    syscall_puts("\n\nPress any key to exit...\n", 26, 0x07);
    
    syscall_getchar();
    
    return 0;
}
