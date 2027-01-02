# VERSION: 1.10
# Dio's build: what a download is. The film or the show with its cast, the album with its tracks, the audiobook with its
# narrator, the book, the game. Only services that are open to everyone: Cinemeta and TVmaze (films and shows), AniList
# (anime), Wikidata and IMDb's search box (who is in a film, and their faces), iTunes and Deezer (music), Audible's catalog (audiobooks), Open Library (books), Steam's shop (games). Nothing
# comes back unless the title, and the year when there is one, fit. What the critics and the audience thought of a film or a show is read from its page
# on Rotten Tomatoes.
#
#   about(name, files, kind) -> {"kind": "movie", "title": ..., "year": ..., "cast": [...], "poster": ..., ...} or None
#
# files: the names of what's inside, as far as it's known. kind: what the app takes it for ("video", "music", "book",
# "audiobook", "game" or ""), going by what most of it is.

import html
import json
import re
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
from concurrent.futures import ThreadPoolExecutor

import dio_artwork as art
from dio_artwork import VIDEO, alike, ask, fold, plain, spaced, tried

quote = urllib.parse.quote

AUDIOBOOK = r"\baudio ?books?\b|\bunabridged\b|\babridged\b|\bnarrated by\b|\bread by\b|\bm4b\b|\baudible\b|\bhörbuch\b|\baudiolibro\b"
BOOK = r"\b(?:e-?pub|mobi|azw3?|pdf|djvu|cbr|cbz|e-?book)\b"
REPACKERS = r"fitgirl|dodi|elamigos|kaos|masquerade|xatab|decepticon|chovka|empress|codex|cpy|skidrow|reloaded|plaza|rune|tenoke|flt|razor1911|hoodlum|gog|darksiders|tinyiso|simplex|p2p|doge|dinobytes|i_know"


def kind_of(name, files, kind=""):
    n = spaced(name)
    endings = [f.rsplit(".", 1)[-1].lower() for f in files if "." in f]
    sounds = sum(e in ("mp3", "flac", "m4a", "ogg", "opus", "aac", "wav", "wma", "ape", "m4b", "aiff", "dsf", "wv") for e in endings)
    videos = sum(e in ("mkv", "mp4", "avi", "m4v", "ts", "m2ts", "mov", "wmv", "webm", "mpg", "mpeg", "vob", "iso") for e in endings)
    pages = sum(e in ("epub", "pdf", "mobi", "azw3", "azw", "djvu", "cbr", "cbz", "fb2") for e in endings)
    if (re.search(AUDIOBOOK, n, re.I) or "m4b" in endings) and not videos and (sounds or not pages):
        return "audiobook"
    if kind in ("video", "music", "book", "audiobook", "game"):
        return kind
    if re.search(r"\b(?:%s)\b" % VIDEO, n, re.I) and videos >= sounds:
        return "video"
    if sounds > max(videos, 0):
        return "music"
    if videos:
        return "video"
    if pages:
        return "book"
    if re.search(r"\b(?:repack|%s)\b" % REPACKERS, n, re.I) or any(e in ("exe", "bin", "nsp", "xci") for e in endings):
        return "game"
    if re.search(BOOK, n, re.I):
        return "book"
    if re.search(r"\b(?:flac|mp3|alac|320 ?kbps|lossless|discography)\b", n, re.I):
        return "music"
    return "video" if art.video_name(name) else ""


def clean(text):
    text = html.unescape(re.sub(r"<br\s*/?>|</p>", "\n", text or "", flags=re.I))
    return re.sub(r"[ \t]+", " ", re.sub(r"\s*\n\s*", "\n", re.sub(r"<[^>]+>", "", text))).strip()


def number(text):
    m = re.search(r"\d+", str(text or ""))
    return int(m.group(0)) if m else 0


def names(value):
    value = [value] if isinstance(value, str) else value or []
    return [html.unescape(v).strip() for v in value if isinstance(v, str) and v.strip()]


def day(text):
    m = re.match(r"\d{4}-\d\d-\d\d", str(text or ""))
    return m.group(0) if m else ""


# ---- Films and shows

def meta(kind, ident):
    return (tried("https://v3-cinemeta.strem.io/meta/%s/%s.json" % (kind, ident)) or {}).get("meta") or {}


def from_meta(m):
    out = {
        "title": html.unescape(m.get("name") or ""), "years": str(m.get("releaseInfo") or m.get("year") or "").rstrip("\u2013-"),
        "year": number(m.get("releaseInfo") or m.get("year")), "released": day(m.get("released")), "runtime": minutes(m.get("runtime")),
        "genres": names(m.get("genres") or m.get("genre")), "rating": str(m.get("imdbRating") or ""), "director": names(m.get("director")),
        "writer": names(m.get("writer")), "cast": names(m.get("cast")), "country": names((m.get("country") or "").split(",")),
        "plot": clean(m.get("description")), "awards": clean(m.get("awards")), "imdb": m.get("imdb_id") or "",
        "poster": (m.get("poster") or "").replace("/poster/small/", "/poster/medium/"), "backdrop": m.get("background") or "", "logo": m.get("logo") or "",
    }
    if out["awards"].upper() == "N/A":
        out["awards"] = ""
    return {k: v for k, v in out.items() if v}


def minutes(text):
    text = str(text or "").lower()
    hours = re.search(r"(\d+)\s*h", text)
    rest = re.search(r"(\d+)\s*m", text)
    return (int(hours.group(1)) * 60 if hours else 0) + (int(rest.group(1)) if rest else 0 if hours else number(text))


def suggested(title, year, kinds):
    """IMDb's own search box knows the small ones, too: [id, picture] of the first that fits."""
    found = tried("https://v2.sg.media-imdb.com/suggestion/x/%s.json" % quote(fold(title) or title, safe="")) or {}
    for d in found.get("d") or []:
        if d.get("qid") not in kinds or not str(d.get("id", "")).startswith("tt") or year and abs((d.get("y") or 0) - year) > 1:
            continue
        if fold(d.get("l") or "") == fold(title) or plain(d.get("l") or "") == fold(title):
            return d["id"], d
    return "", {}


# ---- Who is in it, and what they look like

def portrait(address, width=360):
    """As large as a face needs to be."""
    return re.sub(r"\._V1_.*(?=\.\w+$)", "._V1_UX%d_" % width, address or "")


ONE_AT_A_TIME = threading.Lock()
# what all the episodes of a show are called, as well: for a list that has many of them
EVERY = False


