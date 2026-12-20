# Builds every sample app with the PlatformIO RISC-V compiler.
# Usage: make -C runtime/apps   (or set RISCV_GCC / RISCV_OBJCOPY)

TOOLCHAIN_DIR ?= $(shell echo $$HOME)/.platformio/packages/toolchain-riscv32-esp/bin
RISCV_GCC ?= $(shell command -v riscv32-esp-elf-gcc 2>/dev/null || echo $(TOOLCHAIN_DIR)/riscv32-esp-elf-gcc)
RISCV_OBJCOPY ?= $(shell command -v riscv32-esp-elf-objcopy 2>/dev/null || echo $(TOOLCHAIN_DIR)/riscv32-esp-elf-objcopy)

CFLAGS = -march=rv32im -mabi=ilp32 -Os -ffreestanding -nostdlib -ffunction-sections -fdata-sections \
         -fno-builtin -Wall -Wextra -I../sdk
LDFLAGS = -T ../sdk/app.ld -Wl,--gc-sections -Wl,--build-id=none -Wl,--no-warn-rwx-segments

APPS = hello dice lights selftest

all: $(foreach app,$(APPS),build/$(app)/app.bin)

build/%/app.bin: %/app.c ../sdk/start.S ../sdk/app.ld ../sdk/deck.h ../sdk/deck_calls.h ../sdk/deck_util.h
	@mkdir -p build/$*
	$(RISCV_GCC) $(CFLAGS) $(LDFLAGS) ../sdk/start.S $< -o build/$*/app.elf
	$(RISCV_OBJCOPY) -O binary build/$*/app.elf build/$*/app.bin

clean:
	rm -rf build

.PHONY: all clean
