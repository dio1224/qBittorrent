"""Goes through the test copy like somebody who tries everything: finds all there is to press, presses each with a real click and says what
came of it. What does nothing stands out, and every window that opens gets its picture taken.   walk.py [page…], see PAGES"""
import fcntl, json, os, re, sys, time
sys.path.insert(0, os.path.expanduser("~/.sharewright-build"))
from hook import steps
from scene import call

OUT = "/private/tmp/walk"
os.makedirs(OUT, exist_ok=True)
MAIN = {"class": "MainWindow"}
NEVER = re.compile(r"^(Quit|Restart the Mac|Shut Down|Put the Mac|Exit|Customize Toolbar)", re.I)
CLOSES = r"“(Check for Updates|OK|Cancel|Send|Resume|Pause|Restart|Done|Close|Save|Add|Apply|Create|Remove|Delete|Not Now|Yes|No|Download|Choose|Open)\b"
dead = []


def do(*s):
    for _ in range(3):
        try: return steps(list(s))
        except Exception as e: last = e; time.sleep(1)
    raise last


def say(*t): print(" ".join(str(x) for x in t), flush=True)


def shoot(name, window=MAIN):
    f = f"{OUT}/{re.sub(r'[^A-Za-z0-9 ]', '', name)[:60].strip()}.png"
    # a sheet can't be seen for itself
    r = do(dict({"do": "screen", "file": f, "ms": 400} if window == MAIN else {"do": "grab", "file": f}, **window))[0]
    return os.path.basename(f) if r.get("ok") else "no picture: " + str(r)


def things(window=MAIN, rows=3): return do(dict({"do": "things", "rows": rows}, **window))[0]


def label(t): return f"{t['kind']} “{t['text']}”" + (f" ({t['class']}{'/' + t['name'] if t['name'] and not t['name'].startswith('qt_') else ''})" if t["kind"] not in ("bar", "row", "column", "place", "part") else "")


def effect(o, c, ignore=()):
    out = []
    for s in o.get("seen", []):
        if "MENU OPEN" in s: out.append("menu: " + s.split("MENU OPEN", 1)[1].strip()[:700])
    if o.get("moves"): out.append("moves the window")
    if c.get("came"): out.append("opens: " + "; ".join(c["came"]))
    if c.get("went"): out.append("closes a window")
    if c.get("asked"): out.append("asks: " + "; ".join(c["asked"])[:500])
    if c.get("away"): out.append("goes to: " + "; ".join(c["away"])[:240])
    big = [x for x in c.get("changed", []) if x["pixels"] >= 12]
    if big and not c.get("came"): out.append("changes " + ", ".join(f"{x['pixels']} at {x['where']}" for x in big))
    if o.get("buttons"): out.append("A BUTTON IS STUCK")
    return out


def press(t, window=MAIN, right=False, **more):
    do({"do": "look"})
    o = do(dict({"do": "click", "at": t["at"], "right": right, "after": 260}, **window, **more))[0]
    return o, do({"do": "wait", "ms": 300}, {"do": "look"})[1]


def find(text, kind=None, window=MAIN, n=0, rows=3):
    hits = [t for t in things(window, rows).get("list", []) if t["seen"] and (kind is None or t["kind"] == kind) and (t["text"] == text or t["name"] == text)]
    return hits[n] if len(hits) > n else None


def tap(text, kind=None, window=MAIN, **more):
    t = find(text, kind, window)
    if not t: say(f"   !! there's no {kind or 'thing'} “{text}” to press"); return None
    return press(t, window, **more)


def panel(tab):
    if not [t for t in things()["list"] if t["class"] == "SegmentedBar" and t["seen"]]: say("   !! no tabs")
    tap(tab, "part")
    do({"do": "wait", "ms": 500})