def wiki(question):
    """Wikidata only takes a few questions a minute. When it wants a pause, it gets one."""
    with ONE_AT_A_TIME:
        for _ in range(3):
            try:
                return ask("https://www.wikidata.org/w/api.php?format=json&" + question) or {}
            except urllib.error.HTTPError as e:
                if e.code != 429:
                    return {}
                time.sleep(min(60, number(e.headers.get("Retry-After")) or 20) + 1)
            except Exception:  # noqa: BLE001
                return {}
    return {}


def on_wikidata(imdb):
    """The cast of a film, in the order it's listed there, [(name, IMDb's number, a picture)], and the series it belongs to: None when it couldn't be asked."""
    answer = wiki("action=query&list=search&srlimit=1&srsearch=" + quote("haswbstatement:P345=" + imdb))
    found = (answer.get("query") or {}).get("search") or []
    if not found:
        return [], [] if "query" in answer else None

    def values(claims, what):
        return [v for v in (((c.get("mainsnak") or {}).get("datavalue") or {}).get("value") for c in (claims or {}).get(what) or [] if c.get("rank") != "deprecated") if v]

    answer = wiki("action=wbgetentities&props=claims&ids=" + found[0]["title"])
    if "entities" not in answer:
        return [], None
    film_ = answer["entities"].get(found[0]["title"]) or {}
    people = [v["id"] for v in values(film_.get("claims"), "P161") if isinstance(v, dict) and v.get("id")][:16]
    parts = [v["id"] for v in values(film_.get("claims"), "P179") if isinstance(v, dict) and v.get("id")][:4]
    if not people and not parts:
        return [], []
    answer = wiki("action=wbgetentities&props=labels%7Cclaims&languages=en&ids=" + "%7C".join(people + parts))
    if "entities" not in answer:
        return [], None
    known = answer["entities"]
    series = [n for n in (((known.get(q) or {}).get("labels") or {}).get("en", {}).get("value") for q in parts) if n]
    out = []
    for q in people:
        e = known.get(q) or {}
        name = ((e.get("labels") or {}).get("en") or {}).get("value") or ""
        picture = next((v for v in values(e.get("claims"), "P18") if isinstance(v, str)), "")
        if name:
            out.append((name, next((v for v in values(e.get("claims"), "P345") if isinstance(v, str)), ""),
                        "https://commons.wikimedia.org/wiki/Special:FilePath/%s?width=360" % quote(picture) if picture else ""))
    return out, series


def face_of(name, ident="", title=""):
    """By IMDb's number it's that person. By name alone, only when there's no doubt who is meant."""
    found = tried("https://v2.sg.media-imdb.com/suggestion/x/%s.json" % quote(ident or fold(name) or name, safe="")) or {}
    people = [d for d in found.get("d") or [] if str(d.get("id", "")).startswith("nm")]
    if ident:
        d = next((d for d in people if d["id"] == ident), None)
    else:
        same = [d for d in people if fold(d.get("l") or "") == fold(name)]
        acts = [d for d in same if re.match(r"act(?:or|ress)\b", d.get("s") or "", re.I)]
        rank = lambda d: d.get("rank") or 10 ** 9
        d = next((d for d in acts if title and fold(title) in fold(d.get("s") or "")), None)
        if not d and same and (same[0] in acts or len(same) == 1 and rank(same[0]) < 300000) and all(rank(o) > 20 * rank(same[0]) for o in same[1:]):
            d = same[0]
    return portrait(((d or {}).get("i") or {}).get("imageUrl"))


def lacks_faces(out):
    return bool(out) and out.get("kind") in ("movie", "show") and "faces" not in out and bool(out.get("imdb") or out.get("cast"))


def with_faces(out):
    """Who is in it, ten at most, and "faces": {name: picture}. This takes longer than all the rest, so it's a step of its own.
    The ones who come first stay first, the others in it follow."""
    cast = out.get("cast") or []
    listed, series = on_wikidata(out["imdb"]) if out.get("imdb") else ([], None)
    known = {fold(n): (n, i, p) for n, i, p in reversed(listed)}
    everyone = [(n, *(known.get(fold(n)) or ("", "", ""))[1:]) for n in cast]
    everyone += [w for w in listed if fold(w[0]) not in {fold(n) for n in cast}]
    everyone = everyone[:10]
    with ThreadPoolExecutor(5) as pool:
        faces = list(pool.map(lambda w: face_of(w[0], w[1], out.get("title") or ""), everyone))
    out = dict(out, faces={w[0]: f or w[2] for w, f in zip(everyone, faces) if f or w[2]})
    if everyone:
        out["cast"] = [n for n, _, _ in everyone]
    if out.get("kind") == "movie" and series is not None:
        out["series"] = series          # empty when it belongs to none: then that's known
    return out


# ---- What people thought of it

TOMATOES = "https://www.rottentomatoes.com/"
LAST, TURN = [0.0], threading.Lock()


def percent(value):
    m = re.fullmatch(r"\s*(\d{1,3})\s*%?\s*", str(value if value is not None else ""))
    return int(m.group(1)) if m and int(m.group(1)) <= 100 else None


def page_scores(where):
    """{"name", "day", "people", "critics": 85, "audience": 81, "certified": True} from its own page. {}: there's no such page. None: it couldn't be had."""
    with TURN:                      # not one right after the other
        wait = LAST[0] + .6 - time.monotonic()
        LAST[0] = time.monotonic() + max(0, wait)
    time.sleep(max(0, wait))
    try:
        request = urllib.request.Request(TOMATOES + where, headers={"User-Agent": "Sharewright/1.0 (one person's app; reads the scores of what he looks at)", "Accept": "text/html"})
        with urllib.request.urlopen(request, timeout=15) as response:  # nosec B310
            text = response.read(3_000_000).decode("utf-8", "replace")
    except urllib.error.HTTPError as e:
        return {} if e.code in (404, 410) else None
    except Exception:  # noqa: BLE001
        return None
    out, people = {}, []
    for part in re.findall(r'<script type="application/ld\+json">(.*?)</script>', text, re.S):         # what it tells search engines
        try:
            told = json.loads(part)
        except ValueError:
            continue
        if not isinstance(told, dict) or told.get("@type") not in ("Movie", "TVSeries"):
            continue
        out.update(name=html.unescape(told.get("name") or ""), day=day(told.get("dateCreated") or told.get("datePublished") or told.get("startDate")))
        for who in ("actor", "actors", "director", "creator", "author"):
            people += [p.get("name") for p in (told.get(who) if isinstance(told.get(who), list) else [told.get(who)]) if isinstance(p, dict) and isinstance(p.get("name"), str)]
        rated = told.get("aggregateRating") or {}
        if rated.get("name") == "Tomatometer":
            out["critics"] = percent(rated.get("ratingValue"))
    try:
        told = json.loads(re.search(r'<script[^>]+id="media-scorecard-json"[^>]*>(.*?)</script>', text, re.S).group(1))
        critics, audience = told.get("criticsScore") or {}, told.get("audienceScore") or {}
        out.update(critics=percent(critics.get("scorePercent") or critics.get("score")), certified=bool(critics.get("certified")),
                   audience=None if told.get("hideAudienceScore") else percent(audience.get("scorePercent") or audience.get("score")))
    except (AttributeError, ValueError):
        pass
    return dict({k: v for k, v in out.items() if v is not None and v is not False}, people=people) if out.get("name") else None


