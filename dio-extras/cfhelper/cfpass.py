#!/usr/bin/env python3
"""Cloudflare pass helper for Dio's qBittorrent search plugins (1337x, EXT).

Lives in ~/.qbt-cf and runs with that folder's own Python (~/.qbt-cf/bin/python).
  cfpass.py fetch <url>    print the page; opens Chrome only if the saved pass stopped working and somebody is at this Mac
  cfpass.py refresh <url>  always open Chrome on that site and save a fresh pass
  cfpass.py post <url> <form-body|-> <referer> [form]   send a form (EXT magnets, RuTracker login);
                                                      "-" reads the body from stdin, "form" = normal form post
The pass (Cloudflare cookie + matching browser ID) is saved in ~/.qbt-cf/session.json.
"""
import fcntl
import json
import os
import plistlib
import re
import signal
import subprocess
import sys
import time
from urllib.parse import urlparse

BASE = os.path.dirname(os.path.abspath(__file__))
SESSION = os.path.join(BASE, "session.json")
PROFILE = os.path.join(BASE, "chrome-profile")
LOCK = os.path.join(BASE, "refresh.lock")
LOG = os.path.join(BASE, "cfpass.log")
GAVE_UP = os.path.join(BASE, "gave-up.json")
BROWSER_WAIT = 120  # seconds to wait for the check to clear (or for a click)
AGAIN = 180         # a window nobody answered isn't opened again for this long: a search asks the same site three times


def log(msg):
    try:
        with open(LOG, "a") as f:
            f.write(time.strftime("%Y-%m-%d %H:%M:%S ") + msg + "\n")
    except Exception:
        pass


def challenged(text):
    head = text[:30000]
    return bool(re.search(r"<title>\s*Just a moment|_cf_chl_opt|Performing security verification", head))


def host_of(url):
    return (urlparse(url).hostname or "").lower()


def load():
    try:
        with open(SESSION) as f:
            return json.load(f)
    except Exception:
        return {}


def save(data):
    tmp = SESSION + ".tmp"
    with open(tmp, "w") as f:
        json.dump(data, f, indent=1)
    os.replace(tmp, SESSION)


def nobody_here():
    """Why nobody can answer a site's check at this Mac now, or "". A window would only wait there, and the search with it: every search from the phone
    did, for two minutes each time, while the Mac was locked (Jan 1)."""
    if os.environ.get("QBT_CF_SOMEBODY"):
        return ""
    look = lambda *a: subprocess.run(["/usr/sbin/ioreg", *a], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=10).stdout
    try:
        root = plistlib.loads(look("-n", "Root", "-d1", "-a"))
        root = root[0] if isinstance(root, list) else root
        if any(u.get("CGSSessionScreenIsLocked") for u in root.get("IOConsoleUsers") or [] if u.get("kCGSSessionOnConsoleKey")):
            return "the screen is locked"
        idle = re.search(rb'"HIDIdleTime" = (\d+)', look("-c", "IOHIDSystem", "-r", "-d", "4"))
        if idle and int(idle[1]) > 900e9:
            return "nobody has touched this Mac for a while"
    except Exception as e:
        log("could not tell whether somebody is here: %r" % (e,))
    return ""


def gave_up(host, now=None):
    """Was its window there a moment ago, and nobody went through? now: True says so, False takes it back."""
    try:
        with open(GAVE_UP) as f:
            had = json.load(f)
    except Exception:
        had = {}
    if now is None:
        return time.time() - had.get(host, 0) < AGAIN
    if now or host in had:
        had.pop(host, None)
        if now:
            had[host] = int(time.time())
        with open(GAVE_UP + ".tmp", "w") as f:
            json.dump(had, f)
        os.replace(GAVE_UP + ".tmp", GAVE_UP)


def fetch_once(url, data=None, referer=None, ajax=True):
    """GET (or POST when data is given) with the saved pass; keeps any new site cookies."""
    from curl_cffi import requests as cr
    host = host_of(url)
    entry = load().get(host, {})
    headers = {"User-Agent": entry["ua"]} if entry.get("ua") else {}
    with cr.Session(impersonate="chrome") as s:
        s.cookies.update(entry.get("cookies", {}))
        if data is None:
            r = s.get(url, headers=headers, timeout=30, allow_redirects=True)
        else:
            headers.update({"Content-Type": "application/x-www-form-urlencoded",
                            "Origin": "https://" + host, "Referer": referer or url})
            if ajax:
                headers.update({"X-Requested-With": "XMLHttpRequest",
                                "Accept": "application/json, text/javascript, */*; q=0.01"})
            r = s.post(url, data=data, headers=headers, timeout=30)
        jar = {}
        for c in s.cookies.jar:
            jar[c.name] = c.value
    if jar:
        merged = dict(entry.get("cookies", {}))
        merged.update(jar)
        if merged != entry.get("cookies"):
            all_data = load()
            all_data.setdefault(host, {})["cookies"] = merged
            save(all_data)
    return r.status_code, r.text


