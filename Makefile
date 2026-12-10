# ============================================================
#  nightglean kernel - 构建脚本
#  Build 006: NGFS filesystem + preemptive multitasking
# ============================================================

NASM  := nasm
CC    := gcc
LD    := ld
QEMU  := qemu-system-x86_64
BUILD := build

BOOT_BIN   := $(BUILD)/boot.bin
ENTRY_O    := $(BUILD)/kernel_entry.o
INTR_O     := $(BUILD)/interrupt.o
KERNEL_O   := $(BUILD)/kernel.o
PMM_O      := $(BUILD)/pmm.o
HEAP_O     := $(BUILD)/heap.o
SCHED_O    := $(BUILD)/sched.o
FS_O       := $(BUILD)/fs.o
KERNEL_ELF := $(BUILD)/kernel.elf
KERNEL_BIN := $(BUILD)/kernel.bin
IMG        := $(BUILD)/nightglean.img

CFLAGS := -m32 -ffreestanding -fno-builtin -fno-stack-protector -fno-pie -fno-pic \
          -Wall -Wextra -O2 -I src
LDFLAGS := -m elf_i386 -T src/linker.ld --nostdlib -no-pie
OBJS   := $(ENTRY_O) $(INTR_O) $(KERNEL_O) $(PMM_O) $(HEAP_O) $(SCHED_O) $(FS_O)

.PHONY: all run clean

all: $(IMG)

$(BUILD):
	mkdir -p $(BUILD)

$(BOOT_BIN): src/boot.asm | $(BUILD)
	$(NASM) -f bin $< -o $@
	@echo "[1/8] 引导扇区: $$(stat -c%s $@) 字节"

$(ENTRY_O): src/kernel_entry.asm | $(BUILD)
	$(NASM) -f elf32 $< -o $@
	@echo "[2/8] 内核入口已编译"

$(INTR_O): src/interrupt.asm | $(BUILD)
	$(NASM) -f elf32 $< -o $@
	@echo "[3/8] 中断例程已编译"

$(KERNEL_O): src/kernel.c src/pmm.h src/heap.h src/sched.h src/fs.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[4/8] kernel.c 已编译"

$(PMM_O): src/pmm.c src/pmm.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[5/8] pmm.c 已编译"

$(HEAP_O): src/heap.c src/heap.h src/pmm.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[6/8] heap.c 已编译"

$(SCHED_O): src/sched.c src/sched.h src/pmm.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[7/8] sched.c 已编译"

$(FS_O): src/fs.c src/fs.h src/pmm.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[8/8] fs.c 已编译"

$(KERNEL_ELF): $(OBJS) src/linker.ld
	$(LD) $(LDFLAGS) -o $@ $(OBJS)

$(KERNEL_BIN): $(KERNEL_ELF)
	objcopy -O binary $< $@
	@echo "内核二进制: $$(stat -c%s $@) 字节"

$(IMG): $(BOOT_BIN) $(KERNEL_BIN)
	cat $(BOOT_BIN) $(KERNEL_BIN) > $@
	truncate -s 14336 $@
	@echo "✅ 镜像生成: $@ ($$(stat -c%s $@) 字节)"

run: $(IMG)
	$(QEMU) -m 128M -drive format=raw,file=$(IMG) -serial mon:stdio

clean:
	rm -rf $(BUILD)
