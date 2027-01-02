# VERSION: 1.19
# Dio's build: reads a torrent's own page (description, MediaInfo, file list) and reports
# quality details the name doesn't show, such as Dolby Vision or Atmos, and the page's pictures.
#
#   python dio_details.py <page url> [<page url> ...]        "Look up details" on the selected results
#
# Prints one JSON line per page as it finishes:
#   {"url": ..., "ok": true, "resolution": 2160, "hdr": 3, "hdrText": "DV", "audio": 5,
#    "audioText": "Atmos", "codec": "HEVC", "source": 6, "sourceText": "REMUX", "found": [...],
#    "pictures": [[small, full, page that knows the full one], ...]}
# Pages are fetched through Dio's Cloudflare helper (~/.qbt-cf) when it's installed.
#
#   python dio_details.py --serve                            what the app looks up by itself
#
# Stays running: one JSON request per line in, one answer per line out.
#   {"do": "page", "url": U}               the same as above, with "do": "page"
#   {"do": "full", "small": S, "via": U}   the full picture on a picture host's page: "big"
#   {"do": "art", "key": K, "name": N, "audio": false, "files": [...]}    matched artwork (dio_artwork.py)
#   {"do": "about", "key": K, "name": N, "kind": "video", "files": [...]}  what it is: "about" (dio_titles.py)
# This way only ever makes plain requests. A site that wants to check for a robot answers "check": true and isn't
# asked again; one that says "too many" answers "later": seconds.

import html
import json
import os
import re
import sys
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
from concurrent.futures import ThreadPoolExecutor
from html.parser import HTMLParser

HELPER_DIR = os.path.expanduser("~/.qbt-cf")
USER_AGENT = "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0 Safari/537.36"
PRINT_LOCK = threading.Lock()
SERVE = "--serve" in sys.argv[1:]

_cfpass = None
if not SERVE and os.path.exists(os.path.join(HELPER_DIR, "cfpass.py")):
    try:
        import curl_cffi  # noqa: F401  (only in the helper's own Python)
        sys.path.insert(0, HELPER_DIR)
        import cfpass as _cfpass
    except Exception:
        _cfpass = None


def fetch(url):
    if _cfpass is not None:
        status, text = _cfpass.fetch_once(url)
        if _cfpass.challenged(text):
            os.chdir(HELPER_DIR)  # Chrome automation works from the helper's folder
            if _cfpass.refresh(url):
                status, text = _cfpass.fetch_once(url)
        if _cfpass.challenged(text):
            raise RuntimeError("blocked by Cloudflare")
        if status >= 400:
            raise RuntimeError("HTTP %d" % status)
        return text
    request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    with urllib.request.urlopen(request, timeout=30) as response:  # nosec B310
        charset = response.headers.get_content_charset() or "utf-8"
        return response.read().decode(charset, "replace")


VOID_TAGS = {"area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta", "param", "source", "track", "wbr"}
SECTION_HINTS = re.compile(r"(^|[\s_-])(description|torrent-description|descr|files|file-list|filelist|torrent-file-list|"
                           r"post_body|mediainfo|media-info|tech-spec[\w-]*|nfo)($|[\s_-])", re.I)
SKIP_TAGS = {"script", "style", "noscript", "head", "nav", "footer"}


class SectionText(HTMLParser):
    """Text inside the description / MediaInfo / file-list parts of a page, and the page text without links."""

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.depth = 0
        self.capture_depth = []     # depths where a captured section started
        self.skip_depth = None
        self.link_depth = 0
        self.sections = []
        self.page = []
        self.post_bodies = 0

    def handle_starttag(self, tag, attrs):
        if tag in VOID_TAGS:
            if tag == "br":
                self._text("\n")
            return
        self.depth += 1
        if self.skip_depth is None and tag in SKIP_TAGS:
            self.skip_depth = self.depth
        if tag == "a":
            self.link_depth += 1
        attributes = dict(attrs)
        names = " ".join(filter(None, [attributes.get("id", ""), attributes.get("class", "")]))
        if names and SECTION_HINTS.search(names) and "comment" not in names.lower():
            if "post_body" in names:
                self.post_bodies += 1
                if self.post_bodies > 1:  # forum topics: only the first post is the release
                    return
            self.capture_depth.append(self.depth)

    def handle_endtag(self, tag):
        if tag in VOID_TAGS:
            return
        if self.capture_depth and self.capture_depth[-1] == self.depth:
            self.capture_depth.pop()
            self.sections.append("\n")
        if self.skip_depth == self.depth:
            self.skip_depth = None
        if tag == "a" and self.link_depth > 0:
            self.link_depth -= 1
        self.depth = max(0, self.depth - 1)

    def handle_data(self, data):
        self._text(data)

    def _text(self, data):
        if self.skip_depth is not None:
            return
        if self.capture_depth:
            self.sections.append(data)
        elif self.link_depth == 0:  # other torrents are listed as links: leave them out
            self.page.append(data)


