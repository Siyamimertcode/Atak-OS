"""Run from the repository root with PYTHONPATH=tools python3 tests/display_qemu.py."""
from pathlib import Path
import subprocess
import tempfile
import time

from bridge import connect, prompt


def click(port, x, y):
    for button in (1, 0):
        port.sendall(f"M{button}{x:04}{y:04}\n".encode())
        time.sleep(.15)


def check_modes(directory, vm):
    with connect(directory/"input", vm) as port, connect(directory/"monitor", vm) as monitor:
        monitor.settimeout(10)
        prompt(monitor)
        frame = directory / "frame.ppm"

        def expect(width, height, timeout=10):
            deadline = time.monotonic() + timeout
            while time.monotonic() < deadline:
                time.sleep(.5)
                monitor.sendall(f"screendump {frame}\n".encode())
                prompt(monitor)
                with frame.open("rb") as stream:
                    if stream.readline().strip() != b"P6":
                        raise ValueError("Invalid screen dump")
                    actual = tuple(map(int, stream.readline().split()))
                if actual == (width, height):
                    print("OK", actual, flush=True)
                    return
            raise AssertionError((actual, (width, height)))

        expect(1280, 1024, 30)
        time.sleep(4)
        click(port, 946, 970)
        time.sleep(1)
        click(port, 706, 494)
        expect(1920, 1080)
        click(port, 670, 535)
        click(port, 300, 494)
        expect(1024, 768)
        expect(1920, 1080, 80)
        click(port, 570, 490)
        expect(1600, 900)
        click(port, 540, 535)
        expect(1920, 1080)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        args = ["qemu-system-x86_64", "-m", "128M", "-display", "none", "-snapshot",
                "-drive", "file=obj/x86_64/atak-a2-x86_64.img,format=raw", "-serial", "null",
                "-serial", f"unix:{tmp}/input,server=on,wait=off",
                "-monitor", f"unix:{tmp}/monitor,server=on,wait=off",
                "-netdev", "user,id=n0", "-device", "rtl8139,netdev=n0", "-no-reboot"]
        with subprocess.Popen(args) as vm:
            try:
                check_modes(Path(tmp), vm)
            finally:
                vm.terminate()