def addresses(title, year, kind):
    """Where its page may be: it's called like the film, with the year when there's more than one of that name. Old ones leave "the" out."""
    name = re.sub(r"[^a-z0-9]+", "_", fold(re.sub(r"['\u2019`.]", "", title.replace("&", " and "))) or "").strip("_")
    if not name:
        return []
    root, short = ("m/" if kind == "movie" else "tv/"), re.sub(r"^(?:the|a|an)_(?=.)", "", name)
    return list(dict.fromkeys(root + n for n in (name, "%s_%d" % (name, year) if year else name, short, "%s_%d" % (short, year) if year else short)))


def scores(about_):
    """What the critics and the audience of Rotten Tomatoes thought of it, and where it says so. {"at": ...} alone: it isn't there. None: it couldn't be asked."""
    title, year, kind = about_.get("title") or "", about_.get("year") or 0, about_.get("kind")
    known = {fold(n) for k in ("cast", "director", "creator", "writer") for n in names(about_.get(k))}
    for where in addresses(title, year, kind):
        page = page_scores(where)
        if page is None:
            return None
        # the same name isn't enough: the same year, or the same people
        began = number(page.get("day"))
        if not page or fold(page["name"]) != fold(title) and plain(page["name"]) != plain(title):
            continue
        if known & {fold(p) for p in page["people"]} or began and year and abs(began - year) <= 1:
            return dict({k: page[k] for k in ("critics", "audience", "certified") if k in page}, page=TOMATOES + where, at=int(time.time()))
    return {"at": int(time.time())}


def lacks_scores(out):
    return bool(out) and out.get("kind") in ("movie", "show") and bool(out.get("title")) and "scores" not in out


def lacks_more(out):
    return lacks_faces(out) or lacks_scores(out)


def with_more(out):
    """What takes longer: who is in it, and what people thought of it."""
    with ThreadPoolExecutor(1) as pool:
        told = pool.submit(scores, out) if lacks_scores(out) else None
        out = with_faces(out) if lacks_faces(out) else dict(out)
        told = told.result() if told else None
    if told is not None:
        out["scores"] = told
    return out


def film(v):
    found = film_called(v)
    if not found and v["year"]:
        # "Big Zay / Big Buck Bunny", "Big Buck Bunny 3D"
        others = [t for t in re.split(r"\s+[/|]\s+", v["title"]) if fold(t)][::-1]
        others = (others if len(others) > 1 else []) + ([v["title"][:-3]] if re.search(r"\w 3D$", v["title"]) else [])
        found = next((f for f in (film_called(dict(v, title=t)) for t in others[:4]) if f), None)
    return found


def film_called(v):
    want = fold(v["title"])
    found = tried("https://v3-cinemeta.strem.io/catalog/movie/top/search=%s.json" % quote(v["title"], safe="")) or {}
    fits = []
    for i, m in enumerate(found.get("metas") or []):
        year = number(m.get("releaseInfo") or m.get("year"))
        name = fold(m.get("name") or "")
        if not year or abs(year - v["year"]) > 1:
            continue
        if name == want or plain(m.get("name") or "") == want:
            fits.append((0, abs(year - v["year"]), i, m))
        elif len(want.split()) > 1 and (name.startswith(want + " ") or want.startswith(name + " ") and len(name.split()) > 1) and year == v["year"]:
            fits.append((1, 0, i, m))       # with or without its second title
    for _, _, _, m in sorted(fits, key=lambda f: f[:3]):
        whole = meta("movie", m["imdb_id"])
        if whole:
            return dict(from_meta(whole), kind="movie")
    ident, d = suggested(v["title"], v["year"], ("movie", "short", "tvMovie", "tvSpecial", "video", "tvShort"))
    if ident:
        out = from_meta(meta("movie", ident))
        out.setdefault("title", d.get("l") or "")
        out.setdefault("year", d.get("y") or 0)
        out.setdefault("imdb", ident)
        if d.get("s"):
            out.setdefault("cast", [n.strip() for n in d["s"].split(",")])
        if (d.get("i") or {}).get("imageUrl"):
            out.setdefault("poster", portrait(d["i"]["imageUrl"], 600))
        return dict(out, kind="movie")
    return None


def on_tvmaze(v):
    found = [r.get("show") or {} for r in tried("https://api.tvmaze.com/search/shows?q=" + quote(v["title"])) or []]
    want = fold(v["title"])
    if v["anime"]:                  # not the one with actors
        found.sort(key=lambda s: s.get("type") != "Animation")
    for s in found:
        name, began = fold(s.get("name") or ""), number(s.get("premiered"))
        country = fold(((s.get("network") or s.get("webChannel") or {}).get("country") or {}).get("code") or "")
        if name == want or (country and want == name + " " + country) or (began and want == "%s %d" % (name, began)):
            if v["year"] and began and abs(began - v["year"]) > 1:
                continue
            return s
    return None


def nearly(want, name):
    """The same but for one tiny word: "Dragon Ball Kai" is "Dragon Ball Z Kai"."""
    a, b = want.split(), name.split()
    more = [w for w in b if w not in a]
    return len(a) >= 3 and len(b) == len(a) + 1 and len(more) == 1 and len(more[0]) <= 2 and [w for w in b if w != more[0]] == a


