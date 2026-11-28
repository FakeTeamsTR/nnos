
import argparse
import struct
import sys
from pathlib import Path


NNA_MAGIC = b"NNA0"
NNA_VERSION = 1
NNA_ARCH_I386 = 1
NNA_HEADER_SIZE = 52
USER_BASE = 0x40000000
USER_MEMORY_SIZE = 0x00100000
USER_STACK_SIZE = 0x00004000
STACK_GUARD_SIZE = 0x00001000
ELF_HEADER = struct.Struct("<16sHHIIIIIHHHHHH")
ELF_PROGRAM_HEADER = struct.Struct("<IIIIIIII")
NNA_HEADER = struct.Struct("<4sHH11I")


class PackageError(Exception):
    pass


def align_up(value, alignment):
    return (value + alignment - 1) & ~(alignment - 1)


def read_elf(data):
    if len(data) < ELF_HEADER.size:
        raise PackageError("ELF header is truncated")

    fields = ELF_HEADER.unpack_from(data)
    ident = fields[0]
    elf_type = fields[1]
    machine = fields[2]
    version = fields[3]
    entry = fields[4]
    program_offset = fields[5]
    header_size = fields[8]
    program_entry_size = fields[9]
    program_count = fields[10]

    if ident[:4] != b"\x7fELF" or ident[4] != 1 or ident[5] != 1:
        raise PackageError("input must be a little-endian ELF32 file")
    if elf_type != 2 or machine != 3 or version != 1:
        raise PackageError("input must be a statically linked i386 executable")
    if header_size != ELF_HEADER.size:
        raise PackageError("unsupported ELF header size")
    if program_entry_size != ELF_PROGRAM_HEADER.size or program_count == 0:
        raise PackageError("invalid ELF program-header table")
    if program_offset > len(data) or program_count > (
        len(data) - program_offset
    ) // program_entry_size:
        raise PackageError("ELF program-header table is out of bounds")

    segments = []
    for index in range(program_count):
        offset = program_offset + index * program_entry_size
        segment = ELF_PROGRAM_HEADER.unpack_from(data, offset)
        (
            segment_type,
            file_offset,
            virtual,
            _,
            file_size,
            memory_size,
            flags,
            alignment,
        ) = segment

        if segment_type == 2 or segment_type == 3:
            raise PackageError("dynamic executables and interpreters are unsupported")
        if segment_type != 1:
            continue
        if file_size == 0 and memory_size == 0:
            continue
        if file_size > memory_size:
            raise PackageError("ELF load segment has an invalid memory size")
        if file_offset > len(data) or file_size > len(data) - file_offset:
            raise PackageError("ELF load segment is out of bounds")
        if virtual + memory_size > 0xFFFFFFFF:
            raise PackageError("ELF load segment address overflows")
        if alignment not in (0, 1):
            if alignment & (alignment - 1):
                raise PackageError("ELF segment alignment is invalid")
            if (virtual - file_offset) % alignment:
                raise PackageError("ELF segment alignment is inconsistent")

        segments.append({
            "offset": file_offset,
            "virtual": virtual,
            "filesz": file_size,
            "memsz": memory_size,
            "flags": flags,
        })

    code_segments = [
        segment for segment in segments
        if segment["flags"] & 1 and not segment["flags"] & 2
    ]
    data_segments = [
        segment for segment in segments
        if segment["flags"] & 2 and not segment["flags"] & 1
    ]

    if (
        len(code_segments) != 1
        or len(data_segments) > 1
        or len(segments) != len(code_segments) + len(data_segments)
    ):
        raise PackageError("ELF must have one code segment and at most one data segment")

    code = code_segments[0]
    if code["virtual"] != USER_BASE or code["filesz"] == 0:
        raise PackageError("ELF code segment must start at the NNA user base")
    if code["filesz"] != code["memsz"]:
        raise PackageError("uninitialized data is not supported in the code segment")
    if not (code["virtual"] <= entry < code["virtual"] + code["memsz"]):
        raise PackageError("ELF entry point is outside the code segment")

    data_segment = data_segments[0] if data_segments else None
    if data_segment:
        if data_segment["virtual"] < USER_BASE:
            raise PackageError("ELF data segment is below the NNA user base")
        data_memory_offset = data_segment["virtual"] - USER_BASE
        if data_memory_offset % 4096 or data_memory_offset < align_up(
            code["memsz"], 4096
        ):
            raise PackageError("ELF data segment must start on a separate page")
    else:
        data_memory_offset = align_up(code["memsz"], 4096)

    required_memory = data_memory_offset
    data_bytes = b""
    bss_size = 0

    if data_segment:
        data_bytes = data[
            data_segment["offset"]:
            data_segment["offset"] + data_segment["filesz"]
        ]
        bss_size = data_segment["memsz"] - data_segment["filesz"]
        required_memory = data_memory_offset + data_segment["memsz"]

    if required_memory > USER_MEMORY_SIZE - USER_STACK_SIZE - STACK_GUARD_SIZE:
        raise PackageError("application exceeds the fixed user-memory limit")

    return {
        "entry": entry,
        "code": data[
            code["offset"]:code["offset"] + code["filesz"]
        ],
        "code_size": code["memsz"],
        "data": data_bytes,
        "data_memory_offset": data_memory_offset,
        "bss_size": bss_size,
        "required_memory": required_memory,
    }


def package_elf(data):
    image = read_elf(data)
    code_file_offset = NNA_HEADER_SIZE
    data_file_offset = code_file_offset + len(image["code"])
    bss_memory_offset = image["data_memory_offset"] + len(image["data"])

    header = NNA_HEADER.pack(
        NNA_MAGIC,
        NNA_VERSION,
        NNA_ARCH_I386,
        NNA_HEADER_SIZE,
        image["entry"],
        code_file_offset,
        0,
        image["code_size"],
        data_file_offset,
        image["data_memory_offset"],
        len(image["data"]),
        bss_memory_offset,
        image["bss_size"],
        image["required_memory"],
    )

    return header + image["code"] + image["data"]


def main():
    parser = argparse.ArgumentParser(
        description="Package a statically linked ELF32 i386 application as NNA."
    )
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()

    try:
        packed = package_elf(args.input.read_bytes())
        args.output.write_bytes(packed)
    except (OSError, PackageError, struct.error) as error:
        print("nna_packager: " + str(error), file=sys.stderr)
        return 1

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
