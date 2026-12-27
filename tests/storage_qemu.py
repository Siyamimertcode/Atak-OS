"""Verify FAT import, persistence, PCI mode switching and safe fallback."""
from shutil import copyfile
import struct
import zlib
from uefi_qemu import IMAGE, OUTPUT, OFFSET, Path, TemporaryDirectory, boot, digest, run
from tools.atakfs import NODE, create, extract


def require(name, marker):
    if marker not in (OUTPUT / f"{name}.log").read_text(errors="replace"):
        raise RuntimeError(f"{name}: missing {marker}")


with TemporaryDirectory() as directory:
    tmp = Path(directory)
    data = tmp / "data.img"
    create(data)
    media = tmp / "boot.img"
    copyfile(IMAGE, media)
    note = tmp / "ATAKIN.TXT"
    note.write_bytes(b"Atak persistence check\n")
    run(["mcopy", "-i", f"{media}@@{OFFSET}", note, "::ATAKIN.TXT"], check=True)
    marker = "[nvme] AtakFS v1 mounted"
    boot("nvme", media, nvme=data, expected=marker)
    require("nvme", "[fat] ATAKIN.TXT imported")
    require("nvme", "[display] Bochs PCI MMIO")
    # Seed a 1024x768 display preference on this disposable image only.
    with data.open("r+b") as disk:
        disk.seek(1048576)
        entries = list(NODE.iter_unpack(disk.read(4096)))
        system = next(i for i, e in enumerate(entries) if e[0].rstrip(b"\0") == b"system")
        slot = next(i for i, e in enumerate(entries) if not e[3])
        disk.seek(1048576 + slot * NODE.size)
        disk.write(NODE.pack(b"display.cfg", 5, 32767, 1, system))
        disk.seek(32767 * 512)
        disk.write(b"A2000")
        # Simulate power loss after the log commit, before the home write completes.
        disk.seek(1048576)
        directory_bytes = disk.read(4096)
        disk.write(struct.pack("<8sI", b"ATAKLOG1", zlib.crc32(directory_bytes)).ljust(512, b"\0"))
        disk.write(directory_bytes)
        disk.seek(1048576)
        disk.write(bytes(512))
    boot("remount", IMAGE, nvme=data, expected=marker)
    require("remount", "[fs] journal recovered")
    extract(data, "/home/user/Desktop/ATAKIN.TXT", tmp / "result")
    if digest(note) != digest(tmp / "result"):
        raise RuntimeError("Guest file changed")
    with (OUTPUT / "remount.ppm").open("rb") as screen:
        screen.readline()
        if screen.readline().strip() != b"1024 768":
            raise RuntimeError("PCI mode change failed")
    blank = tmp / "blank.img"
    with blank.open("xb") as disk:
        disk.truncate(16777216)
    before = digest(blank)
    boot("fallback", IMAGE, nvme=blank, gpu="virtio")
    require("fallback", "[display] UEFI GOP framebuffer")
    if digest(blank) != before:
        raise RuntimeError("Unmarked disk modified")