def page_text(url, raw):
    host = urllib.parse.urlparse(url).hostname or ""
    if host.endswith("apibay.org"):
        try:
            return json.loads(raw).get("descr", ""), False
        except Exception:
            return raw, True
    if host.endswith("archive.org") and raw.lstrip().startswith("{"):
        try:
            data = json.loads(raw)
            about = (data.get("metadata") or {}).get("description") or ""
            about = " ".join(about) if isinstance(about, list) else str(about)
            return html.unescape(re.sub(r"<[^>]+>", " ", about)) + "\n" + "\n".join(f.get("name", "") for f in data.get("files") or []
                                                                                     if f.get("source") == "original"), False
        except (ValueError, AttributeError):
            return "", False
    parser = SectionText()
    try:
        parser.feed(raw)
    except Exception:
        pass
    text = "".join(parser.sections)
    if len(text.strip()) >= 40:
        return html.unescape(text), False
    # no description section found: the whole page, read strictly (only unmistakable terms)
    return html.unescape("".join(parser.page)), True


def details_url(url):
    # The Pirate Bay's page is built by script; its description comes from the API
    parts = urllib.parse.urlparse(url)
    if (parts.hostname or "").endswith("thepiratebay.org"):
        query = urllib.parse.parse_qs(parts.query)
        if "id" in query:
            return "https://apibay.org/t.php?id=" + query["id"][0]
    # The Internet Archive's page is built by script too
    if (parts.hostname or "").endswith("archive.org") and parts.path.startswith("/details/") and len(parts.path) > 9:
        return "https://archive.org/metadata/" + parts.path.split("/")[2]
    return url


# ---- The page's own pictures

PICTURE = re.compile(r"\.(jpe?g|png|webp|gif)(?=$|[?#&!]|\.\d+p\.jpe?g$)", re.I)
IN_TEXT = re.compile(r"https?://[^\s\"'<>()\[\]|\\]+?\.(?:jpe?g|png|webp|gif)(?![\w.])(?:\?[^\s\"'<>()\[\]|\\]*)?", re.I)
MARKDOWN = re.compile(r"(?:\[\s*)?!\[[^\]]*\]\(\s*<?(?P<small>https?://[^\s)>]+)[^)]*\)(?:\s*\]\(\s*<?(?P<link>https?://[^\s)>]+)[^)]*\))?", re.I)
BBCODE = re.compile(r"(?:\[url=[\"']?(?P<link>https?://[^\]\"']+)[\"']?\]\s*)?\[img[^\]]*\]\s*(?P<small>https?://[^\[\s]+)\s*\[/img\]", re.I)
# Not pictures of what's in the torrent: whole folders, whole names, and other sites' counters and badges
JUNK_FOLDER = re.compile(r"/(icons?|flags?|smil(y|ies|es|eys?)|emoji|emoticons?|avatars?|logos?|banners?|buttons?|ratings?|ads?|badges?|static/img|website|themes?|skins?|templates?)/", re.I)
JUNK_NAME = re.compile(r"(^|[_.\-\d])(logo|icon|favicon|avatar|banner|button|btn|sprite|smiley|emoji|captcha|ajax|spinner|loading|loader|"
                       r"profile-load|blank|spacer|pixel|placeholder|no-?(image|poster|cover|torrent-image)|donat(e|ion)|support|paypal|patreon|"
                       r"telegram|discord|facebook|twitter|imdb|metacritic|rotten-?tomatoes|torrent-?stats)([_.\-\d]|$)", re.I)
