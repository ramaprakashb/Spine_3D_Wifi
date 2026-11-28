CC = "C:/Program Files (x86)/Arm GNU Toolchain arm-none-eabi/13.2 Rel1/bin/arm-none-eabi-gcc.exe"
OBJCOPY = "C:/Program Files (x86)/Arm GNU Toolchain arm-none-eabi/13.2 Rel1/bin/arm-none-eabi-objcopy.exe"
SIZE = "C:/Program Files (x86)/Arm GNU Toolchain arm-none-eabi/13.2 Rel1/bin/arm-none-eabi-size.exe"

CFLAGS = -mcpu=cortex-m33 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=soft -Os -Wall -Wextra -ffunction-sections -fdata-sections -fno-tree-loop-distribute-patterns
LDFLAGS = -T ra6e2.ld -nostdlib -Wl,--gc-sections -Wl,-Map=wifi_ra6e2.map

all: wifi_ra6e2.bin

wifi_ra6e2.elf: startup.c main.c ra6e2.ld
	$(CC) $(CFLAGS) $(LDFLAGS) startup.c main.c -o $@
	$(SIZE) $@

wifi_ra6e2.bin: wifi_ra6e2.elf
	$(OBJCOPY) -O binary $< $@

clean:
	del /Q wifi_ra6e2.elf wifi_ra6e2.bin wifi_ra6e2.map 2>nul
