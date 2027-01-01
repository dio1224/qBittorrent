"""No window for a check nobody can answer: with the Mac locked, or when it was there a moment ago. No site and no browser: both are stand-ins."""
import importlib.util, os, shutil, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); T = tempfile.mkdtemp(); shutil.copy(HERE + "/cfpass.py", T)
sp = importlib.util.spec_from_file_location("cfpass", T + "/cfpass.py"); c = importlib.util.module_from_spec(sp); sp.loader.exec_module(c)
c.fetch_once = lambda url, **k: (403, "<title>Just a moment...</title>"); opened, bad = [], 0
c.open_browser = lambda url: (opened.append(url), False)[1]


def go(why):
    c.nobody_here = lambda: why; sys.argv = ["cfpass.py", "fetch", "https://site.example/a"]; cwd = os.getcwd(); r = c.main(); os.chdir(cwd)
    return r


def check(what, ok, more=""):
    global bad; bad += not ok; print("ok  " if ok else "BAD ", what, more)


r = go("the screen is locked"); check("locked: no window, and it says so at once", r == 4 and not opened, (r, opened))
r = go(""); check("somebody is here: the window opens", r == 3 and len(opened) == 1, (r, opened))
r = go(""); check("nobody went through: not again for the next query", r == 4 and len(opened) == 1, (r, opened))
c.gave_up("site.example", now=False); r = go(""); check("and again later", len(opened) == 2, (r, opened))
c.refresh("https://site.example/a", force=True); check("asked for by hand: always", len(opened) == 3, len(opened))
c.open_browser = lambda url: (opened.append(url), True)[1]; c.gave_up("site.example", now=False); go(""); check("when it goes through, nothing is remembered", not c.gave_up("site.example"))
shutil.rmtree(T); print(bad, "BAD")
