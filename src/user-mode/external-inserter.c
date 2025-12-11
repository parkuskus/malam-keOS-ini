#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>

#include "header/filesystem/ext2.h"
#include "header/driver/disk.h"
#include "header/stdlib/string.h"

// Global variable
uint8_t *image_storage;
uint8_t *file_buffer;
uint8_t *read_buffer;

// Emulasi fungsi baca/tulis blok (simulasi disk)
void read_blocks(void *ptr, uint32_t logical_block_address, uint8_t block_count)
{
    for (int i = 0; i < block_count; i++)
    {
        memcpy(
            (uint8_t *)ptr + FS_BLOCK_SIZE * i,
            image_storage + FS_BLOCK_SIZE * (logical_block_address + i),
            FS_BLOCK_SIZE);
    }
}

void write_blocks(const void *ptr, uint32_t logical_block_address, uint8_t block_count)
{
    for (int i = 0; i < block_count; i++)
    {
        memcpy(
            image_storage + FS_BLOCK_SIZE * (logical_block_address + i),
            (uint8_t *)ptr + FS_BLOCK_SIZE * i,
            FS_BLOCK_SIZE);
    }
}

bool disk_read_blocks(void *buf, uint32_t lba, uint8_t count)
{
    // Gantikan pembacaan disk ke buffer memory image_storage
    memcpy(buf, image_storage + (lba * 512), 512 * count);
    return true;
}

bool disk_write_blocks(const void *buf, uint32_t lba, uint8_t count)
{
    // Gantikan penulisan disk ke buffer memory image_storage
    memcpy(image_storage + (lba * 512), buf, 512 * count);
    return true;
}

int main(int argc, char *argv[])
{
    if (argc < 2)
    {
        fprintf(stderr, "Usage: ./inserter <file_to_insert> [destination_path] [storage.bin]\n");
        fprintf(stderr, "  file_to_insert: Path to binary file (e.g., bin/shell)\n");
        fprintf(stderr, "  destination_path: Optional. Path in filesystem (e.g., /bin/shell). Default: /<filename>\n");
        fprintf(stderr, "  storage.bin: Optional. Disk image file. Default: bin/disk.img\n");
        exit(1);
    }

    // Alokasi buffer 16 MiB untuk image dan file
    image_storage = malloc(16 * 1024 * 1024);
    file_buffer = malloc(16 * 1024 * 1024);
    read_buffer = malloc(16 * 1024 * 1024);

    // Alokasi buffer 16 MiB untuk image dan file
    image_storage = malloc(16 * 1024 * 1024);
    file_buffer = malloc(16 * 1024 * 1024);
    read_buffer = malloc(16 * 1024 * 1024);

    // Determine storage file path
    const char *storage_path = (argc >= 4) ? argv[3] : "bin/disk.img";

    // Baca image disk ke memori
    FILE *fptr = fopen(storage_path, "rb");
    if (!fptr)
    {
        perror("Error opening storage file");
        exit(1);
    }
    fread(image_storage, 16 * 1024 * 1024, 1, fptr);
    fclose(fptr);

    // Baca file target ke memori
    FILE *fptr_target = fopen(argv[1], "rb");
    size_t filesize = 0;
    if (!fptr_target)
    {
        perror("Error opening target file");
        exit(1);
    }
    else
    {
        fseek(fptr_target, 0, SEEK_END);
        filesize = ftell(fptr_target);
        fseek(fptr_target, 0, SEEK_SET);
        fread(file_buffer, 1, filesize, fptr_target);
        fclose(fptr_target);
    }

    printf("Source file: %s\n", argv[1]);
    printf("File size  : %ld bytes\n", filesize);

    // Determine destination path in filesystem
    const char *dest_path;
    char full_path_buffer[256];
    if (argc >= 3) {
        dest_path = argv[2];
    } else {
        // Extract filename from source path
        const char *filename = strrchr(argv[1], '/');
        if (filename) {
            filename++; // Skip the '/'
        } else {
            filename = argv[1];
        }
        dest_path = filename;
    }
    
    // Ensure path starts with '/' for API consistency
    if (dest_path[0] != '/') {
        snprintf(full_path_buffer, sizeof(full_path_buffer), "/%s", dest_path);
        dest_path = full_path_buffer;
    }
    
    printf("Destination: %s\n", dest_path);

    // Inisialisasi EXT2 dengan fungsi blok emulator
    initialize_filesystem_ext2(32768, 1024);

    // Create /bin directory if destination is in /bin
    if (strncmp(dest_path, "/bin/", 5) == 0) {
        printf("Creating /bin directory...\n");
        ext2_create_dir("/bin");
    }

    // Use ext2_write_file API instead of old DriverRequest
    printf("Writing file to filesystem...\n");
    
    // Delete old file if exists
    ext2_delete(dest_path);
    
    // Create and write new file
    if (!ext2_create_file(dest_path)) {
        printf("✗ Error: Failed to create file\n");
        goto cleanup;
    }
    
    if (!ext2_write_file(dest_path, file_buffer, filesize, 0)) {
        printf("✗ Error: Failed to write file data\n");
        goto cleanup;
    }
    
    printf("✔ Write success\n");

cleanup:
    // Simpan hasil image kembali ke file storage
    fptr = fopen(storage_path, "wb");
    fwrite(image_storage, 16 * 1024 * 1024, 1, fptr);
    fclose(fptr);

    printf("Done writing image.\n");
    
    free(image_storage);
    free(file_buffer);
    free(read_buffer);
    
    return 0;
}
