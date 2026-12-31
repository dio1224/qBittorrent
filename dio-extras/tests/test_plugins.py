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
print("\n%d BAD" % bad)
sys.exit(bad > 0)
