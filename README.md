# nnos v0.0.5

nnos is a small x86 operating system written in C and Assembly.

### Highlights

- Kernel heap memory management with allocation, reallocation, and deallocation support
- Kernel heap statistics and memory management utilities
- Multiboot memory detection and RAM requirement checks
- Improved kernel initialization and memory setup
- Reduced xHCI resource usage with fewer controller and scratchpad allocations
- Native i386 NNA application format and Ring 3 execution support
- Paging and system call support
- C, C++, and NASM application development support
- ELF32-to-NNA application packaging tool
- ATA LBA48 and expanded AHCI disk access
- MBR partition management and disk format wizard
- FAT12/FAT16/FAT32 filesystem support
- USB HID keyboard and USB mass-storage drivers

### Testing status

The kernel builds successfully. Boot testing with low-memory configurations and real hardware has not yet been performed for this release.

Some USB controller paths, memory initialization behavior, and newer application execution features have not yet been fully validated on real hardware or in emulators. Their implementation should be considered experimental.

### Notes

This is a development build intended for experimentation and testing. Use disposable virtual disk images when testing disk-writing, formatting, or partition-management commands.

The kernel currently requires at least 8 MiB of RAM according to its startup check. Actual minimum memory requirements may vary depending on enabled features and hardware configuration.

See the README for build instructions, supported features, limitations, and testing details.
