"""Exercise real A2 storage on a disposable copy. PYTHONPATH=tools python3 tests/desktop_qemu.py"""
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import time

from bridge import connect, prompt


def files(disk):
    with disk.open("rb") as f:
        f.seek(2048*512)
        rows = [struct.unpack("<32sIIIi16x", f.read(64)) for _ in range(64)]
        result = {}
        for name, size, lba, flags, parent in rows:
            if not flags:
                continue
            path = name.split(b"\0")[0]
            while parent >= 0:
                path = rows[parent][0].split(b"\0")[0]+b"/"+path
                parent = rows[parent][4]
            f.seek(lba*512)
            result[path.decode()] = f.read(size)
        return result


def wait_for(test, log, timeout=90):
    deadline = time.monotonic()+timeout
    while time.monotonic() < deadline:
        if test():
            return
        time.sleep(.3)
    raise AssertionError(log.read_text(errors="replace")[-700:])


def boot(base, disk, phase):
    log = base/f"serial-{phase}.log"
    args = ["qemu-system-x86_64", "-m", "128M", "-display", "none", "-no-reboot",
            "-drive", f"file={disk},format=raw", "-serial", f"file:{log}",
            "-serial", f"unix:{base}/input{phase},server=on,wait=off",
            "-monitor", f"unix:{base}/monitor{phase},server=on,wait=off",
            "-netdev", "user,id=n0", "-device", "rtl8139,netdev=n0"]
    with subprocess.Popen(args) as vm:
        try:
            with connect(base/f"monitor{phase}", vm) as monitor, connect(base/f"input{phase}", vm) as port:
                monitor.settimeout(12)
                prompt(monitor)
                if phase == 3:
                    wait_for(lambda: b"mount failed" in log.read_bytes(), log, 30)
                    return
                wait_for(lambda: b"[smoke] suite ok" in log.read_bytes(), log, 180)
                assert (b"initial format" in log.read_bytes()) == (phase == 1)

                def click(x, y):
                    for pressed in (1, 0):
                        port.sendall(f"M{pressed}{x:04}{y:04}\n".encode())
                        time.sleep(.35)

                if phase == 1:
                    port.sendall(b"K241\n")
                    time.sleep(.8)
                    click(490, 277)
                    port.sendall(b"K000A\nK0002\nK1c0\n")
                    wait_for(lambda: files(disk).get("home/user/Tasks.txt")==b"0A2\n", log)
                    port.sendall(b"K010\n")
                    time.sleep(.7)
                    click(410, 970)
                    time.sleep(1.5)
                    click(452, 193)
                    wait_for(lambda: "home/user/Desktop/YeniDosya.txt" in files(disk), log)
                    click(436, 302)
                    click(683, 193)
                    click(750, 558)
                    wait_for(lambda: "home/user/Trash/YeniDosya.txt" in files(disk), log)
                else:
                    assert files(disk)["home/user/Tasks.txt"] == b"0A2\n"
                    click(410, 970)
                    time.sleep(1.5)
                    click(211, 416)
                    click(460, 247)
                    click(493, 193)
                    wait_for(lambda: "home/user/Desktop/YeniDosya.txt" in files(disk), log)
                monitor.sendall(b"quit\n")
                vm.wait(timeout=10)
        finally:
            if vm.poll() is None:
                vm.terminate()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        base = Path(tmp)
        disk = base/"guest.img"
        shutil.copyfile("obj/x86_64/atak-a2-x86_64.img", disk)
        boot(base, disk, 1)
        print("Task saved and file trashed", flush=True)
        boot(base, disk, 2)
        print("Remount and restore passed", flush=True)
        with disk.open("r+b") as f:
            f.seek(2048*512+44)
            f.write(struct.pack("<i", 1024))
        original = disk.read_bytes()
        boot(base, disk, 3)
        assert disk.read_bytes() == original
        print("Invalid volume left intact")