def show(v):
    s = on_tvmaze(v)
    imdb = ((s or {}).get("externals") or {}).get("imdb") or ""
    if not imdb:
        found = tried("https://v3-cinemeta.strem.io/catalog/series/top/search=%s.json" % quote(v["title"], safe="")) or {}
        listed = [m for m in found.get("metas") or [] if m.get("imdb_id") and not (v["year"] and abs(number(m.get("releaseInfo")) - v["year"]) > 1)]
        imdb = next((m["imdb_id"] for m in listed if fold(m.get("name") or "") == fold(v["title"])), "")
        imdb = imdb or suggested(v["title"], v["year"], ("tvSeries", "tvMiniSeries"))[0]
        imdb = imdb or next((m["imdb_id"] for m in listed if nearly(fold(v["title"]), fold(m.get("name") or ""))), "")
    if not s and not imdb:
        return None
    with ThreadPoolExecutor(3) as pool:
        whole = pool.submit(meta, "series", imdb) if imdb else None
        cast = pool.submit(tried, "https://api.tvmaze.com/shows/%d/cast" % s["id"]) if s else None
        listed = pool.submit(tried, "https://api.tvmaze.com/shows/%d/episodes" % s["id"]) if s else None
        whole = whole.result() if whole else {}
        cast = (cast.result() if cast else None) or []
        listed = (listed.result() if listed else None) or []
    out = dict(from_meta(whole), kind="show") if whole else {"kind": "show"}
    if s:
        out.setdefault("title", s.get("name") or "")
        out.setdefault("year", number(s.get("premiered")))
        out.setdefault("years", "%s\u2013%s" % (number(s.get("premiered")) or "", number(s.get("ended")) or "") if s.get("premiered") else "")
        out.setdefault("plot", clean(s.get("summary")))
        out.setdefault("genres", names(s.get("genres")))
        out.setdefault("runtime", s.get("averageRuntime") or s.get("runtime") or 0)
        out.setdefault("poster", (s.get("image") or {}).get("original") or "")
        if (s.get("rating") or {}).get("average"):
            if "rating" not in out:
                out.update(rating=str(s["rating"]["average"]), rated="TVmaze")
        out["network"] = (s.get("network") or s.get("webChannel") or {}).get("name") or ""
        out["status"] = s.get("status") or ""
        out["language"] = [s["language"]] if s.get("language") else []
        people = list(dict.fromkeys((c.get("person") or {}).get("name") or "" for c in cast))
        if [p for p in people if p]:
            out["cast"] = [p for p in people if p][:10]
            out["faces"] = {(c.get("person") or {}).get("name"): ((c.get("person") or {}).get("image") or {}).get("medium") for c in cast
                            if (c.get("person") or {}).get("name") in out["cast"] and ((c.get("person") or {}).get("image") or {}).get("medium")}
    out.pop("director", None)
    if out.get("writer"):
        out["creator"] = out.pop("writer")

    episodes = {}
    for e in listed:
        episodes[(e.get("season"), e.get("number"))] = {
            "season": e.get("season"), "number": e.get("number"), "name": e.get("name") or "", "aired": day(e.get("airdate")), "runtime": e.get("runtime") or 0,
            "plot": clean(e.get("summary")), "still": (e.get("image") or {}).get("original") or ""}
    for e in whole.get("videos") or []:
        key = (e.get("season"), e.get("episode") or e.get("number"))
        known = episodes.setdefault(key, {"season": key[0], "number": key[1], "name": e.get("name") or e.get("title") or "", "aired": day(e.get("released")), "runtime": 0,
                                          "plot": clean(e.get("overview") or e.get("description")), "still": ""})
        if not known["still"]:
            known["still"] = e.get("thumbnail") or ""
        if not known["plot"]:
            known["plot"] = clean(e.get("overview") or e.get("description"))
    season = v["season"]
    if v["anime"] and v["episode"] > 0 and (season, v["episode"]) not in episodes:
        # counted through all the seasons, as anime often is
        through = sorted(k for k in episodes if isinstance(k[0], int) and k[0] > 0 and k[1])
        if v["episode"] <= len(through):
            season = through[v["episode"] - 1][0]
            episodes[(season, v["episode"])] = episodes[through[v["episode"] - 1]]
    if v["episode"] > 0 and (season, v["episode"]) in episodes:
        out["episode"] = episodes[(season, v["episode"])]
    first, last = (1, 99) if v.get("whole") else (season, max(season, v.get("last") or 0))
    if last >= 0:
        listed = sorted(((k, e) for k, e in episodes.items() if isinstance(k[0], int) and first <= k[0] <= last and k[1]), key=lambda i: i[0])
        out["episodes"] = [{x: e[x] for x in ("season", "number", "name", "aired", "runtime")} for _, e in listed][:300]
    if EVERY:
        out["every"] = [{"season": k[0], "number": k[1], "name": e["name"]} for k, e in sorted(((k, e) for k, e in episodes.items() if isinstance(k[0], int) and isinstance(k[1], int) and k[1]), key=lambda i: i[0])][:2500]
    if not v.get("whole"):
        out["season"] = season
    return {k: x for k, x in out.items() if x not in ("", [], None, 0) or k == "season"}


def anime(v):
    body = {"query": "query($s:String){Page(perPage:6){media(search:$s,type:ANIME){title{romaji english native} synonyms seasonYear episodes duration "
                     "description(asHtml:false) genres averageScore status format coverImage{extraLarge large} bannerImage startDate{year month day} "
                     "studios(isMain:true){nodes{name}} staff(perPage:6){edges{role node{name{full}}}}}}}",
            "variables": {"s": v["title"]}}
    found = tried("https://graphql.anilist.co", body) or {}
    want = fold(v["title"])
    listed = []
    for m in (((found.get("data") or {}).get("Page") or {}).get("media")) or []:
        titles = [t for t in (m.get("title") or {}).values() if t]
        how = 0 if any(fold(t) == want for t in titles) else 1 if any(fold(t) == want for t in m.get("synonyms") or []) else 2 if any(alike(t, v["title"]) >= .75 for t in titles) else 9
        if how < 9:
            listed.append((how, len(listed), m))
    for _, _, m in sorted(listed, key=lambda i: i[:2]):
        if v["year"] and m.get("seasonYear") and abs(m["seasonYear"] - v["year"]) > 1:
            continue
        start = m.get("startDate") or {}
        staff = ((m.get("staff") or {}).get("edges")) or []
        director = [e["node"]["name"]["full"] for e in staff if (e.get("role") or "").lower() == "director"]
        out = {
            "kind": "movie" if m.get("format") == "MOVIE" else "show", "title": m["title"].get("english") or m["title"].get("romaji"), "original": m["title"].get("romaji") or "",
            "year": m.get("seasonYear") or start.get("year") or 0, "runtime": m.get("duration") or 0, "genres": names(m.get("genres")),
            "rating": "%.1f" % (m["averageScore"] / 10) if m.get("averageScore") else "", "rated": "AniList" if m.get("averageScore") else "", "plot": clean(m.get("description")), "director": director,
            "studio": [n["name"] for n in ((m.get("studios") or {}).get("nodes")) or []], "status": (m.get("status") or "").replace("_", " ").capitalize(),
            "poster": (m.get("coverImage") or {}).get("extraLarge") or "", "backdrop": m.get("bannerImage") or "", "language": ["Japanese"],
            "released": "%04d-%02d-%02d" % (start["year"], start["month"], start["day"]) if start.get("day") else "",
        }
        out["titles"] = list(dict.fromkeys(t for t in (m.get("title") or {}).values() if t and re.search(r"[A-Za-z]", t)))
        if v["episode"] > 0:
            out["episode"] = {"season": 0, "number": v["episode"], "name": ""}
        if out["original"] == out["title"]:
            out["original"] = ""
        return {k: x for k, x in out.items() if x not in ("", [], None, 0)}
    return None


