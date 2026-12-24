"""Optional viewer-only session lock. The guest disk is not encrypted."""
import hashlib
import hmac
import secrets
import time
import tkinter as tk


def derive(secret, salt):
    return hashlib.scrypt(secret.encode(), salt=salt, n=16384, r=8, p=1, dklen=32)


class SessionLock:
    def __init__(self, root, canvas):
        self.root = root
        self.canvas = canvas
        self.panel = None
        self.digest = None
        self.failures = 0
        self.next_try = 0

    def show(self):
        if self.panel:
            return
        bg = '#07162d'
        self.panel = tk.Frame(self.root, bg=bg)
        self.panel.place(relwidth=1, relheight=1)
        body = tk.Frame(self.panel, bg=bg)
        body.place(relx=.5, rely=.47, anchor='center')

        def label(text, size, color='#eff8ff'):
            item = tk.Label(body, text=text, font=('Segoe UI', size), bg=bg, fg=color)
            item.pack(pady=6)
            return item

        self.clock = label('', 68)
        self.tick()
        label('Atak OS A2', 20)
        self.prompt = label('Oturumu aç' if self.digest else 'Bu oturum için PIN veya parola oluştur', 13)
        self.secret = tk.Entry(body, show='●', justify='center', width=24, font=('Segoe UI', 16),
                               bg='#193450', fg='white', insertbackground='white', relief='flat')
        self.secret.pack(pady=14, ipady=9)
        self.secret.focus_set()
        self.secret.bind('<Return>', self.submit)
        self.secret.bind('<Escape>', self.cancel)
        self.first = None
        tk.Button(body, text='Devam', command=self.submit, bg='#82ddff', fg=bg,
                  font=('Segoe UI', 12), width=22, relief='flat').pack(ipady=5)
        self.info = label('Enter ile devam et' if self.digest else 'En az 6 karakter    /    Esc ile vazgeç', 11, '#b4c9df')

    def tick(self):
        if self.panel:
            self.clock.configure(text=time.strftime('%H:%M'))
            self.clock.after(1000, self.tick)

    def cancel(self, event=None):
        if self.digest is None:
            self.hide()

    def hide(self):
        self.panel.destroy()
        self.panel = None
        self.first = None
        self.canvas.focus_set()

    def submit(self, event=None):
        value = self.secret.get()
        self.secret.delete(0, 'end')
        if time.monotonic() < self.next_try:
            self.info.configure(text='Biraz bekleyip tekrar deneyin')
            return
        if self.digest is None:
            if not 6 <= len(value) <= 128:
                self.info.configure(text='6 ile 128 karakter arasında olmalı')
                return
            if self.first is None:
                self.salt = secrets.token_bytes(16)
                self.first = derive(value, self.salt)
                self.prompt.configure(text='Tekrar girin')
            elif hmac.compare_digest(self.first, derive(value, self.salt)):
                self.digest, self.first = self.first, None
                self.prompt.configure(text='Oturum kilitli')
                self.info.configure(text='Açmak için PIN veya parolayı girin')
            else:
                self.info.configure(text='Girişler eşleşmedi. Esc ile vazgeçebilirsiniz.')
        elif len(value) <= 128 and hmac.compare_digest(self.digest, derive(value, self.salt)):
            self.failures = 0
            self.hide()
        else:
            self.failures += 1
            self.next_try = time.monotonic() + min(30, self.failures)
            self.info.configure(text='Hatalı PIN veya parola')
