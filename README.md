# nnos

A small x86 operating system written in C and Assembly.

## Features

- VGA text mode output
- PS/2 keyboard input and USB boot-keyboard input through UHCI, OHCI, EHCI,
  and xHCI
- UHCI and OHCI USB mass-storage devices using Bulk-Only Transport
- Basic shell
- Minimum 8 MiB RAM requirement with Multiboot memory reporting
- i386 Ring 3 native applications with supervisor/user paging
- NNA v1 executables and `int 0x80` write/exit system calls
- Kernel heap with allocation, reallocation, clearing, freeing, and statistics
- Legacy ATA PIO and AHCI SATA disk access
- ATA/AHCI LBA48 sector commands
- MBR partition table inspection and editing

## Build

### Requirements

* GCC
* G++
* NASM
* GNU Make
* GNU Binutils (`ld`)
* Python 3 (NNA packaging)
* GRUB (`grub-mkrescue`)
* Xorriso

### Build

Clone the repository:

```bash
git clone https://github.com/FakeTeamsTR/nnos.git
cd nnos
```

Build the kernel and bootable ISO:

```bash
make iso
```

This generates:

* `kernel.bin` — the nnos kernel
* `nnos.iso` — bootable ISO image

Build the C, C++, and NASM sample applications separately:

```bash
make apps
```

`make apps` is a separate target and is not required by `make iso`. It creates
the application object files, ELF files, and packaged NNA files under
`build/apps/`, including `hello.nna`, `hellocpp.nna`, `helloasm.nna`,
`badcall.nna`, and `badmem.nna`. The ISO target copies only `kernel.bin` and
`grub.cfg`; it does not include these application files.

### Run with QEMU

```bash
qemu-system-i386 -cdrom nnos.iso
```

### Clean Build Files

```bash
make clean
```

This removes the kernel object files listed in the Makefile, `kernel.bin`,
`nnos.iso`, `iso_root/`, and `build/`. It does not remove NNA fixtures under
`tests/nna/`.

## MBR disk commands

The kernel supports four legacy ATA PIO devices (primary/secondary channel,
master/slave), up to twelve ports on the first detected AHCI controller, and
up to four full-speed USB mass-storage devices on UHCI controllers and
root-port BOT mass-storage devices on OHCI, EHCI, and xHCI.
ATA and AHCI devices use LBA48 commands when IDENTIFY reports support; sector
I/O accepts 64-bit LBAs and checks them against the reported device capacity.
Drive IDs 0-3 are legacy ATA, IDs 4-15 are AHCI ports 0-11, and IDs 16-19
remain the existing UHCI USB mass-storage slots. OHCI slots use IDs 20-79,
EHCI slots 80-139, and xHCI slots 140-169. USB HCD slots are fixed
controller/port indices and do not shift on detach; only discovered,
supported storage devices report available.
The current block interface uses 512-byte logical sectors; devices reporting
larger logical sectors are rejected rather than accessed with the wrong size.

The current partition editor understands only the four primary MBR entries.
MBR partition start/count fields remain 32-bit, so partitions cannot extend
beyond the first 2 TiB even though raw sector I/O and `diskzero` can address
the full reported capacity. GPT, extended-partition traversal, multiple AHCI
controllers, and AHCI devices with MMIO BARs above 4 GiB are not supported yet.

UHCI supports low- and full-speed boot-protocol keyboards, class-compliant USB
hubs, and full-speed USB mass-storage devices implementing SCSI transparent
command set over Bulk-Only Transport. Hub ports on UHCI are powered and polled
for connection changes; devices may be connected or disconnected while the
kernel is running. Hub trees are scanned recursively within the fixed
hub/device limits in the driver. One UHCI USB
keyboard is exposed to the shell at a time. UHCI storage exposes 512-byte
logical sectors and READ(10)/WRITE(10), so its accessible LBA range is limited
to 32 bits. UAS, non-512-byte sectors, hubs requiring unsupported features,
and unsupported SCSI commands are not supported. OHCI supports full-speed
root-port devices; EHCI supports high-speed root-port devices; xHCI supports
root-port devices at low/full/high/SuperSpeed. These use SCSI transparent
command set over BOT, INQUIRY, READ CAPACITY(10), and 512-byte READ(10)/
WRITE(10), exposed via fixed controller/port drive IDs. xHCI SuperSpeed
storage accepts only bulk endpoints whose companion descriptors specify no
streams; the advertised max-burst value is applied. Root-port disconnect
clears the controller's keyboard/storage state; reconnect retries direct
device enumeration. The three new storage paths and disconnect/reconnect
cleanup have not been validated on hardware or QEMU.

