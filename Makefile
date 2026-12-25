all: supernova.img

run: supernova.img
	qemu-system-x86_64 -drive format=raw,file=supernova.img

supernova.img: boot.bin kernel.bin
	cat boot.bin kernel.bin > supernova.img
	dd if=/dev/zero bs=512 count=500 >> supernova.img

boot.bin: boot.s disk_load.s gdt.s 32bit_switch.s
	nasm -f bin boot.s -o boot.bin

kernel.bin: entry.o kernel.o irq_stubs.o pic.o irq_handlers.o idt.o paging.o heap.o kernel.ld
	ld -m elf_i386 -T kernel.ld --oformat binary entry.o kernel.o irq_stubs.o pic.o irq_handlers.o idt.o paging.o heap.o -o kernel.bin
	@test "$$(wc -c < kernel.bin)" -le 25600 || { echo "kernel.bin exceeds the 50-sector bootloader limit"; exit 1; }

entry.o: entry.s
	nasm -f elf32 entry.s -o entry.o

kernel.o: kernel.c keyboard.h keyboard_irq.h
	gcc -m32 -ffreestanding -fno-stack-protector -fno-pie -c kernel.c -o kernel.o

irq_stubs.o: irq_stubs.s
	nasm -f elf32 irq_stubs.s -o irq_stubs.o

pic.o: pic.s
	nasm -f elf32 pic.s -o pic.o

irq_handlers.o: irq_handlers.c ports.h
	gcc -m32 -ffreestanding -fno-stack-protector -fno-pie -c irq_handlers.c -o irq_handlers.o

idt.o: idt.c
	gcc -m32 -ffreestanding -fno-stack-protector -fno-pie -c idt.c -o idt.o

paging.o: paging.c
	gcc -m32 -ffreestanding -fno-stack-protector -fno-pie -c paging.c -o paging.o

heap.o: heap.c
	gcc -m32 -ffreestanding -fno-stack-protector -fno-pie -c heap.c -o heap.o

clean:
	rm -f *.bin *.o *.img

.PHONY: all run clean
