"""Everything in the menus at the top and behind the buttons of the bar: what is off, and do the groups and the order work?"""
import os, sys, time, json
sys.path.insert(0, os.path.expanduser("~/.sharewright-build/tools"))
import walk as W
from walk import *
W.downloads("As Icons")()
def show(l, pad=""):
    for x in l:
        say(pad + x["text"] + ("" if x["on"] else "  (off)") + ("  *" if x.get("ticked") else "") + ("   !! IN TWO PLACES" if x.get("twice") else ""))
        if "in" in x:
            if len(x["in"]) == 0: say(pad + "    !! NOTHING IN IT")
            show(x["in"], pad + "    ")
b = do({"do": "bar"})[0]; show(b["list"]) if b.get("ok") else say(b)
say("=== the buttons with a menu")
for t in [t for t in things()["list"] if t["kind"] == "bar"]:
    o, c = press(t); m = [x.split("MENU OPEN", 1)[1].strip() for x in o["seen"] if "MENU OPEN" in x]
    if m: say(t["text"], "|", m[0][:600])
    if c.get("came"): do({"do": "close"})
say("=== choosing")
W.downloads("As Icons")()
for path in (["Group By", "Kind"], ["Group By", "None"], ["Sort By", "Name"], ["Sort By", "Date Added"]):
    t = find("Group and Sort", "bar"); do({"do": "look"}); o = press(t, pick=path, after=900)[0]; do({"do": "wait", "ms": 900})
    say(path, [x.split(" ", 1)[-1] for x in o.get("seen", [str(o)]) if "PICK" in x or "CHOSEN" in x or "ok" in x], shoot("Arrange " + " ".join(path)))
say(do({"do": "bar", "path": ["View", "Group By", "Kind"]})[0], shoot("Bar group kind")); do({"do": "bar", "path": ["View", "Group By", "None"]})
