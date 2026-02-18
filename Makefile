KERNEL_CFLAGS = -ffreestanding -fno-stack-protector -fno-pic -fno-pie -mcmodel=kernel -mno-red-zone -O2 -Wall -Wextra
KERNEL_LDFLAGS = -nostdlib -T kernel/linker.ld

ISO = ILTD_os.iso
OVMF = /usr/share/OVMF/OVMF_CODE_4M.fd

all: iso

kernel.elf: kernel/start.S kernel/kernel.c kernel/linker.ld kernel/limine.h
	clang --target=x86_64-elf $(KERNEL_CFLAGS) -c kernel/start.S -o start.o
	clang --target=x86_64-elf $(KERNEL_CFLAGS) -c kernel/kernel.c -o kernel.o
	ld.lld $(KERNEL_LDFLAGS) -no-pie start.o kernel.o -o iso_root/kernel.elf
	rm -f start.o kernel.o

iso: kernel.elf
	mkdir -p iso_root/EFI/BOOT
	# Copy Limine boot files into ISO root
	cp -f limine/BOOTX64.EFI iso_root/EFI/BOOT/BOOTX64.EFI
	cp -f limine/limine-bios-cd.bin iso_root/limine-bios-cd.bin
	cp -f limine/limine-uefi-cd.bin iso_root/limine-uefi-cd.bin
#	cp -f limine/limine.sys iso_root/limine.sys
	# Build ISO
	xorriso -as mkisofs -b limine-bios-cd.bin \
		-no-emul-boot -boot-load-size 4 -boot-info-table \
		-eltorito-alt-boot -e limine-uefi-cd.bin \
		-no-emul-boot \
		-isohybrid-gpt-basdat \
		-o $(ISO) iso_root
	# Patch/install Limine to ISO (needed for BIOS boot; harmless otherwise)
#	./limine/limine-deploy disabled

run: iso
	qemu-system-x86_64 -m 512M \
		-cdrom $(ISO) \
		-bios $(OVMF) \
		-serial stdio

clean:
	rm -f $(ISO) iso_root/kernel.elf

