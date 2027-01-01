# VERSION: 1.05
# Dio's build: artwork for a download that has no pictures of its own: the album's cover, the show's or film's poster, or
# the episode's own still. Only services that are open to everyone: iTunes and Deezer (albums), TVmaze (shows), AniList
# (anime), Cinemeta and Wikipedia (films). Nothing comes back unless the title, and the year when there is one, fit.

import json
import re
import unicodedata
import urllib.error
import urllib.parse
import urllib.request

USER_AGENT = "Sharewright/1.0"

VIDEO = r"2160p|1440p|1080[pi]|720p|576p|480p|4k|uhd|blu-?ray|bdrip|brrip|bdremux|remux|web-?dl|web-?rip|web|hdtv|dvdrip|dvd[59]?|hdrip|hdcam|telesync|" \
        r"x26[45]|h ?26[45]|hevc|avc|xvid|divx|av1|10bit|8bit|hdr(?:10)?|dv|imax|open matte|bd25|bd50|bd66|bd100"
SOUND = r"flac|mp3|aac|alac|ape|wav|dsd\d*|sacd|320 ?kbps|\d+ ?kbps|cbr|vbr|v0|24bit|16bit|24[- ]\d+|lossless|vinyl|cd-?rip|web-?flac|tracks|cue|log|ost|soundtrack|" \
        r"discography|\blp\b|\bep\b|album"
EDITION = r"proper|repack|extended|unrated|uncut|directors? cut|remastered|theatrical|criterion|internal|limited|complete|multi|dual(?: audio)?|dubbed|subbed|" \
          r"deluxe|expanded|anniversary|edition|bonus|remaster|reissue|mono|stereo|explicit|clean version"


def fold(text):
    """"Amélie: Le Fabuleux…" -> "amelie le fabuleux"; "Tom & Jerry" -> "tom and jerry"."""
    text = unicodedata.normalize("NFKD", text.replace("&", " and "))
    text = "".join(c for c in text if not unicodedata.combining(c)).lower().replace("'", "").replace("\u2019", "")
    return " ".join(re.sub(r"[^\w]+|_", " ", text).split())


