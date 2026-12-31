#!/usr/bin/env python3
"""The download step of the search plugins for sites that check for a robot: the page they load for the magnet link also
gives its pictures. The pages are made up, nothing is fetched.
   python3 dio-extras/tests/test_plugins.py"""
import contextlib
import importlib
import io
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, "../../src/searchengine/nova3"), os.path.join(HERE, "../engines")]
sys.dont_write_bytecode = True
MAGNET = "magnet:?xt=urn:btih:" + "a" * 40 + "&dn=Some+Film"
SHOT = "https://imgtraffic.com/1s/2020/06/19/5eec.jpeg"
bad = 0


def run(plugin, page, url, asked):
    module = importlib.import_module(plugin)
    engine = getattr(module, plugin)()
    for name in ("cf_get", "get"):
        if hasattr(module, name):
            setattr(module, name, lambda u: page)
    if hasattr(engine, "get_logged_in"):
        engine.get_logged_in = lambda u: page
    if hasattr(module, "dlog"):
        module.dlog = lambda m: None
    os.environ["DIO_PICTURES"] = "1" if asked else ""
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        engine.download_torrent(url)
    return out.getvalue().splitlines()


def check(name, good, lines):
    global bad
    print(("ok   " if good else "BAD  ") + name + ("" if good else "\n     " + repr(lines)))
    bad += not good


MARKED = '<div id="description"><a href="http://imgtraffic.com/i-1/2020/06/19/5eec.jpeg.html"><img data-original="%s" src="/images/load.svg"></a></div>' % SHOT
RU = '<table><tbody id="post_1"><tr><td><div class="post_body" id="p-1"><var class="postImg" title="%s">&#10;</var></div></td></tr></tbody></table>' % SHOT
EXT = '<div class="row"><img class="detail-torrent-image" src="%s" alt="x"/></div>' % SHOT
for plugin, url, body in (("leetx", "https://1337x.to/torrent/1/Some-Film/", MARKED), ("exttorrents", "https://ext.to/some-film-123/", EXT),
                          ("rutracker", "https://rutracker.org/forum/viewtopic.php?t=6", RU), ("xxxclubto", "https://xxxclub.to/torrents/details/1", MARKED)):
    link = '<a href="%s">Magnet</a>' % MAGNET.replace("&", "&amp;")
    lines = run(plugin, "<html><body>" + body + link + "</body></html>", url, True)
    good = len(lines) == 2 and lines[0].startswith("pictures ") and json.loads(lines[0][9:])[0][0] == SHOT and lines[1].startswith("magnet:") and len(lines[1].split(" ")) == 2
    check(plugin + ": pictures, then the link", good, lines)
    lines = run(plugin, "<html><body>" + body + link + "</body></html>", url, False)
    check(plugin + ": only the link for an app that doesn't ask", len(lines) == 1 and lines[0].startswith("magnet:"), lines)
    lines = run(plugin, "<html><body>" + link + "</body></html>", url, True)
    check(plugin + ": no pictures, no line", len(lines) == 1 and lines[0].startswith("magnet:"), lines)


# MyPorn Club: a made-up page of results, and a torrent's own page
import nova2dl  # noqa: E402,F401  (the same folder the plugins get their helpers from)
import mypornclub  # noqa: E402
import animetosho  # noqa: E402

ROW = ("<div class='torrent_element'><div class='torrent_element_text_div'><a href='/u/someone' class='uploader_tel tdn'><span class='uploader_nick'>@someone</span></a><a href='/t/%s?sk=x&sp=1' class='tdn' title='x'>"
       "<span class='torrent_element_text_span'> <b class=\"torrent_text_bold\">New</b> Quiet House &amp; Garden %s <i class=\"hash_link\" data-key=\"a\">#tag</i></span></a></div><div class='torrent_element_info'><span class='teis'>[added]:</span>"
       "<span class='teiv'><a href='/t/x' class='tdn linkadd'>24 days ago</a></span><span class='teis'>[size]:</span><span class='teiv'>533.3 Mb</span><span class='teis'>[seeders]:</span><span class='teiv teiv_seeders'>30</span>"
       "<span class='teis'>[leechers]:</span><span class='teiv teiv_leechers'>5</span></div></div>")
