# Makefile untuk MartOS (Ubuntu / WSL2)
ASM = nasm
CC = gcc
LD = ld

CFLAGS = -m32 -ffreestanding -O0 -Wall -Wextra -fno-pie -fno-stack-protector
LDFLAGS = -m elf_i386 -T linker.ld

OBJS = boot.o kernel.o utils.o memory.o vfs.o sched_sync.o mart.o

all: martos.bin

boot.o: boot.asm
	$(ASM) -f elf32 boot.asm -o boot.o

%.o: %.c mart.h
	$(CC) $(CFLAGS) -c $< -o $@

martos.bin: $(OBJS)
	$(LD) $(LDFLAGS) -o martos.bin $(OBJS)

run: martos.bin
	qemu-system-i386 -kernel martos.bin

clean:
	rm -f *.o martos.bin
