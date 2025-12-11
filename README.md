# Malam KeOS ini
Tugas Besar IF2130 - Sistem Operasi 2025/2026

<img width="1918" height="1079" alt="mascot" src="mascot.gif" fetchpriority="high">

<img width="1918" height="1079" alt="image" src="https://github.com/user-attachments/assets/ed589ec9-c9af-46e2-9099-adc2616995e0" />

https://github.com/user-attachments/assets/a577bb2d-29a8-4d79-a2cd-5dbe8200336f


# Authors

| Nama                           | NIM      |
| ------------------------------ | -------- |
| Muhammad Aufar Rizqi Kusuma    | 13524061 |
| Bryan Pratama Putra Hendra     | 13524067 |
| Athilla Zaidan Zidna Fann      | 13524068 |
| Philipp Hamara                 | 13524101 |

# Description
**Malam KeOS ini** adalah sistem operasi 32-bit x86 yang dibangun dari *from scratch*. OS ini menampilkan shell interaktif dengan berbagai command Unix-like, filesystem EXT2 custom, multitasking dengan round-robin scheduler, serta tampilan grafis VGA dengan wallpaper anime aesthetic. Dilengkapi dengan video Bad-apple yang ditampilkan secara ascii.
```

├── .github/
│   └── .keep
│
├── .kit/                   # Template & resources dari modul praktikum
│   ├── ch1/
│   ├── ch2/
│   ├── ch3/
│   └── ch4/
│
├── bin/                    # Output binaries (kernel, user programs)
│
├── other/                  # Misc / utilities
│
├── src/
│   ├── cpu/                # Low-level CPU setup
│   │   ├── gdt.c
│   │   └── portio.c
│   │
│   ├── driver/             # Hardware drivers
│   │   ├── cmos.c
│   │   ├── disk.c
│   │   └── speaker.c
│   │
│   ├── filesystem/         # Filesystem implementation
│   │   └── ext2.c
│   │
│   ├── graphics/           # Rendering utilities
│   │   ├── graphics.c
│   │   └── wallpaper_data.c
│   │
│   ├── header/             # Header files collection
│   │   └── ...
│   │
│   ├── memory/             # Memory management
│   │   └── paging.c
│   │
│   ├── process/            # Process & scheduler
│   │   ├── process.c
│   │   └── scheduler.c
│   │
│   ├── stdlib/             # Custom libc-like utilities
│   │   └── string.c
│   │
│   ├── text/               # Framebuffer text mode & video
│   │   ├── framebuffer.c
│   │   ├── framebuffer.c.bak
│   │   ├── video_frames.c
│   │   ├── video_player.c
│   │   └── video_player_rle.c
│   │
│   ├── user-mode/          # Components used in user-mode helpers
│   │   └── external-inserter.c
│   │
│   ├── user-program/       # All ELF user programs
│   │   ├── clock.c
│   │   ├── command-shell.c
│   │   ├── command-shell.h
│   │   ├── crt0.s
│   │   ├── hello.c
│   │   ├── music-player.c
│   │   ├── snake.c
│   │   ├── user-linker.ld
│   │   └── user-shell.c
│   │
│   ├── video/              # Bad Apple ASCII frames
│   │   ├── ascii_frames/
│   │   └── ...
│   │
│   ├── idt.c
│   ├── interrupt.c
│   ├── intsetup.s
│   ├── kernel-entrypoint.s
│   ├── kernel.c
│   ├── keyboard.c
│   └── linker.ld
│
├── garamnmadu.txt         
├── LICENSE                # MIT License
├── Makefile               # Build script
├── mascot.gif
├── mascot.jpg
├── menu.lst               
├── README.md
└── storage.bin            # Disk image

```

# Requirements

Program ini dirancang untuk dapat dikompilasi dengan spesifikasi berikut.

- **Compiler C** (Untuk program ini, dirancangkan untuk dapat dikompilasi menggunakan GCC)
- **Windows Subsystem for Linux (WSL 2)** atau **Unix-based OS** lainnya.

Untuk menggunakan WSL untuk compilation, pastikan anda sudah install package-package essential.

```
make --version
gcc --version
```

Jika belum, update list package dan install package essential.

```bash
sudo apt update
sudo apt upgrade

sudo apt update
sudo apt install -y nasm gcc qemu-system-x86 make genisoimage gdb
```

# Installation and How to run

1. Clone repository ke dalam suatu folder dan masuk ke folder project.

```bash
git clone https://github.com/labsister23/tugas-besar-os-malam_keos_ini.git
cd tugas-besar-os-malam_keos_ini
```

2. Inisialisasi dan jalankan program dengan menggunakan.

```bash
make ulang
```

3. Inisialisasi dan Jalankan program dengan disk yang sama seperti sebelumnya.

```bash
make hantam
```

# Fitur-fitur yang ada

## 🖥️ Sistem Operasi

