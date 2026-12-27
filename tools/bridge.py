"""WSL side of the native Atak OS A2 viewer. All channels stay private to this VM."""
import os
from pathlib import Path
import re
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time

from pusula import response


def connect(path, vm):
    for _ in range(200):
        if vm.poll() is not None:
            raise RuntimeError("QEMU failed to start")
        channel = socket.socket(socket.AF_UNIX)
        try:
            channel.connect(str(path))
            return channel
        except (FileNotFoundError, ConnectionRefusedError):
            channel.close()
            time.sleep(.025)
    raise TimeoutError(path)


def prompt(monitor):
    buf = bytearray()
    while not buf.endswith(b"(qemu) "):
        block = monitor.recv(65536)
        if not block:
            raise EOFError("QEMU stopped")
        buf.extend(block)
    return buf.split(b"\r\n")[1:-1]


def serve(port, send, *, prefix=b""):
    history = []
    with port.makefile("rb") as stream:
        while request := stream.readline(260):
            # OVMF mirrors its boot menu to COM2 before the guest takes over.
            if not request.startswith(prefix):
                continue
            request = request[len(prefix):]
            if request.startswith((b"Q", b"I")) and request.endswith(b"\n"):
                query = request[1:-1].decode("utf-8", "replace")
                for line in response(query, [] if request.startswith(b"I") else history):
                    send(line.encode())


def run(base, vm):
    frame = base / "frame.ppm"
    with connect(base / "monitor", vm) as monitor, connect(base / "input", vm) as port:
        monitor.settimeout(10)
        prompt(monitor)
        lock = threading.Lock()

        def send(data):
            with lock:
                port.sendall(data)

        threading.Thread(target=serve, args=(port, send), daemon=True).start()
        for line in sys.stdin.buffer:
            if line == b"screen\n":
                monitor.sendall(f"screendump {frame}\n".encode())
                error = prompt(monitor)
                if error:
                    raise RuntimeError(error)
                data = frame.read_bytes()
                sys.stdout.buffer.write(struct.pack("<I", len(data)))
                sys.stdout.buffer.write(data)
                sys.stdout.buffer.flush()
            elif re.fullmatch(rb"(M[012]\d{8}|K[0-7][0-9a-f][01][^\r\n]{0,4})\n", line):
                send(line)


def main():
    os.chdir(Path(__file__).resolve().parents[1])
    image = Path("obj/x86_64/atak-a2-x86_64.img")
    if not image.exists():
        subprocess.run(["make", "-j6", "all-x86_64"], stdout=sys.stderr, check=True)
    # A build replaces the base image. Keep the user's writable disk separate.
    disk = Path("atak-a2-release-user.img")
    if not disk.exists():
        with disk.open("xb") as out:
            out.write(image.read_bytes())
    with tempfile.TemporaryDirectory(prefix="atak-") as path:
        args = ["qemu-system-x86_64", "-m", "128M", "-display", "none",
                "-drive", f"format=raw,file={disk}", "-serial", "file:obj/atak-a2-release-live.log",
                "-serial", f"unix:{path}/input,server=on,wait=off",
                "-monitor", f"unix:{path}/monitor,server=on,wait=off",
                "-netdev", "user,id=n0", "-device", "rtl8139,netdev=n0", "-no-reboot"]
        with subprocess.Popen(args, stdin=subprocess.DEVNULL, stdout=sys.stderr) as vm:
            try:
                run(Path(path), vm)
            finally:
                if vm.poll() is None:
                    vm.terminate()


if __name__ == "__main__":
    main()
