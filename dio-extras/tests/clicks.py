"""Real clicks, sent through AppKit into the running test copy: a right-click's menu stays open, nothing sticks afterwards, and the
window can be moved by its top."""
import base64, hashlib, json, os, sys, time, urllib.parse, urllib.request
sys.path.insert(0, os.path.expanduser("~/.sharewright-build"))
from hook import steps

bad = 0


def check(name, ok, more=""):
    global bad
    bad += not ok
    print(("ok   " if ok else "BAD  ") + name, more)


def click(**k):
    return steps([dict({"do": "click", "after": 150}, **k)])[0]


def got(o, what="press"):
    return [s.split(" ")[1].split("/")[0] for s in o["seen"] if s.endswith(" " + what)][1:2]


def bencode(v):
    if isinstance(v, int): return b"i%de" % v
    if isinstance(v, str): v = v.encode()
    if isinstance(v, bytes): return b"%d:" % len(v) + v
    if isinstance(v, list): return b"l" + b"".join(map(bencode, v)) + b"e"
    return b"d" + b"".join(bencode(k) + bencode(v[k]) for k in sorted(v)) + b"e"


def call(path, o):
    link = json.load(open(os.path.expanduser("~/.sharewright-build/link/link.json")))
    r = urllib.request.Request(f"http://127.0.0.1:{link['port']}/api/{path}", data=("j=" + urllib.parse.quote(json.dumps(o))).encode(),
                               headers={"Cookie": "sw=" + link["key"], "X-Mediawright": "1", "Content-Type": "application/x-www-form-urlencoded"})
    return urllib.request.urlopen(r, timeout=12).read()


def torrents():
    # files of our own, private and without a tracker: nothing goes anywhere
    for name in ("A test film (2001) 1080p.mkv", "Another one S01E02 720p.mkv"):
        data = name.encode() * 4000
        size = 16384
        torrent = {"info": {"name": name, "length": len(data), "piece length": size, "private": 1, "pieces": b"".join(hashlib.sha1(data[i:i + size]).digest() for i in range(0, len(data), size))}}
        print("added:", name, call("torrents", {"do": "push", "file": base64.b64encode(bencode(torrent)).decode()})[:120])


if __name__ == "__main__":
    steps([{"do": "resize", "w": 1400, "h": 860}, {"do": "wait", "ms": 500}, {"do": "menus"}])
    LIST = {"class": "TransferListWidget"}
    if not steps([{"do": "select", **LIST, "row": 0}])[0].get("text"):
        torrents()
        time.sleep(3)
    print(steps([{"do": "select", **LIST, "row": 0}])[0])
    TAB = {"class": "SegmentedBar"}
    # the first one in the list, or the first picture
    ITEM = {"at": [116, 130]} if steps([{"do": "click", "at": [116, 130]}])[0]["under"].startswith("QWidget/qt_scroll") and "--list" not in sys.argv else {**LIST, "row": 0}
    check("a tab takes a click", got(click(**TAB, at=[190, 14])) == ["SegmentedBar"])
    for hold in (10, 120):
        o = click(**ITEM, right=True, hold=hold, after=450)
        check(f"right-click, button held {hold} ms: the menu stays", any("still open" in s for s in o["seen"]), json.dumps(o["seen"][-6:]))
        check("   no button is stuck", o["buttons"] == 0, o["buttons"])
        t = click(**TAB, at=[190 if hold == 120 else 40, 14])
        check("   the next click goes to the tab", got(t) == ["SegmentedBar"], got(t))
    o = click(**ITEM, right=True, hold=100, after=700, choose=16)
    print("choosing the first entry:", json.dumps(o["seen"][4:]), o["buttons"])
    t = click(**TAB, at=[40, 14])
    check("   the next click goes to the tab", got(t) == ["SegmentedBar"], got(t))
    # a release that somebody else kept to himself: over with the next click
    for first, second, name in ((dict(ITEM, right=False), TAB, "SegmentedBar"), (dict(TAB, at=[190, 14]), ITEM, None)):
        o = click(**first, noup=True, after=100)
        t = click(**dict(second, **({"at": [40, 14]} if second is TAB else {})))
        check("after a release that got lost the next click goes where it's made", t["buttons"] == 0 and o["buttons"] == 1 and (name is None or got(t) == [name]), (o["buttons"], t["buttons"], got(t)))
    for name, at, moves in (("the top over the sidebar", [60, 12], True), ("beside the lights", [100, 6], True), ("the title", [280, 20], True), ("beside the title", [420, 20], True),
                            ("the gap before the buttons", [440, 14], True), ("below the buttons", [700, 48], True), ("the list", [400, 200], False), ("a view button", [500, 16], False)):
        steps([{"do": "wait", "ms": 600}])      # two clicks in a row are something else
        o = click(at=at)
        check(f"the window follows at {name}: {'yes' if moves else 'no'}", (o["moves"] > 0) == moves, o["moves"])
        check("   no button is stuck", o["buttons"] == 0, o["buttons"])
    # with the lists as a view of their own inside the window (Jan 1: after a right-click there every click went nowhere)
    print(steps([{"do": "split"}, {"do": "wait", "ms": 500}])[0])
    for n in range(2):
        o = click(**ITEM, right=True, hold=100, after=450)
        check("split: right-click, the menu stays", any("still open" in s for s in o["seen"]))
        for at in (190, 40):
            t = click(**TAB, at=[at, 14])
            check("   the next click goes to the tab, and nothing sticks", got(t) == ["SegmentedBar"] and t["buttons"] == 0, (got(t), t["buttons"]))
    t = click(**TAB, at=[190, 14])
    check("the tab still takes a click after that", got(t) == ["SegmentedBar"] and t["buttons"] == 0, (got(t), t["buttons"]))
    print("BAD:", bad)
