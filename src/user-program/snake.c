#include "command-shell.h"
#include <stdint.h>
#include <stdbool.h>

#define GRID_WIDTH 40
#define GRID_HEIGHT 15
#define MAX_SNAKE_LENGTH 100  // Much smaller
#define INITIAL_LENGTH 4

#define DIR_UP 0
#define DIR_RIGHT 1
#define DIR_DOWN 2
#define DIR_LEFT 3

#define COLOR_SNAKE_HEAD 0x0A  // Bright green
#define COLOR_SNAKE_BODY 0x02  // Dark green
#define COLOR_FOOD 0x0C        // Bright red
#define COLOR_BORDER 0x09      // Bright blue
#define COLOR_BG 0x00          // Black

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

// Simple pseudo-random number generator
static uint32_t rand_seed = 12345;

static uint32_t rand(void) {
    rand_seed = rand_seed * 1103515245 + 12345;
    return (rand_seed / 65536) % 32768;
}
    // Draw title and score
    syscall_puts("=== SNAKE GAME ===  Score: ", 27, 0x0E);
    
    // Convert score to string
    char score_str[10];
    uint32_t temp_score = score;
    uint8_t digits = 0;
    
    if (temp_score == 0) {
        score_str[0] = '0';
        digits = 1;
    } else {
        while (temp_score > 0) {
            score_str[digits++] = '0' + (temp_score % 10);
            temp_score /= 10;
        }
        // Reverse digits
        for (uint8_t i = 0; i < digits / 2; i++) {
            char tmp = score_str[i];
            score_str[i] = score_str[digits - 1 - i];
            score_str[digits - 1 - i] = tmp;
        }
    }
    syscall_puts(score_str, digits, 0x0F);
    syscall_putchar('\n', 0x00);
    
    // Draw grid
    char grid[GRID_HEIGHT][GRID_WIDTH + 3];
    
    // Initialize grid with empty spaces
    for (uint8_t y = 0; y < GRID_HEIGHT; y++) {
        grid[y][0] = '|';
        for (uint8_t x = 0; x < GRID_WIDTH; x++) {
            grid[y][x + 1] = ' ';
        }
        grid[y][GRID_WIDTH + 1] = '|';
        grid[y][GRID_WIDTH + 2] = '\0';
    }
    
    // Draw food
    grid[food.y][food.x + 1] = '*';
    
    // Draw snake
    for (uint16_t i = 0; i < snake_length; i++) {
        if (i == 0) {
            grid[snake[i].y][snake[i].x + 1] = '@';  // Head
        } else {
            grid[snake[i].y][snake[i].x + 1] = 'o';  // Body
        }
    }
    
    // Top border
    syscall_putchar('+', COLOR_BORDER);
    for (uint8_t i = 0; i < GRID_WIDTH; i++) {
        syscall_putchar('-', COLOR_BORDER);
    }
    syscall_putchar('+', COLOR_BORDER);
    syscall_putchar('\n', COLOR_BG);
    
    // Draw grid rows
    for (uint8_t y = 0; y < GRID_HEIGHT; y++) {
        for (uint8_t x = 0; x < GRID_WIDTH + 2; x++) {
            char c = grid[y][x];
            uint8_t color = COLOR_BORDER;
            
            if (c == '@') {
                color = COLOR_SNAKE_HEAD;
            } else if (c == 'o') {
                color = COLOR_SNAKE_BODY;
            } else if (c == '*') {
                color = COLOR_FOOD;
            } else if (c == ' ') {
                color = COLOR_BG;
            }
            
            syscall_putchar(c, color);
        }
        syscall_putchar('\n', COLOR_BG);
    }
    
    // Bottom border
    syscall_putchar('+', COLOR_BORDER);
    for (uint8_t i = 0; i < GRID_WIDTH; i++) {
        syscall_putchar('-', COLOR_BORDER);
    }
    syscall_putchar('+', COLOR_BORDER);
    syscall_putchar('\n', COLOR_BG);
    
    // Instructions
    syscall_puts("WASD=move Q=quit", 16, 0x07);
    syscall_putchar('\n', COLOR_BG);
}

static void spawn_food(void) {
    bool valid;
    
    do {
        valid = true;
        food.x = rand() % GRID_WIDTH;
        food.y = rand() % GRID_HEIGHT;
        
        // Check if food spawned on snake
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
    game_speed = 50000;  // Number of iterations before update (adjust for speed)
    
    // Initialize snake in the middle
    uint8_t start_x = GRID_WIDTH / 2;
    uint8_t start_y = GRID_HEIGHT / 2;
    
    for (uint16_t i = 0; i < snake_length; i++) {
        snake[i].x = start_x - i;
        snake[i].y = start_y;
    }
    
    spawn_food();
}

static void update_game(void) {
    if (game_over) return;
    
    // Update direction (can't reverse)
    if ((direction == DIR_UP && next_direction != DIR_DOWN) ||
        (direction == DIR_DOWN && next_direction != DIR_UP) ||
        (direction == DIR_LEFT && next_direction != DIR_RIGHT) ||
        (direction == DIR_RIGHT && next_direction != DIR_LEFT)) {
        direction = next_direction;
    }
    
    // Calculate new head position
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
    
    // Check self-collision
    for (uint16_t i = 0; i < snake_length; i++) {
        if (snake[i].x == new_head.x && snake[i].y == new_head.y) {
            game_over = true;
            return;
        }
    }
    
    // Check food collision
    bool ate_food = (new_head.x == food.x && new_head.y == food.y);
    
    if (ate_food) {
        score += 10;
        if (snake_length < MAX_SNAKE_LENGTH) {
            snake_length++;
        }
        spawn_food();
        
        // Increase speed slightly
        if (game_speed > 10000) {
            game_speed -= 2000;
        }
    }
    
    // Move snake
    for (uint16_t i = snake_length - 1; i > 0; i--) {
        snake[i] = snake[i - 1];
    }
    snake[0] = new_head;
}

int main(void) {
    // Minimal test - just print and wait
    syscall_puts("Snake: Starting...", 18, 0x0F);
    syscall_putchar('\n', 0x00);
    syscall_puts("Press Q to quit", 15, 0x0E);
    syscall_putchar('\n', 0x00);
    
    // Simple loop waiting for Q
    while (1) {
        char c = syscall_getchar_nonblock();
        if (c == 'q' || c == 'Q') {
            syscall_puts("Quitting...", 11, 0x0C);
            syscall_putchar('\n', 0x00);
            return 0;
        }
        
        // Show we're alive
        if (c != 0) {
            syscall_puts("You pressed: ", 13, 0x07);
            syscall_putchar(c, 0x0F);
            syscall_putchar('\n', 0x00);
        }
        
        // Delay and yield
        for (volatile uint32_t i = 0; i < 10000; i++);
        syscall_yield();
    }
    
    return 0;
}
