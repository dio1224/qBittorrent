"""The helper's window goes away with it, also when the helper is killed in the middle. No site and no browser: both are stand-ins."""
import os, shutil, signal, subprocess, sys, tempfile, time
HERE = os.path.dirname(os.path.abspath(__file__)); T = tempfile.mkdtemp(); shutil.copy(HERE + "/cfpass.py", T)
open(T + "/seleniumbase.py", "w").write("""
import subprocess, sys
class SB:
    def __init__(self, **k): self.k = k
    def __enter__(self): self.p = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(300)", "--user-data-dir=" + self.k["user_data_dir"]], start_new_session=True); return self
    def __exit__(self, *a): pass
    def uc_open_with_reconnect(self, *a): pass
    def get_page_source(self): return "<title>Just a moment</title>"
""")
window = lambda: [l for l in subprocess.run(["ps", "-axo", "pid=,stat=,command="], capture_output=True, text=True).stdout.splitlines() if "--user-data-dir=" + T in l and " Z" not in l[:14]]
bad = 0
for how in (signal.SIGKILL, signal.SIGTERM):
    p = subprocess.Popen([sys.executable, T + "/cfpass.py", "refresh", "https://site.example/"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(50):
        if window(): break
        time.sleep(.1)
    there = len(window()); time.sleep(1.5); still = len(window()); p.send_signal(how); p.wait(); t = time.time()
    while window() and time.time() - t < 15: time.sleep(.2)
    ok = there == 1 and still == 1 and not window(); bad += not ok
    print("ok  " if ok else "BAD ", how.name, "-> the window was open, and closed %.1f s later" % (time.time() - t) if ok else (there, still, window()))
shutil.rmtree(T); print(bad, "BAD")
