"""Start the UEFI image with a local Windows QEMU runtime and no WSL services."""
import ctypes
from ctypes import wintypes
from pathlib import Path
import os
import socket
import subprocess
import threading
import time
import traceback

import atakfs
from bridge import serve

HERE = Path(__file__).resolve().parent
PACKAGED = (HERE / "firmware").is_dir()
ROOT = HERE if PACKAGED else HERE.parent
RUNTIME = ROOT / ("session" if PACKAGED else "obj/win")
MEDIA = Path(".") if PACKAGED else Path("obj/efi")
FIRMWARE = Path("firmware" if PACKAGED else "obj/win")
SERIAL = RUNTIME / "boot.log"
ERRORS = RUNTIME / "launcher.log"
DISK = HERE / "AtakFS.img"
TITLE = "Atak OS A2 | UEFI Preview 4"
user = ctypes.WinDLL("user32", use_last_error=True)
user.LoadImageW.restype = wintypes.HANDLE
user.SendMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
user.SendMessageW.restype = ctypes.c_ssize_t


def window_for(pid):
    windows = []

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def collect(hwnd, _):
        owner = wintypes.DWORD()
        user.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid and user.IsWindowVisible(hwnd) and user.GetWindowTextLengthW(hwnd):
            windows.append(hwnd)
        return True

    user.EnumWindows(collect, 0)
    return windows[0] if windows else None


def show_window(hwnd):
    icon = user.LoadImageW(None, str(ROOT / "assets/atak-a2.ico"), 1, 0, 0, 0x50)
    if icon:
        for kind in (0, 1):
            user.SendMessageW(hwnd, 0x80, kind, icon)
    user.SetWindowTextW(hwnd, TITLE)
    user.ShowWindow(hwnd, 3)
    user.SetForegroundWindow(hwnd)


def serve_web(port):
    with port:
        try:
            serve(port, port.sendall, prefix=b"@A3:")
        except ConnectionError:
            return
        except Exception:
            with ERRORS.open("a", encoding="utf-8") as log:
                traceback.print_exc(file=log)


def start():
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as listener:
        listener.bind(("127.0.0.1", 0))
        listener.listen(1)
        listener.settimeout(0.1)
        run_vm(listener)


def run_vm(listener):
    exe = RUNTIME / "qemu/qemu-system-x86_64.exe"
    if not exe.is_file():
        exe = Path(os.environ["ProgramFiles"]) / "qemu/qemu-system-x86_64.exe"
    if os.environ.get("ATAK_QEMU"):
        exe = Path(os.environ["ATAK_QEMU"])
    if not exe.is_absolute() or not exe.is_file():
        raise FileNotFoundError("QEMU bulunamadı. QEMU x64 kurun veya ATAK_QEMU ile exe yolunu belirtin.")
    image = MEDIA / "Atak-OS-A2-UEFI.img"
    code = FIRMWARE / "OVMF_CODE_4M.fd"
    variables = FIRMWARE / "OVMF_VARS_4M.fd"
    for file in (image, code, variables):
        if not (ROOT / file).is_file():
            raise FileNotFoundError(f"Eksik dosya {file}. ZIP dosyasını tamamen çıkarın.")
    if not DISK.exists():
        atakfs.create(DISK)
    if DISK.is_symlink() or not DISK.is_file():
        raise ValueError("Geçersiz AtakFS.img dosyası")
    atakfs.check(DISK)
    args = [str(exe), "-name", "Atak OS A2", "-machine", "pc,vmport=on",
            "-m", "512M", "-nic", "user,model=rtl8139", "-display", "gtk,zoom-to-fit=on,gl=off",
            "-monitor", "stdio", "-serial", f"file:{SERIAL.relative_to(ROOT).as_posix()}",
            "-serial", f"tcp:127.0.0.1:{listener.getsockname()[1]}",
            "-fw_cfg", "name=opt/atak/web,string=1",
            "-drive", f"if=pflash,format=raw,readonly=on,file={code.as_posix()}",
            "-drive", f"if=pflash,format=raw,snapshot=on,file={variables.as_posix()}",
            "-drive", f"file={image.as_posix()},format=raw,snapshot=on",
            "-drive", f"file={DISK.relative_to(ROOT).as_posix()},format=raw,if=none,id=data",
            "-device", "nvme,drive=data,serial=ATAKFS01"]
    SERIAL.write_bytes(b"")
    with ERRORS.open("wb") as errors, subprocess.Popen(
        args, cwd=ROOT, stdin=subprocess.PIPE, stdout=subprocess.DEVNULL,
        stderr=errors, creationflags=subprocess.CREATE_NO_WINDOW
    ) as vm:
        (RUNTIME / "vm.pid").write_text(str(vm.pid))
        deadline = time.monotonic() + 15
        while vm.poll() is None:
            try:
                port, _ = listener.accept()
            except TimeoutError:
                if time.monotonic() < deadline:
                    continue
                vm.terminate()
                raise RuntimeError("Web bağlantısı başlatılamadı.")
            listener.close()
            port.settimeout(None)
            threading.Thread(target=serve_web, args=(port,), daemon=True).start()
            break
        offset = 0
        pending = b""
        shown = False
        while vm.poll() is None:
            with SERIAL.open("rb") as stream:
                stream.seek(offset)
                pending += stream.read(65536)
                offset = stream.tell()
            # Firmware prompts repeat on reboot. Consume each marker only once.
            prompt = b"Starting in 6 seconds"
            if prompt in pending:
                pending = pending.rsplit(prompt, 1)[1]
                vm.stdin.write(b"sendkey n\n")
                vm.stdin.flush()
                shown = False
            if not shown and b"[boot] desktop ready" in pending:
                hwnd = window_for(vm.pid)
                if hwnd:
                    show_window(hwnd)
                    shown = True
                    if b"[nvme] AtakFS v1 mounted" not in pending:
                        user.MessageBoxW(hwnd, "Kalıcı disk bağlanamadı. Dosyalar geçici RAM oturumunda.", TITLE, 48)
            pending = pending[-65536:]
            time.sleep(.4 if shown else .1)
        if vm.wait() != 0:
            raise RuntimeError(ERRORS.read_text(errors="replace")[-1200:] or "QEMU başlatılamadı.")


def main():
    api = ctypes.WinDLL("kernel32", use_last_error=True)
    api.CreateMutexW.restype = wintypes.HANDLE
    handle = api.CreateMutexW(None, False, r"Local\AtakUEFIPreview3")
    if not handle:
        raise ctypes.WinError(ctypes.get_last_error())
    if ctypes.get_last_error() == 183:
        pid_file = RUNTIME / "vm.pid"
        if not pid_file.is_file():
            user.MessageBoxW(None, "Atak OS başka bir oturumda açık.", TITLE, 64)
            return
        hwnd = window_for(int(pid_file.read_text()))
        if hwnd:
            user.ShowWindow(hwnd, 9)
            user.SetForegroundWindow(hwnd)
        else:
            user.MessageBoxW(None, "Atak OS zaten çalışıyor.", TITLE, 64)
        return
    start()


if __name__ == "__main__":
    try:
        RUNTIME.mkdir(parents=True, exist_ok=True)
        main()
    except Exception as exc:
        try:
            with ERRORS.open("a", encoding="utf-8") as log:
                traceback.print_exc(file=log)
        except OSError:
            exc = OSError(f"{exc}\nGünlük yazılamadı. Paketi yazılabilir bir klasöre çıkarın.")
        user.MessageBoxW(None, str(exc), TITLE, 16)
        raise SystemExit(1) from exc
