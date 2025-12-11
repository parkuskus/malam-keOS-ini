#ifndef _ENVIRONMENT_H
#define _ENVIRONMENT_H

#include <stdint.h>
#include <stdbool.h>

#define MAX_PATH_ENTRIES 8
#define MAX_PATH_LENGTH 256
#define ENV_FILE_PATH "/etc/environment"

struct EnvironmentVariables {
    char path_entries[MAX_PATH_ENTRIES][MAX_PATH_LENGTH];
    uint8_t path_count;
};

// Global environment (shared across all processes)
extern struct EnvironmentVariables global_env;

// Initialize environment (load from file or set defaults)
void env_init(void);

// Add directory to PATH
bool env_add_to_path(const char *dir);

// Remove directory from PATH
bool env_remove_from_path(const char *dir);

// Search for executable in PATH
bool env_find_in_path(const char *name, char *full_path_out);

// Save environment to persistent storage
bool env_save(void);

// Load environment from persistent storage
bool env_load(void);

// Get PATH as string (for display)
void env_get_path_string(char *buffer, uint32_t max_len);

#endif