JUNK_HOST = re.compile(r"(^|\.)(gravatar\.com|shields\.io|torrent-stats\.info|yadro\.ru|histats\.com|statcounter\.com|doubleclick\.net|"
                       r"googlesyndication\.com|paypal\.com|paypalobjects\.com|addthis\.com|sharethis\.com)$", re.I)
JUNK_CLASS = re.compile(r"(^|[\s_-])(icon|avatar|logo|flag|smil(e|ey|ies)|emoji|banner|ads?|rating|badge|related|similar|recommend\w*)($|[\s_-])", re.I)
COVER = re.compile(r"(^|[\s_.-])(poster|cover|detail-torrent-image|movie-poster|screenshots?\d*|snapshots?\d*)($|[\s_.-])", re.I)
PICTURE_HINTS = re.compile(r"(^|[\s_-])(description|torrent-description|torrent-desc|descr|post_body|entry-content|screenshots?|"
                           r"detailsdescr|torrent-info|nfo|content-text)($|[\s_-])", re.I)
WHERE = ("data-original", "data-src", "data-lazy-src", "data-lazy", "data-echo", "data-full", "src")
MOST = 40


def is_picture(address):
    return bool(PICTURE.search(urllib.parse.urlparse(address).path or ""))


def is_junk(address):
    parts = urllib.parse.urlparse(address)
    path = urllib.parse.unquote(parts.path)
    name = path.rsplit("/", 1)[-1]
    return bool(JUNK_HOST.search(parts.hostname or "") or JUNK_FOLDER.search(path) or JUNK_NAME.search(name)) or path.lower().endswith(".svg")


def full_version(address):
    """The full picture, for hosts where its address follows from the small one's. Empty when it doesn't."""
    host = (urllib.parse.urlparse(address).hostname or "").lower()
    for ending, pattern, change in FULL:
        if host.endswith(ending):
            bigger, n = re.subn(pattern, change, address)
            if n and bigger != address:
                return bigger
    return ""


FULL = [
    ("imgur.com", r"(//i\.imgur\.com/(?:\w{7}|\w{5}))[sbtmlh](\.\w+)$", r"\1\2"),
    ("imageban.ru", r"/thumbs/(\d{4})\.(\d\d)\.(\d\d)/", r"/out/\1/\2/\3/"),
    ("pixhost.to", r"//t(\d+)\.pixhost\.to/thumbs/", r"//img\1.pixhost.to/images/"),
    ("riotpixels.net", r"\.(jpe?g|png)\.\d+p\.jpe?g$", r".\1"),
    ("imgtraffic.com", r"/1s/", r"/1/"),
    ("", r"/medium-(screenshot\d+|cover)\.jpg$", r"/large-\1.jpg"),     # YTS, on whichever address it is this month
    ("", r"\.(?:th|md)(\.(?:jpe?g|png|webp|gif))$", r"\1"),             # hosts that run on Chevereto
]