External USB hub enumeration, hub-port power/reset/status polling, downstream
device enumeration, and recursive hub disconnect cleanup are implemented only
by UHCI. OHCI, EHCI, and xHCI do not enumerate external hubs: their supported
keyboard and BOT paths are direct root-port devices only. In particular,
EHCI does not schedule split transactions through a transaction translator;
full-/low-speed devices behind an EHCI high-speed hub are unsupported (root
ports are handed to companions where available). xHCI hub/slot contexts and
hub-port routing are not implemented. OHCI downstream hub address allocation
and topology tracking are not implemented. Multi-tier hubs and hub interrupt
endpoint change notifications on these three controllers are also unsupported.
Low-speed mass storage, BOT reset recovery, larger sectors, and LBAs above the
READ(10) 32-bit range are unsupported.

OHCI, EHCI, and xHCI enumerate one HID boot-protocol keyboard per controller,
using control transfers for descriptors/configuration and interrupt transfers
for reports. Root-port disconnect clears the keyboard and reconnect triggers reset and
enumeration. EHCI enumerates high-speed root-port keyboards and hands off
low/full-speed ports to companion controllers when indicated by port status
or a failed high-speed reset; it does not enumerate those devices itself.
xHCI supports low-, full-, high-, and SuperSpeed root-port boot keyboards.
The SuperSpeed path accepts the standard 512-byte EP0 packet-size encoding and
only interrupt endpoints with a SuperSpeed companion descriptor specifying no
burst and an eight-byte service interval payload. Other SuperSpeed endpoint
companion configurations are rejected. Keyboard polling is synchronous and
may wait for a transfer completion; input responsiveness depends on controller
behavior. Events from OHCI, EHCI, and xHCI are queued together, supporting
simultaneous keyboards across those controllers (one enumerated keyboard per
controller). BOT storage is exposed for UHCI, OHCI, EHCI, and xHCI. EHCI may
enumerate storage on multiple root ports, but exposes only one keyboard per
controller. xHCI currently supports only one enumerated device (keyboard or
mass-storage) per controller; per-port drive slots remain stable. Hub traversal/hotplug is
implemented only on UHCI; OHCI/EHCI/xHCI do not enumerate hubs or devices
below hubs. Disk I/O dispatch retains the original UHCI IDs and routes the
fixed OHCI/EHCI/xHCI ranges separately.

The drivers use statically allocated, identity-mapped DMA structures and
32-bit MMIO/DMA addresses below 4 GiB; controllers whose memory BAR lies above
that range are skipped. xHCI currently uses one controller slot and is limited
to 16 4-KiB scratchpad buffers, reducing the low-memory static footprint.
Hardware/QEMU validation has not been performed for the OHCI,
EHCI, or xHCI device-transfer paths; the controllers have only received
editor diagnostics and static inspection.
AHCI DMA buffers rely on the same current kernel memory-layout limits.

The VFS currently mounts one FAT12, FAT16, or FAT32 volume at a time. It
supports 8.3 names and root-level or nested directories; long names and
multiple simultaneously mounted volumes are not supported. FAT12 is limited
to 4084 clusters, FAT16 to 65524 clusters, and FAT32 to the MBR partition limit.
File writes are limited to 4096 clusters per file. Directories created by nnos
use one cluster and do not grow; FAT12/16 root directories have fixed entry
counts, while FAT32 root directories follow their FAT cluster chain.

Use these shell commands to partition, format, mount, and use a FAT12 volume:

```text
disks
disk 0
mbrinit CONFIRM
partlist
partcreate 1 1 1 16 CONFIRM
formatdisk 0 1 FAT12 CONFIRM
ls
mkdir DOCS
cd DOCS
dir
edit HELLO.TXT Hello from nnos
cat HELLO.TXT
cd ..
ls DOCS
rm DOCS/HELLO.TXT
rmdir DOCS
write HELLO.TXT Hello from nnos
cat HELLO.TXT
rm HELLO.TXT
umount
```