def video(name, files):
    v = art.video_name(name)
    if not v:
        # the file may say more than the torrent
        v = next((x for x in (art.video_name(f.rsplit("/", 1)[-1]) for f in files if re.search(r"\.(mkv|mp4|avi|m4v|ts|m2ts|mov|wmv|webm)$", f, re.I)) if x), None)
    if not v:
        return None
    v = dict(v, whole=v["season"] == 1 and v["episode"] == 0 and not re.search(r"\bs0?1\b|season[ s]*0?1\b", spaced(name), re.I))
    several = re.search(r"\bs(?:easons?)?\s*0?(\d{1,2})\s*(?:-|\u2013|to|thru|through)\s*(?:s(?:eason)?)?\s*0?(\d{1,2})\b", spaced(name), re.I)
    if several and v["episode"] == 0 and int(several.group(2)) > int(several.group(1)):
        v.update(season=int(several.group(1)), last=int(several.group(2)), whole=False)
    if v["season"] < 0:
        return film(v)
    if not v["anime"]:
        found = show(v) or anime(v)
    else:
        # one knows who made it, the other the episodes, the cast and the artwork, though often under its English name
        with ThreadPoolExecutor(2) as pool:
            by_name = pool.submit(show, v)
            drawn = anime(v) or {}
            found = by_name.result()
        if drawn.get("kind") != "movie":
            found = found or next((s for s in (show(dict(v, title=t)) for t in drawn.get("titles") or [] if fold(t) != fold(v["title"])) if s), None)
            if found and drawn:
                # it knows every season by itself, and this may be another one
                isSame = abs((found.get("year") or 0) - (drawn.get("year") or 0)) <= 1
                found = dict({k: x for k, x in drawn.items() if isSame or k in ("studio", "language")}, **found)
            found = found or drawn
        else:
            acted = next((f for f in (film(dict(v, title=t, year=drawn.get("year") or v["year"])) for t in drawn.get("titles") or [] if drawn.get("year") or v["year"]) if f), None)
            found = dict({k: x for k, x in drawn.items() if not acted or k in ("studio", "original", "language")}, **(acted or {}))
        if found and found.get("original") == found.get("title"):
            found.pop("original", None)
    if found:
        found.pop("titles", None)
    return found or None


# ---- Music

def cover(address, side=1200):
    return re.sub(r"/\d+x\d+bb", "/%dx%dbb" % (side, side), address or "")


def tracks_of(found):
    songs = [r for r in found if r.get("wrapperType") == "track" and r.get("kind") == "song"]
    several = len({r.get("discNumber") for r in songs}) > 1
    return [{"number": r.get("trackNumber") or 0, "disc": r.get("discNumber") or 0 if several else 0, "name": r.get("trackName") or "", "length": (r.get("trackTimeMillis") or 0) // 1000,
             "artist": r.get("artistName") or ""} for r in songs]


def label_of(text):
    text = re.sub(r"^\s*(?:[\u2117\u00a9]|\([pc]\))?\s*(?:originally )?(?:recorded|released)?[\s\d,&-]*(?:originally )?(?:released )?[\s\d,&-]*", "", text or "", flags=re.I)
    licensed = re.search(r"\b(?:exclusive(?:ly)? licen[cs]e(?:d)?|licen[cs]ed exclusively|distributed by|marketed by)(?: to| by)?\s+(?!the\b)(.+)", text, re.I)
    text = licensed.group(1) if licensed else text
    return re.split(r",?\s+(?:an? )?(?:division|label|unit|imprint) of\b|\s+\(|;|\.\s", text, flags=re.I)[0].strip(" .,")


def itunes_album(r, songs=True):
    found = (tried("https://itunes.apple.com/lookup?entity=song&limit=200&id=%d" % r["collectionId"]) or {}).get("results") or [] if songs else []
    listed = tracks_of(found)
    for t in listed:        # only who else is on it
        t["artist"] = re.sub(r"^%s(?:\s*(?:,|&|\band\b|\bfeat\.?|\bft\.?|\bwith\b|\bx\b)\s*|$)" % re.escape(r.get("artistName") or "-"), "", t["artist"], flags=re.I).strip()
        if fold(t["artist"]) == fold(r.get("artistName") or ""):
            t["artist"] = ""
    return {k: x for k, x in {
        "kind": "album", "title": r.get("collectionName") or "", "artist": r.get("artistName") or "", "year": number(r.get("releaseDate")), "released": day(r.get("releaseDate")),
        "genres": names(r.get("primaryGenreName")), "label": label_of(r.get("copyright")), "count": r.get("trackCount") or len(listed), "tracks": listed,
        "length": sum(t["length"] for t in listed), "poster": cover(r.get("artworkUrl100")),
    }.items() if x not in ("", [], None, 0)}


