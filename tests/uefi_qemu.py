"""Boot live media, install into a disposable GPT disk, and boot that disk alone."""
from pathlib import Path
from subprocess import PIPE, DEVNULL, Popen, run
from tempfile import TemporaryDirectory
from time import monotonic, sleep
import hashlib
import errno
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.uefi_image import IMAGE, OFFSET, OUTPUT, build


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").digest()


def boot(name, disk, target=None, action=None, firmware=True, machine="pc", fmt="raw",
         nvme=None, gpu="std", expected=None):
    log = OUTPUT / f"{name}.log"
    log.write_bytes(b"")
    args = ["qemu-system-x86_64", "-machine", machine, "-m", "256M",
            "-display", "none", "-nic", "none", "-no-reboot", "-monitor", "stdio",
            "-serial", f"file:{log}", "-drive", f"format={fmt},file={disk},snapshot=on"]
    if firmware:
        args.extend(["-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd",
                     "-drive", "if=pflash,format=raw,snapshot=on,file=/usr/share/OVMF/OVMF_VARS_4M.fd"])
    if target:
        args.extend(["-drive", f"format=raw,file={target}"])
    args.extend(["-vga", gpu])
    if nvme:
        args.extend(["-drive", f"file={nvme},format=raw,if=none,id=data",
                     "-device", "nvme,drive=data,serial=ATAKFS01"])
    with Popen(args, stdin=PIPE, stdout=DEVNULL, text=True) as vm:
        def wait(marker):
            deadline = monotonic() + (180 if marker == "[smoke] suite ok" else 25)
            while monotonic() < deadline:
                try:
                    data = log.read_text(errors="replace")
                except OSError as exc:
                    # WSL mounted drives can return ENODATA during concurrent writes.
                    if exc.errno != errno.ENODATA:
                        raise
                    sleep(.1)
                    continue
                if vm.poll() is not None or "[panic]" in data or "[smoke] suite failed" in data:
                    break
                if marker in data:
                    return data
                sleep(.1)
            raise RuntimeError(f"{name}: missing {marker}\n{log.read_text(errors='replace')[-1500:]}")

        def send(key):
            print("sendkey", key, file=vm.stdin, flush=True)

        try:
            if firmware:
                wait("Starting in 6 seconds")
                send("i" if action else "n" if nvme else "ret")
            if action:
                if action == "refuse":
                    wait("Refusing to modify")
                elif action == "missing":
                    wait("Prepare a separate")
                else:
                    wait("Press Y")
                    send("y" if action == "install" else "n")
                    wait("Install: Success" if action == "install" else "Install: Aborted")
            else:
                data = wait("[smoke] suite ok")
                for marker in ("[boot] desktop ready", "[smoke] proc_test OK", "[ring3] PIT preemption",
                               "[ring3] process terminated, vector=0x000000000000000E"):
                    if marker not in data:
                        raise RuntimeError(f"{name}: missing {marker}")
                if firmware and (expected or "[storage] UEFI RAM disk") not in data:
                    raise RuntimeError("Unexpected storage backend")
                if firmware and "[display]" not in data:
                    raise RuntimeError("Missing display driver")
                print(f"screendump {OUTPUT}/{name}.ppm", file=vm.stdin, flush=True)
                sleep(.5)
            print(name, "OK", flush=True)
        finally:
            if vm.poll() is None:
                print("quit", file=vm.stdin, flush=True)
                vm.wait(timeout=10)


if __name__ == "__main__":
    with TemporaryDirectory() as tmp:
        dest = Path(tmp) / "target.img"
        build(dest)
        initial = digest(dest)
        boot("missing", IMAGE, action="missing")
        boot("cancel", IMAGE, dest, "cancel")
        if digest(dest) != initial:
            raise RuntimeError("Cancelled installation changed the target")
        boot("install", IMAGE, dest, "install")
        installed = digest(dest)
        copied = Path(tmp) / "check.efi"
        run(["mcopy", "-i", f"{dest}@@{OFFSET}", "::EFI/BOOT/BOOTX64.EFI", copied], check=True)
        if digest(copied) != digest(OUTPUT / "BOOTX64.EFI"):
            raise RuntimeError("Installed file differs from release")
        boot("refuse", IMAGE, dest, "refuse")
        if digest(dest) != installed:
            raise RuntimeError("Existing EFI directory was modified")
        boot("installed", dest, machine="q35")
        boot("live", IMAGE)
        vdi = OUTPUT / "Atak-OS-A2-UEFI.vdi"
        run(["qemu-img", "convert", "-f", "raw", "-O", "vdi", IMAGE, vdi], check=True)
        boot("virtual-disk", vdi, fmt="vdi")
        boot("bios", Path("obj/x86_64/atak-a2-x86_64.img"), firmware=False)