For safer testing, create and attach a disposable raw disk image to QEMU:

```bash
qemu-img create -f raw test-disk.img 32M
qemu-system-i386 -cdrom nnos.iso -drive file=test-disk.img,format=raw,if=ide,index=0
```

To exercise the AHCI path on QEMU's q35 machine, attach a disposable image to
the emulated SATA controller:

```bash
qemu-system-i386 -machine q35 -cdrom nnos.iso -drive file=test-disk.img,format=raw,if=none,id=testdisk -device ide-hd,drive=testdisk,bus=ide.0
```

To test the UHCI USB path on a disposable image, use QEMU's PC chipset USB
controller and attach a USB keyboard and storage device:

```bash
qemu-img create -f raw test-usb.img 32M
qemu-system-i386 -usb -cdrom nnos.iso -drive if=none,id=usbdisk,file=test-usb.img,format=raw -device usb-storage,drive=usbdisk -device usb-kbd
```

**Warning:** Partition initialization and formatting modify the attached disk.
Use only a disposable image. `mbrinit` operates on the selected disk and only
initializes a completely zero-filled sector 0. Formatting erases filesystem
metadata and makes existing partition contents inaccessible. Never use these
commands on a disk containing data you need.

The USB disk is listed as drive `16` when it is the first detected mass-storage
device. List and select it before initializing its MBR; the following sequence
creates slot 1 at 1 MiB with a size of 16 MiB and formats it as FAT12:

```text
disks
disk 16
mbrinit CONFIRM
partlist
partcreate 1 1 1 16 CONFIRM
format 1 FAT12 CONFIRM
```

To test UHCI hubs and hot-plug events, attach devices to a QEMU USB hub and use the
monitor to add/remove a device while the kernel is waiting for input:

```bash
qemu-system-i386 -usb -monitor stdio -cdrom nnos.iso -device usb-hub,id=hub1
```

At the QEMU monitor, `device_add usb-kbd,id=hotkey,bus=hub1.0` connects a
keyboard and `device_del hotkey` disconnects it; repeat those commands to test
reconnection. The shell currently exposes only one USB keyboard at a time.
Use a USB storage device instead to observe drive appearance/removal with
`disks`.

Legacy ATA drive IDs are `0` primary master, `1` primary slave, `2` secondary
master, and `3` secondary slave. IDs `4`-`15` map to ports `0`-`11` on the
first detected AHCI controller; IDs `16`-`19` map to UHCI USB storage,
`20`-`79` to fixed OHCI controller/port slots, `80`-`139` to fixed EHCI
controller/port slots, and `140`-`169` to fixed xHCI controller/port slots. `disk DRIVE` selects the target for `mbr`, `partlist`, `mbrwritetest`,
`format`, `mount`, and `diskzero`. `formatdisk` takes its target drive ID
directly.

Partition table commands support either the selected disk or an explicit disk
ID. `partcreate SLOT TYPE START_MIB SIZE_MIB CONFIRM` uses the selected disk;
`partcreate DRIVE SLOT TYPE START_MIB SIZE_MIB CONFIRM` targets the specified
disk directly. `partdelete SLOT CONFIRM` and `partactive SLOT CONFIRM` use the
selected disk, while `partdelete DRIVE SLOT CONFIRM` and
`partactive DRIVE SLOT CONFIRM` target a disk directly. Disk IDs are `0`-`169`;
partition slots are `1`-`4`. Explicit-disk commands do not change the selected
disk. The type is a decimal byte value, and MiB uses 1,048,576 bytes (2,048
sectors). For example, `partcreate 1 1 1 16 CONFIRM` creates an inactive
type-1 partition on the selected disk, starting at 1 MiB with a size of 16 MiB.
`partcreate 6 1 1 1 16 CONFIRM` does the same on disk 6. Run `format 1 CONFIRM`
after selecting that disk, or `formatdisk 6 1 FAT12 CONFIRM`, to format the
partition. The kernel checks the disk capacity, partition table validity, and
overlap before writing. `partactive` marks one existing entry active and clears
the active flag on the others; for example, `partactive 6 1 CONFIRM` activates
slot 1 on disk 6. `partdelete 6 1 CONFIRM` deletes slot 1's partition entry on
disk 6 without erasing its contents.
Extended-partition and GPT protective entries are preserved and cannot be
created, deleted, or activated by these commands.

