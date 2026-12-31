# VERSION: 1.1
# AUTHORS: tolotp (original), changed for Sharewright (built with Claude)
#
# nekoBT, a tracker for anime with mostly English releases. Uses the site's own search for programs (wiki.nekobt.to), which
# needs no account. 1.1, Dec 2026: up to three pages of results, exact sizes, and no messages where the app expects results.

import json
import sys
from urllib.parse import quote, quote_plus, unquote

from helpers import retrieve_url
from novaprinter import prettyPrinter


class nekobt(object):
    url = "https://nekobt.to"
    name = "nekoBT"
    supported_categories = {"all": "0", "anime": "0"}
    max_pages = 3  # 50 on each

    def search(self, what, cat="all"):
        query = quote_plus(unquote(what).replace("+", " "))
        for n in range(self.max_pages):
            try:
                answer = json.loads(retrieve_url("%s/api/v1/torrents/search?query=%s&limit=50&offset=%d" % (self.url, query, n * 50)) or "{}")
            except ValueError as e:
                sys.stderr.write("nekoBT: %r\n" % (e,))
                return
            data = answer.get("data") or {}
            rows = data.get("results") or []
            for t in rows:
                name = t.get("title") or t.get("auto_title") or ""
                link = t.get("magnet") or ("magnet:?xt=urn:btih:%s&dn=%s" % (t["infohash"], quote(name)) if t.get("infohash") else "")
                if not name or not link:
                    continue
                prettyPrinter({
                    "link": link.replace(" ", "%20"),
                    "name": name,
                    "size": "%d B" % int(float(t.get("filesize") or 0)),
                    "seeds": int(t.get("seeders") or 0),
                    "leech": int(t.get("leechers") or 0),
                    "engine_url": self.url,
                    "desc_link": "%s/torrents/%s" % (self.url, t.get("id")),
                    "pub_date": int(float(t.get("uploaded_at") or 0) / 1000) or -1,
                })
            if len(rows) < 50 or not data.get("more"):
                break
