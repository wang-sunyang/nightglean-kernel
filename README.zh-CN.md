# nightglean-kernel

> **2026 — nightglean 重新定义了操作系统。**

从一个汇编字符开始构建的新一代操作系统内核。

🌐 **语言**: [English](README.md) | **简体中文**

[![Build 005](docs/build-005-screenshot.png)](docs/build-005-screenshot.png)

*Build 005 在 QEMU 中运行——抢占式轮转调度器。三个独立任务各自递增计数器，由 100Hz PIT 定时器中断驱动切换。*

## 当前状态

- [x] 引导扇区——上电打印宣言
- [x] 保护模式切换（GDT、A20、CR0.PE）
- [x] 32 位 C 内核主体——直接写 VGA 显存
- [x] 物理内存探测（BIOS E820）
- [x] 4KB 分页——identity mapping 128MB，CR3 + CR0.PG 已启用
- [x] 物理页帧管理器（PMM）——位图分配器，分配/释放
- [x] 内核堆——`kmalloc`/`kfree`，first-fit + 块合并
- [x] 抢占式调度器——IDT + PIC + PIT @ 100Hz，轮转上下文切换
- [ ] 文件系统

## 快速开始

```bash
# 安装依赖（Ubuntu/Debian）
sudo apt-get install nasm qemu-system-x86 build-essential

# 编译并运行
make
make run
```

预期输出（三个任务计数器持续递增）：

```
MEMORY: paging(128MB) + PMM(32639 pages) + heap OK
TIMER : PIT @ 100Hz, IRQ0 -> vector 32, PIC remapped
SCHED : round-robin, 3 tasks, preemptive context switch

LIVE TASK COUNTERS (watch all three advance):
  [A] counter: 96       << running
  [B] counter: 96       << running
  [C] counter: 96       << running

CR0 = 0x80000011  (PG=1, PE=1)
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
  │ 4. sched_init(): IDT + PIC 重映射 + PIT @ 100Hz
  │ 5. 创建 3 个任务，各有独立 4KB 栈 + 寄存器帧
  │ 6. sched_start(): iret 进入任务0；定时器 IRQ 驱动轮转
  │
  │  每次定时器 tick：irq0_stub 保存完整寄存器帧，
  │  timer_isr() 选择下一任务，交换 ESP，popad + iret 恢复执行。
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

## 愿景

设计哲学与路线图见 [docs/VISION.md](docs/VISION.md)。

---

*nightglean——于暗处耕耘，拾取新知。*
