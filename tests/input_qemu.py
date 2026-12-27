"""Exercise absolute pointing, short clicks and keyboard input in the UEFI desktop."""
from pathlib import Path
from subprocess import Popen, PIPE
from tempfile import TemporaryDirectory
from time import monotonic, sleep
import json
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.atakfs import create

image = Path("obj/efi/Atak-OS-A2-UEFI.img").resolve()
out = Path("obj/efi/input")
out.mkdir(exist_ok=True)
with TemporaryDirectory() as tmp:
    log = Path(tmp) / "serial"
    data = Path(tmp) / "AtakFS.img"
    create(data)
    args = ["qemu-system-x86_64", "-machine", "pc,vmport=on", "-m", "512M",
            "-display", "none", "-nic", "user,model=rtl8139", "-qmp", "stdio", "-serial", f"file:{log}",
            "-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd",
            "-drive", "if=pflash,format=raw,snapshot=on,file=/usr/share/OVMF/OVMF_VARS_4M.fd",
            "-drive", f"file={data},format=raw,if=none,id=data",
            "-device", "nvme,drive=data,serial=ATAKFS01",
            "-drive", f"file={image},format=raw,snapshot=on"]
    with Popen(args, stdin=PIPE, stdout=PIPE, text=True) as vm:
        def qmp(command, **kwargs):
            print(json.dumps({"execute":command,"arguments":kwargs}),file=vm.stdin,flush=True)
            while True:
                response=json.loads(vm.stdout.readline())
                if "error" in response:
                    raise RuntimeError(response)
                if "return" in response:
                    return response["return"]

        def capture(name):
            sleep(1)
            path=out/(name+".ppm")
            qmp("screendump",filename=str(path))
            with path.open("rb") as screen:
                assert screen.readline().strip()==b"P6"
                assert screen.readline().strip()==b"1920 1080"
                screen.readline()
                return screen.read()

        def point(x,y):
            qmp("input-send-event",events=[
                {"type":"abs","data":{"axis":a,"value":v*32768//size}}
                for a,v,size in (("x",x,1920),("y",y,1080))])

        def click(button):
            for down in (True,False):
                qmp("input-send-event",events=[{"type":"btn","data":{"button":button,"down":down}}])

        try:
            qmp("qmp_capabilities")
            deadline=monotonic()+45
            while b"Starting in 6" not in log.read_bytes():
                if monotonic()>deadline:
                    raise RuntimeError("Missing UEFI menu")
                sleep(.1)
            qmp("human-monitor-command", **{"command-line":"sendkey n"})
            while b"desktop ready" not in log.read_bytes():
                if monotonic()>deadline:
                    raise RuntimeError(log.read_text(errors="replace")[-500:])
                sleep(.2)
            assert b"[input] VMMouse absolute" in log.read_bytes()
            assert b"[nvme] AtakFS v1 mounted" in log.read_bytes()
            sleep(2)
            start=capture("start")
            point(72,180)
            hovered=capture("hover")
            point(900,600)
            move=capture("move")
            click("right")
            menu=capture("menu")
            point(932,1023)
            sleep(.3)
            click("left")
            sleep(.5)
            click("left")
            terminal=capture("terminal")
            qmp("human-monitor-command", **{"command-line":"sendkey ctrl-e"})
            files=capture("files")

            def verify(before,after,x,y,w,h,minimum):
                rows = 0
                for line in range(y,y+h):
                    offset = 3*(1920*line+x)
                    if before[offset:offset+3*w] != after[offset:offset+3*w]:
                        rows += 1
                if rows < minimum:
                    raise AssertionError(f"Missing UI change at ({x}, {y}): {rows} rows")

            verify(start,hovered,30,176,26,63,50)
            verify(hovered,move,30,176,26,63,50)
            verify(start, move, 895, 595, 30, 32, 8)
            verify(move, menu, 920, 640, 100, 80, 70)
            verify(menu, terminal, 150, 170, 300, 150, 120)
            verify(terminal, files, 250, 200, 400, 200, 150)
            assert b"[panic]" not in log.read_bytes()

            def tap(x, y):
                point(x, y)
                sleep(.35)
                click("left")

            def pixel(frame, x, y):
                offset = 3*(1920*y+x)
                return frame[offset:offset+3].hex()

            qmp("human-monitor-command", **{"command-line":"sendkey ctrl-l"})
            browser = capture("browser")
            colors = ["28c840", "ffbd35", "ff6059"]
            assert [pixel(browser, x, 219) for x in (1298,1325,1352)] == colors
            tap(1298,219)
            assert pixel(capture("zoom"),1844,60) == colors[0]
            tap(1844,60)
            assert pixel(capture("restore"),1298,219) == colors[0]
            tap(1325,219)
            assert pixel(capture("minimize"),1298,219) != colors[0]
            qmp("human-monitor-command", **{"command-line":"sendkey ctrl-l"})
            assert pixel(capture("reopen"),1298,219) == colors[0]
            tap(1352,219)
            assert pixel(capture("close"),1298,219) != colors[0]
            def key(name):
                qmp("human-monitor-command", **{"command-line":"sendkey "+name})
                sleep(.25)

            key("ctrl-l")
            sleep(.6)
            tap(1230,495)
            guide = capture("guide")
            assert pixel(guide,575,396) == "82ddff"
            key("ctrl-n")
            sleep(.6)
            for letter in "atak":
                key(letter)
            key("ctrl-p")
            note = capture("preview")
            assert pixel(note,1298,219) == colors[0]
            assert len({pixel(note,x,y) for x in range(594,635) for y in range(394,413)}) > 1
            verify(guide,note,590,389,180,50,10)
            assert b"[panic]" not in log.read_bytes()
            tap(70,20)
            point(85,335)
            menu=capture("system")
            verify(note,menu,18,66,300,270,245)
            click("left")
            dialog=capture("shutdown")
            verify(menu,dialog,770,451,370,165,145)
            key("esc")
            sleep(.5)
            assert b"[sys] poweroff requested" not in log.read_bytes()
            tap(70,20)
            tap(100,285)
            sleep(.4)
            tap(1050,598)

            def wait_for(marker, count=1):
                until=monotonic()+40
                while log.read_bytes().count(marker)<count:
                    if monotonic()>until or vm.poll() is not None:
                        raise RuntimeError(f"Missing {marker}: {log.read_bytes()[-300:]}")
                    sleep(.2)

            wait_for(b"[sys] reboot requested")
            wait_for(b"Starting in 6",2)
            key("n")
            wait_for(b"desktop ready",2)
            wait_for(b"[nvme] AtakFS v1 mounted",2)
            sleep(2)
            tap(70,20)
            tap(90,335)
            sleep(.5)
            tap(1050,598)
            assert vm.wait(timeout=12)==0
            assert b"[sys] poweroff requested" in log.read_bytes()
            print("Icon highlight, system menu, cancel, reboot and shutdown OK")
            print("Offline HTML guide and note preview OK")
            print("NVMe + RTL8139, pointer, dock, shortcuts and title bar controls OK")
        finally:
            vm.terminate()
            vm.wait(timeout=8)
