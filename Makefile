# ============================================================
#  nightglean kernel - 构建脚本
#  Build 004: bootloader + PMM + heap
# ============================================================

NASM  := nasm
CC    := gcc
LD    := ld
QEMU  := qemu-system-x86_64
BUILD := build

BOOT_BIN   := $(BUILD)/boot.bin
ENTRY_O    := $(BUILD)/kernel_entry.o
KERNEL_O   := $(BUILD)/kernel.o
PMM_O      := $(BUILD)/pmm.o
HEAP_O     := $(BUILD)/heap.o
KERNEL_ELF := $(BUILD)/kernel.elf
KERNEL_BIN := $(BUILD)/kernel.bin
IMG        := $(BUILD)/nightglean.img

# gcc 编译 32 位裸机代码：禁用标准库、禁用内建函数、freestanding
CFLAGS := -m32 -ffreestanding -fno-builtin -fno-stack-protector \
          -Wall -Wextra -O2 -I src
LDFLAGS := -m elf_i386 -T src/linker.ld --nostdlib
OBJS   := $(ENTRY_O) $(KERNEL_O) $(PMM_O) $(HEAP_O)

.PHONY: all run clean

all: $(IMG)

$(BUILD):
	mkdir -p $(BUILD)

# 1. 汇编编译引导扇区 (512 字节)
$(BOOT_BIN): src/boot.asm | $(BUILD)
	$(NASM) -f bin $< -o $@
	@echo "[1/6] 引导扇区: $$(stat -c%s $@) 字节"

# 2. 汇编编译 32 位内核入口
$(ENTRY_O): src/kernel_entry.asm | $(BUILD)
	$(NASM) -f elf32 $< -o $@
	@echo "[2/6] 内核入口已编译"

# 3-5. gcc 编译各 C 模块
$(KERNEL_O): src/kernel.c src/pmm.h src/heap.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[3/6] kernel.c 已编译"

$(PMM_O): src/pmm.c src/pmm.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[4/6] pmm.c 已编译"

$(HEAP_O): src/heap.c src/heap.h src/pmm.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[5/6] heap.c 已编译"

# 6. 链接 -> 纯二进制
$(KERNEL_ELF): $(OBJS) src/linker.ld
	$(LD) $(LDFLAGS) -o $@ $(OBJS)

$(KERNEL_BIN): $(KERNEL_ELF)
	objcopy -O binary $< $@
	@echo "[6/6] 内核二进制: $$(stat -c%s $@) 字节"

# 7. 拼接引导扇区 + 内核 = 最终镜像
#    truncate 到 16384 字节 (32 sectors)：从 sector 2 读 16 扇区需要到 sector 17，
#    镜像必须至少有 18 扇区，留余量到 32 扇区。.bss 运行时清零，无需从磁盘读。
$(IMG): $(BOOT_BIN) $(KERNEL_BIN)
	cat $(BOOT_BIN) $(KERNEL_BIN) > $@
	truncate -s 16384 $@
	@echo "✅ 镜像生成: $@ ($$(stat -c%s $@) 字节)"

# 在 QEMU 虚拟机里运行
run: $(IMG)
	$(QEMU) -m 128M -drive format=raw,file=$(IMG) -serial mon:stdio

clean:
	rm -rf $(BUILD)
