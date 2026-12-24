"""Atak Search text reader. Only public HTTP(S) GETs, no cookies or scripts."""
import http.client
import ipaddress
import json
import re
import socket
import textwrap
import time
from html.parser import HTMLParser
from urllib.parse import quote, urljoin, urlsplit, urlunsplit

DIRECTORY = [
    ("Vikipedi - Türkçe ansiklopedi", "https://tr.wikipedia.org/wiki/Ana_Sayfa"),
    ("Python - Programlama", "https://www.python.org/"),
    ("NASA - Uzay ve bilim", "https://www.nasa.gov/"),
    ("Linux - Kernel", "https://www.kernel.org/"),
    ("IANA - İnternet standartları", "https://www.iana.org/"),
    ("Example Domain - Bağlantı testi", "https://example.com/"),
]
LIMIT = 1024 * 1024


def clean(value):
    value = value.translate(str.maketrans("‘’“”–—…", "''\"\"--."))
    value = value.translate(str.maketrans("âîûÂÎÛ", "aiuAIU"))
    return " ".join(re.sub(r"[^ -~çğıöşüÇĞİÖŞÜ]", " ", value).split())


def endpoint(url):
    parts = urlsplit(url)
    if (parts.scheme not in ("http", "https") or not parts.hostname
            or parts.username is not None or "\\" in parts.netloc
            or parts.port not in (None, 443 if parts.scheme == "https" else 80)):
        raise ValueError("Geçersiz web adresi")
    port = 443 if parts.scheme == "https" else 80
    host = parts.hostname.encode("idna").decode()
    if not re.fullmatch(r"[a-zA-Z0-9.-]+", host):
        raise ValueError("Geçersiz alan adı")
    # Connect to the validated IPv4 address, keeping the DNS name for TLS and Host.
    ip = socket.getaddrinfo(host, port, socket.AF_INET, socket.SOCK_STREAM)[0][4][0]
    addr = ipaddress.ip_address(ip)
    if not addr.is_global or addr.is_multicast or addr.is_reserved:
        raise ValueError("Yerel adreslere erişim kapalı")
    connection = http.client.HTTPSConnection if port == 443 else http.client.HTTPConnection
    client = connection(host, port, timeout=5)
    client._create_connection = lambda *args, **kwargs: socket.create_connection((ip, port), 5)
    return client, quote(urlunsplit(("", "", parts.path or "/", parts.query, "")),
                         safe="/%?&=+:@,;!$'()*-._~")


def fetch(url):
    deadline = time.monotonic() + 12
    for _ in range(5):
        if time.monotonic() > deadline or len(url) > 2048:
            raise ValueError("İstek sınırı aşıldı")
        client, path = endpoint(url)
        try:
            client.request("GET", path, headers={"User-Agent": "AtakSearch/2.0 (Atak OS 2.0 text reader)"})
            response = client.getresponse()
            if response.status in (301, 302, 303, 307, 308):
                location = urljoin(url, response.getheader("Location", ""))
                if url.startswith("https:") and not location.startswith("https:"):
                    raise ValueError("Güvensiz yönlendirme")
                url = location
                continue
            if response.status != 200:
                raise ValueError(f"HTTP {response.status}")
            mime = response.headers.get_content_type()
            if mime not in ("text/html", "text/plain", "application/json", "application/xhtml+xml"):
                raise ValueError("Bu dosya biçimi desteklenmiyor")
            body = bytearray()
            while len(body) < LIMIT:
                if time.monotonic() > deadline:
                    raise TimeoutError()
                chunk = response.read1(min(65536, LIMIT - len(body)))
                if not chunk:
                    break
                body.extend(chunk)
            charset = response.headers.get_content_charset("utf-8")
            if charset not in ("utf-8", "iso-8859-1", "iso-8859-9", "windows-1254", "windows-1252"):
                charset = "utf-8"
            return url, mime, body.decode(charset, "replace")
        finally:
            client.close()
    raise ValueError("Çok fazla yönlendirme")


