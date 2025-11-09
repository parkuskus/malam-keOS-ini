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
    if (argc < 4)
    {
        fprintf(stderr, "Usage: ./inserter <file_to_insert> <parent_inode> <storage.bin>\n");
        exit(1);
    }

    // Alokasi buffer 4 MiB untuk image dan file
    image_storage = malloc(4 * 1024 * 1024);
    file_buffer = malloc(4 * 1024 * 1024);
    read_buffer = malloc(4 * 1024 * 1024);

    // Baca image disk ke memori
    FILE *fptr = fopen(argv[3], "rb");
    if (!fptr)
    {
        perror("Error opening storage file");
        exit(1);
    }
    fread(image_storage, 4 * 1024 * 1024, 1, fptr);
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

    printf("Filename : %s\n", argv[1]);
    printf("Filesize : %ld bytes\n", filesize);

    // Inisialisasi EXT2 dengan fungsi blok emulator
    // Catatan: kalau versi ext2.c kamu masih pakai (uint32_t, uint32_t),
    // ubah signature-nya agar sesuai versi host ini
    initialize_filesystem_ext2(32768, 1024); // misal total blok 32768, inode 1024

    struct EXT2DriverRequest request;
    struct EXT2DriverRequest reqread;
    bool is_replace = false;

    uint8_t filename_length = strlen(argv[1]);
    request.buf = file_buffer;
    request.buffer_size = filesize;
    request.name = argv[1];
    request.name_len = filename_length;
    request.is_directory = false;
    sscanf(argv[2], "%u", &request.parent_inode);

    // Baca dulu untuk cek duplikat
    reqread = request;
    reqread.buf = read_buffer;
    int retcode = read(&reqread);
    if (retcode == 0)
    {
        bool same = true;
        for (uint32_t i = 0; i < filesize; i++)
        {
            if (read_buffer[i] != file_buffer[i])
            {
                same = false;
                break;
            }
        }
        printf(same ? "File already identical in image.\n" : "File exists but different content.\n");
        if (!same)
            is_replace = true;
    }

    // Tulis file baru
    retcode = write(&request);

    // If file exists (retcode == 1), try to replace it
    if (retcode == 1) {
        printf("File exists, attempting to replace...\n");
        
        // Try to delete first
        int del_ret = delete(&request);
        if (del_ret != 0) {
            printf("Error: Failed to delete existing file (code %d)\n", del_ret);
        } else {
            printf("Old file deleted, writing new one...\n");
            retcode = write(&request);
        }
    }

    // Check final result
    if (retcode == 0)
        puts("✔ Write success");
    else if (retcode == 1)
        puts("✗ Error: File/folder name already exists");
    else if (retcode == 2)
        puts("✗ Error: Invalid parent node index");
    else if (retcode == 3)
        puts("✗ Error: File not found");
    else if (retcode == -1)
        puts("✗ Error: General filesystem error");
    else
        printf("✗ Error: Unknown error (code %d)\n", retcode);


    // Simpan hasil image kembali ke file storage
    fptr = fopen(argv[3], "wb");
    fwrite(image_storage, 4 * 1024 * 1024, 1, fptr);
    fclose(fptr);

    printf("Done writing image.\n");
    return 0;
}
