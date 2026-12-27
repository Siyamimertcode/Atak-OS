"""Package a tested UEFI preview from the repository root."""
from hashlib import file_digest
from pathlib import Path
from subprocess import run
from zipfile import ZipFile, ZIP_DEFLATED

OUTPUT = Path("obj/efi")
NAME = "Atak-OS-A2-UEFI"


def sha256(path):
    with path.open("rb") as stream:
        return file_digest(stream, "sha256").hexdigest()


def package():
    image = OUTPUT / f"{NAME}.img"
    for filename in ("installed.log", "live.log", "virtual-disk.log", "bios.log",
                     "nvme.log", "remount.log", "fallback.log", f"{NAME}.vdi"):
        if (OUTPUT / filename).stat().st_mtime_ns < image.stat().st_mtime_ns:
            raise RuntimeError(f"Re-run tests for the current image: stale {filename}")
    if "[fs] journal recovered" not in (OUTPUT / "remount.log").read_text(errors="replace"):
        raise RuntimeError("Recovery test missing")
    notices = Path("/usr/share/doc/gnu-efi/copyright")
    if not notices.exists():
        notices = OUTPUT / "local/usr/share/doc/gnu-efi/copyright"
    binary = OUTPUT / f"{NAME}.zip"
    source = OUTPUT / f"{NAME}-source.zip"
    for mode in ("installed", "live", "virtual-disk", "bios", "nvme", "remount", "fallback"):
        log = (OUTPUT / f"{mode}.log").read_text(errors="replace")
        for marker in ("[smoke] suite ok", "[ring3] PIT preemption", "[smoke] proc_test OK"):
            if marker not in log:
                raise RuntimeError(f"{mode} missing {marker}")
    with ZipFile(binary, "w", ZIP_DEFLATED, compresslevel=9) as archive:
        for ext in ("img", "vdi"):
            file = OUTPUT / f"{NAME}.{ext}"
            archive.write(file, file.name)
        archive.write(OUTPUT / "BOOTX64.EFI", "EFI/BOOT/BOOTX64.EFI")
        for path in ("KURULUM.md", "LICENSE", "assets/DejaVu-LICENSE.txt",
                     "tools/run-uefi.sh", "tools/Atak-UEFI.cmd",
                     "tools/atakfs.py", "tools/Atak-Persistent.cmd",
                     "tools/Atak-Windows.cmd", "tools/launch_windows.pyw",
                     "tools/install-shortcut.ps1", "tools/bridge.py", "tools/pusula.py"):
            archive.write(path, Path(path).name)
        archive.write("assets/atak-a2.ico")
        for name in ("OVMF_CODE_4M.fd", "OVMF_VARS_4M.fd"):
            archive.write(Path("/usr/share/OVMF") / name, f"firmware/{name}")
        archive.write("/usr/share/doc/ovmf/copyright", "firmware/OVMF-LICENSE.txt")
        archive.write(notices, "GNU-EFI-LICENSE.txt")
    # Export the complete committed tree without local disks, logs or build caches.
    run(["git", "archive", "--format=zip", f"--prefix={NAME}/", "-o", str(source), "HEAD"],
        check=True)
    for path in (binary, source):
        with ZipFile(path) as archive:
            if archive.testzip() is not None:
                raise RuntimeError(f"Invalid archive: {path}")
    (OUTPUT / "SHA256SUMS.txt").write_text("".join(
        f"{sha256(file)}  {file.name}\n" for file in (binary, source)
    ))


if __name__ == "__main__":
    package()
