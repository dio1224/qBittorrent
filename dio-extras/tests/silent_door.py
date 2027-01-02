"""Somebody who can only be reached by uTP, while their TCP door opens for everyone and nobody ever says a word there: as it is behind Proton VPN for people who
can't be reached. silent_door.py [SECONDS], with the test copy running: how soon it gets the first byte, and when it has everything. Without the engine's
second patch it never does. Everything stays on this Mac; the one who shares needs Homebrew's python3 with libtorrent-rasterbar."""
import http.server, os, random, shutil, socket, socketserver, struct, subprocess, sys, threading, time
B = os.path.expanduser("~/.sharewright-build"); W = "/private/tmp/silent-door"; SEED, DOOR, TRACK = 48200, 48301, 8794
if len(sys.argv) > 1 and sys.argv[1] == "seed":
    import libtorrent as lt
    s = lt.session({"listen_interfaces": f"127.0.0.1:{SEED}", "enable_dht": False, "enable_lsd": False, "enable_upnp": False, "enable_natpmp": False, "allow_multiple_connections_per_ip": True, "alert_mask": 0})
    s.add_torrent({"ti": lt.torrent_info(W + "/own.torrent"), "save_path": W + "/arch", "flags": lt.torrent_flags.seed_mode}); print("there", flush=True)
    while True: time.sleep(5)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import scene; ask = scene.call; tor = lambda: ask("torrents")["list"]
asked = []
class T(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        asked.append(time.time())
        b = b"d8:intervali30e12:min intervali20e5:peers6:" + bytes([127, 0, 0, 1]) + struct.pack(">H", DOOR) + b"e" if "left=0" not in self.path else b"d8:intervali60e5:peers0:e"
        self.send_response(200); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
class S(socketserver.ThreadingMixIn, http.server.HTTPServer): daemon_threads = True; allow_reuse_address = True
threading.Thread(target=S(("127.0.0.1", TRACK), T).serve_forever, daemon=True).start()
tcp = socket.socket(); tcp.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); tcp.bind(("127.0.0.1", DOOR)); tcp.listen(50); opened = []
def deaf():
    while True: c, _ = tcp.accept(); opened.append((time.time(), c))
threading.Thread(target=deaf, daemon=True).start()
udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); udp.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1 << 21); udp.bind(("127.0.0.1", DOOR)); ways = {}; first = []
def back(s, a):
    while True:
        d = s.recv(65536); udp.sendto(d, a); log.append((time.time(), '<', d[:1].hex(), len(d)))
def relay():
    while True:
        d, a = udp.recvfrom(65536); log.append((time.time(), '>', d[:1].hex(), len(d)))
        if a not in ways: ways[a] = s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1 << 21); s.connect(("127.0.0.1", SEED)); threading.Thread(target=back, args=(s, a), daemon=True).start(); first.append(time.time())
        ways[a].send(d)
states = set(); log = []
threading.Thread(target=relay, daemon=True).start()
V = B + "/test/vpn.txt"; open(V, "w").write("lo0 127.0.0.1 48123"); time.sleep(5)          # the VPN of the test copy
shutil.rmtree(W, ignore_errors=True); os.makedirs(W + "/arch"); name = f"own {random.randrange(10**6)}.bin"; open(f"{W}/arch/{name}", "wb").write(os.urandom(60_000_000))
t = scene.torrent(f"{W}/arch/{name}").replace(b"27:http://127.0.0.1:9/announce", b"30:http://127.0.0.1:8794/announce"); open(W + "/own.torrent", "wb").write(t)
p = subprocess.Popen(["/opt/homebrew/bin/python3", __file__, "seed"], stdout=subprocess.PIPE, text=True); p.stdout.readline()
try:
    scene.add(t); t0 = time.time(); h = None; got = done = None; most = float(sys.argv[1]) if len(sys.argv) > 1 else 60
    while time.time() - t0 < most:
        time.sleep(.2); x = next((x for x in tor() if x["name"] == name), None)
        if not x: continue
        states.add(x["state"])
        h = x["hash"]
        if x["progress"] > 0 and got is None: got = time.time() - t0
        if x["progress"] >= 1: done = time.time() - t0; break
    print(f"TCP door opened {len(opened)} times, first after {opened[0][0] - t0:.1f} s" if opened else "TCP never tried", "| uTP first tried after", f"{first[0] - t0:.1f} s" if first else "NEVER", "| first byte after", f"{got:.1f} s" if got else "NEVER", "| all of it after", f"{done:.1f} s" if done else "NEVER", "| seeds", x and x["num_seeds"])
    print("packets", len(log), [(round(t - t0, 2), w, k, n) for t, w, k, n in log[:14]])
    print("tracker asked", len(asked), "states", states)
finally:
    p.kill()
    if h: ask("torrents", {"do": "remove", "hash": h})
    time.sleep(1); shutil.rmtree(W, ignore_errors=True)
    f = f"{B}/dl/{name}"; os.path.exists(f) and os.remove(f); os.remove(V)
