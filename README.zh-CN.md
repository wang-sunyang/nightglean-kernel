# nightglean-kernel

> **2026 — nightglean 重新定义了操作系统。**

从一个汇编字符开始构建的新一代操作系统内核。

🌐 **语言**: [English](README.md) | **简体中文**

[![Build 009](docs/build-009-screenshot.png)](docs/build-009-screenshot.png)

*Build 009 在 QEMU 中运行——两个进程各有独立 CR3 页目录，都访问虚拟地址 0x40000 却读到不同数据（'A' 和 'B'），证明地址空间相互独立。*

## 当前状态

- [x] 引导扇区——上电打印宣言
- [x] 保护模式切换（GDT、A20、CR0.PE）
- [x] 32 位 C 内核主体——直接写 VGA 显存
- [x] 物理内存探测（BIOS E820）
- [x] 4KB 分页——identity mapping 128MB，CR3 + CR0.PG 已启用
- [x] 物理页帧管理器（PMM）——位图分配器，分配/释放
- [x] 内核堆——`kmalloc`/`kfree`，first-fit + 块合并
- [x] 抢占式调度器——IDT + PIC + PIT @ 100Hz，轮转上下文切换
- [x] NGFS 文件系统——64KB RAM disk，超级块 + inode + 位图，完整 CRUD
- [x] Ring 3 用户态 + `int 0x80` 系统调用（GDT 用户段、TSS、系统调用门）
- [x] 进程隔离——U/S 分页（内核页仅 supervisor 可访问）+ 系统调用参数校验
- [x] 多进程——独立 CR3 页目录，相同虚拟地址映射到不同物理数据

## 快速开始

```bash
# 安装依赖（Ubuntu/Debian）
sudo apt-get install nasm qemu-system-x86 build-essential

# 编译并运行
make
make run
```

预期输出：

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

TWO PROCESSES, INDEPENDENT CR3 ADDRESS SPACES:
A : my private page @0x40000 (independent CR3 space)
B : my private page @0x40000 (independent CR3 space)
LIVE TASK COUNTERS (preemptive, ring0 kernel tasks):
  [A] counter: 96       << running
  [B] counter: 96       << running
  [C] counter: 96       << running
```

## 架构

```
BIOS
  │ 把 boot.bin 加载到 0x7C00
  ▼
boot.asm (16 位实模式)
  │ 1. 通过 CHS 读盘把内核加载到 0x10000
  │ 2. 通过 INT 15h/E820 探测内存 -> 缓冲区 0x8000
  │ 3. lgdt -> A20 -> CR0.PE=1 -> 远跳转到 0x08:0x10000
  ▼
kernel_entry.asm (32 位) -> kernel.c
  │ 1. setup_paging(): 32 个页表，identity-map 128MB，CR3 + CR0.PG
  │ 2. pmm_init(): 基于 E820 RAM 区域的位图分配器
  │ 3. heap_init(): 建立在 PMM 页之上的 first-fit 内核堆
  │ 4. fs_init(): 从 PMM 分配 16 页作 RAM disk，格式化 NGFS
  │ 5. 自检：创建/写入/读取/列目录/删除文件，校验数据
  │ 6. gdt_install(): 内核+用户段(DPL3) + TSS
  │ 7. syscall_init(): int 0x80 DPL3 门，然后 lidt
  │ 8. switch_to_user(): iret 进入 ring 3 用户程序
  │    → 用户调用 SYS_PRINT (int 0x80) → 内核写 VGA
  │    → 用户调用 SYS_EXIT → 内核在 ring 0 恢复
  │ 9. kernel_boot_tasks(): sched_init()(IDT+PIC+PIT)，创建3任务，
  │    sched_start(): iret 进入任务0；定时器 IRQ 驱动轮转
  │
  │  每次定时器 tick：irq0_stub 保存完整寄存器帧，
  │  timer_isr() 选择下一任务，交换 ESP，popad + iret 恢复执行。
  │
  │  注意：PDE 和 PTE 都必须设 U/S 位，用户态内存访问才合法；
  │  用户态在 PIC 重映射前以 IF=0 运行。
  │
  │  Build 008 隔离：
  │  - 内核页（代码/数据/VGA/内核栈/页表）：U/S=0
  │    → 用户态任何访问触发 #PF（硬件强制边界）。
  │  - 仅用户代码/字符串/栈页为 U/S=1。
  │  - SYS_PRINT 校验 EBX 缓冲区必须在用户页内；传入 0xB8000
  │    （VGA）返回 0xFFFFFFFE，不解引用非法指针。
  │
  │  Build 009 多进程：
  │  - process_init() 建立 2 个页目录，各有自己的 PDE[0] 页表；
  │    其他 PDE 从内核复制（identity 内核映射）。
  │  - 每个进程的私有数据页（虚拟 0x40000）映射到不同物理页（'A'/'B'）。
  │  - 同一用户程序 + 同一虚拟地址，不同 CR3 → 读到不同数据。
  │    SYS_EXIT → kernel_resume_after_user() 启动下一进程，
  │    最后恢复内核 CR3 并启动多任务。