asked, found = [], []
mypornclub.prettyPrinter = found.append


def results(address):
    asked.append(address)
    n = int(address.rsplit("/", 1)[1])
    return "<div>Page %d of 9</div><div class='torrents_list'>" % n + ROW % ("aa%d" % n, "1") + ROW % ("bb%d" % n, "Watch/Download: https://host.example/a1 https://host.example/b2 2") + "</div>"


mypornclub.retrieve_url = results
mypornclub.mypornclub().search("quiet%20house")
check("mypornclub: a few pages, and nothing but those", asked == ["https://myporn.club/s/quiet-house/seeders/%d" % n for n in (1, 2, 3, 4)] and len(found) == 8, asked)
check("mypornclub: a row", found[0]["name"] == "New Quiet House & Garden 1" and found[0]["link"] == "https://myporn.club/t/aa1" and found[0]["size"] == int(533.3 * 1024 ** 2) and (found[0]["seeds"], found[0]["leech"]) == ("30", "5") and found[0]["pub_date"] > 0 and found[1]["name"] == "New Quiet House & Garden 2", found[:2])
mypornclub.retrieve_url = lambda u: "<div>Page 0 of 0</div>"
del found[:]
mypornclub.mypornclub().search("nothing")
check("mypornclub: nothing found", not found, found)
mypornclub.retrieve_url = lambda u: r"""<div class='torrent_links' data-mode='show' data-content='[\"\\/\\/tube.example\\/post\\/1.html\",\"\\/\\/img.example\\/a\\/vidthumb.mp4\",\"\\/\\/img.example\\/a\\/full.jpg\"]'>x</div><a href="magnet:?xt=urn:btih:%s&dn=Some Film">m</a>""" % ("a" * 40)
os.environ["DIO_PICTURES"] = "1"
out = io.StringIO()
with contextlib.redirect_stdout(out):
    mypornclub.mypornclub().download_torrent("https://myporn.club/t/aa1")
lines = out.getvalue().splitlines()
check("mypornclub: pictures, then the link", len(lines) == 2 and json.loads(lines[0][9:]) == [["https://img.example/a/full.jpg", "", ""]] and lines[1].startswith("magnet:") and len(lines[1].split(" ")) == 2, lines)
found = []
animetosho.prettyPrinter, seen = found.append, []
animetosho.retrieve_url = lambda u: seen.append(u) or json.dumps([{"title": "Show - 01", "magnet_uri": MAGNET, "total_size": 5, "seeders": None, "leechers": 2, "timestamp": 9, "link": "https://animetosho.net/view/1"}, {"title": "no link"}])
animetosho.animetosho().search("some%20show")
check("animetosho: its new address, and a row", seen == ["https://feed.animetosho.net/json?q=some+show"] and len(found) == 1 and found[0]["seeds"] == -1 and found[0]["size"] == "5 B", [seen, found])
import nekobt  # noqa: E402
found, seen = [], []
nekobt.prettyPrinter = found.append
row = {"id": "7", "title": "Show S01", "magnet": MAGNET, "filesize": "1234", "seeders": "5", "leechers": None, "uploaded_at": 1787099818069}
nekobt.retrieve_url = lambda u: seen.append(u) or json.dumps({"error": False, "data": {"results": [row] * (50 if u.endswith("offset=0") else 2), "more": True}})
nekobt.nekobt().search("some%20show")
check("nekobt: two pages, and a row", len(seen) == 2 and "query=some+show&" in seen[0] and len(found) == 52 and found[0]["size"] == "1234 B" and (found[0]["seeds"], found[0]["leech"], found[0]["pub_date"]) == (5, 0, 1787099818) and found[0]["desc_link"] == "https://nekobt.to/torrents/7", [seen, found[:1]])
print("\n%d BAD" % bad)
sys.exit(bad > 0)
