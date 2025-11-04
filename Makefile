# ==== TOOLCHAIN (host gcc 32-bit). Kalau pakai cross, ganti CC/LD ke i386-elf-* dan hapus -m32
CC   := gcc
AS   := nasm
LD   := ld

# ==== PATHS
SRC  := src
BIN  := bin
ISO  := $(BIN)/iso
GRUB := $(ISO)/boot/grub

# ==== FLAGS
CFLAGS := -m32 -ffreestanding -fshort-wchar -g -nostdlib -fno-builtin -fno-stack-protector \
          -nostartfiles -nodefaultlibs -Wall -Wextra -Werror -Isrc -Iheader
AFLAGS := -f elf32 -g -F dwarf
LFLAGS := -m elf_i386 -T $(SRC)/linker.ld

# ==== FILES
KERNEL_ELF := $(BIN)/kernel
ISO_FILE   := $(BIN)/OS2025.iso
DISK_IMG   := $(BIN)/disk.img  # HDD image untuk test driver disk

# ==== OBJECTS
OBJS := \
	$(BIN)/kernel.o \
	$(BIN)/kernel-entrypoint.o \
	$(BIN)/cpu/gdt.o \
	$(BIN)/cpu/portio.o \
	$(BIN)/text/framebuffer.o \
	$(BIN)/idt.o \
	$(BIN)/interrupt.o \
	$(BIN)/intsetup.o \
	$(BIN)/keyboard.o \
	$(BIN)/driver/disk.o \
	$(BIN)/filesystem/ext2.o \
	$(BIN)/memory/paging.o

# ==== PHONY
.PHONY: build just-build run iso clean dirs disk inserter

# VSCode biasanya panggil "build". Ini akan build & RUN qemu.
build: run

# Build tanpa run (kalau butuh)
just-build: iso
	@echo "Build selesai: $(ISO_FILE)"

# Jalankan QEMU
run: iso disk
	qemu-system-i386 -cdrom $(ISO_FILE) -drive file=$(strip $(DISK_IMG)),format=raw,if=ide,media=disk

# Buat ISO bootable
iso: $(KERNEL_ELF) $(SRC)/menu.lst other/grub1 | dirs
	cp $(BIN)/kernel    $(ISO)/boot/
	cp other/grub1     $(GRUB)/
	cp $(SRC)/menu.lst $(GRUB)/
	@if command -v genisoimage >/dev/null 2>&1; then \
	  genisoimage -R -b boot/grub/grub1 -no-emul-boot -boot-load-size 4 \
	    -A os -input-charset utf8 -quiet -boot-info-table \
	    -o $(ISO_FILE) $(ISO); \
	elif command -v mkisofs >/dev/null 2>&1; then \
	  mkisofs -R -b boot/grub/grub1 -no-emul-boot -boot-load-size 4 \
	    -A os -input-charset utf8 -quiet -boot-info-table \
	    -o $(ISO_FILE) $(ISO); \
	else \
	  echo "ERROR: genisoimage/mkisofs tidak ditemukan"; exit 1; \
	fi
	@echo "ISO dibuat: $(ISO_FILE)"

# Link kernel ELF
$(KERNEL_ELF): $(OBJS) | dirs
	$(LD) $(LFLAGS) $(OBJS) -o $(KERNEL_ELF)
	@echo "✔ Linked -> $(KERNEL_ELF)"

# ==== Compile & Assemble rules
$(BIN)/%.o: $(SRC)/%.c | dirs
	$(CC) $(CFLAGS) -c $< -o $@

$(BIN)/%.o: $(SRC)/%.s | dirs
	$(AS) $(AFLAGS) $< -o $@

# === khusus ext2: relax warning
$(BIN)/filesystem/ext2.o: CFLAGS += -Wno-unused-function -Wno-unused-parameter -Wno-error=unused-function -Wno-error=unused-parameter

# Pastikan semua folder ada
dirs:
	@mkdir -p $(BIN) \
	         $(BIN)/cpu \
	         $(BIN)/text \
	         $(BIN)/driver \
	         $(BIN)/filesystem \
	         $(BIN)/memory \
	         $(BIN)/user-mode \
	         $(ISO)/boot \
	         $(GRUB)

# ==== Build Inserter (sesuai gaya dari kit)
inserter:
	@$(CC) -Wno-builtin-declaration-mismatch -g -Isrc -Iheader \
		src/stdlib/string.c \
		src/filesystem/ext2.c \
		src/user-mode/external-inserter.c \
		-o bin/inserter
	@echo "✔ Inserter build selesai -> bin/inserter"

# ==== Build simple user program (shell)
user-shell:
	@$(AS) $(AFLAGS) src/user-program/crt0.s -o crt0.o
	@$(CC) -m32 -ffreestanding -nostdlib -fno-pie -c src/user-program/user-shell.c -o user-shell.o
	@$(LD) -T src/user-program/user-linker.ld -m elf_i386 --oformat=binary \
		crt0.o user-shell.o -o bin/shell
	@echo "✔ Linked -> bin/shell (flat binary user program)"
	@size --target=binary bin/shell
	@rm -f *.o

# ==== Insert shell ke dalam filesystem
insert-shell: inserter user-shell
	@echo "Inserting shell into root directory..."
	@cd bin; ./inserter shell 2 disk.img


# ==== Disk image
disk: $(DISK_IMG)

$(DISK_IMG):
	@if [ ! -f $(DISK_IMG) ]; then \
	  echo "Membuat $(DISK_IMG) (16 MiB)"; \
	  if command -v dd >/dev/null 2>&1; then \
	    dd if=/dev/zero of=$(DISK_IMG) bs=1M count=16 >/dev/null 2>&1; \
	  elif command -v fsutil >/dev/null 2>&1; then \
	    fsutil file createnew $(DISK_IMG) 16777216 >/dev/null 2>&1; \
	  else \
	    echo "WARNING: dd/fsutil tidak ditemukan. Buat manual: dd if=/dev/zero of=$(DISK_IMG) bs=1M count=16"; \
	  fi; \
	fi

# Bersih-bersih
clean:
	rm -rf $(BIN)/*
	@echo "Clean"