```

## 仓库结构

```
nightglean-kernel/
├── src/
│   ├── boot.asm           # 第一阶段引导程序
│   ├── kernel_entry.asm   # 32 位内核入口
│   ├── kernel.c / .h      # 内核主体 + 分页设置
│   ├── pmm.c / pmm.h      # 物理页帧管理器（位图）
│   ├── heap.c / heap.h    # 内核堆（kmalloc/kfree）
│   ├── interrupt.asm      # IDT 加载、IRQ0 桩、任务切换原语
│   ├── sched.c / sched.h  # IDT/PIC/PIT + 轮转调度器
│   ├── fs.c / fs.h        # RAM disk 上的 NGFS 文件系统
│   ├── gdt.c / gdt.h      # 含用户段 + TSS 的 GDT
│   ├── syscall.c / .h     # int 0x80 分发器 + ring3 启动器
│   ├── syscall_asm.asm    # 系统调用桩 + ring3 用户程序
│   ├── process.c / .h     # 每进程页目录（CR3 地址空间）
│   └── linker.ld          # 链接脚本（内核位于 0x10000，导出 _kernel_end）
├── docs/                  # VISION + 各构建截图
├── Makefile
├── README.md              # 英文（默认）
└── README.zh-CN.md        # 简体中文
```

## 技术栈

| 层次 | 选型 |
|------|------|
| 引导阶段 | 汇编（NASM，16 位实模式） |
| 内核主体 | C（freestanding，无标准库） |
| 内存探测 | BIOS E820（INT 15h） |
| 分页 | 4KB 页，identity mapping 128MB |
| 物理内存 | 位图页帧分配器 |
| 内核堆 | First-fit + 块合并 |
| 中断 | IDT + 8259A PIC（已重映射） |
| 定时器 | 8253/8254 PIT @ 100Hz |
| 调度器 | 抢占式轮转，软件上下文切换 |
| 文件系统 | NGFS——RAM disk，超级块 + inode + 位图 |
| 特权级 | Ring 0 内核 + Ring 3 用户（GDT DPL3 段） |
| 系统调用 | `int 0x80` 门 → 分发（SYS_PRINT、SYS_GETPID、SYS_EXIT） |
| 隔离 | U/S 分页（内核页仅 supervisor）+ 系统调用参数校验 |
| 多进程 | 每进程独立 CR3 页目录 |
| 测试环境 | QEMU |
| 初始架构 | x86（规划支持 RISC-V / ARM） |

## 构建记录

| 构建 | 日期 | 里程碑 |
|------|------|--------|
| 001 | 2026-12-09 | 引导扇区——屏幕打印宣言 |
| 002 | 2026-12-09 | 32 位保护模式 + C 内核——`CR0 PE=1` |
| 003 | 2026-12-09 | E820 探测 + 4KB 分页——`CR0 PG=1` |
| 004 | 2026-12-09 | PMM 位图分配器 + 内核堆——分配/释放测试通过 |
| 005 | 2026-12-10 | 抢占式轮转调度器——3 任务，PIT 驱动上下文切换 |
| 006 | 2026-12-10 | NGFS 文件系统——64KB RAM disk，完整创建/写入/读取/删除 |
| 007 | 2026-12-10 | Ring 3 用户态 + `int 0x80` 系统调用——用户/内核特权隔离 |
| 008 | 2026-12-12 | 进程隔离——U/S 分页 + 系统调用参数校验 |
| 009 | 2026-12-12 | 多进程——独立 CR3 空间，相同虚拟地址读到不同数据 |

## 愿景

设计哲学与路线图见 [docs/VISION.md](docs/VISION.md)。

---

*nightglean——于暗处耕耘，拾取新知。*
