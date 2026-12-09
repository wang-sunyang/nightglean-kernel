# nightglean-kernel

> **2026 — nightglean redefines the operating system.**

A next-generation OS kernel, built from the very first line of assembly.

[![Build 003](docs/build-003-screenshot.png)](docs/build-003-screenshot.png)

*Build 003 running in QEMU — physical memory detected via E820, 4KB paging enabled. `CR0 = 0x80000011` (PG=1), `CR3 = 0x12000` (page directory).*

## Status

- [x] Boot sector — prints the manifesto on power-on
- [x] Protected mode switch (GDT, A20, CR0.PE)
- [x] 32-bit C kernel core — direct VGA text buffer output
- [x] Physical memory detection (BIOS E820)
- [x] 4KB paging — identity mapping, CR3 + CR0.PG enabled
- [ ] Process scheduling
- [ ] Filesystem

## Quick Start

```bash
# Install dependencies (Ubuntu/Debian)
sudo apt-get install nasm qemu-system-x86 build-essential

# Build the boot image
make

# Run it in QEMU (128 MB RAM)
qemu-system-x86_64 -m 128M -drive format=raw,file=build/nightglean.img
```

Expected output — E820 memory map, total RAM, and verified control registers:

```
  nightglean kernel
  Build 003 - PAGING ENABLED + PHYSICAL MEMORY DETECTED

  E820 MEMORY MAP:
  [00] 00000000  0009FC00  RAM
  [01] 0009FC00  00000400  RESERVED
  ...
  TOTAL RAM: 127 MB
  Paging: 4KB pages, identity mapping first 4MB, CR3 loaded.

  CR0 = 0x80000011  (PG bit 31 = 1, PE bit 0 = 1)
  CR3 = 0x00012000  (page directory physical address)
```

## How It Works (Build 003)

```
BIOS
  │ loads sector 0 (boot.bin) to 0x7C00
  ▼
boot.asm (16-bit real mode)
  │ 1. load kernel from disk to 0x10000 (int 13h)
  │ 2. detect physical memory via int 15h/E820 -> buffer at 0x8000
  │ 3. lgdt -> enable A20 -> CR0.PE=1 -> far jump 0x08:0x10000
  ▼
kernel.c (32-bit protected mode, freestanding C)
  │ 1. read E820 entries, compute total RAM
  │ 2. build page directory + page table (identity map first 4MB)
  │ 3. load CR3, set CR0.PG (bit 31) -> PAGING ON
  │ 4. read back CR0/CR3, display to prove paging is active
```

## Repository Layout

```
nightglean-kernel/
├── src/
│   ├── boot.asm           # Stage-1 bootloader (real mode -> protected mode)
│   ├── kernel_entry.asm   # 32-bit kernel entry point
│   ├── kernel.c           # C kernel core (freestanding) + paging
│   └── linker.ld          # Linker script (kernel at 0x10000)
├── docs/
│   ├── VISION.md
│   ├── build-001-screenshot.png
│   ├── build-002-screenshot.png
│   └── build-003-screenshot.png
├── Makefile
└── README.md
```

## Tech Stack

| Layer | Choice |
|-------|--------|
| Boot stage | Assembly (NASM, 16-bit real mode) |
| Protected-mode entry | Assembly (NASM, 32-bit) |
| Kernel core | C (freestanding, no stdlib) |
| Memory detection | BIOS E820 (INT 15h) |
| Paging | 4KB pages, identity mapping (4MB) |
| Test environment | QEMU |
| Initial architecture | x86 (RISC-V / ARM planned) |

## Build Log

| Build | Date | Milestone |
|-------|------|-----------|
| 001 | 2026-12-09 | Boot sector — prints the manifesto on screen |
| 002 | 2026-12-09 | 32-bit Protected Mode + C kernel core — `CR0 PE=1` verified |
| 003 | 2026-12-09 | E820 memory detection + 4KB paging — `CR0 PG=1`, total RAM shown |

## Vision

See [docs/VISION.md](docs/VISION.md) for the design philosophy and roadmap.

---

*nightglean — building in the dark, gleaning something new.*