def running():
    """{process number: (its parent, what it is)} for everything on this Mac."""
    out = subprocess.run(["ps", "-axo", "pid=,ppid=,command="], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL).stdout
    rows = [line.split(None, 2) for line in out.decode("utf-8", "replace").splitlines()]
    return {int(r[0]): (int(r[1]), r[2]) for r in rows if len(r) == 3}


def close_leftovers():
    """A search that was stopped while its window was open leaves that window behind. It keeps the profile locked, and every
    window after it fails before it can load anything (from Dec 30, 8:33 PM until the next morning).
    Only called with the lock held: whatever still uses our own profile or driver then belongs to nobody."""
    ours = "--user-data-dir=" + PROFILE
    drivers = os.path.join(BASE, "lib") + os.sep
    left = [pid for pid, (parent, what) in running().items()
            if (ours in what and "--type=" not in what) or (what.startswith(drivers) and "uc_driver" in what and parent == 1)]
    for how in (signal.SIGTERM, signal.SIGKILL):
        for pid in left:
            try:
                os.kill(pid, how)
            except OSError:
                pass
        end = time.time() + 6
        while left and time.time() < end:
            now = running()
            left = [pid for pid in left if pid in now and "<defunct>" not in now[pid][1] and not now[pid][1].startswith("(")]
            time.sleep(0.2)
        if not left:
            break
    return left


def close_when_gone():
    """A search can be stopped at any moment, and this program with it. Nobody is left then to close the window, and a second Chrome
    that stays open gets links that were meant for yours, and loses them (Dec 31). So a small process waits for this one to end."""
    subprocess.Popen([sys.executable, os.path.abspath(__file__), "after", str(os.getpid())], stdin=subprocess.DEVNULL,
                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)


def after(pid):
    end = time.time() + 1800
    while time.time() < end:
        try:
            os.kill(pid, 0)
        except OSError:
            break
        time.sleep(1)
    with open(LOCK, "w") as lf:
        try:
            fcntl.flock(lf, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError:
            return 0                      # the next one is at it, and clears up by itself
        close_leftovers()
    return 0


def open_browser(url):
    """Open Chrome on the site, wait for the real page (a click if needed), save the pass."""
    from seleniumbase import SB
    close_leftovers()
    close_when_gone()
    ok = False
    with SB(uc=True, headless=False, user_data_dir=PROFILE) as sb:
        sb.uc_open_with_reconnect(url, 3)
        end = time.time() + BROWSER_WAIT
        while time.time() < end:
            if not challenged(sb.get_page_source()):
                ok = True
                break
            time.sleep(1.5)
        if ok:
            time.sleep(1)
            data = load()
            data[host_of(url)] = {
                "ua": sb.get_user_agent(),
                "cookies": {c["name"]: c["value"] for c in sb.get_cookies()},
                "saved": int(time.time()),
            }
            save(data)
    log("browser pass for %s: %s" % (host_of(url), "ok" if ok else "FAILED"))
    close_leftovers()
    return ok


def refresh(url, force=False):
    # One Chrome at a time: both plugins share the same Chrome profile.
    with open(LOCK, "w") as lf:
        fcntl.flock(lf, fcntl.LOCK_EX)
        if not force:
            try:
                status, text = fetch_once(url)  # another search may have just renewed it
                if not challenged(text):
                    return True
            except Exception:
                pass
            if gave_up(host_of(url)):         # the one before this was given two minutes for the same site
                return False
        ok = open_browser(url)
        gave_up(host_of(url), now=not ok)
        return ok


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "after":
        return after(int(sys.argv[2]))
    if len(sys.argv) < 3 or sys.argv[1] not in ("fetch", "refresh", "post"):
        sys.stderr.write(__doc__)
        return 1
    cmd, url = sys.argv[1], sys.argv[2]
    # qBittorrent starts us from "/" (read-only); Chrome automation writes a working
    # folder in the current directory, so always work from our own folder.
    os.chdir(BASE)
    try:
        if cmd == "refresh":
            ok = refresh(url, force=True)
            print("Pass saved for " + host_of(url) if ok else "Could not get a pass for " + host_of(url))
            return 0 if ok else 3
        if cmd == "post":
            body = sys.stdin.read() if sys.argv[3] == "-" else sys.argv[3]
            status, text = fetch_once(url, data=body, referer=sys.argv[4] if len(sys.argv) > 4 else None,
                                      ajax=not (len(sys.argv) > 5 and sys.argv[5] == "form"))
            sys.stdout.buffer.write(text.encode("utf-8"))
            return 0 if status < 400 and not challenged(text) else 3
        status, text = fetch_once(url)
        if challenged(text):
            host = host_of(url)
            why = nobody_here() or ("its window was there a moment ago" if gave_up(host) else "")
            log("pass not accepted by %s (HTTP %s), %s" % (host, status, why or "opening Chrome"))
            if why:
                return 4
            if not refresh(url):
                return 3
            status, text = fetch_once(url)
            if challenged(text):
                log("still blocked after browser pass: " + url)
                return 3
        sys.stdout.buffer.write(text.encode("utf-8"))
        return 0
    except Exception as e:
        log("error on %s: %r" % (url, e))
        sys.stderr.write("cfpass error: %r\n" % (e,))
        return 2


if __name__ == "__main__":
    sys.exit(main())
