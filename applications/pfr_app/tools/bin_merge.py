#!/usr/bin/env python3
import argparse
from pathlib import Path


def parse_addr(value: str) -> int:
    try:
        addr = int(value, 0)
    except ValueError as exc:
        raise argparse.ArgumentTypeError(f"Invalid address: {value}") from exc

    if addr < 0 or addr > 0xFFFFFFFF:
        raise argparse.ArgumentTypeError(
            f"Address out of 32-bit range: {value} (must be 0..0xFFFFFFFF)"
        )
    return addr


def read_bin(path: Path, name: str) -> bytes:
    if not path.exists():
        raise FileNotFoundError(f"{name} not found: {path}")

    data = path.read_bytes()
    if not data:
        raise ValueError(f"{name} is empty: {path}")
    return data


def place_image(out: bytearray, data: bytes, addr: int, name: str) -> None:
    end = addr + len(data)
    if end > len(out):
        raise ValueError(
            f"{name} range [0x{addr:X}, 0x{end - 1:X}] exceeds output size."
        )

    # Detect overlap on non-0xFF bytes (already occupied region)
    occupied = out[addr:end]
    if any(b != 0xFF for b in occupied):
        raise ValueError(
            f"{name} overlaps with an existing image at [0x{addr:X}, 0x{end - 1:X}]."
        )
    out[addr:end] = data


def build_output(data1: bytes, addr1: int, data2: bytes, addr2: int) -> bytes:
    output_size = max(addr1 + len(data1), addr2 + len(data2))
    out = bytearray([0xFF] * output_size)

    place_image(out, data1, addr1, "Image1")
    place_image(out, data2, addr2, "Image2")
    return bytes(out)


def main() -> None:
    parser = argparse.ArgumentParser(
        description=(
            "Concatenate two input bin files by placing each one at a specified address. "
            "Uncovered regions are filled with 0xFF."
        )
    )
    parser.add_argument("-i", "--input", required=True, help="First input bin file path")
    parser.add_argument(
        "-a",
        "--address",
        required=True,
        type=parse_addr,
        help="Address for first input bin (supports hex like 0x10000 or decimal)",
    )
    parser.add_argument(
        "-i2",
        "--second-input",
        required=True,
        help="Optional second input bin file path for concatenation by address",
    )
    parser.add_argument(
        "-a2",
        "--second-address",
        required=True,
        type=parse_addr,
        help="Address where second input bin is placed",
    )
    parser.add_argument("-o", "--output", required=True, help="Output bin file path")
    args = parser.parse_args()

    input_path = Path(args.input)
    second_input_path = Path(args.second_input)
    output_path = Path(args.output)

    data1 = read_bin(input_path, "Image1")
    data2 = read_bin(second_input_path, "Image2")
    merged = build_output(data1, args.address, data2, args.second_address)
    output_path.write_bytes(merged)

    print(f"Image1 : {input_path} ({len(data1)} bytes) @ 0x{args.address:X}")
    print(f"Image2 : {second_input_path} ({len(data2)} bytes) @ 0x{args.second_address:X}")
    print(f"Output : {output_path} ({len(merged)} bytes)")


if __name__ == "__main__":
    main()
