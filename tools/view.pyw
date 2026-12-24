import ctypes
from ctypes import wintypes
import io, queue, struct, subprocess, threading, time, tkinter as tk, traceback
from pathlib import Path
from session import SessionLock
from capture import Clip
from tkinter import messagebox
from PIL import Image, ImageTk

home = Path(__file__).resolve().parents[1]


def launch_event():
    # The writable QEMU disk belongs to one viewer per Windows session.
    api = ctypes.WinDLL("kernel32", use_last_error=True)
    api.CreateEventW.argtypes = (ctypes.c_void_p, wintypes.BOOL, wintypes.BOOL, wintypes.LPCWSTR)
    api.CreateEventW.restype = wintypes.HANDLE
    api.SetEvent.argtypes = (wintypes.HANDLE,)
    api.WaitForSingleObject.argtypes = (wintypes.HANDLE, wintypes.DWORD)
    handle = api.CreateEventW(None, False, False, r"Local\Atak-OS-A2-Release-Viewer")
    if not handle:
        raise ctypes.WinError(ctypes.get_last_error())
    if ctypes.get_last_error() == 183:  # ERROR_ALREADY_EXISTS
        if not api.SetEvent(handle):
            raise ctypes.WinError(ctypes.get_last_error())
        raise SystemExit(0)
    return api, handle


def poll_launch():
    if kernel32.WaitForSingleObject(activate, 0) == 0:
        root.deiconify()
        root.lift()
        root.attributes("-topmost", True)
        root.after(250, lambda: root.attributes("-topmost", False))
        (lock.secret if lock.panel else canvas).focus_force()
    root.after(200, poll_launch)


kernel32, activate = launch_event()
(home / 'obj').mkdir(exist_ok=True)
log = open(home / 'obj/viewer-a2.log', 'a', encoding='utf-8', buffering=1)
root = tk.Tk()
root.title('Atak OS A2 | Masaüstü')
icon = ImageTk.PhotoImage(Image.open(home / 'assets/atak_logo.png').resize((48,48),Image.Resampling.LANCZOS))
root.iconphoto(True,icon)
root.configure(bg='#091019')
root.geometry('1024x750')
root.state('zoomed')
canvas = tk.Canvas(root, bg='#061122', bd=0, highlightthickness=0)
canvas.pack(expand=True, fill='both')
lock = SessionLock(root, canvas)
frames = queue.Queue(1)
inputs = queue.SimpleQueue()
pending = None
screen = None
view = None
current = None
stop = threading.Event()
proc = subprocess.Popen(['wsl.exe','-d','Ubuntu','--exec','python3','-u','tools/bridge.py'], cwd=home, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=log, creationflags=subprocess.CREATE_NO_WINDOW)

def stream():
    global pending
    try:
        while not stop.is_set():
            start = time.monotonic()
            msgs = []
            while not inputs.empty():
                msgs.append(inputs.get())
            with motion_lock:
                if pending:
                    msgs.append(pending)
                    pending = None
            msgs.append('screen')
            proc.stdin.write(('\n'.join(msgs)+'\n').encode('utf-8'))
            proc.stdin.flush()
            size, = struct.unpack('<I',proc.stdout.read(4))
            if size > 8*1024*1024:
                raise ValueError('Invalid frame')
            data = proc.stdout.read(size)
            if not frames.full():
                frames.put(data)
            stop.wait(max(0, .064 - (time.monotonic()-start)))
    except Exception:
        if not stop.is_set():
            traceback.print_exc(file=log)
            log.flush()
            root.after(1,lambda:root.title('Atak OS A2 | Bağlantı kesildi - obj/viewer-a2.log'))

clip = None
def finish_clip():
    global clip
    recording, clip = clip, None
    root.title('Atak OS A2 | Masaüstü')
    if recording and recording.frames:
        try:
            dest = recording.save(home / 'Captures')
            root.title(f'Atak OS A2 | {dest.name}')
        except (KeyError, OSError, ValueError) as error:
            messagebox.showerror("Atak OS A2", str(error))

