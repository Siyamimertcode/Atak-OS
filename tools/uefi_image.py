"""Build GPT media in regular files only, without mounting or root access."""
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory

OUTPUT = Path("obj/efi")
IMAGE = OUTPUT / "Atak-OS-A2-UEFI.img"
OFFSET = 1024 * 1024


def build(path, loader=None):
    with TemporaryDirectory(dir=path.parent) as temp:
        disk = Path(temp) / "media.img"
        with disk.open("xb") as stream:
            stream.truncate(68 * OFFSET)
        run(["sgdisk", "-n", "1:2048:+64M", "-t", "1:ef00", str(disk)], check=True)
        label = "ATAKLIVE" if loader else "ATAKDEST"
        run(["mkfs.fat", "-F32", "-n", label, "--offset=2048", str(disk), "65536"], check=True)
        if loader:
            fat = f"{disk}@@{OFFSET}"
            run(["mmd", "-i", fat, "::EFI", "::EFI/BOOT"], check=True)
            run(["mcopy", "-i", fat, str(loader), "::EFI/BOOT/BOOTX64.EFI"], check=True)
        run(["sgdisk", "-v", str(disk)], check=True)
        disk.replace(path)


if __name__ == "__main__":
    build(IMAGE, OUTPUT / "BOOTX64.EFI")
