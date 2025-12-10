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
	$(BIN)/graphics/graphics.o \
	$(BIN)/text/framebuffer.o \
	$(BIN)/text/video_player.o \
	$(BIN)/text/video_frames.o \
	$(BIN)/idt.o \
	$(BIN)/interrupt.o \
	$(BIN)/intsetup.o \
	$(BIN)/keyboard.o \
	$(BIN)/driver/disk.o \
	$(BIN)/driver/cmos.o \
	$(BIN)/driver/speaker.o \
	$(BIN)/filesystem/ext2.o \
	$(BIN)/memory/paging.o \
	$(BIN)/stdlib/string.o \
	$(BIN)/process/process.o \
	$(BIN)/process/scheduler.o \
	$(BIN)/process/environment.o

# ==== PHONY
.PHONY: build just-build run iso clean dirs disk inserter user-shell user-clock user-snake user-speaker-test user-music-player user-hello user-test insert-shell insert-clock insert-snake insert-speaker-test insert-music-player insert-hello insert-test insert-garamnmadu ulang telanjang hantam testrun

# VSCode biasanya panggil "build". Ini akan build & RUN qemu.
build: run

# Build tanpa run (kalau butuh)
just-build: iso
	@echo "Build selesai: $(ISO_FILE)"

# Jalankan QEMU
run: iso disk
	qemu-system-i386 -cdrom $(ISO_FILE) -drive file=$(strip $(DISK_IMG)),format=raw,if=ide,media=disk -audiodev sdl,id=speaker -machine pcspk-audiodev=speaker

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

# ==== Pastikan semua folder ada
dirs:
	@mkdir -p $(BIN) \
	         $(BIN)/cpu \
	         $(BIN)/graphics \
	         $(BIN)/text \
	         $(BIN)/driver \
	         $(BIN)/filesystem \
	         $(BIN)/memory \
	         $(BIN)/user-mode \
	         $(BIN)/user-program \
			 $(BIN)/stdlib \
			 $(BIN)/process \
	         $(ISO)/boot \
	         $(GRUB)

# ==== Build Inserter (untuk host, bukan kernel)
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
	@$(CC) -m32 -ffreestanding -nostdlib -fno-pie -Iheader -Isrc -c src/user-program/user-shell.c -o user-shell.o
	@$(CC) -m32 -ffreestanding -nostdlib -fno-pie -Iheader -Isrc -c src/user-program/command-shell.c -o command-shell.o
	@$(CC) -m32 -ffreestanding -nostdlib -fno-pie -Iheader -Isrc -c src/stdlib/string.c -o string.o

	@$(LD) -T src/user-program/user-linker.ld -m elf_i386 --oformat=binary \
		crt0.o user-shell.o command-shell.o string.o -o bin/shell
	@echo "✔ Linked -> bin/shell (flat binary user program)"

	@$(LD) -T src/user-program/user-linker.ld -m elf_i386 --oformat=elf32-i386 \
		crt0.o user-shell.o command-shell.o string.o -o bin/shell_elf
	@echo "✔ Linked -> bin/shell_elf (ELF32 debug version)"

	@size --target=binary bin/shell
	@rm -f *.o


user-clock:
	@$(AS) $(AFLAGS) src/user-program/crt0.s -o crt0.o
	@$(CC) -m32 -ffreestanding -nostdlib -fno-pie -Iheader -Isrc -c src/user-program/clock.c -o clock.o
	@$(CC) -m32 -ffreestanding -nostdlib -fno-pie -Iheader -Isrc -c src/user-program/command-shell.c -o command-shell.o
	@$(CC) -m32 -ffreestanding -nostdlib -fno-pie -Iheader -Isrc -c src/stdlib/string.c -o string.o

	@$(LD) -T src/user-program/user-linker.ld -m elf_i386 --oformat=binary \
		crt0.o clock.o command-shell.o string.o -o bin/clock
	@echo "✔ Linked -> bin/clock (flat binary user program)"

	@$(LD) -T src/user-program/user-linker.ld -m elf_i386 --oformat=elf32-i386 \
		crt0.o clock.o command-shell.o string.o -o bin/clock_elf
	@echo "✔ Linked -> bin/clock_elf (ELF32 debug version)"

	@size --target=binary bin/clock
	@rm -f *.o

