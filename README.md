# nightglean-kernel

> **2026 — nightglean redefines the operating system.**

A next-generation OS kernel, built from the very first line of assembly.

[![Build 002](docs/build-002-screenshot.png)](docs/build-002-screenshot.png)

*Build 002 running in QEMU — 32-bit Protected Mode with a C kernel core. The `CR0 = 0x00000011` line is read directly from the CPU control register.*

## Status

- [x] Boot sector — prints the manifesto on power-on
- [x] Protected mode switch (GDT, A20, CR0.PE)
- [x] 32-bit C kernel core — direct VGA text buffer output
- [ ] Memory management
- [ ] Process scheduling
- [ ] Filesystem

## Quick Start

```bash
# Install dependencies (Ubuntu/Debian)
sudo apt-get install nasm qemu-system-x86 build-essential

# Build the boot image
make

# Run it in QEMU
make run
```

Expected output on screen:

```
  nightglean kernel
  Build 002 - PROTECTED MODE ACTIVATED
  CPU is now running in 32-bit protected mode.
  C kernel is executing - no BIOS, no stdlib.
  CR0 = 0x00000011  (PE bit = 1 => Protected Mode)
```

## How It Works (Build 002)

```
BIOS
  │ loads sector 0 (boot.bin) to 0x7C00
  ▼
boot.asm (16-bit real mode)
  │ 1. print "Loading..." via BIOS int 10h
  │ 2. read kernel from disk to 0x10000 via BIOS int 13h
  │ 3. lgdt -> load GDT (code + data descriptors)
  │ 4. enable A20 address line
  │ 5. CR0 |= PE (bit 0) -> Protected Mode
  │ 6. far jump 0x08:0x10000
  ▼
kernel_entry.asm (32-bit protected mode)
  │ set segment registers (ds/es/fs/gs/ss = 0x10)
  │ set up stack at 0x90000
  │ call kernel_main()
  ▼
kernel.c (32-bit C, freestanding)
  │ clear screen, write directly to VGA buffer 0xB8000
  │ read CR0 to prove PE=1, print status, halt
```

## Repository Layout

```
nightglean-kernel/
├── src/
│   ├── boot.asm           # Stage-1 bootloader (real mode -> protected mode)
│   ├── kernel_entry.asm   # 32-bit kernel entry point
│   ├── kernel.c           # C kernel core (freestanding)
│   ├── linker.ld          # Linker script (kernel at 0x10000)
│   └── (boot.asm was the first line of code in Build 001)
├── docs/
│   ├── VISION.md          # Design vision
│   ├── build-001-screenshot.png
│   └── build-002-screenshot.png
├── Makefile               # Build script
└── README.md
```

## Tech Stack

| Layer | Choice |
|-------|--------|
| Boot stage | Assembly (NASM, 16-bit real mode) |
| Protected-mode entry | Assembly (NASM, 32-bit) |
| Kernel core | C (freestanding, no stdlib) |
| Test environment | QEMU |
| Initial architecture | x86 (RISC-V / ARM planned) |

## Build Log

| Build | Date | Milestone |
|-------|------|-----------|
| 001 | 2026-12-09 | Boot sector — prints the manifesto on screen |
| 002 | 2026-12-09 | 32-bit Protected Mode + C kernel core — `CR0 PE=1` verified |

## Vision

See [docs/VISION.md](docs/VISION.md) for the design philosophy and roadmap.

---

*nightglean — building in the dark, gleaning something new.*
