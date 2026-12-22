"""raw_sectors.py IN OUT: a film of an import (2336-byte sectors) as raw 2352-byte sectors, the form FFmpeg's psxstr demuxer reads."""

import sys
from pathlib import Path


def main() -> None:
    data = Path(sys.argv[1]).read_bytes()

    def bcd(value: int) -> int:
        return value // 10 << 4 | value % 10

    with Path(sys.argv[2]).open("wb") as out:
        for sector in range(len(data) // 2336):
            at = sector + 150
            out.write(b"\0" + b"\xff" * 10 + b"\0" + bytes([bcd(at // 4500), bcd(at // 75 % 60), bcd(at % 75), 2]))
            out.write(data[sector * 2336 : sector * 2336 + 2336])


if __name__ == "__main__":
    main()