def spaced(name):
    """Dots and underscores that stand for spaces, but not the ones in "Mr. Smith"."""
    name = re.sub(r"^\s*(?:\[\s*(?:www\.)?[\w-]+\.\w{2,4}\s*\]|(?:www\.)?[\w-]+\.(?:com|org|net|to|io|cc|me))\s*-?\s+(?=\S)", "", name, flags=re.I)
    name = re.sub(r"\.(mkv|mp4|avi|m4v|ts|iso|flac|mp3|zip|rar|torrent)$", "", name, flags=re.I)
    if name.count(" ") <= max(1, len(re.findall(r"[._]", name)) // 3):
        name = re.sub(r"[_.]+", " ", name)
    return re.sub(r"\s+", " ", name.replace("_", " ")).strip()


def private(name):
    """Adult releases are never looked up: they'd only find something wrong, and it's nobody's business."""
    n = spaced(name)
    return bool(re.search(r"\bxxx\b|\b(onlyfans|manyvids|brazzers|jav)\b", n, re.I) or re.match(r"^\[?[\w' ]{3,40}\]?[ -]+\(?\d\d[ .-]\d\d[ .-]\d\d\b", n))


def video_name(name):
    """{"title", "year", "season", "episode", "anime"} of a film or an episode, or None when the name doesn't say enough."""
    n = spaced(name)
    anime = re.match(r"^\[(?P<group>[^\]]+)\]\s*(?P<title>.+?)(?:\s+-\s+(?P<episode>\d{1,4})(?:v\d)?)?(?=\s*[\[(]|\s*$)", n)
    if anime and not re.search(r"\bs\d{1,2} ?e\d{1,3}\b", n, re.I):
        title = re.sub(r"\s*(?:\bS(?:eason)? ?\d+\b|\d+(?:st|nd|rd|th) Season).*$", "", anime.group("title"), flags=re.I).strip(" -")
        # "Dragon Ball Kai - COMPLETE (01-98)"
        title = re.sub(r"\s*(?:-\s*)?\b(?:(?:the )?complete|batch)\b.*$|\s+0?1 ?[-~] ?\d{2,4}$", "", title, flags=re.I).strip(" -") or title
        year = re.search(r"\((19\d\d|20\d\d)\)", n)
        return {"title": title, "year": int(year.group(1)) if year else 0, "season": 1, "episode": int(anime.group("episode") or 0), "anime": True}
    n = re.sub(r"^\s*\[[^\]]*\]\s*-?\s*", "", n)
    show = re.search(r"\b(?:s(\d{1,2}) ?(?:e(?:p ?)?(\d{1,3}))?(?:[ -]*(?:e|s)?\d{1,3})*\b|(\d{1,2})x(\d{2,3})\b|season[s ]*(\d{1,2})\b)", n, re.I)
    if show and show.start() > 0:
        title, season = n[:show.start()].strip(" -.(["), int(show.group(1) or show.group(3) or show.group(5))
        episode = int(show.group(2) or show.group(4) or 0)
        year = re.search(r"\(?\b(19\d\d|20\d\d)\b\)?\s*$", title)
        if year and year.start() > 0:
            title = title[:year.start()]
        title = re.sub(r"\b(complete|the complete series|mini ?series)\b.*$", "", title, flags=re.I).strip(" -([")
        return {"title": title, "year": int(year.group(1)) if year and year.start() > 0 else 0, "season": season, "episode": episode, "anime": False} if title else None
    # counted through all its seasons: "Dragon Ball Kai 2009 026 1080p". A year and then another number make no film
    count = re.match(r"^(?P<title>\S.*?)\s+\(?(?P<year>19[1-9]\d|20[0-4]\d)\)?\s+(?:-\s+)?(?:e(?:p(?:isode)?)?\s?)?(?!(?:19|20)\d\d\b)(?P<episode>\d{2,4})(?:v\d)?\s+[\[(]?(?:%s)\b" % VIDEO, n, re.I)
    if count and int(count.group("episode")) and fold(count.group("title")):
        return {"title": count.group("title").strip(" -.(["), "year": int(count.group("year")), "season": 1, "episode": int(count.group("episode")), "anime": True}
    # everything there is of a show: "Dragon Ball Z Complete Series", "Seinfeld - All Seasons"
    whole = re.search(r"\b(?:the )?(?:complete|entire|full|whole) (?:tv |animated |original )?(?:series|show)\b|\b(?:the )?(?:complete|all) (?:\d+ )?(?:seasons|episodes)\b", n, re.I)
    if whole and whole.start() > 0:
        title = n[:whole.start()].strip(" -.([")
        year = re.search(r"\(?\b(19\d\d|20\d\d)\b\)?\s*$", title)
        if year and year.start() > 0:
            title = title[:year.start()].strip(" -.([")
        return {"title": title, "year": int(year.group(1)) if year and year.start() > 0 else 0, "season": 1, "episode": 0, "anime": False} if fold(title) else None
    # several films: known by the first one, "The Godfather Trilogy (1972-1990)"
    films = re.search(r"\b(?:the )?(?:complete )?(?:film |movie )?(?:trilogy|quadrilogy|tetralogy|duology|pentalogy|hexalogy|anthology|collection|saga)\b", n, re.I)
    first = re.search(r"\b(19[1-9]\d|20[0-4]\d)\b", n[films.end():]) if films and films.start() > 0 else None
    if first:
        title = n[:films.start()].strip(" -.([")
        return {"title": title, "year": int(first.group(1)), "season": -1, "episode": 0, "anime": False} if fold(title) else None
    # a film: the last year in front of the release words ("2001 A Space Odyssey 1968 2160p"), or the one in brackets
    words = re.search(r"\b(?:%s)\b" % VIDEO, n, re.I)
    years = [m for m in re.finditer(r"\b(19[1-9]\d|20[0-4]\d)\b", n) if 0 < m.start() and (not words or m.start() < words.start() or n[m.start() - 1] == "(")]
    # "Title [1080p] [Italy, 1960, drama, BDRip]"
    listed = None if years else re.search(r"\[[^\[\]]*?(?<=[\[ ,])(19[1-9]\d|20[0-4]\d)(?=\s*,)[^\[\]]*\]", n)
    if listed:
        title = re.split(r"\s*[\[(]", n)[0].strip(" -")
        title = re.split(r"\s+(?:/|\|)\s+", title)[-1] if re.search(r"[\u0400-\u04ff]", title) else title
        return {"title": title, "year": int(listed.group(1)), "season": -1, "episode": 0, "anime": False} if fold(title) else None
    if not years:
        # "Dragon Ball Z 30th Anniversary Complete 1080p"
        every = re.search(r"\b(?:\d{1,3}(?:st|nd|rd|th) anniversary )?(?:complete|batch)\b", n, re.I)
        title = n[:every.start()].strip(" -.([") if every and words and 0 < every.start() < words.start() else ""
        return {"title": title, "year": 0, "season": 1, "episode": 0, "anime": False} if fold(title) else None
    year = next((m for m in years if n[m.start() - 1] == "(" and n[m.end():m.end() + 1] == ")"), years[-1])
    title = n[:year.start()].strip(" -([")
    if words and 0 < words.start() < year.start():          # "Blade Runner 1080p BluRay (1982)"
        title = (re.split(r"\s*[\[(]", n[:words.start()])[0] or n[:words.start()]).strip(" -([")
    shorter = re.sub(r"\s*\b(?:%s)\b.*$" % EDITION, "", title, flags=re.I).strip(" -([")
    title = shorter if fold(shorter) not in ("", "a", "an", "the") else title        # "A Complete Unknown"
    title = re.split(r"\s+(?:/|\|)\s+", title)[-1] if re.search(r"[\u0400-\u04ff]", title) else title      # "Название / Title"
    return {"title": title, "year": int(year.group(1)), "season": -1, "episode": 0, "anime": False} if fold(title) else None


def album_name(name):
    """(artist, album, year) from "Miles Davis - Kind of Blue (1959) [FLAC 24-192]" and its many relatives."""
    n = name
    scene = " " not in n.strip() and n.count("-") >= 2
    if scene:                       # Miles_Davis-Kind_Of_Blue-CD-FLAC-1997-GROUP
        parts = [p.replace("_", " ").replace(".", " ").strip() for p in n.split("-")]
        years = [p for p in parts if re.fullmatch(r"(19|20)\d\d", p)]
        return parts[0], re.sub(r"\((%s)[^)]*\)" % EDITION, "", parts[1], flags=re.I).strip(), int(years[-1]) if years else 0
    n = re.sub(r"[\u2013\u2014]", "-", spaced(n))
    n = re.sub(r"[^\w\s\-&'\u2019.,!?()\[\]{}/:+]", " ", n)
    years = re.findall(r"(?<!\d)(19[2-9]\d|20[0-4]\d)(?!\d)", n)
    n = re.sub(r"^\s*(?:\([^)]*\)\s*|\[[^\]]*\]\s*)+", "", n)                     # (Jazz) [CD] ...
    n = re.sub(r"[\[({][^\])}]*(?:%s|%s|\b(19|20)\d\d\b)[^\])}]*[\])}]" % (SOUND, EDITION), " ", n, flags=re.I)
    n = re.sub(r"[\[{][^\]}]*[\]}]", " ", n)
    n = re.sub(r",?\s*\b(?:%s)\b.*$" % SOUND.replace(r"|\blp\b|\bep\b|album", ""), "", n, flags=re.I) if re.search(r"\w.*\b(?:%s)\b" % SOUND, n, re.I) else n
    parts = [p.strip(" -,.") for p in re.split(r"\s+-\s+", n) if p.strip(" -,.")]
    parts = [p for p in parts if not re.fullmatch(r"(19|20)\d\d(\s*-\s*(19|20)?\d\d)?", p)] or parts
    if not parts:
        return "", "", 0
    album = re.sub(r"\s*\b(19|20)\d\d\b\s*$", "", parts[1]).strip() if len(parts) > 1 else ""
    return parts[0], album or (parts[1] if len(parts) > 1 else ""), int(years[-1]) if years else 0


def plain(title):
    """Without what editions add: "Kind of Blue (Legacy Edition) [Remastered]" -> "kind of blue"."""
    return fold(re.sub(r"\s*[\[(][^\])]*[\])]|\s+-\s+(?:%s|single|ep)\b.*$" % EDITION, " ", title, flags=re.I))


def alike(a, b):
    a, b = set(plain(a).split()), set(plain(b).split())
    small = {"the", "a", "an", "of", "and"}
    x, y = (a - small) or a, (b - small) or b
    return len(x & y) / max(len(x), len(y)) if x and y else 0


def ask(url, body=None):
    request = urllib.request.Request(url, data=json.dumps(body).encode() if body else None,
                                     headers={"User-Agent": USER_AGENT, "Accept": "application/json", **({"Content-Type": "application/json"} if body else {})})
    with urllib.request.urlopen(request, timeout=15) as response:  # nosec B310
        return json.loads(response.read(4_000_000))


UNREACHED = [0]     # how often a service couldn't be reached, which isn't the same as not knowing it


def tried(*args):
    try:
        return ask(*args)
    except urllib.error.HTTPError as e:
        UNREACHED[0] += e.code >= 429
    except Exception:  # noqa: BLE001
        UNREACHED[0] += 1
    return None


def got(picture, title, where):
    return {"picture": picture, "title": title, "from": where} if picture and picture.startswith("http") else None


SCREEN_OR_STAGE = r"\b(?:cast recording|soundtrack|motion picture|film score|original score|ost)\b"


def score_of(title, year):
    """The music of a film or a show: "Hamilton (Original Broadway Cast Recording)". The performer is anyone's guess."""
    kind = "cast recording" if re.search(r"cast recording", title, re.I) else "soundtrack"
    name = re.split(SCREEN_OR_STAGE + r"|[\[(]", title, flags=re.I)[0].strip(" -:")
    name = re.sub(r"\s+(?:the )?original$|\s+(?:music from|songs from).*$", "", name, flags=re.I)
    if not fold(name):
        return None
    found = tried("https://itunes.apple.com/search?entity=album&limit=15&term=" + urllib.parse.quote(fold(name) + " " + kind)) or {}
    for r in found.get("results") or []:
        candidate = r.get("collectionName") or ""
        began = int((r.get("releaseDate") or "0")[:4] or 0)
        if (fold(candidate) + " ").startswith(fold(name) + " ") and re.search(SCREEN_OR_STAGE, candidate, re.I) and not (year and began and abs(began - year) > 2):
            return got(re.sub(r"/\d+x\d+bb", "/600x600bb", r.get("artworkUrl100") or ""), candidate, "iTunes")
    return None


def album(artist, title, year):
    q = urllib.parse.quote
    if not title:           # a discography, or only an artist: a picture of the artist
        found = tried("https://api.deezer.com/search/artist?limit=3&q=" + q(artist)) or {}
        for a in found.get("data") or []:
            if plain(a.get("name", "")) == plain(artist) and "/artist//" not in (a.get("picture_xl") or "/artist//"):
                return got(a["picture_xl"], a["name"], "Deezer")
        return None
    various = fold(artist) in ("va", "various artists", "various")
    found = tried("https://itunes.apple.com/search?entity=album&limit=10&term=" + q(fold(title if various else artist + " " + title))) or {}
    best = None
    for r in found.get("results") or []:
        score = alike(r.get("collectionName", ""), title)
        if score >= .6 and (various or alike(r.get("artistName", ""), artist) >= .5 or plain(artist) in plain(r.get("artistName", ""))):
            right_year = abs(int((r.get("releaseDate") or "0")[:4] or 0) - year) <= 1 if year else False
            rank = (score, right_year)
            if not best or rank > best[0]:
                best = (rank, r)
    if best:
        r = best[1]
        return got(re.sub(r"/\d+x\d+bb", "/600x600bb", r.get("artworkUrl100") or ""), "%s - %s" % (r["artistName"], r["collectionName"]), "iTunes")
    found = tried("https://api.deezer.com/search/album?limit=10&q=" + q(title if various else artist + " " + title)) or {}
    for r in found.get("data") or []:
        if alike(r.get("title", ""), title) >= .6 and (various or alike((r.get("artist") or {}).get("name", ""), artist) >= .5):
            return got(r.get("cover_xl") or r.get("cover_big"), "%s - %s" % (r["artist"]["name"], r["title"]), "Deezer")
    return None


def show(v):
    found = tried("https://api.tvmaze.com/search/shows?q=" + urllib.parse.quote(v["title"])) or []
    want = fold(v["title"])
    fits = []
    for r in found:
        s = r.get("show") or {}
        name, began = fold(s.get("name") or ""), int((s.get("premiered") or "0")[:4] or 0)
        # "The Office US", "Ghosts 2021": the name may carry the country or the year
        country = fold(((s.get("network") or s.get("webChannel") or {}).get("country") or {}).get("code") or "")
        if name == want or (country and want == name + " " + country) or (began and want == "%s %d" % (name, began)):
            if v["year"] and began and abs(began - v["year"]) > 1:
                continue
            fits.append(s)
    if not fits:
        return None
    s = fits[0]
    if v["episode"] > 0:
        e = tried("https://api.tvmaze.com/shows/%d/episodebynumber?season=%d&number=%d" % (s["id"], v["season"], v["episode"])) or {}
        still = (e.get("image") or {}).get("original")
        if still:
            return got(still, "%s, %s" % (s["name"], e.get("name") or ""), "TVmaze")
    return got((s.get("image") or {}).get("original") or (s.get("image") or {}).get("medium"), s["name"], "TVmaze")


def anime(v):
    body = {"query": "query($s:String){Page(perPage:6){media(search:$s,type:ANIME){title{romaji english native} synonyms seasonYear coverImage{extraLarge large}}}}",
            "variables": {"s": v["title"]}}
    found = tried("https://graphql.anilist.co", body) or {}
    want = fold(v["title"])
    for m in (((found.get("data") or {}).get("Page") or {}).get("media")) or []:
        names = [t for t in list((m.get("title") or {}).values()) + (m.get("synonyms") or []) if t]
        if any(fold(t) == want or alike(t, v["title"]) >= .75 for t in names):
            if v["year"] and m.get("seasonYear") and abs(m["seasonYear"] - v["year"]) > 1:
                continue
            c = m.get("coverImage") or {}
            return got(c.get("extraLarge") or c.get("large"), (m["title"].get("english") or m["title"].get("romaji")), "AniList")
    return None


def film(v):
    want = fold(v["title"])
    found = tried("https://v3-cinemeta.strem.io/catalog/movie/top/search=%s.json" % urllib.parse.quote(v["title"], safe="")) or {}
    for m in found.get("metas") or []:
        year = re.search(r"\d{4}", str(m.get("releaseInfo") or m.get("year") or ""))
        if fold(m.get("name") or "") == want and year and abs(int(year.group(0)) - v["year"]) <= 1 and m.get("poster"):
            return got(m["poster"].replace("/poster/small/", "/poster/medium/"), "%s (%s)" % (m["name"], year.group(0)), "Cinemeta")
    found = tried("https://en.wikipedia.org/w/api.php?action=query&format=json&prop=pageimages&piprop=original&pilicense=any&generator=search&gsrlimit=4&gsrsearch=" +
                  urllib.parse.quote("%s %d film" % (v["title"], v["year"]))) or {}
    pages = sorted(((found.get("query") or {}).get("pages") or {}).values(), key=lambda p: p.get("index", 99))
    for p in pages:
        named = re.search(r"\((\d{4}) (?:\w+ )?film\)", p.get("title", ""))
        if plain(p.get("title", "")) == want and (not named or abs(int(named.group(1)) - v["year"]) <= 1) and p.get("index") == 1:
            source = (p.get("original") or {}).get("source", "")
            return got(source if re.search(r"\.(jpe?g|png|webp)$", source, re.I) else "", p["title"], "Wikipedia")
    return None


def match(name, audio=False, files=()):
    if private(name):
        return None
    n = spaced(name)
    if audio or (re.search(r"\b(flac|mp3|alac|320 ?kbps|lossless)\b", n, re.I) and not re.search(r"\b(?:%s)\b" % VIDEO, n, re.I)):
        artist, title, year = album_name(name)
        found = album(artist, title, year) if artist and title else None
        if not found and re.search(SCREEN_OR_STAGE, n, re.I):
            found = score_of(title or re.sub(r"[\[(](?!original|music|the original|deluxe)[^\])]*[\])]", " ", n, flags=re.I), year)
        return found or (album(artist, "", year) if artist and not title else None)
    v = video_name(name)
    if not v or not re.search(r"\b(?:%s)\b" % VIDEO, n, re.I) and not any(re.search(r"\.(mkv|mp4|avi|m4v|ts|m2ts|mov|wmv|iso)$", f, re.I) for f in files) and not v["anime"]:
        return None
    if v["anime"]:
        return anime(v) or show(v)
    return show(v) or anime(v) if v["season"] >= 0 else film(v)
