#!/usr/bin/env python3
"""The second way to a page for the search plugins: a site that turns them away is asked through your own browser, after the Cloudflare helper and never
instead of it. A made-up site and a stand-in for the browser, both on this computer.
   python3 dio-extras/tests/test_browser.py"""
import contextlib
import http.server
import importlib
import io
import os
import sys
import threading
import urllib.parse

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, "../../src/searchengine/nova3"), os.path.join(HERE, "../engines")]
sys.dont_write_bytecode = True
bad, asked, way = 0, [], {"code": 200}


def check(name, good, more=""):
    global bad
    print(("ok   " if good else "BAD  ") + name + ("" if good else "\n     " + repr(more)))
    bad += not good


class Here(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass

    def do_GET(self):
        u = urllib.parse.urlsplit(self.path)
        if u.path == "/open":
            code, body = 200, b"<p>open &amp; here</p>"
        elif u.path.endswith("/page"):
            asked.append(urllib.parse.unquote(u.query[2:]))
            code, body = way["code"], "<title>Films</title><p>Nosferatu &amp; Caf\u00e9</p>".encode() if way["code"] == 200 else b""
        else:
            code, body = 403, b"<title>Just a moment...</title>"
        self.send_response(code)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Here)
threading.Thread(target=srv.serve_forever, daemon=True).start()
B = f"http://127.0.0.1:{srv.server_port}"
import helpers  # noqa: E402
tried = []
helpers._cloudflare_fetch = lambda url, data=None: tried.append(url)


def get(f, *a):
    err = io.StringIO()
    with contextlib.redirect_stderr(err):
        r = f(*a)
    return r, err.getvalue()


r, e = get(helpers.retrieve_url, B + "/search?q=night+of&p=1")
check("without a browser to ask it stays as it was", r == "" and not asked and "Connection error" in e, (r, e))
os.environ["DIO_BROWSER"] = B + "/abc123/page?u="
r, e = get(helpers.retrieve_url, B + "/open")
check("a site that answers isn't asked twice", r == "<p>open & here</p>" and not asked, (r, asked))
tried.clear()
r, e = get(helpers.retrieve_url, B + "/search?q=night+of&p=1")
check("one that turns it away: the helper first, then the browser", r == "<title>Films</title><p>Nosferatu & Caf\u00e9</p>" and tried == asked == [B + "/search?q=night+of&p=1"], (r, tried, asked))
helpers._cloudflare_fetch = lambda url, data=None: "<p>helper</p>"
n = len(asked)
r, e = get(helpers.retrieve_url, B + "/search?q=x")
check("what the helper gets is enough", r == "<p>helper</p>" and len(asked) == n, (r, asked))
helpers._cloudflare_fetch = lambda url, data=None: None
r, e = get(helpers.retrieve_url, B + "/form", {}, b"q=x")
check("a form isn't sent through the browser", r == "" and len(asked) == n, (r, asked))
way["code"] = 403
r, e = get(helpers.retrieve_url, B + "/search?q=x")
check("a check for people is yours to answer, and it says so", r == "" and "wants to see a person first" in e, e)
way["code"] = 200
os.environ["DIO_NO_HELPER"] = "1"
n = len(asked)
r, e = get(helpers.retrieve_url, B + "/search?q=x")
check("what the app looks up by itself doesn't go there", r == "" and len(asked) == n, asked)
del os.environ["DIO_NO_HELPER"]
for plugin in ("leetx", "exttorrents", "rutracker", "xxxclubto"):
    m = importlib.import_module(plugin)
    m.CF_PYTHON = m.CF_HELPER = "/nowhere"
    if hasattr(m, "dlog"):
        m.dlog = lambda t: None
    f = m.get if plugin == "xxxclubto" else m.cf_get
    r, e = get(f, B + "/" + plugin)
    check(f"{plugin}: the browser when the helper can't", "Nosferatu" in r and asked[-1] == B + "/" + plugin, (r, e, asked[-1:]))
print(bad, "BAD")