class PagePictures(HTMLParser):
    """Every picture on a page, with what it links to and whether it's in the description."""

    def __init__(self, page):
        super().__init__(convert_charrefs=True)
        self.page = page
        self.host = (urllib.parse.urlparse(page).hostname or "").lower()
        self.open = []              # the elements we're in: (tag, what it means here)
        self.inside = 0             # how many of them are a description
        self.skip = 0               # how many of them are menus, comments, other torrents
        self.posts = 0
        self.links = []             # the links we're in: [address, had a picture]
        self.found = []             # (small, link, in the description, looks like a cover)
        self.text = []

    def address(self, value):
        value = (value or "").strip()
        if not value or value.startswith(("data:", "javascript:", "#", "blob:")):
            return ""
        try:
            whole = urllib.parse.urljoin(self.page, value)
            return whole if urllib.parse.urlparse(whole).scheme in ("http", "https") else ""
        except ValueError:
            return ""

    def handle_starttag(self, tag, attrs):
        attributes = {k: (v or "") for k, v in attrs}
        names = "%s %s" % (attributes.get("id", ""), attributes.get("class", ""))
        if tag not in VOID_TAGS:
            meaning = ""
            if tag in ("script", "style", "noscript", "head", "nav", "footer", "aside") or "comment" in names.lower() \
                    or re.search(r"(^|[\s_-])(related|similar|recommended|sidebar|widget-area)($|[\s_-])", names, re.I):
                meaning = "skip"
                self.skip += 1
            elif PICTURE_HINTS.search(names):
                if "post_body" in names:
                    self.posts += 1
                if self.posts <= 1:         # a forum topic: only the first post is the release
                    meaning = "inside"
                    self.inside += 1
            elif tag == "a" and not self.skip:
                meaning = "link"
                self.links.append([self.address(attributes.get("href")), False])
            self.open.append((tag, meaning))
        if self.skip:
            return
        if tag == "img":
            self.picture(attributes, names)
        elif tag == "var" and "postImg" in names:       # RuTracker
            self.add(self.address(attributes.get("title")), names)
        elif tag == "br" and self.inside:
            self.text.append("\n")

    def handle_startendtag(self, tag, attrs):
        self.handle_starttag(tag, attrs)
        if tag not in VOID_TAGS:
            self.handle_endtag(tag)

    def handle_endtag(self, tag):
        # pages leave things open and close things twice: an end only counts for the newest one of its kind
        for i in range(len(self.open) - 1, -1, -1):
            if self.open[i][0] == tag:
                break
        else:
            return
        for _, meaning in reversed(self.open[i:]):
            if meaning == "skip":
                self.skip -= 1
            elif meaning == "inside":
                self.inside -= 1
            elif meaning == "link":
                link, used = self.links.pop()
                if not used and not self.skip and self.inside and link and is_picture(link) and not is_junk(link):
                    self.found.append((link, "", True, False))      # a plain link to a picture in the description
        del self.open[i:]

    def handle_data(self, data):
        if self.inside and not self.skip:
            self.text.append(data)

    def picture(self, attributes, names):
        if attributes.get("data-original") is None and "srcset" in attributes and not attributes.get("src"):
            attributes["src"] = attributes["srcset"].split(",")[-1].strip().split(" ")[0]
        address = ""
        for key in WHERE:
            address = self.address(attributes.get(key))
            if address and not is_junk(address):
                break
        size = [int(n) for n in re.findall(r"^\s*(\d+)", "%s\n%s" % (attributes.get("width", ""), attributes.get("height", "")), re.M)]
        if size and max(size) < 90 or JUNK_CLASS.search(names):
            return
        self.add(address, names)

    def add(self, address, names):
        if not address or is_junk(address):
            return
        link = self.links[-1][0] if self.links else ""
        if self.links:
            self.links[-1][1] = True
        # a picture that leads to another page of the same site is another torrent, or the site's own menu
        if link and not is_picture(link):
            other, here = urllib.parse.urlparse(link), urllib.parse.urlparse(self.page)
            if (other.hostname or "").lower() == self.host and (other.path.rstrip("/"), other.query) != (here.path.rstrip("/"), here.query):
                return
        self.found.append((address, link, bool(self.inside), bool(COVER.search(names) or COVER.search(address.rsplit("/", 1)[-1]))))


