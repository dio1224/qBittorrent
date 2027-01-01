"""Pictures of the test copy, page by page, to look at with one's own eyes.   tour.py <folder> <page>…"""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import walk
from walk import do, tap, find, things, MAIN


def select(name):
    for row in range(40):
        r = do({"do": "rect", "class": "TransferListWidget", "row": row, "column": 1})[0]
        if not r.get("ok"): return False
        if name in r.get("text", ""): return do({"do": "select", "class": "TransferListWidget", "row": row}, {"do": "wait", "ms": 700})[0]["ok"]


def shot(name, window=MAIN): print(walk.shoot(name, window), flush=True)


if __name__ == "__main__":
    walk.OUT = sys.argv[1]; os.makedirs(walk.OUT, exist_ok=True)
    do({"do": "close"}, {"do": "menus"}, {"do": "resize", "w": int(os.environ.get("W", 1500)), "h": int(os.environ.get("H", 940))}, {"do": "wait", "ms": 600})
    if not find("All Downloads", "place"): print("the sidebar was hidden"); do({"do": "action", "text": "Show Sidebar"}, {"do": "wait", "ms": 700})
    for page in sys.argv[2:]:
        what, _, rest = page.partition(":")
        if what == "tab":
            name, _, torrent = rest.partition("/")
            if torrent: print("selected:", select(torrent))
            tap(name, "part"); do({"do": "wait", "ms": 900}); shot("tab " + name + " " + torrent[:20])
        if what == "view": tap(rest, "bar"); do({"do": "wait", "ms": 700}); shot("view " + rest)
        if what == "go": tap(rest, "place"); do({"do": "wait", "ms": 900}); shot("page " + rest)
        if what == "action":
            do({"do": "look"}); do({"do": "action", "text": rest}); c = do({"do": "wait", "ms": 1200}, {"do": "look"})[1]; print(rest, c.get("came"), c.get("away"))
            for w in c.get("came", []): shot("window " + rest, {"class": w.split(" ")[0]})
            do({"do": "close"})
