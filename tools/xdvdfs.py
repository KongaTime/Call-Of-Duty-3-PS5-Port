"""Inspect an XDVDFS disc without extracting or modifying its contents."""
import argparse
import hashlib
import json
import struct
from pathlib import Path


def inspect(path):
    magic = b"MICROSOFT*XBOX*MEDIA"
    size = path.stat().st_size
    with path.open("rb") as disc:
        def read(offset, count):
            if offset < 0 or count < 0 or offset + count > size:
                raise ValueError("Disc extent exceeds image bounds")
            disc.seek(offset)
            data = disc.read(count)
            if len(data) != count:
                raise ValueError("Truncated image")
            return data

        for base in (0, 0xFD90000, 0x2080000, 0x18300000):
            if base + 0x10800 > size:
                continue
            header = read(base + 0x10000, 2048)
            if header.startswith(magic) and header.endswith(magic):
                break
        else:
            raise ValueError("No XDVDFS partition found")

        pending = [("", *struct.unpack_from("<II", header, 20), 0)]
        seen_tables = set()
        names = set()
        entries = []
        while pending:
            parent, sector, length, depth = pending.pop()
            if not length:
                continue
            if depth > 64 or length > 16 * 1024 * 1024 or (sector, length) in seen_tables:
                raise ValueError("Invalid directory table")
            seen_tables.add((sector, length))
            table = read(base + sector * 2048, length)
            nodes, occupied = [0], set()
            while nodes:
                at = nodes.pop()
                if at in occupied or at + 14 > len(table):
                    raise ValueError("Invalid directory node")
                left, right, extent, count, flags, n = struct.unpack_from("<HHIIBB", table, at)
                end = at + 14 + n
                if end > len(table) or any(i in occupied for i in range(at, end)):
                    raise ValueError("Overlapping directory nodes")
                occupied.update(range(at, end))
                nodes.extend(child * 4 for child in (left, right) if child)
                name = table[at + 14:end].decode("ascii")
                if not name or name in (".", "..") or any(c in name for c in "/\\:"):
                    raise ValueError("Unsafe file name")
                relative = f"{parent}/{name}".lstrip("/")
                if relative.lower() in names:
                    raise ValueError("Duplicate path")
                names.add(relative.lower())
                offset = base + extent * 2048
                if offset + count > size:
                    raise ValueError("File exceeds disc bounds")
                if flags & 0x10:
                    pending.append((relative, extent, count, depth + 1))
                else:
                    entry = dict(path=relative, offset=offset, size=count)
                    if relative.lower() == "default.xex" or relative.lower().endswith(".dll"):
                        if count > 64 * 1024 * 1024:
                            raise ValueError("Executable exceeds inspection limit")
                        data = read(offset, count)
                        entry["sha256"] = hashlib.sha256(data).hexdigest()
                        entry["magic"] = data[:4].decode("ascii", errors="replace")
                    entries.append(entry)
                if len(names) > 200000:
                    raise ValueError("Excessive file count")
    return dict(image=str(path), image_bytes=size, partition_offset=base,
                file_count=len(entries), files=entries)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    report = inspect(args.image)
    args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({k: v for k, v in report.items() if k != "files"}, indent=2))
    for entry in report["files"]:
        if "sha256" in entry:
            print(json.dumps(entry))
