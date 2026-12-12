# ============================================================
#  nightglean kernel - 构建脚本
#  Build 007: ring 3 user mode + system calls
# ============================================================

NASM  := nasm
CC    := gcc
LD    := ld
QEMU  := qemu-system-x86_64
BUILD := build

BOOT_BIN   := $(BUILD)/boot.bin
ENTRY_O    := $(BUILD)/kernel_entry.o
INTR_O     := $(BUILD)/interrupt.o
SYSCALL_O  := $(BUILD)/syscall_asm.o
KERNEL_O   := $(BUILD)/kernel.o
PMM_O      := $(BUILD)/pmm.o
HEAP_O     := $(BUILD)/heap.o
SCHED_O    := $(BUILD)/sched.o
FS_O       := $(BUILD)/fs.o
GDT_O      := $(BUILD)/gdt.o
PROCESS_O  := $(BUILD)/process.o
SYSCALL_C_O:= $(BUILD)/syscall.o
KERNEL_ELF := $(BUILD)/kernel.elf
KERNEL_BIN := $(BUILD)/kernel.bin
IMG        := $(BUILD)/nightglean.img

CFLAGS := -m32 -ffreestanding -fno-builtin -fno-stack-protector -fno-pie -fno-pic \
          -Wall -Wextra -O2 -I src
LDFLAGS := -m elf_i386 -T src/linker.ld --nostdlib -no-pie
OBJS   := $(ENTRY_O) $(INTR_O) $(SYSCALL_O) $(KERNEL_O) $(PMM_O) $(HEAP_O) $(SCHED_O) $(FS_O) $(GDT_O) $(PROCESS_O) $(SYSCALL_C_O)

.PHONY: all run clean

all: $(IMG)

$(BUILD):
	mkdir -p $(BUILD)

$(BOOT_BIN): src/boot.asm | $(BUILD)
	$(NASM) -f bin $< -o $@
	@echo "[1/10] 引导扇区: $$(stat -c%s $@) 字节"

$(ENTRY_O): src/kernel_entry.asm | $(BUILD)
	$(NASM) -f elf32 $< -o $@
	@echo "[2/10] 内核入口已编译"

$(INTR_O): src/interrupt.asm | $(BUILD)
	$(NASM) -f elf32 $< -o $@
	@echo "[3/10] 中断例程已编译"

$(SYSCALL_O): src/syscall_asm.asm | $(BUILD)
	$(NASM) -f elf32 $< -o $@
	@echo "[4/10] 系统调用汇编已编译"

$(KERNEL_O): src/kernel.c src/pmm.h src/heap.h src/sched.h src/fs.h src/gdt.h src/syscall.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[5/10] kernel.c 已编译"

$(PMM_O): src/pmm.c src/pmm.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[6/10] pmm.c 已编译"

$(HEAP_O): src/heap.c src/heap.h src/pmm.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[7/10] heap.c 已编译"

$(SCHED_O): src/sched.c src/sched.h src/pmm.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[8/10] sched.c 已编译"

$(FS_O): src/fs.c src/fs.h src/pmm.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[9/10] fs.c 已编译"

$(GDT_O): src/gdt.c src/gdt.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[10/11] gdt.c 已编译"

$(PROCESS_O): src/process.c src/process.h src/pmm.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[11/11] process.c 已编译"

$(SYSCALL_C_O): src/syscall.c src/syscall.h src/gdt.h src/sched.h src/process.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[12/12] syscall.c 已编译"

$(KERNEL_ELF): $(OBJS) src/linker.ld
	$(LD) $(LDFLAGS) -o $@ $(OBJS)

$(KERNEL_BIN): $(KERNEL_ELF)
	objcopy -O binary $< $@
	@echo "内核二进制: $$(stat -c%s $@) 字节"

$(IMG): $(BOOT_BIN) $(KERNEL_BIN)
	cat $(BOOT_BIN) $(KERNEL_BIN) > $@
	truncate -s 20480 $@
	@echo "✅ 镜像生成: $@ ($$(stat -c%s $@) 字节)"

run: $(IMG)
	$(QEMU) -m 128M -drive format=raw,file=$(IMG) -serial mon:stdio

clean:
	rm -rf $(BUILD)