class Reader(HTMLParser):
    def __init__(self, url):
        super().__init__()
        self.url = url
        self.title = ""
        self.links = {}
        self.lines = []
        self.skip = self.field = self.href = ""

    def handle_starttag(self, tag, attrs):
        if self.skip:
            return
        if tag in ("script", "style", "svg", "noscript", "template"):
            self.skip = tag
        elif tag in ("title", "p", "h1", "h2", "h3", "li", "pre", "blockquote"):
            self.field = tag
            self.lines.append([])
        elif tag == "a":
            try:
                href = dict(attrs).get("href") or ""
                link = urljoin(self.url, href)
                if href and not href.startswith("#") and link.startswith(("http:", "https:")) and len(link.encode()) < 240:
                    self.href = link
            except ValueError:
                self.href = ""

    def handle_endtag(self, tag):
        if tag == self.skip:
            self.skip = ""
        elif not self.skip:
            if tag == "a":
                self.href = ""
            if tag == self.field:
                self.field = ""

    def handle_data(self, data):
        if self.skip:
            return
        if self.field == "title":
            self.title += data[:100]
        elif self.field:
            self.lines[-1].append(data)
        if self.href and data.strip() and len(self.links) < 300:
            self.links.setdefault(self.href, data)


def results(query, history):
    folded = query.casefold().replace("i̇", "i")
    matches = []
    for name, url in [*history, *DIRECTORY]:
        value = (name + " " + url).casefold().replace("i̇", "i")
        score = sum(word in value for word in folded.split()) + 2 * name.casefold().startswith(folded)
        if score:
            matches.append((score, name, url))
    items = {url: name for _, name, url in sorted(matches, reverse=True)}
    try:
        _, _, raw = fetch("https://tr.wikipedia.org/w/api.php?action=opensearch&search="
                          + quote(query) + "&limit=8&format=json")
        data = json.loads(raw)
        for name, url in zip(data[1][:8], data[3][:8]):
            if isinstance(name, str) and isinstance(url, str) and url.startswith("https://tr.wikipedia.org/"):
                items.setdefault(url, name + "   /   Vikipedi")
    except (OSError, ValueError, http.client.HTTPException, IndexError, TypeError, KeyError):
        yield "P", "Vikipedi'ye ulaşılamadı. Yerel dizin ve geçmiş gösteriliyor."
    if not items:
        yield "P", "Sonuç bulunamadı. Daha kısa bir sözcük veya tam adres dene."
    for url, name in items.items():
        yield "L", name, url


def browse(query, history):
    if not query.startswith(("http://", "https://")):
        if " " in query or "." not in query.split("/")[0]:
            yield "D", "Atak Search   /   " + query
            yield from results(query, history)
            return
        query = "https://" + query
    url, mime, body = fetch(query)
    reader = Reader(url)
    if mime in ("text/plain", "application/json"):
        reader.lines = [[line] for line in body.splitlines()[:100]]
    else:
        # Discard site navigation before indexing the main reading area.
        article = body.find('id="mw-content-text"') if urlsplit(url).hostname.endswith(".wikipedia.org") else -1
        main = re.search(r"<main\b", body, re.I)
        start = article if article >= 0 else main.start() if main else 0
        if start:
            title = re.search(r"<title[^>]*>[^<]*</title>", body[:start], re.I)
            if title:
                reader.feed(title.group())
        reader.feed(body[start:])
        reader.close()
    name = clean(reader.title)[:80] or urlsplit(url).hostname
    history.insert(0, (name, url))
    del history[24:]
    yield "D", name
    yield "P", url[:92]
    links = [(clean(label), link) for link, label in reader.links.items() if clean(label)]
    count = 0
    lines = [clean("".join(line)) for line in reader.lines]
    if urlsplit(url).hostname.endswith(".wikipedia.org"):
        first = next((i for i, line in enumerate(lines) if len(line)>100), 0)
        lines = lines[first:]
    for line in lines:
        for text in textwrap.wrap(line, 74):
            yield "P", text
            count += 1
            if count >= 64:
                break
        if count >= 64:
            yield "P", "Okuma sınırına ulaşıldı."
            break
    if not count and not links:
        yield "P", "Okunabilir metin yok. Bu site JavaScript gerektirebilir."
    for label, link in links[:24]:
        yield "L", label, link


def response(query, history):
    try:
        for row in browse(query.strip(), history):
            kind, label, *target = row
            # Strip protocol delimiters from all external fields.
            line = kind + clean(label)[:90]
            if target:
                addr = quote(target[0], safe=":/%?&=+@,;!$'()*-._~")
                if len(addr) >= 240:
                    continue
                line += "\t" + addr
            yield line + "\n"
    except (OSError, http.client.HTTPException, ValueError, UnicodeError, RecursionError) as exc:
        yield "DSayfa açılamadı\n"
        yield "P" + (clean(str(exc))[:72] if isinstance(exc, ValueError) else "Adres, bağlantı veya sertifika hatası.") + "\n"
    yield "E\n"
