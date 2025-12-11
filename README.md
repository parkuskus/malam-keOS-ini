<img width="1918" height="1079" alt="image" src="https://github.com/user-attachments/assets/ed589ec9-c9af-46e2-9099-adc2616995e0" />

https://github.com/user-attachments/assets/a577bb2d-29a8-4d79-a2cd-5dbe8200336f

![mascot](mascot.gif)

# Malam KeOS ini
Tugas Besar IF2130 - Sistem Operasi 2025/2026,


# Authors

| Nama                           | NIM      |
| ------------------------------ | -------- |
| Muhammad Aufar Rizqy Kusuma    | 13524061 |
| Bryan Pratama Putra Hendra     | 13524067 |
| Athilla Zaidan Zidna Fann      | 13524078 |
| Philipp Hamara                 | 13524101 |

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
├── .vscode/                # Config editor
│   ├── launch.json
│   ├── settings.json
│   └── tasks.json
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
│   │   ├── music-player.c
│   │   ├── speaker-test.c
│   │   ├── user-linker.ld
│   │   ├── user-shell.c
│   │   └── video/
│   │
│   ├── idt.c
│   ├── interrupt.c
│   ├── intsetup.s
│   ├── kernel-entrypoint.s
│   ├── kernel.c
│   ├── keyboard.c
│   └── linker.ld
│
├── menu.lst               # GRUB multiboot configuration
├── Makefile               # Build script
├── README.md
├── mascot.jpg
└── storage.bin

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