def pictures(url, raw):
    """[[small, full, page that knows the full one], ...] of the torrent this page is about."""
    host = urllib.parse.urlparse(url).hostname or ""
    if host.endswith("archive.org") and raw.lstrip().startswith("{"):
        return archive_pictures(url, raw)
    found = []
    text = ""
    if host.endswith("apibay.org"):
        try:
            text = json.loads(raw).get("descr") or ""
        except ValueError:
            text = ""
    else:
        parser = PagePictures(url)
        try:
            parser.feed(raw)
        except Exception:  # noqa: BLE001  (a page can be broken in any way)
            pass
        own = [f for f in parser.found if f[2] or f[3]]
        found = [(small, link) for small, link, _, _ in (own or [f for f in parser.found if not small_site_picture(url, f[0])])]
        text = "".join(parser.text)
        if host.endswith("myporn.club"):        # what it shows under "links +" is kept in the page as a list
            kept = re.search(r"class=['\"]torrent_links['\"][^>]*?data-content='([^']*)'", raw)
            links = re.findall(r"(?:https?:)?//[^\s\"'<>\\]+", re.sub(r"\\+/", "/", html.unescape(kept.group(1)))) if kept else []
            found += [(parser.address(link), "") for link in links if is_picture(link) and not is_junk(link)]
    written = []
    for pattern in (MARKDOWN, BBCODE):
        for m in pattern.finditer(text):
            written.append((m.group("small"), m.group("link") or ""))
        text = pattern.sub(" ", text)
    written += [(m.group(0), "") for m in IN_TEXT.finditer(text)]
    found += [(html.unescape(small), html.unescape(link)) for small, link in written if not is_junk(small)]

    result, seen = [], set()
    for small, link in found:
        big = link if is_picture(link) and not is_junk(link) else full_version(small)
        via = link if link and not is_picture(link) else ""
        if {small, big or small} & seen:
            continue
        seen.update((small, big or small))
        result.append([small, big, via])
    return result[:MOST]


def show_pictures(url, page):
    """For a search plugin that had to load the torrent's page for the download anyway: the app takes this line off
    before it reads the one with the link. It only asks for it when it knows about it."""
    if os.environ.get("DIO_PICTURES") != "1":
        return
    try:
        found = pictures(url, page)
    except Exception:  # noqa: BLE001  (the download matters more)
        return
    if found:
        print("pictures " + json.dumps(found), flush=True)


def small_site_picture(page, address):
    """On a page without a description only pictures from elsewhere count: the site's own are its decoration."""
    ours, theirs = (".".join((urllib.parse.urlparse(u).hostname or "").lower().split(".")[-2:]) for u in (page, address))
    return ours == theirs


