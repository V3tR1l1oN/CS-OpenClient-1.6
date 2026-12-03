"""Build the two GameUI resources from a country CSV and svg-country-flags tarball."""

import argparse
import csv
import io
from pathlib import Path
import re
import struct
import tarfile

from PIL import Image


def build_flags(archive, destination):
    flags = {}
    with tarfile.open(archive) as files:
        for member in files:
            match = re.fullmatch(r"package/png100px/([a-z]{2})\.png", member.name)
            if not match:
                continue
            with Image.open(io.BytesIO(files.extractfile(member).read())) as image:
                icon = image.convert("RGBA").resize((16, 11), Image.Resampling.LANCZOS)
            canvas = Image.new("RGBA", (16, 16))
            canvas.paste(icon, (0, 0))
            flags[match[1].upper()] = canvas.tobytes()
    destination.write_bytes(b"".join(code.encode("ascii") + flags[code] for code in sorted(flags)))
    return flags


def build_ranges(source, destination, flags):
    last = None
    with source.open(encoding="ascii", newline="") as rows, destination.open("wb") as out:
        for start, end, country in csv.reader(rows):
            if country not in flags:
                continue
            start, end = int(start), int(end)
            if last and start <= last[1]:
                raise ValueError(f"Unsorted or overlapping IPv4 range: {start}–{end}")
            if last and start == last[1] + 1 and country == last[2]:
                last = (last[0], end, country)
                continue
            if last:
                out.write(struct.pack("<II2s", last[0], last[1], last[2].encode("ascii")))
            last = (start, end, country)
        if last:
            out.write(struct.pack("<II2s", last[0], last[1], last[2].encode("ascii")))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("country_csv", type=Path)
    parser.add_argument("flags_tarball", type=Path)
    args = parser.parse_args()
    output = Path(__file__).resolve().parent
    flags = build_flags(args.flags_tarball, output / "server-flags.rgba")
    build_ranges(args.country_csv, output / "server-country.bin", flags)
