# VERSION: 1.2
# AUTHORS: BurningMop (burning.mop@yandex.com), changed for Sharewright (built with Claude)

# LICENSING INFORMATION
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in
# all copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.
#
# 1.2, Dec 2026, what is different from 1.1: a search reads the first few pages of results and nothing else. 1.1 read every page there was and
# opened every torrent on it for its magnet link, hundreds of pages for one search. The magnet link is now fetched for the one you download. The
# part that also took direct links from another site and hung them on the magnet link is gone.

import html
import re
import sys
import time
from urllib.parse import quote, unquote

from helpers import retrieve_url
from novaprinter import prettyPrinter

try:
    from dio_details import show_pictures   # comes with this app
except ImportError:
    def show_pictures(url, page):
        pass

ROW = re.compile(r"<div class='torrent_element'>(.*?)(?=<div class='torrent_element'>|$)", re.S)
LINK = re.compile(r"""<a href=['"](/t/[A-Za-z0-9]+)[^'"]*['"][^>]*>\s*<span class=['"]torrent_element_text_span['"]>(.*?)</span>\s*</a>""", re.S)
AGO = {"second": 1, "minute": 60, "hour": 3600, "day": 86400, "week": 604800, "month": 2629800, "year": 31557600}


def plain(text):
    return re.sub(r"\s+", " ", html.unescape(re.sub(r"<[^>]+>", "", text))).strip()


def cell(row, label):
    m = re.search(r"\[%s\]:</span>\s*<span class=['\"]teiv[^>]*>(.*?)</span>" % label, row, re.S)
    return plain(m.group(1)) if m else ""


def to_bytes(text):
    m = re.search(r"([\d.,]+)\s*([KMGTP]?)i?b", text, re.I)
    return int(float(m.group(1).replace(",", "")) * 1024 ** " KMGTP".index(m.group(2).upper() or " ")) if m else -1


def to_timestamp(text):
    m = re.search(r"(\d+)\s+(second|minute|hour|day|week|month|year)s?\s+ago", text)
    return int(time.time()) - int(m.group(1)) * AGO[m.group(2)] if m else -1


class mypornclub(object):
    url = "https://myporn.club"
    name = "MyPorn Club"
    supported_categories = {"all": "all"}
    max_pages = 4  # 40 on each, the ones with the most seeders first

    def search(self, what, cat="all"):
        query = quote(re.sub(r"\s+", "-", unquote(what).replace("+", " ").strip()))
        for n in range(1, self.max_pages + 1):
            page = retrieve_url("%s/s/%s/seeders/%d" % (self.url, query, n)) or ""
            for row in ROW.findall(page):
                m = LINK.search(row)
                if not m:
                    continue
                name = plain(re.sub(r"<i\b.*?</i>", "", m.group(2), flags=re.S))      # without the hashtags, and the links some put in front
                name = re.sub(r"\s+", " ", re.sub(r"https?://\S+|\b(?:watch|download)(?:\s*/\s*download)?\s*(?:here)?\s*:", " ", name, flags=re.I)).strip(" -|/")
                desc = self.url + m.group(1)
                prettyPrinter({
                    "link": desc,
                    "name": name or m.group(1),
                    "size": to_bytes(cell(row, "size")),
                    "seeds": cell(row, "seeders") or "-1",
                    "leech": cell(row, "leechers") or "-1",
                    "engine_url": self.url,
                    "desc_link": desc,
                    "pub_date": to_timestamp(cell(row, "added")),
                })
            of = re.search(r"<div>Page\s+(\d+)\s+of\s+(\d+)</div>", page)
            if not of or int(of.group(1)) >= int(of.group(2)):
                break

    def download_torrent(self, info):
        page = retrieve_url(info) or ""
        m = re.search(r"""href=["'](magnet:\?.+?)["']""", page)
        if not m:
            sys.stderr.write("MyPorn Club: no magnet on %s\n" % info)
            return
        show_pictures(info, page)
        print(html.unescape(m.group(1)).replace(" ", "%20") + " " + info)