def archive_pictures(url, raw):
    # the Internet Archive takes a still every so often from each video, and keeps covers next to the music
    try:
        files = json.loads(raw).get("files") or []
    except ValueError:
        return []
    item = urllib.parse.urlparse(url).path.split("/")[2]
    base = "https://archive.org/download/%s/" % urllib.parse.quote(item)
    names = {f.get("name", ""): f for f in files}
    stills = sorted(n for n, f in names.items() if f.get("format") == "Thumbnail" and ".thumbs/" in n)
    if len(stills) > 12:
        stills = [stills[i * (len(stills) - 1) // 11] for i in range(12)]
    covers = [n for n, f in names.items() if f.get("format") in ("Item Image", "JPEG", "PNG") and f.get("source") == "original"
              and re.search(r"\.(jpe?g|png)$", n, re.I) and "__ia_thumb" not in n]
    covers.sort(key=lambda n: (not re.search(r"cover|front|folder|poster", n, re.I), n))
    result = []
    for n in covers[:12] + stills:
        small = re.sub(r"\.(jpe?g|png)$", "_thumb.jpg", n, flags=re.I)
        result.append([base + urllib.parse.quote(small if small in names else n), base + urllib.parse.quote(n), ""])
    return result or ([["https://archive.org/services/img/" + urllib.parse.quote(item), "", ""]] if "__ia_thumb.jpg" in names else [])


def picked_from(page, raw, small):
    """The full picture on a picture host's own page."""
    parser = PagePictures(page)
    try:
        parser.feed(raw)
    except Exception:  # noqa: BLE001
        pass
    known = {small, full_version(small)}
    stem = re.sub(r"(^thumbs?[_-]|[_-]?(thumb|small|t|s|m)$)", "", re.sub(r"\.\w+$", "", small.rsplit("/", 1)[-1]), flags=re.I).strip("_-")
    direct = re.findall(r"<img[^>]*\bid=[\"']?(?:image|img|imgViewer|main-?image|pic|newImg|full\w*|image-viewer-container)[\"']?[^>]*>", raw, re.I)
    ordered = [parser.address(m.group(1)) for tag in direct for m in [re.search(r"\bsrc=[\"']([^\"']+)", tag)] if m]
    og = re.search(r"<meta[^>]+property=[\"']og:image[\"'][^>]+content=[\"']([^\"']+)", raw, re.I) or \
        re.search(r"<meta[^>]+content=[\"']([^\"']+)[\"'][^>]+property=[\"']og:image[\"']", raw, re.I)
    if og:
        ordered.append(parser.address(html.unescape(og.group(1))))
    everything = [f[0] for f in parser.found] + [f[1] for f in parser.found if is_picture(f[1])]
    ordered += [a for a in everything if len(stem) >= 5 and stem.lower() in a.lower()]
    for address in ordered:
        if address and address not in known and is_picture(address) and not is_junk(address) and not re.search(r"/thumbs?/|[_.-](t|th|thumb)\.\w+$", address):
            return address
    return ""


def first(text, patterns):
    for pattern, value in patterns:
        if re.search(pattern, text):
            return value
    return None


def analyse(text, strict=False):
    """strict: the text is a whole page, not a description, so only unmistakable terms count."""
    t = text.lower()
    found = []
    result = {}

    hdr_patterns = [
        (r"dolby\s*vision|(?<![a-z0-9])dovi(?![a-z])|(?<![a-z0-9])dv(?![a-z])\s*(profile|p\d|hdr)|dvhe\.|dvh1", (3, "DV")),
        (r"hdr10\s*(\+|plus)|smpte\s*st\s*2094", (2, "HDR10+")),
        (r"hdr10|smpte\s*st\s*20(84|86)", (1, "HDR10")),
    ]
    if not strict:
        hdr_patterns += [
            (r"(?<![a-z])pq(?![a-z])|(?<![a-z0-9])hdr(?![a-z])", (1, "HDR10")),
            (r"(?<![a-z])hlg(?![a-z])|arib\s*std-?b67", (1, "HLG")),
        ]
    hdr = first(t, hdr_patterns)
    if hdr:
        result["hdr"], result["hdrText"] = hdr
        found.append(hdr[1])

    audio_patterns = [
        (r"atmos", (5, "Atmos")),
        (r"dts[\s:-]*x(?![a-z0-9])|dts\s*xll\s*x", (5, "DTS:X")),
        (r"true\s*-?hd|mlp\s*fba", (4, "TrueHD")),
        (r"dts-?hd\s*(master|ma)|dts\s*xll", (4, "DTS-HD MA")),
        (r"e-?ac-?3|dolby\s*digital\s*plus|(?<![a-z0-9])ddp(?![a-z])|dd\+", (3, "DD+")),
    ]
    if not strict:
        audio_patterns[4:4] = [
            (r"(?<![a-z])flac(?![a-z])", (4, "FLAC")),
            (r"(?<![a-z])l?pcm(?![a-z])", (4, "PCM")),
        ]
        audio_patterns += [
            (r"(?<![a-z])dts(?![a-z])", (3, "DTS")),
            (r"(?<![a-z])ac-?3(?![a-z])|dolby\s*digital", (2, "DD")),
            (r"(?<![a-z])aac(?![a-z])", (1, "AAC")),
        ]
    audio = first(t, audio_patterns)
    if audio:
        result["audio"], result["audioText"] = audio
        found.append(audio[1])

    result["found"] = found
    if strict:
        return result  # resolution, codec and source only from a real description

    resolution = first(t, [
        (r"(?<![0-9])2\s?160\s*(p|pixels)|3\s?840\s*(x|×|pixels)|(?<![a-z0-9])(4k|uhd)(?![a-z0-9])", 2160),
        (r"(?<![0-9])1\s?080\s*(p|i|pixels)|1\s?920\s*(x|×|pixels)", 1080),
        (r"(?<![0-9])720\s*(p|pixels)|1\s?280\s*(x|×|pixels)", 720),
    ])
    if resolution:
        result["resolution"] = resolution

    codec = first(t, [
        (r"(?<![a-z0-9])(hevc|h\.?265|x265)(?![a-z0-9])", "HEVC"),
        (r"(?<![a-z0-9])av1(?![a-z0-9])", "AV1"),
        (r"(?<![a-z0-9])(avc|h\.?264|x264)(?![a-z0-9])", "AVC"),
    ])
    if codec:
        result["codec"] = codec

    source = first(t, [
        (r"(?<![a-z])remux(?![a-z])", (6, "REMUX")),
        (r"blu-?ray|bdrip", (5, "Blu-ray")),
        (r"web-?dl", (4, "WEB-DL")),
        (r"web-?rip", (3, "WEBRip")),
    ])
    if source:
        result["source"], result["sourceText"] = source
    return result


def read(url, get):
    source = details_url(url)
    raw = get(source)
    text, strict = page_text(source, raw)
    info = analyse(text, strict)
    info.update({"url": url, "ok": True, "pictures": pictures(source, raw)})
    magnet = only_magnet(raw)
    if magnet:
        info["magnet"] = magnet
    name, link = uploader(url, source, raw)
    if name:
        info.update({"uploader": name, "uploaderUrl": link})
    return info


UPLOADER = re.compile(r"(?:uploaded\s*by|uploader|submitter|submitted\s*by|posted\s*by|added\s*by|\u0437\u0430\u043b\u0438\u043b)\s*:?\s*(?:</?(?!a\b)\w+[^>]*>\s*|&nbsp;\s*){0,8}"
                      r"(?:<a\b[^>]*?\bhref\s*=\s*[\"'](?P<link>[^\"']+)[\"'][^>]*>(?P<name>.*?)</a>|(?P<text>[\w.\-]{2,40})\s*<)", re.I | re.S)


def uploader(url, source, raw):
    """Who put it there, and the page with everything of theirs, as far as this page says so."""
    host = (urllib.parse.urlparse(source).hostname or "").lower()
    name, link = "", ""
    if host.endswith("apibay.org"):
        try:
            name = str(json.loads(raw).get("username") or "")
        except (ValueError, AttributeError):
            name = ""
        link = "https://thepiratebay.org/search.php?q=user:" + urllib.parse.quote(name) if name else ""
    elif not raw.lstrip().startswith("{"):
        m = UPLOADER.search(raw)
        if m:
            name = " ".join(html.unescape(re.sub(r"<[^>]+>", " ", m.group("name") or m.group("text") or "")).split())
            link = urllib.parse.urljoin(url, html.unescape(m.group("link"))) if m.group("link") else ""
    if not name or len(name) > 60 or "@" in name or name.lower() in ("anonymous", "anon", "unknown", "guest", "n/a", "none", "by", "on"):
        return "", ""
    return name, link if link.startswith("http") else ""


def only_magnet(raw):
    """The page's magnet link, when all of them are for one torrent: a list of several doesn't say which is meant."""
    links = [html.unescape(m) for m in re.findall(r"""["'](magnet:\?[^"'<>\s]+)["']""", raw or "")]
    hashes = {h.lower() for link in links for h in re.findall(r"btih:([0-9a-zA-Z]{32,40})", link)}
    return links[0] if len(hashes) == 1 else ""


def say(info):
    with PRINT_LOCK:
        sys.stdout.write(json.dumps(info) + "\n")
        sys.stdout.flush()


def lookup(url):
    try:
        info = read(url, fetch)
    except Exception as e:  # noqa: BLE001
        info = {"url": url, "ok": False, "error": str(e)[:200]}
    say(info)


# ---- What the app looks up by itself: plain requests, and never more than a site is happy with

class Later(Exception):
    def __init__(self, seconds):
        super().__init__("the site wants a pause")
        self.seconds = seconds


class Asks(Exception):
    """The site wants to check for a robot, so it's left alone."""


class Site:
    def __init__(self):
        self.turn = threading.Semaphore(2)
        self.lock = threading.Lock()
        self.next = 0.0
        self.rest_until = 0.0
        self.strikes = 0
        self.asks = False


SITES = {}
SITES_LOCK = threading.Lock()
PAUSE = 0.3
LARGEST = 8 * 1024 * 1024
CHECKING = re.compile(r"<title>\s*Just a moment|_cf_chl_opt|Performing security verification|cf-turnstile|"
                      r"<title>\s*(DDoS-Guard|Checking your browser|Attention Required)", re.I)


def open_fetch(url):
    host = (urllib.parse.urlparse(url).hostname or "").lower()
    with SITES_LOCK:
        site = SITES.setdefault(host, Site())
    if site.asks:
        raise Asks()
    with site.turn:
        with site.lock:
            now = time.monotonic()
            if site.rest_until > now:
                raise Later(int(site.rest_until - now) + 1)
            start = max(now, site.next)
            site.next = start + PAUSE
        time.sleep(max(0.0, start - time.monotonic()))
        request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT, "Accept": "text/html,application/json;q=0.9,*/*;q=0.5"})
        try:
            with urllib.request.urlopen(request, timeout=20) as response:  # nosec B310
                charset = response.headers.get_content_charset() or "utf-8"
                text = response.read(LARGEST).decode(charset, "replace")
                status = response.status
                headers = response.headers
        except urllib.error.HTTPError as e:
            status, headers = e.code, e.headers
            text = e.read(200000).decode("utf-8", "replace")
        if (headers.get("cf-mitigated") or "").lower() == "challenge" or (status in (403, 503) or len(text) < 60000) and CHECKING.search(text[:30000]):
            site.asks = True
            raise Asks()
        if status in (429, 503):
            with site.lock:
                site.strikes += 1
                try:
                    wanted = int(headers.get("Retry-After") or 0)
                except ValueError:
                    wanted = 0
                seconds = min(600, max(wanted, 60 * 2 ** (site.strikes - 1)))
                site.rest_until = time.monotonic() + seconds
            raise Later(seconds)
        if status >= 400:
            raise RuntimeError("HTTP %d" % status)
        site.strikes = 0
        return text


