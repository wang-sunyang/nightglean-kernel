# nightglean-kernel

> 2026，nightglean 重新定义了操作系统。

从第一行汇编开始，构建新一代操作系统内核。

## 当前状态

- [x] 引导扇区：CPU 加电后打印宣言
- [ ] 保护模式切换
- [ ] 内核主体（C 语言）
- [ ] 内存管理
- [ ] 进程调度
- [ ] 文件系统

## 快速开始

```bash
# 安装依赖（Ubuntu/Debian）
sudo apt-get install nasm qemu-system-x86_64

# 编译
make

# 运行
make run
```

屏幕将显示：

```
  nightglean kernel
  Build 001 - the first line of code.
  2026, redefining operating systems.
```

## 目录结构

```
nightglean-kernel/
├── src/
│   └── boot.asm     # 引导扇区（第一行代码）
├── docs/
│   └── VISION.md    # 设计愿景
├── Makefile         # 构建脚本
└── README.md
```

## 技术栈

- 汇编（NASM）→ 引导阶段
- C → 内核主体
- QEMU → 测试环境
- x86 → 初始架构（后续扩展 RISC-V/ARM）

## 构建记录

| Build | 日期 | 里程碑 |
|-------|------|--------|
| 001 | 2026-12-09 | 引导扇区，屏幕打印宣言 |
