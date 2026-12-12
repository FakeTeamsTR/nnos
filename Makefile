ASM = nasm
CC  = gcc
CXX = g++
LD  = ld
PYTHON ?= python3

ASMFLAGS = -f elf32
CFLAGS   = -m32 -ffreestanding -fno-pic -fno-pie -fno-stack-protector \
	-nostdlib -nostartfiles -nodefaultlibs -c
LDFLAGS  = -m elf_i386 -T linker.ld

SRC_ASM  = entry.asm asmtoc.asm interrupts.asm
SRC_C    = main.c print.c input.c usb_uhci.c usb_hcd.c usb_ohci.c usb_ehci.c usb_xhci.c cls.c disablecursor.c echo.c clhis.c disk.c ahci.c mbr.c fat12.c vfs.c number.c cpu.c paging.c syscall.c nna.c memory.c e1000.c network.c
OBJ      = $(SRC_ASM:.asm=.o) $(SRC_C:.c=.o)

KERNEL   = kernel.bin
ISO      = nnos.iso
APP_DIR  = build/apps
APP_COMMON_FLAGS = -m32 -ffreestanding -fno-pic -fno-pie -fno-builtin \
	-fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables \
	-nostdlib -nostartfiles -nodefaultlibs -Iapps/include
APP_CFLAGS = $(APP_COMMON_FLAGS) -c
APP_CXXFLAGS = $(APP_COMMON_FLAGS) -fno-exceptions -fno-rtti \
	-fno-threadsafe-statics -fno-use-cxa-atexit -c
APP_LINKFLAGS = -m elf_i386 -T apps/linker.ld
APP_NNAS = $(APP_DIR)/hello.nna $(APP_DIR)/hellocpp.nna \
	$(APP_DIR)/helloasm.nna $(APP_DIR)/badcall.nna $(APP_DIR)/badmem.nna

all: iso

apps: $(APP_NNAS)

%.o: %.asm
	$(ASM) $(ASMFLAGS) $< -o $@

%.o: %.c
	$(CC) $(CFLAGS) $< -o $@

$(KERNEL): $(OBJ)
	$(LD) $(LDFLAGS) -o $@ $(OBJ)

$(APP_DIR)/crt0.o: apps/crt0.asm
	mkdir -p $(APP_DIR)
	$(ASM) $(ASMFLAGS) $< -o $@

$(APP_DIR)/hello_asm.o: apps/hello.asm
	mkdir -p $(APP_DIR)
	$(ASM) $(ASMFLAGS) $< -o $@

$(APP_DIR)/hello_c.o: apps/hello.c apps/include/nnos.h
	mkdir -p $(APP_DIR)
	$(CC) $(APP_CFLAGS) $< -o $@

$(APP_DIR)/hello_cpp.o: apps/hello.cpp apps/include/nnos.h
	mkdir -p $(APP_DIR)
	$(CXX) $(APP_CXXFLAGS) $< -o $@

$(APP_DIR)/invalid_syscall.o: apps/tests/invalid_syscall.c apps/include/nnos.h
	mkdir -p $(APP_DIR)
	$(CC) $(APP_CFLAGS) $< -o $@

$(APP_DIR)/supervisor_access.o: apps/tests/supervisor_access.c apps/include/nnos.h
	mkdir -p $(APP_DIR)
	$(CC) $(APP_CFLAGS) $< -o $@

$(APP_DIR)/hello.elf: $(APP_DIR)/crt0.o $(APP_DIR)/hello_c.o apps/linker.ld
	$(LD) $(APP_LINKFLAGS) -o $@ $(APP_DIR)/crt0.o $(APP_DIR)/hello_c.o

$(APP_DIR)/hellocpp.elf: $(APP_DIR)/crt0.o $(APP_DIR)/hello_cpp.o apps/linker.ld
	$(LD) $(APP_LINKFLAGS) -o $@ $(APP_DIR)/crt0.o $(APP_DIR)/hello_cpp.o

$(APP_DIR)/helloasm.elf: $(APP_DIR)/hello_asm.o apps/linker.ld
	$(LD) $(APP_LINKFLAGS) -o $@ $(APP_DIR)/hello_asm.o

$(APP_DIR)/badcall.elf: $(APP_DIR)/crt0.o $(APP_DIR)/invalid_syscall.o apps/linker.ld
	$(LD) $(APP_LINKFLAGS) -o $@ $(APP_DIR)/crt0.o $(APP_DIR)/invalid_syscall.o

$(APP_DIR)/badmem.elf: $(APP_DIR)/crt0.o $(APP_DIR)/supervisor_access.o apps/linker.ld
	$(LD) $(APP_LINKFLAGS) -o $@ $(APP_DIR)/crt0.o $(APP_DIR)/supervisor_access.o

$(APP_DIR)/%.nna: $(APP_DIR)/%.elf tools/nna_packager.py
	$(PYTHON) tools/nna_packager.py $< $@

iso: $(KERNEL) grub.cfg
	mkdir -p iso_root/boot/grub
	cp $(KERNEL) iso_root/
	cp grub.cfg iso_root/boot/grub/
	grub-mkrescue -o $(ISO) iso_root

clean:
	rm -f $(OBJ) $(KERNEL) $(ISO)
	rm -rf iso_root
	rm -rf build

.PHONY: all apps iso clean