FACES = ThreadPoolExecutor(max_workers=2)


def serve_one(asked):
    what = asked.get("do")
    answer = {"do": what, "ok": False}
    try:
        if what == "page":
            answer["url"] = asked["url"]
            given = asked.get("html")               # as the browser shows it: its site isn't asked again
            answer.update(read(asked["url"], lambda u: given if given and u == asked["url"] else open_fetch(u)))
            answer["do"] = what
        elif what == "full":
            answer.update({"small": asked["small"], "via": asked["via"]})
            big = picked_from(asked["via"], open_fetch(asked["via"]), asked["small"])
            answer.update({"big": big, "ok": bool(big)})
        elif what == "art":
            answer["key"] = asked["key"]
            import dio_artwork
            found = dio_artwork.match(asked.get("name", ""), bool(asked.get("audio")), asked.get("files") or [])
            answer.update(found or {}, ok=bool(found))
        elif what == "about":
            answer["key"] = asked["key"]
            import dio_titles
            found = dio_titles.about(asked.get("name", ""), asked.get("files") or [], asked.get("kind", ""))
            answer.update({"about": found or {}, "ok": bool(found)})
            if dio_titles.lacks_more(found):        # who is in it and what people thought of it takes longer: the same answer comes once more then
                FACES.submit(lambda: say(dict(answer, about=dio_titles.with_more(found))))
        elif what == "works":
            answer["key"] = asked["key"]
            import dio_titles
            answer.update({"works": dio_titles.works(asked["key"]), "ok": True})
    except Asks:
        answer["check"] = True
    except Later as e:
        answer["later"] = e.seconds
    except Exception as e:  # noqa: BLE001
        answer["error"] = str(e)[:200]
    say(answer)


def serve():
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import helpers
    helpers.enable_socks_proxy(True)    # the same proxy the searches use; without it this must not go on
    pool = ThreadPoolExecutor(max_workers=10)
    for line in sys.stdin:
        try:
            asked = json.loads(line)
        except ValueError:
            continue
        pool.submit(serve_one, asked)
    os._exit(0)     # the app is gone: nobody waits for what's still being read


def main():
    if SERVE:
        return serve()
    urls = [u for u in sys.argv[1:] if u.startswith(("http://", "https://"))]
    with ThreadPoolExecutor(max_workers=4) as pool:
        list(pool.map(lookup, urls))
    return 0


if __name__ == "__main__":
    sys.exit(main())
