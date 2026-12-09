# ============================================================
#  nightglean kernel - 构建脚本
# ============================================================

NASM  := nasm
QEMU  := qemu-system-x86_64
BUILD := build
IMG   := $(BUILD)/nightglean.img

.PHONY: all run clean

all: $(IMG)

$(BUILD):
	mkdir -p $(BUILD)

# 把汇编源码编译成 512 字节的引导镜像
$(IMG): src/boot.asm | $(BUILD)
	$(NASM) -f bin $< -o $@
	@echo "镜像生成: $@ ($$(stat -c%s $@) 字节)"

# 在 QEMU 虚拟机里运行
run: $(IMG)
	$(QEMU) -m 64M -drive format=raw,file=$(IMG) -serial mon:stdio

clean:
	rm -rf $(BUILD)
