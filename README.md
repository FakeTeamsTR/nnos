# nnos

nnos is a small, experimental 32-bit x86 operating system written in C and
Assembly. It boots as a Multiboot kernel through GRUB and provides a
command-line shell, disk and FAT filesystem tools, and an experimental
user-application format.

This repository is at nnos v0.0.6.

The project is intended for learning and development. Hardware support and
some newer kernel features have not been comprehensively tested, so use an
emulator and disposable disk images while experimenting.

## Features

- Multiboot-compatible kernel with x86 CPU initialization, interrupt handling,
  paging, and kernel memory management.
- Shell with command history, text output, and basic file and directory
  operations.
- Disk discovery and sector I/O for ATA PIO, AHCI, and supported USB storage
  controllers.
- MBR partition inspection and management, plus FAT12, FAT16, and FAT32
  formatting and filesystem access.
- USB UHCI, OHCI, EHCI, and xHCI controller code; USB keyboard input is also
  supported.
- Basic Ethernet networking for Intel E1000-family controllers, including
  PCI detection, RX/TX descriptor handling, Ethernet II, ARP, IPv4, ICMP
  echo, UDP, and DHCP client configuration.
- Experimental i386 NNA applications with Ring 3 execution and `int 0x80`
  system calls.
- C, C++, and NASM application examples, plus an ELF32-to-NNA packaging tool.

FAT filenames are limited to the 8.3 format. The kernel checks for at least
8 MiB of RAM at startup when the bootloader reports available memory; the
practical requirement may be higher depending on the machine and enabled
hardware.

## Build requirements

Build in a Linux environment or WSL. The Makefile uses standard Unix commands
such as `mkdir`, `cp`, and `rm`, so a native Windows shell is not supported
without a compatible environment.

Required tools:

- GNU Make
- GCC and G++ with 32-bit (`-m32`) compilation support
- GNU Binutils, including `ld` with i386 ELF support
- NASM
- Python 3
- GRUB utilities providing `grub-mkrescue`, and ISO creation support such as
  `xorriso`

For example, on Debian or Ubuntu, the packages commonly needed are
`build-essential`, `gcc-multilib`, `g++-multilib`, `binutils`, `nasm`,
`python3`, `grub-pc-bin`, and `xorriso`. Package names may vary by
distribution.

QEMU is optional and is only needed to run the resulting image in an emulator.

## Build

From the project directory:

```sh
make
```

The default target builds the kernel and creates `nnos.iso`. Build the NNA
sample applications separately with:

```sh
make apps
```

The application outputs are placed in `build/apps/`, including
`hello.nna`, `hellocpp.nna`, and `helloasm.nna`. `badcall.nna` and
`badmem.nna` are intentionally invalid-access test applications, not normal
examples.

To remove generated object files, the ISO, and build directories:

```sh
make clean
```

The Makefile variables `CC`, `CXX`, `LD`, `ASM`, and `PYTHON` can be overridden
when invoking `make` if your toolchain uses different executable names.

## Run in QEMU

With QEMU installed, boot the ISO using:

```sh
qemu-system-i386 -m 64M -cdrom nnos.iso
```

To test the basic network stack with QEMU's user-mode network and an emulated
Intel E1000 controller:

```sh
qemu-system-i386 -m 64M -cdrom nnos.iso \
  -netdev user,id=net0 -device e1000,netdev=net0
```

At the shell, `net` displays the interface MAC and configured IPv4 address,
`dhcp` requests an address, and `ping IP` sends an ICMP echo request.

To experiment with disk commands, create and attach a disposable raw disk
image. For example:

```sh
qemu-img create -f raw nnos-test.img 64M
qemu-system-i386 -m 64M -cdrom nnos.iso -drive file=nnos-test.img,format=raw,if=ide
```

At the `nnos:/>` prompt, enter `help` to display the available commands.
`disks` lists detected devices, and `disk DRIVE` selects the disk used by
commands that operate on the selected disk.

The basic DHCP client is started automatically when an Intel E1000 controller
is found. `dhcp` retries DHCP Discover/Request exchanges and `net` displays
the DHCP state, IPv4 address, subnet mask, gateway, and DNS server. DHCP
failure does not stop the kernel or remove other shell and storage features.

## Shell commands

The built-in `help` command is the authoritative list. The main commands are:

