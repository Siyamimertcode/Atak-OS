"""Create, inspect or extract files from an offline AtakFS v1 disk."""
from pathlib import Path
import argparse
import struct
import zlib

HEADER = struct.pack("<8sIII", b"ATAKFS01", 32768, 2048, 4096)
SIZE = 32768 * 512
NODE = struct.Struct("<32sIIIi16x")


def create(path):
    with path.open("xb") as disk:
        disk.write(HEADER)
        disk.truncate(SIZE)


def read_directory(path):
    if path.stat().st_size != SIZE or not path.is_file():
        raise ValueError("Expected a regular 16 MiB disk image")
    with path.open("rb") as disk:
        if disk.read(len(HEADER)) != HEADER:
            raise ValueError("Invalid AtakFS v1 header")
        disk.seek(2056 * 512)
        marker = disk.read(512)
        if any(marker):
            directory = disk.read(4096)
            expected = struct.pack("<8sI", b"ATAKLOG1", zlib.crc32(directory)).ljust(512, b"\0")
            if marker != expected or len(directory) != 4096:
                raise ValueError("Damaged AtakFS journal")
        else:
            disk.seek(2048 * 512)
            directory = disk.read(4096)
        if len(directory) != 4096:
            raise ValueError("Truncated directory")
        return list(NODE.iter_unpack(directory)), bool(any(marker))


def check(path):
    nodes, pending = read_directory(path)
    used = set()
    names = set()
    for index, (raw, size, start, flag, parent) in enumerate(nodes):
        if not flag:
            continue
        name = raw.split(b"\0")[0]
        if flag not in (1, 2) or not name or raw[-1] or b"/" in name:
            raise ValueError(f"Invalid node {index}")
        if (parent, name) in names:
            raise ValueError(f"Duplicate entry {index}")
        names.add((parent, name))
        seen = {index}
        while parent != -1:
            if parent in seen or not 0 <= parent < len(nodes) or nodes[parent][3] != 2:
                raise ValueError(f"Invalid ancestry at node {index}")
            seen.add(parent)
            parent = nodes[parent][4]
        if flag == 2 and (size or start):
            raise ValueError(f"Directory has data at node {index}")
        if size:
            end = start + (size + 511) // 512
            if start < 4096 or end > SIZE // 512 or size > 8 * 1024 * 1024:
                raise ValueError(f"Invalid extent at node {index}")
            extent = range(start, end)
            if not used.isdisjoint(extent):
                raise ValueError(f"Overlapping extent at node {index}")
            used.update(extent)
    return len(names), len(used), pending


def extract(path, guest, output):
    nodes, _ = read_directory(path)
    with path.open("rb") as disk:
        parent = -1
        parts = guest.strip("/").split("/")
        for depth, part in enumerate(parts):
            kind = 1 if depth == len(parts) - 1 else 2
            matches = [i for i, (name, _, _, flag, p) in enumerate(nodes)
                       if p == parent and flag == kind and part.encode() == name.split(b"\0")[0]]
            if len(matches) != 1:
                raise ValueError("Missing or ambiguous path")
            parent = matches[0]
        _, size, lba, _, _ = nodes[parent]
        if size and (lba < 4096 or lba * 512 + size > SIZE):
            raise ValueError("Out-of-bounds extent")
        disk.seek(lba * 512)
        data = disk.read(size)
        if len(data) != size:
            raise ValueError("Short read")
        with output.open("xb") as dest:
            dest.write(data)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--extract", nargs=2, metavar=("GUEST", "OUTPUT"))
    action.add_argument("--check", action="store_true", help="Inspect metadata without writing")
    args = parser.parse_args()
    if args.check:
        count, sectors, pending = check(args.image)
        print(f"AtakFS v1: {count} entries, {sectors} data sectors, recovery pending: {pending}")
    elif args.extract:
        extract(args.image, args.extract[0], Path(args.extract[1]))
    else:
        create(args.image)
