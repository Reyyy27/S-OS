# Makefile untuk SOS (Ubuntu / WSL2)
ASM = nasm
CC = gcc
LD = ld

CFLAGS = -m32 -ffreestanding -O0 -Wall -Wextra -fno-pie -fno-stack-protector
LDFLAGS = -m elf_i386 -T linker.ld

OBJS = boot.o kernel.o utils.o memory.o vfs.o sched_sync.o mart.o

all: sos.bin

boot.o: boot.asm
	$(ASM) -f elf32 boot.asm -o boot.o

%.o: %.c mart.h
	$(CC) $(CFLAGS) -c $< -o $@

sos.bin: $(OBJS)
	$(LD) $(LDFLAGS) -o sos.bin $(OBJS)

run: sos.bin
	qemu-system-i386 -kernel sos.bin -device isa-debug-exit,iobase=0xf4,iosize=0x04

clean:
	rm -f *.o sos.bin
