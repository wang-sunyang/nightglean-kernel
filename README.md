# nightglean-kernel

> **2026 — nightglean redefines the operating system.**

A next-generation OS kernel, built from the very first line of assembly.

[![Build 001](docs/build-001-screenshot.png)](docs/build-001-screenshot.png)

*Build 001 running in QEMU — the screen output is produced by our own boot sector.*

## Status

- [x] Boot sector — prints the manifesto on power-on
- [ ] Protected mode switch
- [ ] Kernel core (C)
- [ ] Memory management
- [ ] Process scheduling
- [ ] Filesystem

## Quick Start

```bash
# Install dependencies (Ubuntu/Debian)
sudo apt-get install nasm qemu-system-x86

# Build the boot image
make

# Run it in QEMU
make run
```

Expected output on screen:

```
  nightglean kernel
  Build 001 - the first line of code.
  2026, redefining operating systems.
```

## Repository Layout

```
nightglean-kernel/
├── src/
│   └── boot.asm      # Boot sector (the first line of code)
├── docs/
│   ├── VISION.md     # Design vision
│   └── build-001-screenshot.png
├── Makefile          # Build script
└── README.md
```

## Tech Stack

| Layer | Choice |
|-------|--------|
| Boot stage | Assembly (NASM) |
| Kernel core | C |
| Test environment | QEMU |
| Initial architecture | x86 (RISC-V / ARM planned) |

## Build Log

| Build | Date | Milestone |
|-------|------|-----------|
| 001 | 2026-12-09 | Boot sector — prints the manifesto on screen |

## Vision

See [docs/VISION.md](docs/VISION.md) for the design philosophy and roadmap.

---

*nightglean — building in the dark, gleaning something new.*