def album(artist, title, year):
    various = fold(artist) in ("va", "various artists", "various")
    found = tried("https://itunes.apple.com/search?entity=album&limit=15&term=" + quote(fold(title if various else artist + " " + title))) or {}
    best = None
    for r in found.get("results") or []:
        score = alike(r.get("collectionName", ""), title)
        if score < .6 or not (various or alike(r.get("artistName", ""), artist) >= .5 or plain(artist) in plain(r.get("artistName", ""))):
            continue
        rank = (score, abs(number(r.get("releaseDate")) - year) <= 1 if year else False, -abs(len(r.get("collectionName", "")) - len(title)))
        if not best or rank > best[0]:
            best = (rank, r)
    if best:
        out = itunes_album(best[1])
        if year and abs(out.get("year", year) - year) > 1:
            out["year"] = year      # a reissue has the year it was put out again
            out.pop("released", None)
        return out
    found = tried("https://api.deezer.com/search/album?limit=10&q=" + quote(title if various else artist + " " + title)) or {}
    for r in found.get("data") or []:
        if alike(r.get("title", ""), title) >= .6 and (various or alike((r.get("artist") or {}).get("name", ""), artist) >= .5):
            a = tried("https://api.deezer.com/album/%d" % r["id"]) or r
            listed = [{"number": i + 1, "disc": 0, "name": t.get("title") or "", "length": t.get("duration") or 0, "artist": ""} for i, t in enumerate((a.get("tracks") or {}).get("data") or [])]
            return {k: x for k, x in {
                "kind": "album", "title": a.get("title") or "", "artist": (a.get("artist") or {}).get("name") or "", "year": number(a.get("release_date")), "released": day(a.get("release_date")),
                "genres": [g["name"] for g in (a.get("genres") or {}).get("data") or []], "label": a.get("label") or "", "count": a.get("nb_tracks") or 0, "tracks": listed,
                "length": a.get("duration") or 0, "poster": a.get("cover_xl") or a.get("cover_big") or "",
            }.items() if x not in ("", [], None, 0)}
    return None


def song(artist, title):
    found = tried("https://itunes.apple.com/search?entity=song&limit=10&term=" + quote(fold(artist + " " + title))) or {}
    for r in found.get("results") or []:
        if alike(r.get("trackName", ""), title) >= .75 and (not artist or alike(r.get("artistName", ""), artist) >= .5 or plain(artist) in plain(r.get("artistName", ""))):
            return {k: x for k, x in {
                "kind": "song", "title": r.get("trackName") or "", "artist": r.get("artistName") or "", "album": r.get("collectionName") or "", "year": number(r.get("releaseDate")),
                "released": day(r.get("releaseDate")), "genres": names(r.get("primaryGenreName")), "track": r.get("trackNumber") or 0, "count": r.get("trackCount") or 0,
                "length": (r.get("trackTimeMillis") or 0) // 1000, "poster": cover(r.get("artworkUrl100")),
            }.items() if x not in ("", [], None, 0)}
    return None


def artist_of(artist):
    found = tried("https://api.deezer.com/search/artist?limit=3&q=" + quote(artist)) or {}
    for a in found.get("data") or []:
        if plain(a.get("name", "")) == plain(artist):
            out = {"kind": "artist", "title": a["name"], "artist": a["name"], "count": a.get("nb_album") or 0}
            if "/artist//" not in (a.get("picture_xl") or "/artist//"):
                out["poster"] = a["picture_xl"]
            return out
    return None


def music(name, files):
    sounds = [f for f in files if re.search(r"\.(mp3|flac|m4a|ogg|opus|aac|wav|wma|ape|aiff|dsf|wv)$", f, re.I)]
    artist, title, year = art.album_name(name)
    if len(sounds) == 1 and not re.search(r"\b(?:album|ep|lp|full album)\b", spaced(name), re.I):
        stem = re.sub(r"\.\w+$", "", sounds[0].rsplit("/", 1)[-1])
        a, t, _ = art.album_name(re.sub(r"^\s*\d{1,3}[\s.\-_]+", "", stem))
        found = song(a if t else artist, t or a)
        if found:
            return found
    if artist and title:
        found = album(artist, title, year) or album(title, artist, year)        # "Kind of Blue - Miles Davis"
        if found:
            return found
    if artist and re.search(r"\bdiscography\b|\bcollection\b|\banthology\b", spaced(name), re.I) or artist and not title:
        return artist_of(re.sub(r"\s*\b(?:discography|collection|anthology)\b.*$", "", artist, flags=re.I))
    return None


# ---- Audiobooks and books

NOISE = r"\b(?:audio ?books?|unabridged|abridged|audible|m4b|mp3|m4a|flac|\d+ ?kbps|\d+k|epub|mobi|azw3?|pdf|djvu|cbr|cbz|e-?books?|retail|fiction|nonfiction|non-fiction|" \
        r"true epub|scan|illustrated|\d+(?:st|nd|rd|th) ed(?:ition)?)\b"


def book_name(name):
    """(author, title, year, narrator); author and title may be the other way round."""
    n = re.sub(r"[\u2013\u2014]", "-", spaced(name))
    narrator = re.search(r"\b(?:narrated|read) by ([\w .'-]+?)(?=\s*[\])\-,]|\s*$)", n, re.I)
    years = re.findall(r"(?<!\d)(1[89]\d\d|20[0-4]\d)(?!\d)", n)
    n = re.sub(r"[\[({][^\])}]*[\])}]", " ", n)
    n = re.sub(NOISE + r".*$", "", n, flags=re.I) if re.search(r"\w.*" + NOISE, n, re.I) else n
    n = re.sub(r"\b(?:narrated|read) by .*$", "", n, flags=re.I)
    by = re.match(r"^\s*(.+?)\s+by\s+([A-Z][\w.'-]*(?:\s+[\w.'-]+){0,4})\s*$", n.strip(" -,."))
    if by:
        return by.group(2), by.group(1), int(years[0]) if years else 0, narrator.group(1) if narrator else ""
    parts = [p.strip(" -,.") for p in re.split(r"\s+-\s+", n) if p.strip(" -,.")]
    parts = [p for p in parts if not re.fullmatch(r"(?:1[89]|20)\d\d", p)] or parts
    author = parts[0] if len(parts) > 1 else ""
    title = parts[-1] if parts else ""
    return author, title, int(years[0]) if years else 0, narrator.group(1) if narrator else ""


def share(a, b):
    """How much of the shorter one is in the longer one: titles of books come with and without their second half."""
    small = {"the", "a", "an", "of", "and", "book"}
    x, y = (set(fold(t).split()) - small for t in (a, b))
    return len(x & y) / min(len(x), len(y)) if x and y else 0