# ==== User Snake Game Program ====
user-snake: | dirs
	@echo "Building snake..."
	@$(AS) $(AFLAGS) src/user-program/crt0.s -o crt0.o
	@$(CC) -m32 -ffreestanding -nostdlib -fno-pie -Iheader -Isrc -c src/user-program/snake.c -o snake.o
	@$(CC) -m32 -ffreestanding -nostdlib -fno-pie -Iheader -Isrc -c src/user-program/command-shell.c -o command-shell.o
	@$(CC) -m32 -ffreestanding -nostdlib -fno-pie -Iheader -Isrc -c src/stdlib/string.c -o string.o

	@$(LD) -T src/user-program/user-linker.ld -m elf_i386 --oformat=binary \
		crt0.o snake.o command-shell.o string.o -o bin/snake
	@echo "✔ Linked -> bin/snake (flat binary user program)"

	@$(LD) -T src/user-program/user-linker.ld -m elf_i386 --oformat=elf32-i386 \
		crt0.o snake.o command-shell.o string.o -o bin/snake_elf
	@echo "✔ Linked -> bin/snake_elf (ELF32 debug version)"

	@size --target=binary bin/snake
	@rm -f *.o

# ==== User Speaker Test Program ====
user-speaker-test: | dirs
	@echo "Building speaker-test..."
	@$(AS) $(AFLAGS) src/user-program/crt0.s -o crt0.o
	@$(CC) -m32 -ffreestanding -nostdlib -fno-pie -Iheader -Isrc -c src/user-program/speaker-test.c -o speaker-test.o
	@$(CC) -m32 -ffreestanding -nostdlib -fno-pie -Iheader -Isrc -c src/user-program/command-shell.c -o command-shell.o
	@$(CC) -m32 -ffreestanding -nostdlib -fno-pie -Iheader -Isrc -c src/stdlib/string.c -o string.o

	@$(LD) -T src/user-program/user-linker.ld -m elf_i386 --oformat=binary \
		crt0.o speaker-test.o command-shell.o string.o -o bin/speaker-test
	@echo "✔ Linked -> bin/speaker-test (flat binary user program)"

	@$(LD) -T src/user-program/user-linker.ld -m elf_i386 --oformat=elf32-i386 \
		crt0.o speaker-test.o command-shell.o string.o -o bin/speaker-test_elf
	@echo "✔ Linked -> bin/speaker-test_elf (ELF32 debug version)"

	@size --target=binary bin/speaker-test
	@rm -f *.o

# ==== User Music Player Program ====
user-music-player: | dirs
	@echo "Building music-player..."
	@$(AS) $(AFLAGS) src/user-program/crt0.s -o crt0.o
	@$(CC) -m32 -ffreestanding -nostdlib -fno-pie -Iheader -Isrc -c src/user-program/music-player.c -o music-player.o
	@$(CC) -m32 -ffreestanding -nostdlib -fno-pie -Iheader -Isrc -c src/user-program/command-shell.c -o command-shell.o
	@$(CC) -m32 -ffreestanding -nostdlib -fno-pie -Iheader -Isrc -c src/stdlib/string.c -o string.o

	@$(LD) -T src/user-program/user-linker.ld -m elf_i386 --oformat=binary \
		crt0.o music-player.o command-shell.o string.o -o bin/music-player
	@echo "✔ Linked -> bin/music-player (flat binary user program)"

	@$(LD) -T src/user-program/user-linker.ld -m elf_i386 --oformat=elf32-i386 \
		crt0.o music-player.o command-shell.o string.o -o bin/music-player_elf
	@echo "✔ Linked -> bin/music-player_elf (ELF32 debug version)"

	@size --target=binary bin/music-player
	@rm -f *.o

# ==== Build hello program ====
user-hello:
	@$(AS) $(AFLAGS) src/user-program/crt0.s -o crt0.o
	@$(CC) -m32 -ffreestanding -nostdlib -fno-pie -Iheader -Isrc -c src/user-program/hello.c -o hello.o
	@$(CC) -m32 -ffreestanding -nostdlib -fno-pie -Iheader -Isrc -c src/user-program/command-shell.c -o command-shell.o
	@$(CC) -m32 -ffreestanding -nostdlib -fno-pie -Iheader -Isrc -c src/stdlib/string.c -o string.o

	@$(LD) -T src/user-program/user-linker.ld -m elf_i386 --oformat=binary \
		crt0.o hello.o command-shell.o string.o -o bin/hello
	@echo "✔ Linked -> bin/hello (flat binary user program)"

	@size --target=binary bin/hello
	@rm -f *.o

