# nightglean-kernel

> **2026 — nightglean redefines the operating system.**

🌐 **Language**: **English** | [简体中文](README.zh-CN.md)

A next-generation OS kernel, built from the very first line of assembly.

[![Build 010](docs/build-010-screenshot.png)](docs/build-010-screenshot.png)

*Build 010 running in QEMU — preemptive multi-process scheduler. The PIT timer (100Hz) preempts ring-3 processes, round-robins CR3, and both private counters grow with balanced switch counts.*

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
- [x] Ring 3 user mode + `int 0x80` system calls (GDT user segments, TSS, syscall gate)
- [x] Process isolation — U/S paging (kernel pages supervisor-only) + syscall argument validation
- [x] Multi-process — independent CR3 page directories, same virtual address → different physical data
- [x] Preemptive process scheduling — PIT timer preempts ring 3, saves/restores CR3 + register frames, round-robin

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
CR0 = 0x00000011  (PG=1, PE=1) | NGFS + PMM + Heap OK

PREEMPTIVE SCHEDULING (PIT 100Hz, IF=1, ring3 preempted):
PROC A private[0x40001] = 120   switches = 145
PROC B private[0x40001] = 117   switches = 146
active = B  CR3 = 0x0003c000
SAME code + SAME vaddr 0x40000, DIFFERENT CR3 -> A vs B
  [A] counter: 96       << running
  [B] counter: 96       << running
  [C] counter: 96       << running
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
  │ 4. fs_init(): allocate 16 PMM pages as RAM disk, format NGFS
  │ 5. self-test: create/write/read/ls/delete files, verify data
  │ 6. gdt_install(): kernel+user segments (DPL3) + TSS
  │ 7. syscall_init(): int 0x80 DPL3 gate, then lidt
  │ 8. switch_to_user(): iret into ring 3 user program
  │    -> user calls SYS_PRINT (int 0x80) -> kernel writes to VGA
  │    -> user calls SYS_EXIT -> kernel resumes in ring 0
  │ 9. kernel_boot_tasks(): sched_init() (IDT+PIC+PIT), create 3 tasks,
  │    sched_start(): iret into task 0; timer IRQ drives round-robin
  │
  │  On each timer tick: irq0_stub saves full register frame,
  │  timer_isr() picks next task, swap ESP, popad + iret resumes it.
  │
  │  NOTE: PDE and PTE both need U/S bit set for ring-3 memory access;
  │  user mode runs with IF=0 until the PIC is remapped in sched_init().
  │
  │  Build 008 ISOLATION:
  │  - Kernel pages (code/data/VGA/kernel-stack/page-tables): U/S=0
  │    => any ring-3 access raises #PF (hardware-enforced boundary).
  │  - Only user code/string/stack pages are U/S=1.
  │  - SYS_PRINT validates EBX buffer is inside a user page; passing
  │    0xB8000 (VGA) returns 0xFFFFFFFE without dereferencing it.
  │
  │  Build 009 MULTI-PROCESS:
  │  - process_init() builds 2 page directories, each with its own PDE[0]
  │    page table; other PDEs copied from kernel (identity kernel map).
  │  - Each process's private data page (virtual 0x40000) maps to a
  │    DIFFERENT physical page ('A' / 'B').
  │  - Same user program + same virtual address, different CR3 => different
  │    data read.
  │
  │  Build 010 PREEMPTIVE PROCESS SCHEDULING:
  │  - Each process has its OWN kernel stack + saved interrupt frame;
  │    initial frame sets EFLAGS.IF=1 so the PIT can preempt ring 3.
  │  - On each timer tick while in ring3: save current ESP, round-robin
  │    to next process, switch CR3 + TSS.esp0, return next saved ESP;
  │    irq0_stub's `popad + iret` transparently resumes that process.
  │  - CRITICAL: irq0_stub must NOT reload DS/ES (IRET can't restore them).
  │  - sched_init() (PIC/PIT) runs BEFORE launching user processes.
  │  - Each process loops forever incrementing its own private counter;
  │    both counters grow with balanced switch counts => real preemption.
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
│   ├── gdt.c / gdt.h      # GDT with user segments + TSS
│   ├── syscall.c / .h     # int 0x80 dispatcher + ring3 launcher
│   ├── syscall_asm.asm    # Syscall stub + ring3 user program
│   ├── process.c / .h     # Per-process page directories (CR3 address spaces)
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
| Privileges | Ring 0 kernel + ring 3 user (GDT DPL3 segments) |
| System calls | `int 0x80` gate → dispatch (SYS_PRINT, SYS_GETPID, SYS_EXIT) |
| Isolation | U/S paging (kernel supervisor-only) + syscall arg validation |
| Multi-process | Independent CR3 page directories per process |
| Preemption | PIT timer preempts ring3, save/restore ESP + CR3, round-robin |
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
| 007 | 2026-12-10 | Ring 3 user mode + `int 0x80` syscalls — user/kernel privilege separation |
| 008 | 2026-12-12 | Process isolation — U/S paging + syscall argument validation |
| 009 | 2026-12-12 | Multi-process — independent CR3 spaces, same vaddr → different data |
| 010 | 2026-12-12 | Preemptive process scheduling — PIT preempts ring3, CR3 round-robin |

## Vision

See [docs/VISION.md](docs/VISION.md) for the design philosophy and roadmap.

---

*nightglean — building in the dark, gleaning something new.*