def draw():
    global screen,view,current
    if not frames.empty():
        data = frames.get()
        if clip and clip.sample(data):
            finish_clip()
        w,h = canvas.winfo_width(),canvas.winfo_height()
        if w>10 and h>10 and (data,w,h)!=current:
            current=(data,w,h)
            img=Image.open(io.BytesIO(data))
            scale=min(w/img.width,h/img.height)
            width,height=round(img.width*scale),round(img.height*scale)
            left,top=(w-width)//2,(h-height)//2
            view=(left,top,scale,img.width,img.height)
            screen=ImageTk.PhotoImage(img.resize((width,height),Image.Resampling.LANCZOS))
            canvas.delete('frame')
            canvas.create_image(left,top,image=screen,anchor='nw',tags='frame')
    root.after(25,draw)

buttons = 0
motion_lock = threading.Lock()

def move(event, click=False):
    global pending
    if lock.panel or not view:
        return
    left, top, scale, width, height = view
    x, y = round((event.x-left)/scale), round((event.y-top)/scale)
    if not click and not (0 <= x < width and 0 <= y < height):
        return
    x, y = max(0, min(x, width-1)), max(0, min(y, height-1))
    with motion_lock:
        pending = f'M{buttons}{x:04d}{y:04d}'
        if click:
            inputs.put(pending)
            pending = None

def button(event, value):
    global buttons
    if lock.panel: return
    canvas.focus_set()
    buttons = value
    move(event, True)

special = {'Return':28, 'KP_Enter':28, 'BackSpace':14, 'Escape':1, 'Tab':15,
           'Up':72, 'Down':80, 'Left':75, 'Right':77, 'Home':71, 'End':79,
           'Prior':73, 'Next':81, 'Delete':83, 'F2':60}
codes = {letter:i for start, row in [(16,'qwertyuiop'),(30,'asdfghjkl'),(44,'zxcvbnm')]
         for i, letter in enumerate(row, start)}
codes['space'] = 57

def key(event):
    global clip
    symbol = event.keysym
    if lock.panel:
        return "break"
    if symbol == "F10":
        if clip:
            finish_clip()
        else:
            clip = Clip()
            root.title("Atak OS A2 | Kayıt sürüyor  /  F10 durdur  /  En fazla 15 sn")
        return "break"
    if symbol == "F9":
        if clip:
            finish_clip()
        lock.show()
        return "break"
    if symbol == "F12" and current and not clip:
        try:
            folder = home / "Captures"
            folder.mkdir(exist_ok=True)
            name = folder / f"Atak-A2-{time.time_ns()}.png"
            Image.open(io.BytesIO(current[0])).save(name)
            root.title(f"Atak OS A2 | Kaydedildi   {name.name}")
            root.after(3500, lambda:None if clip else root.title('Atak OS A2 | Masaüstü'))
        except OSError as error:
            messagebox.showerror("Atak OS A2", str(error))
        return "break"
    if symbol == "F11":
        root.attributes("-fullscreen", not root.attributes("-fullscreen"))
        return "break"
    text = event.char if event.char and event.char.isprintable() else ''
    ctrl = bool(event.state & 4) and not text
    if symbol == 'space' and event.state & 4:
        ctrl, text = True, ''
    code = special.get(symbol, codes.get(symbol.lower(), 0))
    if text or code:
        inputs.put(f'K{code:02x}{int(ctrl)}{text}')
    return 'break'

def close():
    if clip:
        finish_clip()
    stop.set()
    root.destroy()

root.protocol('WM_DELETE_WINDOW',close)
canvas.bind('<Motion>',move)
canvas.bind('<ButtonPress-1>',lambda e:button(e,1))
canvas.bind('<ButtonPress-3>',lambda e:button(e,2))
canvas.bind('<ButtonRelease-1>',lambda e:button(e,0))
canvas.bind('<ButtonRelease-3>',lambda e:button(e,0))
root.bind_all('<KeyPress>',key)
canvas.bind('<MouseWheel>', lambda e: not lock.panel and inputs.put('K480' if e.delta>0 else 'K500'))
root.after(150, canvas.focus_set)
root.after(200, poll_launch)
threading.Thread(target=stream,daemon=True).start()
root.after(30,draw)
root.mainloop()

