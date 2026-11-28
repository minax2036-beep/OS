CC := clang
LD := ld.lld
CFLAGS := --target=x86_64-unknown-none-elf -std=c11 -O2 -Wall -Wextra \
          -ffreestanding -fno-stack-protector -fno-pic -fno-pie \
          -fno-builtin -fno-asynchronous-unwind-tables -fno-unwind-tables \
          -mno-red-zone -mcmodel=kernel -Iinclude
LDFLAGS := -nostdlib -static -z max-page-size=0x1000 -T kernel/linker.ld

LIMINE_DIR ?= limine
BUILD_DIR := build

.PHONY: all kernel iso clean
all: iso
kernel: $(BUILD_DIR)/kernel.elf

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/kernel.o: kernel/main.c include/limine.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/kernel.elf: $(BUILD_DIR)/kernel.o kernel/linker.ld
	$(LD) $(LDFLAGS) $< -o $@

iso: kernel
	test -x $(LIMINE_DIR)/limine
	rm -rf $(BUILD_DIR)/iso_root
	mkdir -p $(BUILD_DIR)/iso_root/boot/limine
	mkdir -p $(BUILD_DIR)/iso_root/EFI/BOOT
	cp $(BUILD_DIR)/kernel.elf $(BUILD_DIR)/iso_root/boot/kernel.elf
	cp limine.conf $(BUILD_DIR)/iso_root/boot/limine/limine.conf
	cp $(LIMINE_DIR)/limine-bios.sys $(BUILD_DIR)/iso_root/boot/limine/
	cp $(LIMINE_DIR)/limine-bios-cd.bin $(BUILD_DIR)/iso_root/boot/limine/
	cp $(LIMINE_DIR)/limine-uefi-cd.bin $(BUILD_DIR)/iso_root/boot/limine/
	cp $(LIMINE_DIR)/BOOTX64.EFI $(BUILD_DIR)/iso_root/EFI/BOOT/
	xorriso -as mkisofs -R -r -J \
		-b boot/limine/limine-bios-cd.bin \
		-no-emul-boot -boot-load-size 4 -boot-info-table \
		--efi-boot boot/limine/limine-uefi-cd.bin \
		-efi-boot-part --efi-boot-image --protective-msdos-label \
		$(BUILD_DIR)/iso_root -o $(BUILD_DIR)/MinaOS.iso
	$(LIMINE_DIR)/limine bios-install $(BUILD_DIR)/MinaOS.iso

clean:
	rm -rf $(BUILD_DIR)
