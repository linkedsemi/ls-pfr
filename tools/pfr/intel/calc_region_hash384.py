#!/usr/bin/env python3
"""
计算 obmc-OBMC-bhs-xxx-pfr-final.bin 文件指定区域的 SHA384 哈希值
区域: 0x1600 到 0x2E000 (含首尾)
"""

import hashlib
import os

FILENAME = "Output/obmc-OBMC-bhs-xxx-pfr-final.bin"
START_OFFSET = 0x44400
END_OFFSET = 0x54C80 # 含该位置

def main():
    script_dir = os.path.dirname(os.path.abspath(__file__))
    filepath = os.path.join(script_dir, FILENAME)

    if not os.path.exists(filepath):
        print("Error: File not found: {}".format(filepath))
        return 1

    with open(filepath, "rb") as f:
        f.seek(START_OFFSET)
        data = f.read(END_OFFSET - START_OFFSET + 1)

    if len(data) != END_OFFSET - START_OFFSET + 1:
        print("Warning: Expected {} bytes, got {} bytes".format(
            END_OFFSET - START_OFFSET + 1, len(data)))

    h = hashlib.sha384(data)
    digest = h.hexdigest()

    print("File: {}".format(filepath))
    print("Region: 0x{:X} - 0x{:X} ({} bytes)".format(
        START_OFFSET, END_OFFSET, len(data)))
    print("SHA384: {}".format(digest))
    print("SHA384 (uppercase): {}".format(digest.upper()))

    return 0

if __name__ == "__main__":
    exit(main())
