"""The helper tidies up windows that an earlier, interrupted search left behind, and nothing else. No browser and no site is needed: stand-ins that
only sleep carry the same command lines.   python3 dio-extras/tests/test_leftovers.py"""
import importlib.util, os, shutil, subprocess, sys, tempfile, time
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
base = os.path.realpath(tempfile.mkdtemp()); bad = 0
shutil.copy(os.path.join(HERE, "cfhelper", "cfpass.py"), base)
spec = importlib.util.spec_from_file_location("cfpass", os.path.join(base, "cfpass.py")); cf = importlib.util.module_from_spec(spec); spec.loader.exec_module(cf)
WAIT = "import signal,sys,time\nif 'stubborn' in sys.argv: signal.signal(signal.SIGTERM, signal.SIG_IGN)\ntime.sleep(60)"


def check(name, good, *more):
    global bad
    print(("ok   " if good else "BAD  ") + name, *more, flush=True); bad += not good


def alive(p): return p.poll() is None


def left_behind(argv):
    """Something whose parent is gone, the way a stopped search leaves it."""
    code = f"import subprocess as s; print(s.Popen({argv!r}, executable='/bin/sleep', start_new_session=True, stdout=s.DEVNULL, stderr=s.DEVNULL).pid)"
    return int(subprocess.run([sys.executable, "-c", code], stdout=subprocess.PIPE).stdout)


def there(pid): return pid in cf.running() and "<defunct>" not in cf.running()[pid][1]


profile = "--user-data-dir=" + os.path.join(base, "chrome-profile")
driver = os.path.join(base, "lib", "python3.9", "site-packages", "seleniumbase", "drivers", "uc_driver")
window = subprocess.Popen([sys.executable, "-c", WAIT, profile]); stubborn = subprocess.Popen([sys.executable, "-c", WAIT, "stubborn", profile])
everyday = subprocess.Popen([sys.executable, "-c", WAIT]); other = subprocess.Popen([sys.executable, "-c", WAIT, "--user-data-dir=" + os.path.join(base, "somebody-else")])
at_work = subprocess.Popen([driver, "61"], executable="/bin/sleep"); lost = left_behind([driver, "62"]); time.sleep(1)
check("a driver left behind is there", there(lost))
t = time.time(); left = cf.close_leftovers()
check("the window left behind is closed", not alive(window)); check("one that doesn't listen, too", not alive(stubborn), f"{time.time() - t:.1f} s"); check("nothing of it is left", not left, left)
check("your everyday Chrome stays", alive(everyday)); check("another profile stays", alive(other)); check("a driver at work stays", alive(at_work))
t = time.time(); cf.close_leftovers(); check("nothing to do is quick", time.time() - t < 1, f"{time.time() - t:.2f} s")
check("the driver left behind is gone", not there(lost))
for p in (everyday, other, at_work): p.kill()
shutil.rmtree(base); print(f"\n{bad} BAD"); sys.exit(bad > 0)