`mbrinit CONFIRM` initializes sector 0 only when all 512 bytes are zero,
allowing a completely blank disk to receive an empty MBR before creating
partitions. It refuses to overwrite any non-zero sector.

`diskzero DRIVE CONFIRM` irreversibly writes zeros to every sector in the
selected drive's reported LBA48 capacity. The drive ID must match the currently
selected drive. This destroys the MBR, boot code, partition tables, filesystems,
and all data; failures report the LBA and can leave the disk partially erased.
The kernel shell remains busy during the operation; it cannot be cancelled
from the shell. This is a logical sector overwrite, not a guaranteed secure
erase for SSDs or drives with remapped sectors. Use only a disposable test disk
image. Do not run this on a disk containing anything you need.

`formatdisk DRIVE PARTITION FAT12|FAT16|FAT32 CONFIRM` takes two different
numbers: `DRIVE` is a detected disk ID (legacy ATA `0`-`3`, AHCI `4`-`15`),
and `PARTITION` is the primary MBR slot `1`-`4`. It validates the requested
disk before changing the current selection or unmounting the current volume;
after a successful format, that disk becomes selected. `format PARTITION
[FAT12|FAT16|FAT32] CONFIRM` instead formats slot `1`-`4` on the already
selected disk. These commands do not use the same number for disk and
partition. Omitting the filesystem type retains the FAT12 default for
`format`. The formatter updates the MBR partition type to
match the selected variant. It does not create or replace the partition table.
Formatting overwrites filesystem metadata, making prior contents inaccessible;
it does not securely erase every old data sector. FAT12 and FAT16 are selected
by cluster-count limits; FAT32 requires at least 65525 data clusters. The
partition table is MBR and therefore remains limited to the first 2 TiB. For
example, a sufficiently large partition can be formatted with `formatdisk 0 1 FAT16 CONFIRM` or
`formatdisk 0 1 FAT32 CONFIRM`.

For guided setup of a new volume, run `formatwizard`. It asks for a disk,
partition size in whole MiB, and FAT type; Enter selects the current disk or
the FAT12 default. It chooses the first empty MBR slot and finds an aligned
free range automatically, then displays a review and requires the exact
`CONFIRM` token before changing the partition table or formatting. The wizard
only creates a new partition in unallocated space; it does not resize or
overwrite existing partitions. The disk must already have a valid MBR, so
initialize a completely blank disk first with `mbrinit CONFIRM`. If formatting
fails after partition creation, the new partition remains and can be inspected
with `partlist`.

`mount PARTITION` mounts an existing supported FAT primary partition on the
selected disk. `cd DIR` changes the current directory, `cd ..` goes to its parent, and
`cd` without an argument prints the current location. `ls` and `dir` list the
current directory; pass a path to list another directory. Relative file and
directory paths use the current location, while paths beginning with `/` are
root-relative. `mkdir DIR` creates a directory and `rmdir DIR` removes only an
empty directory. Nested paths use `/`. `cat FILE` reads a file up to 4096
bytes, `write FILE TEXT` creates a new 8.3 file, `edit FILE TEXT` creates or
replaces a file, and `rm FILE` deletes a file. Text is taken from the command
line, so this is not an interactive full-screen editor. Names are restricted
to FAT 8.3 characters; the implementation supports FAT12, FAT16, and FAT32
root directories and subdirectories.

## Native applications

The kernel loads statically linked i386 NNA v1 applications from the mounted
FAT volume and enters them at Ring 3. Only one application runs synchronously
at a time; concurrent applications, processes, and multitasking are not
implemented.

### NNA v1 binary header

The header is exactly 52 bytes, packed without padding, and stored
little-endian. Integer fields use unsigned 16-bit or 32-bit values as shown.
Offsets are byte offsets from the beginning of the file.