def walk(page, setup=None, window=MAIN, only=None, skip=None, right=True, inside=True, rows=3, pad="", area=None):
    if setup: setup()
    l = things(window, rows)
    if not l.get("ok"): say(pad + "NO SUCH WINDOW", window); return
    say(f"{pad}=== {page}: {l['window']}  [{shoot(page, window)}]")
    count, menus = {}, {}
    for t in l["list"]:
        name = label(t); n = count[name] = count.get(name, -1) + 1
        if (only and not re.search(only, name)) or (skip and re.search(skip, name)) or NEVER.search(t["text"]): continue
        if area and not (area[0] <= t["at"][0] <= area[2] and area[1] <= t["at"][1] <= area[3]): continue
        # where is it now? What was pressed before may have moved it
        now = [x for x in things(window, rows).get("list", []) if label(x) == name]
        if len(now) <= n and setup: setup(); now = [x for x in things(window, rows).get("list", []) if label(x) == name]
        if len(now) <= n: say(f"{pad}  -- {name}: isn't there any more"); continue
        t = now[n]
        if not t["seen"]: say(f"{pad}  .. {name}: out of sight"); continue
        if not t["on"]: say(f"{pad}  .. {name}: switched off"); continue
        o, c = press(t, window); e = effect(o, c)
        if not e: dead.append(f"{page}: {name}")
        say(f"{pad}  {'ok' if e else '??'} {name}: {' | '.join(e) or 'NOTHING HAPPENS, got it: ' + str([s.split(' ')[1] for s in o['seen'] if s.endswith(' press')][1:3])}")
        if t["text"] in ("Downloads", "Library", "Following", "Searches", "Categories", "Trackers", "Feeds") and t["kind"] == "place": press(t, window)    # unfolds it again
        if c.get("came") and inside:
            for w in c["came"]:
                cls = w.split(" ")[0]
                if cls != window["class"]: walk(f"{page} {t['text']}", None, {"class": cls}, skip=CLOSES, right=False, inside=False, pad=pad + "      ")
        if c.get("came"): say(f"{pad}      closed: {do({'do': 'close'})[0]['closed']}")
        if right and t["kind"] in ("row", "place", "column"):
            o, c = press(t, window, right=True)
            m = [s.split("MENU OPEN", 1)[1].strip() for s in o["seen"] if "MENU OPEN" in s]; m = m[0] if m else "no menu"
            say(f"{pad}     right-click: {menus.get(m) or m[:700]}"); menus.setdefault(m, "the same menu")
            if c.get("came"): do({"do": "close"})


def pick(page, cls, at, path, **more):
    """One entry of a right-click's menu, and what it does."""
    do({"do": "look"})
    a = do(dict({"do": "context", "class": cls, "x": at[0], "y": at[1], "pick": path}, **more))[0]
    c = do({"do": "wait", "ms": 600}, {"do": "look"})[1]; e = effect({}, c)
    if not a.get("ok"): say(f"  .. {' > '.join(path)}: can't be chosen"); return
    if not e: dead.append(f"{page}: {' > '.join(path)}")
    say(f"  {'ok' if e else '??'} {' > '.join(path)}: {' | '.join(e) or 'NOTHING TO BE SEEN'}")
    if c.get("came"):
        for w in c["came"]:
            w = w.split(" ")[0]; say("      picture:", shoot(f"{page} {' '.join(path)}", {"class": w}))
            l = things({"class": w}).get("list", []); say("      in it:", "; ".join(label(t) + ("" if t["on"] else " off") for t in l)[:900])
        say(f"      closed: {do({'do': 'close'})[0]['closed']}")


def downloads(view):        # "As Icons", "As List", "As Gallery"
    def go():
        do({"do": "close"})
        tap("All Downloads", "place")
        tap(view, "bar")
        if not find("Overview", "part"): say("   !! the panel has no tabs")
        if not find("PropertiesWidget") and not [t for t in things()["list"] if "AboutPanel" in t["class"] or t["class"] == "PanelButton"]: tap("Overview", "part")
        do({"do": "wait", "ms": 400})
    return go


def tab(name):
    def go():
        tap(name, "part"); do({"do": "wait", "ms": 500})
    return go


def row_of(name, column=1):
    """Where a download stands in the list, which has to be open."""
    for row in range(60):
        r = do({"do": "rect", "class": "TransferListWidget", "row": row, "column": column})[0]
        if not r.get("ok"): return None
        if name in r["text"]: do({"do": "select", "class": "TransferListWidget", "row": row}); return r["rect"]


TORRENT = [["Pause"], ["Resume"], ["Stop Seeding"], ["Seed"], ["Play\u2026"], ["Show in Finder"], ["Get Stills from the Video"], ["Look Up Screenshots and Details"], ["More From", "Find Out Who Uploaded It"], ["Choose Files\u2026"], ["Rename\u2026"],
           ["Move\u2026"], ["Show Under", "Music"], ["Show Under", "Automatically"], ["Advanced", "Category", "New\u2026"], ["Advanced", "Category", "No Category"], ["Advanced", "Check the Files Again"], ["Advanced", "Ask the Trackers Again"], ["Advanced", "Limits and Folder\u2026"],
           ["Advanced", "Edit Trackers\u2026"], ["Advanced", "Super Seeding"], ["Advanced", "Download from Beginning to End"], ["Advanced", "First and Last Pieces First"], ["Advanced", "The Category Chooses the Folder"],
           ["Advanced", "Rename and Move Files\u2026"], ["Advanced", "Export Torrent File\u2026"], ["Remove\u2026"]]      # not "Copy": whoever works here keeps what he has copied