# ==== Build test program ====
user-test:
	@$(AS) $(AFLAGS) src/user-program/crt0.s -o crt0.o
	@$(CC) -m32 -ffreestanding -nostdlib -fno-pie -Iheader -Isrc -c src/user-program/test.c -o test.o
	@$(CC) -m32 -ffreestanding -nostdlib -fno-pie -Iheader -Isrc -c src/user-program/command-shell.c -o command-shell.o
	@$(CC) -m32 -ffreestanding -nostdlib -fno-pie -Iheader -Isrc -c src/stdlib/string.c -o string.o

	@$(LD) -T src/user-program/user-linker.ld -m elf_i386 --oformat=binary \
		crt0.o test.o command-shell.o string.o -o bin/test
	@echo "✔ Linked -> bin/test (flat binary user program)"

	@size --target=binary bin/test
	@rm -f *.o

# ==== Insert programs to /bin (organized and clean)
insert-shell: inserter user-shell disk
	@echo "Inserting shell into root directory..."
	@./bin/inserter bin/shell shell bin/disk.img
	@echo "✔ Done"

insert-clock: inserter user-clock disk
	@echo "Inserting clock into /bin directory..."
	@./bin/inserter bin/clock /bin/clock bin/disk.img
	@echo "✔ Done"

insert-snake: inserter user-snake disk
	@echo "Inserting snake into /bin directory..."
	@./bin/inserter bin/snake /bin/snake bin/disk.img
	@echo "✔ Done"

insert-music-player: inserter user-music-player disk
	@echo "Inserting music-player into /bin directory..."
	@./bin/inserter bin/music-player /bin/music-player bin/disk.img
	@echo "✔ Done"

insert-speaker-test: inserter user-speaker-test disk
	@echo "Inserting speaker-test into /bin/speaker-test..."
	@./bin/inserter bin/speaker-test /bin/speaker-test bin/disk.img
	@echo "✔ Done"

insert-hello: inserter user-hello disk
	@echo "Inserting hello into /bin/hello..."
	@./bin/inserter bin/hello /bin/hello bin/disk.img
	@echo "✔ Done"

insert-garamnmadu: inserter disk
	@echo "Inserting garamnmadu.txt into root /garamnmadu.txt..."
	@./bin/inserter garamnmadu.txt /garamnmadu.txt bin/disk.img
	@echo "✔ Done"

insert-test: inserter user-test disk
	@echo "Inserting test into /bin/test..."
	@./bin/inserter bin/test /bin/test bin/disk.img
	@echo "✔ Done"

# Insert all programs to /bin
insert-all: insert-shell insert-clock insert-snake insert-music-player insert-garamnmadu
	@echo "✔ All programs inserted to /bin"

# ==== Disk image (otomatis dibuat jika belum ada)
disk: $(DISK_IMG)

$(DISK_IMG):
	@if [ ! -f $(DISK_IMG) ]; then \
	  echo "Membuat $(DISK_IMG) (16 MiB)..."; \
	  dd if=/dev/zero of=$(DISK_IMG) bs=1M count=16 >/dev/null 2>&1; \
	fi

# ==== Bersih-bersih
clean:
	rm -rf $(BIN)/*
	@echo "Clean"

# Clean and recreate disk
clean-disk:
	rm -f $(DISK_IMG)
	@echo "Disk image removed"

# bikin ulang all the way with fresh disk
ulang: clean clean-disk user-shell user-clock user-snake user-music-player disk insert-all run

# Minimal: just shell and snake with fresh disk  
telanjang: clean clean-disk user-shell user-snake disk insert-shell insert-snake run

# compile semua tpi disknya sama (no disk clean - might cause corruption!)
hantam: user-shell user-clock user-snake disk insert-shell insert-clock insert-snake run

# Full test with PATH: all programs in /bin
pathtest: clean clean-disk user-shell user-clock user-snake user-music-player disk insert-all run

