# Compiler & linker for Apple Silicon
ASM = nasm
LIN = ld.lld
CC = clang
ISO = mkisofs

# Directory
SOURCE_FOLDER = src
OUTPUT_FOLDER = bin
KIT_FOLDER = .kit
ISO_NAME = OS2025

# Flags
WARNING_CFLAG = -Wall -Wextra -Werror
DEBUG_CFLAG = -fshort-wchar -g
STRIP_CFLAG = -nostdlib -fno-stack-protector -nodefaultlibs -ffreestanding -mno-sse -mno-avx
TARGET_CFLAG = --target=i386-elf -m32
CFLAGS = $(DEBUG_CFLAG) $(WARNING_CFLAG) $(STRIP_CFLAG) $(TARGET_CFLAG) -c -I$(SOURCE_FOLDER)
AFLAGS = -f elf32 -g -F dwarf
LFLAGS = -T $(SOURCE_FOLDER)/linker.ld --oformat elf32-i386


# Auto-detect all C files in src and its subdirectories
C_SOURCES = $(shell find $(SOURCE_FOLDER) -name '*.c')
C_OBJECTS = $(patsubst $(SOURCE_FOLDER)/%.c, $(OUTPUT_FOLDER)/%.o, $(C_SOURCES))

# Auto-detect all C files in .kit folder
# KIT_C_SOURCES = $(shell find $(KIT_FOLDER) -name '*.c' 2>/dev/null)
# KIT_C_OBJECTS = $(patsubst $(KIT_FOLDER)/%.c, $(OUTPUT_FOLDER)/kit_%.o, $(KIT_C_SOURCES))

# Assembly files from src folder (both .s and .S extensions)
ASM_SOURCES = $(shell find $(SOURCE_FOLDER) -name '*.s' -o -name '*.S' 2>/dev/null)
ASM_OBJECTS = $(patsubst $(SOURCE_FOLDER)/%.s, $(OUTPUT_FOLDER)/%.o, $(patsubst $(SOURCE_FOLDER)/%.S, $(OUTPUT_FOLDER)/%.o, $(ASM_SOURCES)))

# All objects
ALL_OBJECTS = $(ASM_OBJECTS) $(C_OBJECTS)

.PHONY: all build clean run iso kernel

run: all
	@qemu-system-i386 -cdrom $(OUTPUT_FOLDER)/$(ISO_NAME).iso

all: build

build: iso

clean:
	rm -rf $(OUTPUT_FOLDER)/*.o $(OUTPUT_FOLDER)/*.iso $(OUTPUT_FOLDER)/kernel
	find $(OUTPUT_FOLDER) -name '*.o' -delete 2>/dev/null || true

# Create necessary directories
$(OUTPUT_FOLDER):
	@mkdir -p $(OUTPUT_FOLDER)

# Compile assembly files
$(OUTPUT_FOLDER)/%.o: $(SOURCE_FOLDER)/%.s | $(OUTPUT_FOLDER)
	@mkdir -p $(dir $@)
	@echo "Assembling $<..."
	@$(ASM) $(AFLAGS) $< -o $@

# Compile C files from src
$(OUTPUT_FOLDER)/%.o: $(SOURCE_FOLDER)/%.c | $(OUTPUT_FOLDER)
	@mkdir -p $(dir $@)
	@echo "Compiling $<..."
	@$(CC) $(CFLAGS) $< -o $@

# Compile C files from .kit folder
$(OUTPUT_FOLDER)/kit_%.o: $(KIT_FOLDER)/%.c | $(OUTPUT_FOLDER)
	@mkdir -p $(dir $@)
	@echo "Compiling $<..."
	@$(CC) $(CFLAGS) $< -o $@

kernel: $(ALL_OBJECTS)
	@echo "Linking object files and generating elf32..."
	@$(LIN) $(LFLAGS) $(ALL_OBJECTS) -o $(OUTPUT_FOLDER)/kernel
	@echo "Kernel built successfully!"

iso: kernel
	@echo "Creating ISO image..."
	@mkdir -p $(OUTPUT_FOLDER)/iso/boot/grub
	@cp $(OUTPUT_FOLDER)/kernel $(OUTPUT_FOLDER)/iso/boot/
	@cp other/grub1 $(OUTPUT_FOLDER)/iso/boot/grub/
	@cp $(SOURCE_FOLDER)/menu.lst $(OUTPUT_FOLDER)/iso/boot/grub/
	@$(ISO) -R \
		-b boot/grub/grub1 \
		-no-emul-boot \
		-boot-load-size 4 \
		-A os \
		-input-charset utf8 \
		-quiet \
		-boot-info-table \
		-o $(OUTPUT_FOLDER)/$(ISO_NAME).iso \
		$(OUTPUT_FOLDER)/iso
	@rm -r $(OUTPUT_FOLDER)/iso/
	@echo "ISO image created: $(OUTPUT_FOLDER)/$(ISO_NAME).iso"
