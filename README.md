# nightglean-kernel

> **2026 — nightglean redefines the operating system.**

🌐 **Language**: **English** | [简体中文](README.zh-CN.md)

A next-generation OS kernel, built from the very first line of assembly.

[![Build 004](docs/build-004-screenshot.png)](docs/build-004-screenshot.png)

*Build 004 running in QEMU — bitmap page-frame allocator + first-fit kernel heap. Page alloc/free, `0xDEADBEEF` write/read-back, and `kmalloc` integrity tests all pass.*

## Status

- [x] Boot sector — prints the manifesto on power-on
- [x] Protected mode switch (GDT, A20, CR0.PE)
- [x] 32-bit C kernel core — direct VGA text buffer output
- [x] Physical memory detection (BIOS E820)
- [x] 4KB paging — identity mapping 128MB, CR3 + CR0.PG enabled
- [x] Physical Page Manager (PMM) — bitmap allocator, alloc/free
- [x] Kernel heap — `kmalloc`/`kfree`, first-fit with block coalescing
- [ ] Process scheduling
- [ ] Filesystem

## Quick Start

```bash
# Install dependencies (Ubuntu/Debian)
sudo apt-get install nasm qemu-system-x86 build-essential

# Build and run
make
make run
```

Expected output:

```
PHYSICAL MEMORY MANAGER (bitmap allocator):
  RAM pages: 32639   Free: 32480   Used: 159
  alloc_page() -> 0x00100000  0x00101000
  write 0xDEADBEEF -> read back: DEADBEEF
  free_page()  -> Free pages now: 32479

KERNEL HEAP (kmalloc / kfree, first-fit):
  kmalloc(64)  -> 0x00101008
  kmalloc(128) -> 0x00101050
  kmalloc(32)  -> 0x00101080
  heap integrity: PASS (patterns intact)
  kfree(b) -> heap used: 96 / total: 4096 bytes

VERIFY:
  CR0 = 0x80000011  (PG=1, PE=1)
  4KB paging + PMM + heap all operational.
```

## Architecture

```
BIOS
  │ loads boot.bin to 0x7C00
  ▼
boot.asm (16-bit real mode)
  │ 1. load kernel via CHS disk read to 0x10000
  │ 2. detect memory via INT 15h/E820 -> buffer at 0x8000
  │ 3. lgdt -> A20 -> CR0.PE=1 -> far jump 0x08:0x10000
  ▼
kernel_entry.asm (32-bit) -> kernel.c
  │ 1. setup_paging(): 32 page tables, identity-map 128MB, CR3 + CR0.PG
  │ 2. pmm_init(): bitmap allocator over E820 RAM regions
  │ 3. heap_init(): first-fit kernel heap on top of PMM pages
  │ 4. self-test: page alloc/free + write/read-back + kmalloc integrity
```

## Repository Layout

```
nightglean-kernel/
├── src/
│   ├── boot.asm           # Stage-1 bootloader
│   ├── kernel_entry.asm   # 32-bit kernel entry
│   ├── kernel.c / .h      # Kernel core + paging setup
│   ├── pmm.c / pmm.h      # Physical page-frame manager (bitmap)
│   ├── heap.c / heap.h    # Kernel heap (kmalloc/kfree)
│   └── linker.ld          # Linker script (kernel at 0x10000, exports _kernel_end)
├── docs/                  # VISION + build screenshots
├── Makefile
├── README.md              # English (default)
└── README.zh-CN.md        # 简体中文
```

## Tech Stack

| Layer | Choice |
|-------|--------|
| Boot stage | Assembly (NASM, 16-bit real mode) |
| Kernel core | C (freestanding, no stdlib) |
| Memory detection | BIOS E820 (INT 15h) |
| Paging | 4KB pages, identity mapping 128MB |
| Physical memory | Bitmap page-frame allocator |
| Kernel heap | First-fit + block coalescing |
| Test environment | QEMU |
| Initial architecture | x86 (RISC-V / ARM planned) |

## Build Log

| Build | Date | Milestone |
|-------|------|-----------|
| 001 | 2026-12-09 | Boot sector — prints the manifesto |
| 002 | 2026-12-09 | 32-bit Protected Mode + C kernel — `CR0 PE=1` |
| 003 | 2026-12-09 | E820 detection + 4KB paging — `CR0 PG=1` |
| 004 | 2026-12-09 | PMM bitmap allocator + kernel heap — alloc/free tests pass |

## Vision

See [docs/VISION.md](docs/VISION.md) for the design philosophy and roadmap.

---

*nightglean — building in the dark, gleaning something new.*
