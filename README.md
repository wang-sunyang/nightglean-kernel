# nightglean-kernel

> **2026 — nightglean redefines the operating system.**

🌐 **Language**: **English** | [简体中文](README.zh-CN.md)

A next-generation OS kernel, built from the very first line of assembly.

[![Build 006](docs/build-006-screenshot.png)](docs/build-006-screenshot.png)

*Build 006 running in QEMU — NGFS filesystem on a 64KB RAM disk (format/create/write/read/delete all verified), with three preemptive tasks still running concurrently.*

## Status

- [x] Boot sector — prints the manifesto on power-on
- [x] Protected mode switch (GDT, A20, CR0.PE)
- [x] 32-bit C kernel core — direct VGA text buffer output
- [x] Physical memory detection (BIOS E820)
- [x] 4KB paging — identity mapping 128MB, CR3 + CR0.PG enabled
- [x] Physical Page Manager (PMM) — bitmap allocator, alloc/free
- [x] Kernel heap — `kmalloc`/`kfree`, first-fit with block coalescing
- [x] Preemptive scheduler — IDT + PIC + PIT @ 100Hz, round-robin context switch
- [x] NGFS filesystem — 64KB RAM disk, superblock + inodes + bitmap, full CRUD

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
NGFS (nightglean File System) on 64KB RAM disk:
  formatted: 128 blocks x 512B, free = 126 blocks
  create README.TXT -> inode 0
  create KERNEL.LOG -> inode 1
  write: README.TXT 52B, KERNEL.LOG 59B
  readback README.TXT: "nightglean OS - 2026 ..." MATCH
  DIRECTORY:
    README.TXT  52 bytes
    KERNEL.LOG  59 bytes
  delete KERNEL.LOG -> lookup = 0 (0=gone), free = 125
LIVE TASK COUNTERS (preemptive, watch all three advance):
  [A] counter: 96       << running
  [B] counter: 96       << running
  [C] counter: 96       << running
CR0 = 0x00000011  (PG=1, PE=1) | NGFS + PMM + Heap + Sched all OK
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
  │ 4. sched_init(): IDT + PIC remap + PIT @ 100Hz
  │ 5. fs_init(): allocate 16 PMM pages as RAM disk, format NGFS
  │ 6. self-test: create/write/read/ls/delete files, verify data
  │ 7. create 3 tasks, each with its own 4KB stack + register frame
  │ 8. sched_start(): iret into task 0; timer IRQ drives round-robin
  │
  │  On each timer tick: irq0_stub saves full register frame,
  │  timer_isr() picks next task, swap ESP, popad + iret resumes it.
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
│   ├── interrupt.asm      # IDT flush, IRQ0 stub, task switch primitives
│   ├── sched.c / sched.h  # IDT/PIC/PIT + round-robin scheduler
│   ├── fs.c / fs.h        # NGFS filesystem on RAM disk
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
| Interrupts | IDT + 8259A PIC (remapped) |
| Timer | 8253/8254 PIT @ 100Hz |
| Scheduler | Preemptive round-robin, software context switch |
| Filesystem | NGFS — RAM disk, superblock + inodes + bitmap |
| Test environment | QEMU |
| Initial architecture | x86 (RISC-V / ARM planned) |

## Build Log

| Build | Date | Milestone |
|-------|------|-----------|
| 001 | 2026-12-09 | Boot sector — prints the manifesto |
| 002 | 2026-12-09 | 32-bit Protected Mode + C kernel — `CR0 PE=1` |
| 003 | 2026-12-09 | E820 detection + 4KB paging — `CR0 PG=1` |
| 004 | 2026-12-09 | PMM bitmap allocator + kernel heap — alloc/free tests pass |
| 005 | 2026-12-10 | Preemptive round-robin scheduler — 3 tasks, PIT-driven context switch |
| 006 | 2026-12-10 | NGFS filesystem — 64KB RAM disk, full create/write/read/delete CRUD |

## Vision

See [docs/VISION.md](docs/VISION.md) for the design philosophy and roadmap.

---

*nightglean — building in the dark, gleaning something new.*
