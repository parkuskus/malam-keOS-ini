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
.PHONY: build just-build run iso clean dirs disk

# VSCode biasanya panggil "build". Ini akan build & RUN qemu.
build: run

# Build tanpa run (kalau butuh)
just-build: iso
	@echo "Build selesai: $(ISO_FILE)"

# Jalankan QEMU (CD-ROM untuk boot, plus HDD untuk driver ATA PIO)
run: iso disk
	qemu-system-i386 -cdrom $(ISO_FILE) -drive file=$(strip $(DISK_IMG)),format=raw,if=ide,media=disk

# Buat ISO bootable (GRUB legacy, sesuai spek)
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

# ==== Compile & Assemble
$(BIN)/kernel.o: $(SRC)/kernel.c | dirs
	$(CC) $(CFLAGS) -c $< -o $@

$(BIN)/kernel-entrypoint.o: $(SRC)/kernel-entrypoint.s | dirs
	$(AS) $(AFLAGS) $< -o $@

$(BIN)/cpu/gdt.o: $(SRC)/cpu/gdt.c | dirs
	$(CC) $(CFLAGS) -c $< -o $@

$(BIN)/cpu/portio.o: $(SRC)/cpu/portio.c | dirs
	$(CC) $(CFLAGS) -c $< -o $@

$(BIN)/text/framebuffer.o: $(SRC)/text/framebuffer.c | dirs
	$(CC) $(CFLAGS) -c $< -o $@

$(BIN)/idt.o: $(SRC)/idt.c | dirs
	$(CC) $(CFLAGS) -c $< -o $@

$(BIN)/interrupt.o: $(SRC)/interrupt.c | dirs
	$(CC) $(CFLAGS) -c $< -o $@

$(BIN)/intsetup.o: $(SRC)/intsetup.s | dirs
	$(AS) $(AFLAGS) $< -o $@

$(BIN)/keyboard.o: $(SRC)/keyboard.c | dirs
	$(CC) $(CFLAGS) -c $< -o $@

# === Disk driver
$(BIN)/driver/disk.o: $(SRC)/driver/disk.c | dirs
	$(CC) $(CFLAGS) -c $< -o $@

# === Filesystem (relax warning hanya untuk file ini)
$(BIN)/filesystem/ext2.o: CFLAGS += -Wno-unused-function -Wno-unused-parameter -Wno-error=unused-function -Wno-error=unused-parameter
$(BIN)/filesystem/ext2.o: $(SRC)/filesystem/ext2.c | dirs
	$(CC) $(CFLAGS) -c $< -o $@

# === Memory Management
$(BIN)/memory/paging.o: $(SRC)/memory/paging.c | dirs
	$(CC) $(CFLAGS) -c $< -o $@

# Pastikan semua folder ada
dirs:
	@mkdir -p $(BIN) \
	         $(BIN)/cpu \
	         $(BIN)/text \
	         $(BIN)/driver \
	         $(BIN)/filesystem \
	         $(BIN)/memory \
	         $(ISO)/boot \
	         $(GRUB)

# Buat disk image 16 MiB kalau belum ada (untuk test driver disk)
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
