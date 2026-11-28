import struct
from pathlib import Path


HEADER = struct.Struct("<4sHH11I")
BASE = 0x40000000


def make_header(
    magic=b"NNA0",
    version=1,
    entry=BASE,
    code_file=52,
    code_memory=0,
    code_size=16,
    data_file=68,
    data_memory=4096,
    data_size=0,
    bss_memory=4096,
    bss_size=4,
    required=4100,
):
    return HEADER.pack(
        magic,
        version,
        1,
        HEADER.size,
        entry,
        code_file,
        code_memory,
        code_size,
        data_file,
        data_memory,
        data_size,
        bss_memory,
        bss_size,
        required,
    )


def main():
    output = Path("tests") / "nna"
    output.mkdir(parents=True, exist_ok=True)

    (output / "TRUNC.NNA").write_bytes(b"NN")
    (output / "BADMAGIC.NNA").write_bytes(
        make_header(magic=b"BAD0") + b"\x90" * 16
    )
    (output / "BADVERS.NNA").write_bytes(
        make_header(version=2) + b"\x90" * 16
    )
    (output / "BADENTRY.NNA").write_bytes(
        make_header(entry=BASE + 0x1000) + b"\x90" * 16
    )
    (output / "BADRANGE.NNA").write_bytes(
        make_header(code_size=0xFFFFFFFF) + b"\x90" * 16
    )
    (output / "BADMEM.NNA").write_bytes(
        make_header(
            bss_size=0xFFFFFFFF,
            required=0xFFFFFFFF,
        ) + b"\x90" * 16
    )


if __name__ == "__main__":
    main()