| Command | Purpose |
| --- | --- |
| `help`, `ver`, `cls` / `clear`, `echo TEXT` | Help, version, screen clearing, and text output |
| `net`, `dhcp`, `ping IP` | Display network state, configure DHCP, and send ICMP echo |
| `disks`, `disk DRIVE` | List disks and select a disk |
| `mbr`, `partlist` | Inspect the selected disk's MBR and partitions |
| `mbrinit CONFIRM` | Initialize sector 0 only when that sector is entirely zero |
| `partcreate SLOT TYPE START_MB SIZE_MB CONFIRM` | Add an MBR partition; `TYPE` is a numeric partition type |
| `partdelete SLOT CONFIRM`, `partactive SLOT CONFIRM` | Remove or activate a partition entry |
| `format PARTITION [FAT12\|FAT16\|FAT32] CONFIRM` | Format a partition on the selected disk |
| `formatdisk DRIVE PARTITION FAT_TYPE CONFIRM` | Format a partition on a specified disk |
| `formatwizard` | Guided partition creation and formatting |
| `mount PARTITION`, `umount` | Mount or unmount a FAT partition |
| `ls [DIR]` / `dir [DIR]`, `cd [DIR]` | List directories and change the current directory |
| `cat FILE`, `write FILE TEXT`, `edit FILE TEXT`, `rm FILE` | Read, write, edit, or remove files |
| `mkdir DIR`, `rmdir DIR` | Create or remove directories |
| `run FILE.NNA` | Load and run an NNA application from the mounted volume |
| `mbrwritetest CONFIRM` | Write and verify the selected disk's MBR sector |
| `diskzero DRIVE CONFIRM` | Write zeros across the entire specified disk |
| `clhis`, `shutdown` | Clear command history or display the shutdown notice |

Some partition commands accept an optional leading `DRIVE` argument; `help`
prints their full syntax. The disk-erasing command is
`diskzero DRIVE CONFIRM`. Formatting, partition changes, MBR writes, and
disk-zero operations can destroy data. Use only disposable virtual disks
unless you fully understand the consequences.

## Building NNA applications

Applications are 32-bit statically linked ELF executables packaged into the
native NNA format. The supplied linker script places application code at
`0x40000000`; the packager enforces the supported segment layout and fixed
user-memory limit. Dynamic linking and general-purpose ELF executables are not
supported.

Applications can use `apps/include/nnos.h` for the currently defined
`nnos_write` and `nnos_exit` system calls. C++ is compiled without exceptions,
RTTI, or thread-safe static initialization. The examples in `apps/` show the
C, C++, and Assembly entry conventions.

The `make apps` target builds the examples and the two intentional failure
cases. To package another supported ELF32 i386 executable manually:

```sh
python3 tools/nna_packager.py input.elf output.nna
```

The optional fixture generator creates malformed NNA files under `tests/nna/`:

```sh
python3 tools/create_nna_fixtures.py
```

This script generates inputs for loader testing; it does not run an automated
test suite.

## Project layout

- `main.c`, `input.c`, `print.c`: kernel startup, shell, input, and console
- `entry.asm`, `interrupts.asm`, `asmtoc.asm`: low-level startup and CPU
  interfaces
- `memory.*`, `paging.*`, `cpu.*`, `syscall.*`, `nna.*`: memory, execution,
  and application support
- `disk.*`, `ahci.*`, `mbr.*`, `fat12.*`, `vfs.*`: storage, partitioning, and
  filesystem code
- `usb_*.c` and `usb_*.h`: USB host-controller and storage support
- `e1000.*`, `network.*`: Intel E1000 and basic Ethernet/IPv4 networking support
- `apps/`: sample applications, application linker script, and NNA syscall
  header
- `tools/`: NNA packaging and test-fixture scripts
- `grub.cfg`, `linker.ld`, `Makefile`: boot menu, kernel layout, and build

## Status and limitations

nnos is a development build. USB controller behavior, memory initialization,
and Ring 3 application execution should be considered experimental and may
vary across hardware and emulators. Boot and disk behavior should be validated
in the intended environment before relying on it. There is no general
automated test target in the Makefile; building the kernel and sample
applications does not by itself verify runtime behavior.

The v0.0.6 network stack is a basic implementation for Intel E1000-family
controllers. It supports frame receive/transmit, ARP, IPv4, ICMP echo, UDP,
and DHCP configuration; it does not provide a general TCP implementation,
routing configuration commands, or a complete socket API.

## License

This project is licensed under the GNU General Public License v3.0.
See the [LICENSE](LICENSE) file for details.
