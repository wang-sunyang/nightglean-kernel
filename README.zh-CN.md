# nightglean-kernel

> **2026 — nightglean 重新定义了操作系统。**

从一个汇编字符开始构建的新一代操作系统内核。

🌐 **语言**: [English](README.md) | **简体中文**

[![Build 004](docs/build-004-screenshot.png)](docs/build-004-screenshot.png)

*Build 004 在 QEMU 中运行——位图页帧分配器 + first-fit 内核堆。页分配/释放、`0xDEADBEEF` 写入读回、`kmalloc` 完整性校验全部通过。*

## 当前状态

- [x] 引导扇区——上电打印宣言
- [x] 保护模式切换（GDT、A20、CR0.PE）
- [x] 32 位 C 内核主体——直接写 VGA 显存
- [x] 物理内存探测（BIOS E820）
- [x] 4KB 分页——identity mapping 128MB，CR3 + CR0.PG 已启用
- [x] 物理页帧管理器（PMM）——位图分配器，分配/释放
- [x] 内核堆——`kmalloc`/`kfree`，first-fit + 块合并
- [ ] 进程调度
- [ ] 文件系统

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
  │ 4. 自检：页分配/释放 + 写入读回 + kmalloc 完整性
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
| 测试环境 | QEMU |
| 初始架构 | x86（规划支持 RISC-V / ARM） |

## 构建记录

| 构建 | 日期 | 里程碑 |
|------|------|--------|
| 001 | 2026-12-09 | 引导扇区——屏幕打印宣言 |
| 002 | 2026-12-09 | 32 位保护模式 + C 内核——`CR0 PE=1` |
| 003 | 2026-12-09 | E820 探测 + 4KB 分页——`CR0 PG=1` |
| 004 | 2026-12-09 | PMM 位图分配器 + 内核堆——分配/释放测试通过 |

## 愿景

设计哲学与路线图见 [docs/VISION.md](docs/VISION.md)。

---

*nightglean——于暗处耕耘，拾取新知。*