| Fitur | Deskripsi |
|-------|-----------|
| **32-bit Protected Mode** | Berjalan dalam mode protected x86 |
| **Paging** | Virtual memory dengan page directory |
| **Multitasking** | Round-robin scheduler dengan context switching |
| **EXT2 Filesystem** | Custom filesystem dengan support direktori nested |
| **Graphics Mode** | VGA 320x200 dengan 256 warna dan wallpaper |
| **Text Mode** | VGA 80x25 text mode dengan scrolling |

## 🐚 Shell Commands

### Navigasi & File Management

| Command | Syntax | Deskripsi |
|---------|--------|-----------|
| `cd` | `cd <dir>` | Pindah direktori |
| `ls` | `ls` | List isi direktori saat ini |
| `pwd` | `pwd` | Print working directory |
| `mkdir` | `mkdir <name>` | Buat folder baru |
| `rm` | `rm <name>` | Hapus file atau folder kosong |
| `touch` | `touch <file>` | Buat file kosong baru |
| `cat` | `cat <file>` | Tampilkan isi file sebagai text |
| `cp` | `cp <src> <dst>` | Copy file (support copy ke folder) |
| `mv` | `mv <src> <dst>` | Pindah/rename file atau folder |

### Pencarian

| Command | Syntax | Deskripsi |
|---------|--------|-----------|
| `find` | `find <name>` | Cari file/folder dari root secara rekursif |
| `find` | `find <path> <name>` | Cari dari path tertentu |
| `grep` | `grep <pattern> <file>` | Cari pattern dalam file, print per line |

### Utilitas

| Command | Syntax | Deskripsi |
|---------|--------|-----------|
| `clear` | `clear` | Bersihkan layar |
| `echo` | `echo <text>` | Print text ke layar |
| `slowcat` | `slowcat <file>` | Tampilkan isi file dengan efek ketik lambat |
| `exit` / `quit` | `exit [code]` | Keluar dari shell |

### Program Execution

| Command | Syntax | Deskripsi |
|---------|--------|-----------|
| `exec` | `exec <program>` | Jalankan program (clock, music-player, dll) |
| `ps` | `ps` | List proses yang berjalan |
| `kill` | `kill <pid>` | Terminate proses berdasarkan PID |

### yang ini keren si jujur

| Command | Deskripsi |
|---------|-----------|
| `meow` | ASCII art kucing |
| `dog` | ASCII art anjing |
| `bear` | ASCII art beruang |
| `bunny` | ASCII art kelinci |
| `fish` | ASCII art ikan |
| `heart` | ASCII art hati |
| `penguin` | ASCII art pinguin |
| `buddha` | ASCII art Buddha dengan efek slow |
| `bad-apple` | Mainkan video Bad Apple ASCII art |

## 🎵 User Programs

### Clock
```bash
exec clock
```
Menampilkan jam digital real-time di pojok kanan atas layar.

### Music Player
```bash
exec music-player
```
Memutar musik melalui PC speaker. Kontrol:
- Pilih sesuai dengan yang ada di daftar musik untuk memilih musik untuk di play
- Tekan **q** untuk quit

### Snake Game
```bash
exec snake
```
Game snake dengan kontrol arrow keys.

### Bad Apple Video
```bash
bad-apple
```
Mainkan video Bad Apple dalam bentuk ASCII art dengan musik PC speaker.

## 🎨 Tampilan

OS ini menggunakan **VGA Graphics Mode** dengan fitur:
- Resolusi 320x200 pixels
- 256 warna palette
- Custom anime wallpaper background
- Transparent terminal overlay
- Blinking cursor
- Real-time clock display

## 📁 Filesystem

### Spesifikasi EXT2
- Block size: 512 bytes
- Max filename: 32 characters
- Max entries per directory: 96 (12 direct blocks × 8 entries)
- Support nested directories
- Support file dan folder operations

### Path Resolution
- **Absolute path**: `/folder/subfolder/file.txt`
- **Relative path**: `folder/file.txt`
- **Parent directory**: `..`
- **Current directory**: `.`

## 🔧 Build Commands

| Command | Deskripsi |
|---------|-----------|
| `make ulang` | Clean, format disk, build, dan run |
| `make hantam` | Build dan run tanpa format disk |
| `make clean` | Hapus file build |

## 📝 Catatan Teknis

### Memory Layout
- Kernel space: 0x00100000 - 0x003FFFFF
- User space: 0x00400000+
- VGA memory: 0xC00A0000 (graphics), 0xC00B8000 (text)

### Interrupt Handlers
- IRQ0: Timer (scheduler tick)
- IRQ1: Keyboard input
- INT 0x30: System calls

### System Calls
| Number | Function |
|--------|----------|
| 0 | read (file) |
| 1 | readdir |
| 2 | write (file/mkdir) |
| 3 | delete |
| 5 | putchar |
| 6 | puts |
| 7 | activate keyboard |
| 8 | clear screen |
| 9 | read CMOS time |

---

### License
This project is licensed under the <u><a href="https://github.com/labsister23/tugas-besar-os-malam_keos_ini/blob/main/LICENSE">MIT</a></u> License.

*Pesan terakhir dariku,*
*Semoga kita semua lebih disayang oleh tuhan setelah mengerjakan tubes 3 bulan ini*

