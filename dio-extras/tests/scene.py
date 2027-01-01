"""Fills the test copy with downloads in every state there is, made of files of our own: seeding, paused, half done, running slowly,
files gone, still without its details. Nothing of it leaves this Mac: the torrents are private and their only source is a server on it."""
import base64, hashlib, http.server, json, os, re, shutil, sys, threading, time, urllib.parse, urllib.request

HOME = os.path.expanduser("~/.sharewright-build")
DL, WEB, PORT = HOME + "/dl", HOME + "/web", 8793


def bencode(v):
    if isinstance(v, int): return b"i%de" % v
    if isinstance(v, str): v = v.encode()
    if isinstance(v, bytes): return b"%d:" % len(v) + v
    if isinstance(v, list): return b"l" + b"".join(map(bencode, v)) + b"e"
    return b"d" + b"".join(bencode(k) + bencode(v[k]) for k in sorted(v)) + b"e"


def call(path, o=None):
    link = json.load(open(HOME + "/link/link.json"))
    data = None if o is None else ("j=" + urllib.parse.quote(json.dumps(o))).encode()
    r = urllib.request.Request(f"http://127.0.0.1:{link['port']}/api/{path}", data=data,
                               headers={"Cookie": "sw=" + link["key"], "X-Mediawright": "1", "Content-Type": "application/x-www-form-urlencoded"})
    return json.loads(urllib.request.urlopen(r, timeout=20).read())


def torrent(path, name=None, web=False, size=262144):
    """The .torrent of a file or a folder."""
    name = name or os.path.basename(path)
    files = [path] if os.path.isfile(path) else sorted(os.path.join(r, f) for r, _, fs in os.walk(path) for f in fs if not f.startswith("."))
    data, pieces = b"", []
    for f in files:
        data += open(f, "rb").read()
        while len(data) >= size: pieces.append(hashlib.sha1(data[:size]).digest()); data = data[size:]
    if data: pieces.append(hashlib.sha1(data).digest())
    info = {"name": name, "piece length": size, "private": 1, "pieces": b"".join(pieces)}
    if os.path.isfile(path): info["length"] = os.path.getsize(path)
    else: info["files"] = [{"length": os.path.getsize(f), "path": os.path.relpath(f, path).split("/")} for f in files]
    t = {"info": info, "announce": "http://127.0.0.1:9/announce", "comment": "A test", "created by": "Sharewright's tests", "creation date": int(time.time())}
    if web: t["url-list"] = [f"http://127.0.0.1:{PORT}/"]
    return bencode(t)


def add(t): return call("torrents", {"do": "push", "file": base64.b64encode(t).decode()})


class Slow(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def do_GET(self):
        p = os.path.normpath(WEB + urllib.parse.unquote(self.path))
        if not p.startswith(WEB) or not os.path.isfile(p): self.send_error(404); return
        size = os.path.getsize(p); m = re.match(r"bytes=(\d+)-(\d*)", self.headers.get("Range", "")); a, b = (int(m[1]), int(m[2] or size - 1)) if m else (0, size - 1)
        self.send_response(206 if m else 200); self.send_header("Content-Length", str(b - a + 1)); self.send_header("Content-Range", f"bytes {a}-{b}/{size}"); self.end_headers()
        with open(p, "rb") as f:
            f.seek(a); left = b - a + 1
            while left > 0:
                part = f.read(min(16384, left)); left -= len(part)
                try: self.wfile.write(part)
                except OSError: return
                time.sleep(0.08)


if __name__ == "__main__":
    what = sys.argv[1]
    if what == "serve":
        http.server.ThreadingHTTPServer(("127.0.0.1", PORT), Slow).serve_forever()
    if what == "make":
        for n in sorted(os.listdir(DL)):
            if n.startswith("."): continue
            p = f"{DL}/{n}"
            t = torrent(p)
            if "S03E01" in n:       # half of it is there
                size = os.path.getsize(p)
                with open(p, "r+b") as f: f.seek(size // 2); f.write(bytes(size - size // 2))
            print(n, add(t))
        os.makedirs(WEB + "/Slow River S01 1080p", exist_ok=True)
        whole = open(f"{DL}/Harbor Lights (2019) 1080p WEB-DL x265.mkv", "rb").read()
        for e in (1, 2, 3): open(f"{WEB}/Slow River S01 1080p/Slow River S01E0{e} 1080p.mkv", "wb").write(whole + bytes([e]))
        print("Slow River", add(torrent(WEB + "/Slow River S01 1080p", web=True)))
        print("magnet", call("torrents", {"do": "add", "text": "magnet:?xt=urn:btih:" + hashlib.sha1(b"a test without details").hexdigest() + "&dn=Green+Valley+2021+1080p"}))
    if what == "list":
        for t in call("torrents")["list"]: print(t["state"], round(t["progress"], 3), t["name"])
    if what == "gone":              # as if they had been moved away behind its back
        os.makedirs(HOME + "/gone", exist_ok=True)
        for n in os.listdir(DL):
            if "Northern Line S02" in n: shutil.move(f"{DL}/{n}", f"{HOME}/gone/{n}")