def blurb(text):
    """Without what a publisher shouts in front: "#1 NEW YORK TIMES BESTSELLER \u2022 ..."."""
    return re.sub(r"^(?:[#\d\W]*(?:[A-Z][A-Z\u2019'&.\-]+[\s,!\u2022|:]+){3,}(?:[\u2022|:\u2014\-]+\s*)?)+(?=[A-Z\u201c\"][a-z\u2019']|[AI] )", "", text).strip() or text


def audiobook(name, files):
    author, title, year, _ = book_name(name)
    if not title:
        return None
    parts = "contributors,product_desc,product_attrs,series,media,rating,category_ladders"
    found = tried("https://api.audible.com/1.0/catalog/products?num_results=10&products_sort_by=Relevance&image_sizes=1024&keywords=%s&response_groups=%s" %
                  (quote((author + " " + title).strip()), parts)) or {}
    best = None
    for p in found.get("products") or []:
        authors = names([a.get("name") for a in p.get("authors") or []])
        whole = "%s %s" % (p.get("title") or "", p.get("subtitle") or "")
        for a, t in ((author, title), (title, author)):
            if not t or a and not any(share(a, x) >= .99 or alike(a, x) >= .5 for x in authors):
                continue
            fit = max(alike(p.get("title") or "", t), .9 * share(whole, t))
            if fit < .6 or not a and fit < .85:
                continue
            rank = (fit, (p.get("language") or "") == "english", (p.get("format_type") or "") == "unabridged")
            if not best or rank > best[0]:
                best = (rank, p, authors)
    if best:
        p, authors = best[1], best[2]
        series = next((s for s in p.get("series") or [] if s.get("sequence")), (p.get("series") or [None])[0])
        genres = list(dict.fromkeys(l["ladder"][-1]["name"] for l in p.get("category_ladders") or [] if l.get("ladder")))
        images = p.get("product_images") or {}
        stars = ((p.get("rating") or {}).get("overall_distribution") or {}).get("display_average_rating")
        return {k: x for k, x in {
            "kind": "audiobook", "title": p.get("title") or "", "subtitle": p.get("subtitle") or "", "author": authors, "narrator": names([n.get("name") for n in p.get("narrators") or []]),
            "series": series["title"] if series else "", "part": (series or {}).get("sequence") or "", "length": (p.get("runtime_length_min") or 0) * 60, "publisher": p.get("publisher_name") or "",
            "released": day(p.get("release_date")), "year": number(p.get("release_date")), "language": names((p.get("language") or "").capitalize()), "genres": genres[:3],
            "rating": str(stars or ""), "plot": blurb(clean(p.get("publisher_summary") or p.get("merchandising_summary"))), "poster": images.get("1024") or next(iter(images.values()), ""),
        }.items() if x not in ("", [], None, 0)}
    out = book(name, files)
    return dict(out, kind="audiobook") if out else None


# what readers call it, out of everything a library writes down about a book
SHELVES = (("science.?fiction", "Sci-Fi"), ("fantasy", "Fantasy"), ("horror", "Horror"), ("thriller|suspense", "Thriller"), ("detective|mystery|crime", "Mystery"), ("romance|love stories", "Romance"),
           ("historical fiction", "Historical Fiction"), ("dystopia", "Dystopian"), ("classic", "Classic"), ("comic|graphic novel", "Comics"), ("poetry", "Poetry"), ("drama|plays", "Drama"),
           ("young adult", "Young Adult"), ("juvenile|children", "Children's"), ("autobiograph|memoir", "Memoir"), ("biograph", "Biography"), ("cook", "Cooking"), ("philosoph", "Philosophy"),
           ("psycholog", "Psychology"), ("self.?help|success", "Self-Help"), ("business|management|econom", "Business"), ("computer|programming|software", "Computers"), ("mathemat", "Math"),
           ("physics|biology|chemistry|astronom|^science", "Science"), ("religio|bible|christian|islam|buddh", "Religion"), ("travel", "Travel"), ("politic", "Politics"), ("history", "History"), ("^art|photograph", "Art"))


def genres_of(subjects, most=2):
    out = []
    for text in (subjects or [])[:40]:
        for words, label in SHELVES:
            if label not in out and re.search(words, text, re.I):
                out.append(label)
                break
    return out[:most]


def fits(author, title, names_of, found):
    """How well a book that was found is the one that's meant; 0: it isn't."""
    if author and not any(share(author, x) >= .99 or alike(author, x) >= .5 for x in names_of):
        return 0
    fit = max(alike(found, title), .9 * share(found, title))
    return fit if fit >= (.6 if author else .85) else 0


def in_shop(author, title):
    """Apple Books: quick, with a description and a good cover, but with the day this edition came out."""
    best = None
    for a, t in dict.fromkeys(((author, title), (title, author))):
        if not t:
            continue
        found = tried("https://itunes.apple.com/search?entity=ebook&limit=10&term=" + quote(fold(a + " " + t))) or {}
        for r in found.get("results") or []:
            fit = fits(a, t, [r.get("artistName") or ""], re.sub(r"\s*\([^)]*\)", "", r.get("trackName") or ""))
            if fit and (not best or fit > best[0]):
                best = (fit, r)
        if best:
            break
    if not best:
        return {}
    r = best[1]
    text = r.get("description") or ""
    rest = re.sub(r"^(?:\s*<b>.*?</b>\s*(?:<br\s*/?>\s*)*)+", "", text, flags=re.S | re.I)      # what's in bold in front is praise
    return {"title": re.sub(r"\s*\((?:movie|tv|media) tie-in[^)]*\)", "", r.get("trackName") or "", flags=re.I), "author": names(re.split(r"\s*(?:,|&)\s+", r.get("artistName") or "")),
            "edition": number(r.get("releaseDate")), "genres": genres_of(r.get("genres")), "rating": "%.1f" % r["averageUserRating"] if r.get("averageUserRating") else "",
            "plot": blurb(clean(rest if len(clean(rest)) > 120 else text)), "poster": cover(r.get("artworkUrl100"))}