| Field name | Byte offset | Field size | Data type | Description |
|---|---:|---:|---|---|
| `magic` | 0 | 4 | `uint8_t[4]` | ASCII signature `NNA0`. |
| `version` | 4 | 2 | `uint16_t` | Format version; supported value is 1. |
| `architecture` | 6 | 2 | `uint16_t` | Target architecture; value 1 denotes i386. |
| `header_size` | 8 | 4 | `uint32_t` | Header size in bytes; must be 52. |
| `entry_point` | 12 | 4 | `uint32_t` | Absolute virtual address; must point inside the code range. |
| `code_file_offset` | 16 | 4 | `uint32_t` | File offset of code; v1 requires 52. |
| `code_memory_offset` | 20 | 4 | `uint32_t` | Offset of code in the user image; v1 requires 0. |
| `code_size` | 24 | 4 | `uint32_t` | Code byte count in both file and memory. Must be nonzero. |
| `data_file_offset` | 28 | 4 | `uint32_t` | File offset of initialized data; must immediately follow code. |
| `data_memory_offset` | 32 | 4 | `uint32_t` | User-image offset of data; must be page-aligned and follow code. |
| `data_size` | 36 | 4 | `uint32_t` | Initialized data byte count in file and memory. |
| `bss_memory_offset` | 40 | 4 | `uint32_t` | User-image offset immediately after initialized data. |
| `bss_size` | 44 | 4 | `uint32_t` | Zero-initialized BSS byte count. |
| `required_memory_size` | 48 | 4 | `uint32_t` | Required image size; must equal the end of BSS. |

The file payload is code followed by initialized data; the data payload ends
at the file end. BSS has no file payload. The loader clears the user pool
before copying code and initialized data, so BSS starts zeroed. The packager
accepts only fixed-address ELF32 i386 images with one code load segment and at
most one data load segment; dynamic linking, load-time relocations, and other
ELF layouts are unsupported.

### User memory, paging, and exception limits

The user virtual base is `0x40000000`; the static physical user-memory pool is
1 MiB. It includes a 16 KiB user stack at the top and a 4 KiB unmapped guard
page immediately below the stack. Code pages are present/user and read-only.
Data and BSS pages and the stack are present/user and writable.

The application page directory identity-maps physical addresses from zero up
to the linker-provided `kernel_end`, using supervisor permissions. This
includes the linked kernel image and its static objects, such as the dedicated
8 KiB Ring 0 interrupt stack and statically allocated driver/DMA buffers that
lie inside that image. The VGA text buffer at `0xB8000` is also identity-mapped
as supervisor read/write. The 1 MiB physical user pool is additionally mapped
at the user virtual base. Device MMIO outside the mapped kernel-image range is
not mapped for applications. The kernel uses port I/O for its devices, but
applications have no hardware-access API.

On a user-to-kernel exception or system call, the TSS supplies the dedicated
Ring 0 stack. The interrupt stubs call the C handlers there. Paging is enabled
immediately before application entry. On return, the code restores the saved
pre-application CR0 value and the saved shell/kernel stack; with the Multiboot
startup state this leaves paging disabled in the shell. CR0.WP is set while
paging is active, enforcing read-only page mappings even for supervisor writes;
the current kernel identity mappings themselves are read/write. Classic i386
paging has no NX bit in this implementation, so user-writable pages are not
protected from instruction fetch.

The kernel heap is a 256 KiB first-fit allocator and does not provide demand
paging or physical-page allocation. There is no simultaneous process isolation.
`paging_configure_user()` reuses the same static user pool and clears all 1 MiB
before each application is loaded. On termination, application bytes remain
in the pool until a later valid load clears it. File-read, header-validation,
and paging-layout validation failures occur before the pool is cleared and
leave its contents unchanged. An exception during execution occurs after the
pool has been populated, so those bytes remain until the next valid load.

IDT entries are installed for exception vectors 0-31 and syscall vector
`0x80`. A correctly framed exception received from Ring 3 while an application
is active is routed to application termination and returns to the shell.
Kernel-mode exceptions are reported and halt in a `cli`/`hlt` loop; they are
not recovered. The exception stubs use fixed error-code conventions, and
handling of newer or processor-specific exception-frame conventions has not
been verified.

The system call ABI uses `int 0x80`:

| EAX | Call | Arguments | Result |
|-----|------|-----------|--------|
| 1 | `write` | EBX = user buffer, ECX = byte count (1-4096) | EAX = 0 or `0xFFFFFFFF` |
| 2 | `exit` | EBX = application exit code | Returns to the shell |

`write` accepts lengths from 1 through 4096 bytes. It rejects a zero length,
a length above 4096, a start address below `0x40000000` or at/above the end of
the 1 MiB user range, and a range whose length exceeds the bytes remaining in
that range. This subtraction-based end check prevents address wraparound. It
then checks that every covered page-table entry is present and user-accessible;
because the syscall reads the buffer, it does not require the page's writable
bit. Invalid pointers/lengths and unsupported syscall numbers return
`0xFFFFFFFF` without terminating the application. This validates the current
page-table mapping, not arbitrary future mapping schemes. The `exit` code in
EBX is currently ignored.

`apps/include/nnos.h` provides the C/C++ syscall helpers. Applications start
at `_start`; the C and C++ examples use `apps/crt0.asm`. `make apps` builds
the examples and manual syscall/memory fault probes, then packages them. The
ELF files, objects, and NNA files are all under `build/apps/`; the NNA files
are not automatically copied into a disk image or included in the ISO. Copy
the desired `.nna` file to a mounted FAT volume using host-side FAT image
tooling before running it in nnos. `make apps` is independent of `make iso`.

C++ support is freestanding only. The build disables exceptions, RTTI,
thread-safe local statics, and `__cxa_atexit`; no standard C++ library,
static-constructor startup, hosted runtime, or other hosted facilities are
provided. The NASM example uses the same syscall ABI directly. To package
another supported ELF32 image directly, run:

```bash
python3 tools/nna_packager.py input.elf output.nna
```

To run an application, copy one of the generated `.nna` files to a mounted
FAT12/16/32 volume using host-side FAT image tooling, then select and mount
the disk in the shell:

```text
disks
disk 0
mount 1
run HELLO.NNA
```

The supported executable names follow FAT 8.3 limits. The sample source calls
`write` with `Hello from nnos!` and then exits; this runtime behavior has not
been verified.

Generate malformed NNA inputs for manual checks with:

```bash
python3 tools/create_nna_fixtures.py
```

This creates `TRUNC.NNA`, `BADMAGIC.NNA`, `BADVERS.NNA`, `BADENTRY.NNA`,
`BADRANGE.NNA`, and `BADMEM.NNA` under `tests/nna/`. These are generated by
this separate Python command, not by `make apps`. Copy the fixtures to a
`TESTS/NNA` directory on the FAT volume and run, for example,
`run TESTS/NNA/BADVERS.NNA`. The generated `build/apps/badcall.nna` checks
rejection of an unknown syscall; `build/apps/badmem.nna` attempts to read
supervisor-only address `0x1000`. Copy them to the volume as `BADCALL.NNA` and
`BADMEM.NNA` and run each separately. These are manual test inputs, not
recorded passing tests.

The page-table pool supports kernel images below 256 MiB. The current paging
setup does not parse the GRUB memory map or discover free physical memory
dynamically. Its low-memory identity map is limited to the linker-defined
kernel end; physical memory and MMIO beyond that range are not explicitly
mapped. The kernel requires at least 8 MiB of RAM and includes a 256 KiB
first-fit heap for kernel objects, with
`kmalloc`, `kcalloc`, `krealloc`, `kfree`, and heap statistics available from
`memory.h`. This heap does not yet provide dynamic user allocations or physical
page allocation based on the GRUB memory map.

Application support status:

| Status | Result |
|---|---|
| Present in source code | Yes; CPU, paging, syscall, loader, packager, and sample sources are present. |
| Statically inspected for this documentation | Yes; the claims above were checked against the source and build scripts. |
| Built successfully | Not verified. |
| Tested in an emulator | Not verified. |
| Tested on real hardware | Not verified. |

No application test result is claimed.

All commands that modify the MBR require the literal `CONFIRM` token. Partition
changes update only the four partition entries and preserve the existing
446-byte boot code. Deleting an entry removes its table entry only; it does
not erase or format the partition's data. Formatting is destructive. Use a
disposable disk image or back up important data before testing.

## License

nnos is licensed under the GNU General Public License v3.0.