def menu(name):
    def go():
        downloads("As List")(); say(f"=== Right-click on {name}")
        for path in TORRENT:
            r = row_of(name)
            if not r: say("   !! it isn't in the list"); return
            pick("Menu", "TransferListWidget", [r[0] + 60, r[1] + r[3] // 2], path)
    return go


def windows():
    say("=== What the menu bar opens")
    for text in ("Add from Link\u2026", "Add Torrent File\u2026", "Create Torrent\u2026", "Use on Your Phone\u2026", "Cookies\u2026", "Speed Limits\u2026", "Statistics", "Set Password\u2026", "Search Sites\u2026", "Settings\u2026",
                 "About Sharewright", "Show View Options", "Search Options (Synonyms, Duplicates)\u2026", "RuTracker Login\u2026", "Sharewright Help", "Donate to qBittorrent\u2026"):
        do({"do": "look"}); a = do({"do": "action", "text": text})[0]
        if not a.get("ok"): say(f"  !! {text}: no such entry"); continue
        c = do({"do": "wait", "ms": 1100}, {"do": "look"})[1]; e = effect({}, c)
        say(f"  {'ok' if e else '??'} {text}: {' | '.join(e) or 'NOTHING TO BE SEEN'}")
        if not e: dead.append("Menu bar: " + text)
        for w in c.get("came", []):
            w = w.split(" ")[0]; say("      picture:", shoot(f"Window {text}", {"class": w}))
            l = things({"class": w}).get("list", []); say("      in it:", "; ".join(label(t) + ("" if t["on"] else " off") for t in l)[:1500])
        if c.get("came"): say(f"      closed: {do({'do': 'close'})[0]['closed']}")


def typed(text, then="Return"):
    f = [t for t in things()["list"] if t["kind"] == "field" and t["seen"]]
    if not f: say("   !! no field to type in"); return
    at = {"name": f[0]["name"]} if f[0]["name"] else {"class": f[0]["class"]}
    press(f[0]); do(dict({"do": "text", "text": text}, **at)); do(dict({"do": "key", "key": then}, **at), {"do": "wait", "ms": 600})


def new_search():
    do({"do": "close"}); tap("New Search", "place"); do({"do": "wait", "ms": 700})


def results():
    """Results of a free film, from sites that are free to ask."""
    if any("big buck" in t["text"].lower() for t in things()["list"] if t["kind"] == "place"): tap([t["text"] for t in things()["list"] if t["kind"] == "place" and "big buck" in t["text"].lower()][0], "place"); do({"do": "wait", "ms": 600}); return
    new_search(); typed("big buck bunny")
    for _ in range(40):
        do({"do": "wait", "ms": 500})
        if not any("Searching" in str(t["text"]) or "Stop" == t["text"] for t in things()["list"]): break


def opened(before=()):
    """The window that has come up by now."""
    for _ in range(20):
        c = do({"do": "wait", "ms": 300}, {"do": "look"})[1]
        if c.get("came"): return c["came"][0].split(" ")[0]


def settings():
    """Every page of the settings, and everything on it. Nothing is kept: it ends with Cancel."""
    do({"do": "close"}, {"do": "look"}, {"do": "action", "text": "Settings\u2026"}); cls = opened(); win = {"class": cls}
    if not cls: say("  !! the settings don't open"); return
    for page in [t["text"] for t in things(win, 40)["list"] if t["kind"] == "place"]:
        tap(page, "place", win); do({"do": "wait", "ms": 400}); say(f"=== Settings, {page}  [{shoot('Settings ' + page, win)}]"); seen = set()
        top = 0
        for t in things(win, 3)["list"]:
            k = (t["kind"], t["class"], t["name"], t["text"])
            if t["kind"] in ("place", "column", "row") or k in seen or t["text"] in ("OK", "Cancel", "Apply", "Search") or t["at"][0] < 240 or NEVER.search(t["text"]): continue
            seen.add(k); name = label(t)
            if t["name"] and not t["name"].startswith("qt_"): do({"do": "reveal", "name": t["name"]}, {"do": "wait", "ms": 60})
            now = [x for x in things(win, 3)["list"] if (x["kind"], x["class"], x["name"]) == k[:3] and (t["name"] or x["text"] == t["text"])]
            if not now: say(f"  -- {name}: isn't there any more"); continue
            if not now[0]["seen"]: say(f"  .. {name}: out of sight"); continue
            if not now[0]["on"]: say(f"  .. {name}: switched off"); continue
            o, c = press(now[0], win); e = effect(o, c); say(f"  {'ok' if e else '??'} {name}: {' | '.join(e)[:300] or 'NOTHING HAPPENS'}")
            if not e: dead.append(f"Settings, {page}: {name}")
            for w in c.get("came", []):
                if "Popup" not in w and "Container" not in w and w.split(" ")[0] != cls: say("      picture:", shoot(f"Settings {page} {t['text']}", {"class": w.split(" ")[0]}))
            if c.get("came"): do({"do": "close", "keep": cls})
            if not things(win).get("ok"): say("   !! the settings went away with it"); do({"do": "look"}, {"do": "action", "text": "Settings\u2026"}); opened(); tap(page, "place", win); do({"do": "wait", "ms": 300})
        # and once to its end
        last = [t["name"] for t in things(win, 3)["list"] if t["name"] and t["at"][0] > 240 and not t["name"].startswith("qt_")]
        if last: do({"do": "reveal", "name": last[-1]}); say("      its end:", shoot("Settings " + page + " end", win))
    tap("Cancel", "button", win); do({"do": "wait", "ms": 400}, {"do": "close"})


def chosen():
    """Each entry of the menus in the toolbar."""
    downloads("As Icons")()
    for title in ("Group and Sort", "Speed", "View", "Group By", "Sort By"):
        r = do({"do": "submenu", "title": title})[0]
        for item in r.get("items", []):
            text = item.removesuffix(" *")
            if not text or NEVER.search(text): continue
            do({"do": "look"}); a = do({"do": "submenu", "title": title, "item": text})[0]; c = do({"do": "wait", "ms": 700}, {"do": "look"})[1]; e = effect({}, c)
            say(f"  {'ok' if e or item.endswith(' *') else '??'} {title} > {item}: {' | '.join(e)[:260] or ('was chosen already' if item.endswith(' *') else 'NOTHING TO BE SEEN')}")
            if c.get("came"): do({"do": "close"})
            # a switch is put back as it was: without the toolbar or with the status bar nothing else here is where it's looked for
            was, now = r["items"], do({"do": "submenu", "title": title})[0].get("items", [])
            if len([1 for x in was if x not in now]) == 1 and item not in now: do({"do": "submenu", "title": title, "item": text}, {"do": "wait", "ms": 500})


def switched(page, name, on):
    """A switch in the settings, kept with OK."""
    do({"do": "close"}, {"do": "look"}, {"do": "action", "text": "Settings\u2026"}); cls = opened(); win = {"class": cls}
    tap(page, "place", win); do({"do": "wait", "ms": 300}, {"do": "reveal", "name": name}); t = [x for x in things(win, 3)["list"] if x["name"] == name][0]
    if t.get("ticked") != on: press(t, win)
    tap("OK", "button", win); do({"do": "wait", "ms": 500})


def adding():
    """A .torrent that's opened from Finder, and the window it comes in."""
    from scene import torrent, DL
    switched("Downloads", "checkAdditionDialogSwitch", True)
    f = [os.path.join(DL, n) for n in sorted(os.listdir(DL)) if "City Walks" in n][0]; open("/private/tmp/walk/new.torrent", "wb").write(torrent(f, f"A new one {int(time.time()) % 1000} 2026 2160p", size=131072))
    do({"do": "close"}, {"do": "look"}, {"do": "open", "url": "file:///private/tmp/walk/new.torrent"}); cls = opened()
    if not cls: say("  !! no window comes up"); return
    walk("Add a torrent", None, {"class": cls}, skip=CLOSES, right=True, inside=True); do({"do": "close"}); switched("Downloads", "checkAdditionDialogSwitch", False)


PAGES = {
    "settings": settings, "chosen": chosen, "adding": adding,
    "search-form": lambda: walk("New search", new_search, skip=r"^place|^bar", area=(236, 40, 1500, 940)),
    "results": lambda: walk("Results", results, skip=r"^place|^bar", area=(236, 40, 1500, 940)),
    "menu-done": menu("City Walks"), "menu-half": menu("Northern Line S03E01"), "windows": windows,
    "icons": lambda: walk("Icons", downloads("As Icons"), skip=r"^place|^part|^column", area=(236, 0, 1500, 560)),
    "sidebar": lambda: walk("Sidebar", downloads("As Icons"), only=r"^place"),
    "list": lambda: walk("List", downloads("As List"), only=r"^row|^column", area=(236, 50, 1500, 520)),
    "gallery": lambda: walk("Gallery", downloads("As Gallery"), skip=r"^place|^part|^bar", area=(236, 50, 1500, 940)),
    **{f"tab-{n}": (lambda n=n: walk(f"Tab {n}", tab(n), skip=r"^place|^bar", area=(236, 500, 1500, 940))) for n in ("Overview", "Files", "Trackers", "Peers", "Web Sources", "Speed")},
}

if __name__ == "__main__":
    # one at a time: two would press each other's buttons
    lock = open("/private/tmp/walk.lock", "w"); fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    do({"do": "close"}, {"do": "menus"}, {"do": "resize", "w": 1500, "h": 940}, {"do": "wait", "ms": 600})
    if not find("All Downloads", "place"): do({"do": "action", "text": "Show Sidebar"}, {"do": "wait", "ms": 700})
    for page in sys.argv[1:] or PAGES: PAGES[page]()
    print("\nNOTHING HAPPENED:", *dead, sep="\n  ")
