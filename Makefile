# ============================================================
#  nightglean kernel - 构建脚本
#  Build 002: bootloader + 32-bit C kernel
# ============================================================

NASM  := nasm
CC    := gcc
LD    := ld
QEMU  := qemu-system-x86_64
BUILD := build

BOOT_BIN   := $(BUILD)/boot.bin
ENTRY_O    := $(BUILD)/kernel_entry.o
KERNEL_O   := $(BUILD)/kernel.o
KERNEL_ELF := $(BUILD)/kernel.elf
KERNEL_BIN := $(BUILD)/kernel.bin
IMG        := $(BUILD)/nightglean.img

# gcc 编译 32 位裸机代码：禁用标准库、禁用内建函数、freestanding
CFLAGS := -m32 -ffreestanding -fno-builtin -fno-stack-protector \
          -Wall -Wextra -O2 -I src
LDFLAGS := -m elf_i386 -T src/linker.ld --nostdlib

.PHONY: all run clean

all: $(IMG)

$(BUILD):
	mkdir -p $(BUILD)

# 1. 汇编编译引导扇区 (512 字节)
$(BOOT_BIN): src/boot.asm | $(BUILD)
	$(NASM) -f bin $< -o $@
	@echo "[1/4] 引导扇区: $$(stat -c%s $@) 字节"

# 2. 汇编编译 32 位内核入口 (ELF32 目标文件)
$(ENTRY_O): src/kernel_entry.asm | $(BUILD)
	$(NASM) -f elf32 $< -o $@
	@echo "[2/4] 内核入口已编译"

# 3. gcc 编译 C 内核主体
$(KERNEL_O): src/kernel.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[3/4] C 内核已编译"

# 4. 链接成内核 ELF，再转成纯二进制
$(KERNEL_ELF): $(ENTRY_O) $(KERNEL_O) src/linker.ld
	$(LD) $(LDFLAGS) -o $@ $(ENTRY_O) $(KERNEL_O)

$(KERNEL_BIN): $(KERNEL_ELF)
	objcopy -O binary $< $@
	@echo "[4/4] 内核二进制: $$(stat -c%s $@) 字节"

# 5. 拼接引导扇区 + 内核 = 最终镜像
#    用 truncate 补齐到 8192 字节，确保 BIOS int 13h 读取时不越界
$(IMG): $(BOOT_BIN) $(KERNEL_BIN)
	cat $(BOOT_BIN) $(KERNEL_BIN) > $@
	truncate -s 8192 $@
	@echo "✅ 镜像生成: $@ ($$(stat -c%s $@) 字节)"

# 在 QEMU 虚拟机里运行
run: $(IMG)
	$(QEMU) -m 64M -drive format=raw,file=$(IMG) -serial mon:stdio

clean:
	rm -rf $(BUILD)