def in_library(author, title):
    """Open Library: knows when a book first came out and how long it is, but can take its time."""
    fields = "key,title,subtitle,author_name,first_publish_year,number_of_pages_median,publisher,subject,ratings_average,cover_i,language"
    for a, t in dict.fromkeys(((author, title), (title, author), ("", title))):
        if not t:
            continue
        found = tried("https://openlibrary.org/search.json?limit=8&fields=%s&title=%s%s" % (fields, quote(t), "&author=" + quote(a) if a else "")) or {}
        for d in found.get("docs") or []:
            if fits(a, t, d.get("author_name") or [], d.get("title") or ""):
                return {"key": d.get("key") or "", "title": d.get("title") or "", "subtitle": d.get("subtitle") or "", "author": names(d.get("author_name"))[:4], "year": d.get("first_publish_year") or 0,
                        "pages": d.get("number_of_pages_median") or 0, "publisher": (d.get("publisher") or [""])[0] if len(d.get("publisher") or []) == 1 else "", "genres": genres_of(d.get("subject")),
                        "rating": "%.1f" % d["ratings_average"] if d.get("ratings_average") else "", "poster": "https://covers.openlibrary.org/b/id/%d-L.jpg" % d["cover_i"] if d.get("cover_i") else ""}
    return {}


def book(name, files):
    author, title, year, _ = book_name(name)
    if not title:
        return None
    pool = ThreadPoolExecutor(2)
    shop, library = pool.submit(in_shop, author, title), pool.submit(in_library, author, title)
    pool.shutdown(wait=False)
    s = shop.result()
    try:
        d = library.result(timeout=12 if s else 40)
    except Exception:  # noqa: BLE001
        d = {}
    if not s and not d:
        return None
    if not s and d.get("key"):
        work = tried("https://openlibrary.org%s.json" % d["key"]) or {}
        plot = work.get("description") or ""
        s = {"plot": clean(re.split(r"\n\s*(?:-{3,}|\(\[source)", plot if isinstance(plot, str) else plot.get("value") or "")[0])}
    out = dict({k: x for k, x in d.items() if x and k != "key"}, **{k: x for k, x in s.items() if x and k != "edition"})
    out["year"] = d.get("year") or year or s.get("edition") or 0
    return {k: x for k, x in dict(out, kind="book").items() if x not in ("", [], None, 0)}


# ---- Games

def game_name(name):
    n = spaced(name)
    n = re.sub(r"[\[({][^\])}]*[\])}]", " ", n)
    n = re.split(r"\s+-\s*(?:%s)\b|-(?:%s)$" % (REPACKERS, REPACKERS), n, flags=re.I)[0]
    n = re.sub(r"\s*\b(?:v ?\d[\w.]*|build \d+|update \d+|repack|multi ?\d*|\+ .*|dlcs?|goty|complete|gog|x64|win(?:dows)?|mac(?:os)?|linux|nsp|xci|switch|ps[345]|xbox|early access|%s)\b.*$" % REPACKERS, "", n, flags=re.I)
    return n.strip(" -+,.")


def game(name, files):
    title = game_name(name)
    if not fold(title):
        return None
    found = tried("https://store.steampowered.com/api/storesearch/?cc=us&l=en&term=" + quote(title)) or {}
    want = fold(title)
    fits = [i for i in found.get("items") or [] if fold(re.sub(r"[\u2122\u00ae]", "", i.get("name") or "")) == want] or \
        [i for i in found.get("items") or [] if alike(re.sub(r"[\u2122\u00ae]", "", i.get("name") or ""), title) >= .8]
    for i in fits[:2]:
        d = ((tried("https://store.steampowered.com/api/appdetails?l=en&appids=%d" % i["id"]) or {}).get(str(i["id"])) or {}).get("data") or {}
        if d.get("type") != "game":
            continue
        systems = [label for key, label in (("windows", "Windows"), ("mac", "Mac"), ("linux", "Linux")) if (d.get("platforms") or {}).get(key)]
        return {k: x for k, x in {
            "kind": "game", "title": re.sub(r"[\u2122\u00ae]", "", d.get("name") or ""), "developer": names(d.get("developers")), "publisher": ", ".join(names(d.get("publishers"))),
            "year": number(re.search(r"\d{4}", (d.get("release_date") or {}).get("date") or "0").group(0) if re.search(r"\d{4}", (d.get("release_date") or {}).get("date") or "") else 0),
            "out": (d.get("release_date") or {}).get("date") or "", "genres": [g["description"] for g in d.get("genres") or []][:4], "score": (d.get("metacritic") or {}).get("score") or 0,
            "platforms": systems, "plot": clean(d.get("short_description")), "poster": "https://shared.akamai.steamstatic.com/store_item_assets/steam/apps/%d/library_600x900.jpg" % i["id"],
            "backdrop": (d.get("screenshots") or [{}])[0].get("path_full") or d.get("header_image") or "", "wide": d.get("header_image") or "",
        }.items() if x not in ("", [], None, 0)}
    return None


def works(name):
    """The films and shows somebody had a part in, or a studio made. The best known come first."""
    want = fold(name)
    if not want:
        return []

    def listed(catalog):
        return (tried("https://v3-cinemeta.strem.io/catalog/%s/top/search=%s.json" % (catalog, quote(name, safe=""))) or {}).get("metas") or []

    with ThreadPoolExecutor(2) as pool:
        films, shows = pool.map(listed, ("movie", "series"))
    found = []
    for kind, all_, weight in (("movie", films, 1), ("show", shows, 1.6)):
        for i, m in enumerate(all_):
            year = number(m.get("releaseInfo") or m.get("year"))
            title = html.unescape(m.get("name") or "")
            # one that's still to come has nothing to find, and one with the name in its title is about them, not by them
            if not title or not 1880 < year <= time.localtime().tm_year or want in fold(title):
                continue
            found.append((i * weight, {"title": title, "year": year, "kind": kind, "imdb": m.get("imdb_id") or "",
                                       "poster": (m.get("poster") or "").replace("/poster/small/", "/poster/medium/")}))
    return [w for _, w in sorted(found, key=lambda f: f[0])]


def about(name, files=(), kind=""):
    """What's quick to have. When lacks_more() says so, with_more() has the rest."""
    if art.private(name):
        return None
    files = [f for f in files if isinstance(f, str)]
    what = kind_of(name, files, kind)
    find = {"video": video, "music": music, "audiobook": audiobook, "book": book, "game": game}.get(what)
    before = art.UNREACHED[0]
    found = find(name, files) if find else None
    if find and not found and art.UNREACHED[0] > before:
        raise RuntimeError("some services couldn't be reached")      # so it's asked again another time
    return found


if __name__ == "__main__":
    import sys
    it = about(sys.argv[1], sys.argv[3:], sys.argv[2] if len(sys.argv) > 2 else "")
    print(json.dumps(with_more(it) if lacks_more(it) else it, ensure_ascii=False, indent=1))
