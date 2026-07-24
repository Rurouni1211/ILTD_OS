CC:=clang
LD:=ld.lld
CFLAGS:=-std=gnu11 -O2 -g -Wall -Wextra -Wpedantic -Werror -ffreestanding -fno-stack-protector -fno-stack-check -fno-lto -fno-pic -fno-pie -m64 -march=x86-64 -mno-red-zone -mcmodel=kernel -mno-mmx -mno-sse -mno-sse2 -Ikernel
ASFLAGS:=-g -ffreestanding -fno-pic -fno-pie -m64 -mno-red-zone
LDFLAGS:=-m elf_x86_64 -nostdlib -static -z max-page-size=0x1000 -T kernel/linker.ld
BUILD:=build
ISO_ROOT:=$(BUILD)/iso_root
KERNEL:=$(BUILD)/kernel.elf
ISO:=$(BUILD)/ILTD_OS.iso
LIMINE:=$(BUILD)/limine
CSRC:=$(shell find kernel -name '*.c')
SSRC:=$(shell find kernel -name '*.S')
OBJS:=$(patsubst %.c,$(BUILD)/%.o,$(CSRC)) $(patsubst %.S,$(BUILD)/%.o,$(SSRC))
.PHONY: all clean distclean run run-debug verify
all: $(ISO)
$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/%.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -c $< -o $@
$(KERNEL): $(OBJS)
	$(LD) $(LDFLAGS) $(OBJS) -o $@
$(LIMINE)/limine:
	@mkdir -p $(BUILD)
	rm -rf $(LIMINE)
	git clone --depth=1 --branch=v8.x-binary https://github.com/limine-bootloader/limine.git $(LIMINE)
	$(MAKE) -C $(LIMINE)
$(ISO): $(KERNEL) $(LIMINE)/limine limine.conf assets/boot.bmp
	rm -rf $(ISO_ROOT)
	mkdir -p $(ISO_ROOT)/boot/limine $(ISO_ROOT)/EFI/BOOT
	cp $(KERNEL) $(ISO_ROOT)/boot/kernel.elf
	cp limine.conf $(ISO_ROOT)/boot/limine/limine.conf
	cp assets/boot.bmp $(ISO_ROOT)/boot/boot.bmp
	cp $(LIMINE)/limine-bios.sys $(ISO_ROOT)/boot/limine/
	cp $(LIMINE)/limine-bios-cd.bin $(ISO_ROOT)/boot/limine/
	cp $(LIMINE)/limine-uefi-cd.bin $(ISO_ROOT)/boot/limine/
	cp $(LIMINE)/BOOTX64.EFI $(ISO_ROOT)/EFI/BOOT/
	cp $(LIMINE)/BOOTIA32.EFI $(ISO_ROOT)/EFI/BOOT/
	xorriso -as mkisofs -b boot/limine/limine-bios-cd.bin -no-emul-boot -boot-load-size 4 -boot-info-table --efi-boot boot/limine/limine-uefi-cd.bin -efi-boot-part --efi-boot-image --protective-msdos-label $(ISO_ROOT) -o $(ISO)
	$(LIMINE)/limine bios-install $(ISO)
DISK_IMAGE := disk/iltd_disk.img

$(DISK_IMAGE): tools/create_fat32_image.py
	mkdir -p disk
	python3 tools/create_fat32_image.py $(DISK_IMAGE) 64

run: $(ISO) $(DISK_IMAGE)
	qemu-system-x86_64 -machine pc -m 512M \
		-drive file=$(DISK_IMAGE),format=raw,if=ide,index=0,media=disk \
		-drive file=$(ISO),format=raw,if=ide,index=2,media=cdrom,readonly=on \
		-device rtl8139,netdev=net0 -netdev user,id=net0 \
		-boot order=d -serial file:build/serial.log -no-reboot -no-shutdown

run-debug: $(ISO) $(DISK_IMAGE)
	qemu-system-x86_64 -machine pc -m 512M \
		-drive file=$(DISK_IMAGE),format=raw,if=ide,index=0,media=disk \
		-drive file=$(ISO),format=raw,if=ide,index=2,media=cdrom,readonly=on \
		-device rtl8139,netdev=net0 -netdev user,id=net0 \
		-boot order=d -serial stdio -no-reboot -no-shutdown

verify: $(ISO)
	xorriso -indev $(ISO) -find / -type f -print
clean:
	rm -rf $(BUILD)/kernel $(ISO_ROOT) $(KERNEL) $(ISO)
distclean:
	rm -rf $(BUILD)
