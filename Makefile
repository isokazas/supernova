all: supernova.img

run: supernova.img
	qemu-system-x86_64 -drive format=raw,file=supernova.img

supernova.img: boot.bin kernel.bin
	@if [ ! -e "$@" ]; then dd if=/dev/zero of="$@" bs=512 count=2048 status=none; fi
	@if [ "$$(wc -c < "$@")" -lt 1048576 ]; then truncate -s 1048576 "$@"; fi
	dd if=/dev/zero of="$@" bs=512 seek=1 count=100 conv=notrunc status=none
	dd if=boot.bin of="$@" bs=512 count=1 conv=notrunc status=none
	dd if=kernel.bin of="$@" bs=512 seek=1 conv=notrunc status=none

boot.bin: boot.s disk_load.s gdt.s 32bit_switch.s print_string.s
	nasm -f bin boot.s -o boot.bin

kernel.bin: entry.o kernel.o graphics.o desktop.o input.o terminal_gui.o irq_stubs.o pic.o irq_handlers.o idt.o paging.o heap.o ata_pio.o nitrofs.o kernel.ld
	ld -m elf_i386 -T kernel.ld --oformat binary entry.o kernel.o graphics.o desktop.o input.o terminal_gui.o irq_stubs.o pic.o irq_handlers.o idt.o paging.o heap.o ata_pio.o nitrofs.o -o kernel.bin
	@test "$$(wc -c < kernel.bin)" -le 51200 || { echo "kernel.bin exceeds the 100-sector bootloader limit"; exit 1; }

entry.o: entry.s
	nasm -f elf32 entry.s -o entry.o
kernel.o: kernel.c desktop.h graphics.h memory.h heap.h boot_info.h nitrofs.h
	gcc -m32 -O2 -ffreestanding -fno-stack-protector -fno-pie -fno-builtin -c kernel.c -o kernel.o
graphics.o: graphics.c graphics.h ports.h boot_info.h memory.h
	gcc -m32 -O2 -ffreestanding -fno-stack-protector -fno-pie -fno-builtin -c graphics.c -o graphics.o
desktop.o: desktop.c desktop.h graphics.h input.h terminal_gui.h ports.h memory.h heap.h nitrofs.h
	gcc -m32 -O2 -ffreestanding -fno-stack-protector -fno-pie -fno-builtin -c desktop.c -o desktop.o
input.o: input.c input.h keyboard.h ports.h
	gcc -m32 -O2 -ffreestanding -fno-stack-protector -fno-pie -fno-builtin -c input.c -o input.o
terminal_gui.o: terminal_gui.c terminal_gui.h terminal.c keyboard.h nitrofs.h memory.h heap.h
	gcc -m32 -O2 -ffreestanding -fno-stack-protector -fno-pie -fno-builtin -c terminal_gui.c -o terminal_gui.o
irq_stubs.o: irq_stubs.s
	nasm -f elf32 irq_stubs.s -o irq_stubs.o
pic.o: pic.s
	nasm -f elf32 pic.s -o pic.o
irq_handlers.o: irq_handlers.c ports.h
	gcc -m32 -O2 -ffreestanding -fno-stack-protector -fno-pie -fno-builtin -c irq_handlers.c -o irq_handlers.o
idt.o: idt.c
	gcc -m32 -ffreestanding -fno-stack-protector -fno-pie -fno-builtin -c idt.c -o idt.o
paging.o: paging.c memory.h boot_info.h
	gcc -m32 -O2 -ffreestanding -fno-stack-protector -fno-pie -fno-builtin -c paging.c -o paging.o
heap.o: heap.c heap.h memory.h
	gcc -m32 -O2 -ffreestanding -fno-stack-protector -fno-pie -fno-builtin -c heap.c -o heap.o
ata_pio.o: ata_pio.c ata_pio.h ports.h
	gcc -m32 -O2 -ffreestanding -fno-stack-protector -fno-pie -fno-builtin -c ata_pio.c -o ata_pio.o
nitrofs.o: nitrofs.c nitrofs.h ata_pio.h
	gcc -m32 -O2 -ffreestanding -fno-stack-protector -fno-pie -fno-builtin -c nitrofs.c -o nitrofs.o
# Keep the disk image because it contains persistent NitroFS data.
clean:
	rm -f *.bin *.o

test-memory:
	gcc -std=c11 -Wall -Wextra -Werror -fno-builtin -I. tests/memory_allocator_test.c paging.c -o /tmp/nitro-memory-test
	/tmp/nitro-memory-test
	gcc -std=c11 -Wall -Wextra -Werror -fno-builtin -I. tests/heap_test.c heap.c -o /tmp/nitro-heap-test
	/tmp/nitro-heap-test

test-filesystem:
	gcc -std=c11 -Wall -Wextra -Werror -fno-builtin -I. tests/nitrofs_test.c nitrofs.c -o /tmp/nitrofs-test
	/tmp/nitrofs-test

test: test-memory test-filesystem
.PHONY: all run clean test-memory test-filesystem test
