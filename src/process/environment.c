#include "header/process/environment.h"
#include "header/stdlib/string.h"
#include "header/filesystem/ext2.h"

struct EnvironmentVariables global_env;

void env_init(void) {
    // Try to load from file
    if (!env_load()) {
        // If loading fails, set default PATH
        global_env.path_count = 0;
        
        // Add default /bin directory
        env_add_to_path("/bin");
        
        // Save the default
        env_save();
    }
}

bool env_add_to_path(const char *dir) {
    if (global_env.path_count >= MAX_PATH_ENTRIES) {
        return false; // PATH is full
    }
    
    // Check if directory already exists in PATH
    for (uint8_t i = 0; i < global_env.path_count; i++) {
        if (strcmp(global_env.path_entries[i], dir) == 0) {
            return false; // Already in PATH
        }
    }
    
    // Add to PATH
    strcpy(global_env.path_entries[global_env.path_count], dir);
    global_env.path_count++;
    
    return true;
}

bool env_remove_from_path(const char *dir) {
    // Find the directory in PATH
    int8_t index = -1;
    for (uint8_t i = 0; i < global_env.path_count; i++) {
        if (strcmp(global_env.path_entries[i], dir) == 0) {
            index = i;
            break;
        }
    }
    
    if (index == -1) {
        return false; // Not found
    }
    
    // Shift remaining entries
    for (uint8_t i = index; i < global_env.path_count - 1; i++) {
        strcpy(global_env.path_entries[i], global_env.path_entries[i + 1]);
    }
    
    global_env.path_count--;
    return true;
}

bool env_find_in_path(const char *name, char *full_path_out) {
    char test_path[MAX_PATH_LENGTH];
    
    // Try each directory in PATH
    for (uint8_t i = 0; i < global_env.path_count; i++) {
        // Construct full path
        strcpy(test_path, global_env.path_entries[i]);
        
        // Add slash if needed (unless it's just "/")
        uint32_t len = strlen(test_path);
        if (len > 1 || (len == 1 && test_path[0] != '/')) {
            if (test_path[len - 1] != '/') {
                test_path[len] = '/';
                test_path[len + 1] = '\0';
            }
        }
        
        // Append filename
        strcat(test_path, name);
        
        // Check if file exists using resolve_path_to_inode
        int inode = resolve_path_to_inode(test_path);
        if (inode > 0) {
            // File found!
            strcpy(full_path_out, test_path);
            return true;
        }
    }
    
    return false;
}

bool env_save(void) {
    // Save environment to file
    char buffer[1024];
    uint32_t offset = 0;
    
    // Format: PATH=dir1:dir2:dir3
    strcpy(buffer, "PATH=");
    offset = 5;
    
    for (uint8_t i = 0; i < global_env.path_count; i++) {
        if (i > 0) {
            buffer[offset++] = ':';
        }
        strcpy(buffer + offset, global_env.path_entries[i]);
        offset += strlen(global_env.path_entries[i]);
    }
    buffer[offset++] = '\n';
    buffer[offset] = '\0';
    
    // Create /etc directory if it doesn't exist
    ext2_create_dir("/etc");
    
    // Delete old environment file if exists (ignore errors)
    ext2_delete("/etc/environment");
    
    // Create and write new file
    if (!ext2_create_file("/etc/environment")) {
        return false;
    }
    
    if (!ext2_write_file("/etc/environment", buffer, offset, 0)) {
        return false;
    }
    
    return true;
}

bool env_load(void) {
    char buffer[1024];
    
    // Try to read the file
    int bytes_read = ext2_read_file("/etc/environment", buffer, sizeof(buffer) - 1, 0);
    
    if (bytes_read <= 0) {
        return false; // File doesn't exist or read error
    }
    
    buffer[bytes_read] = '\0';
    
    // Parse: PATH=dir1:dir2:dir3
    global_env.path_count = 0;
    
    // Find "PATH="
    char *path_start = buffer;
    while (*path_start && *path_start != '=') {
        path_start++;
    }
    
    if (*path_start != '=') {
        return false;
    }
    
    path_start++; // Skip '='
    
    // Parse each directory
    char *current = path_start;
    char temp[MAX_PATH_LENGTH];
    uint32_t temp_idx = 0;
    
    while (*current && *current != '\n' && global_env.path_count < MAX_PATH_ENTRIES) {
        if (*current == ':') {
            // End of one directory
            temp[temp_idx] = '\0';
            strcpy(global_env.path_entries[global_env.path_count], temp);
            global_env.path_count++;
            temp_idx = 0;
        } else {
            temp[temp_idx++] = *current;
        }
        current++;
    }
    
    // Add last directory if any
    if (temp_idx > 0 && global_env.path_count < MAX_PATH_ENTRIES) {
        temp[temp_idx] = '\0';
        strcpy(global_env.path_entries[global_env.path_count], temp);
        global_env.path_count++;
    }
    
    return true;
}

void env_get_path_string(char *buffer, uint32_t max_len) {
    uint32_t offset = 0;
    
    for (uint8_t i = 0; i < global_env.path_count && offset < max_len - 1; i++) {
        if (i > 0) {
            buffer[offset++] = ':';
        }
        
        uint32_t len = strlen(global_env.path_entries[i]);
        if (offset + len >= max_len - 1) {
            break;
        }
        
        strcpy(buffer + offset, global_env.path_entries[i]);
        offset += len;
    }
    
    buffer[offset] = '\0';
}
