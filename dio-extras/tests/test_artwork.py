#!/usr/bin/env python3
"""What dio_artwork.py makes of release names, and which answers it accepts. Nothing here goes online.
   python3 dio-extras/tests/test_artwork.py"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../src/searchengine/nova3"))
import dio_artwork as a  # noqa: E402

bad = 0


def check(name, got, want):
    global bad
    if got != want:
        bad += 1
        print("BAD  %s\n     got  %s\n     want %s" % (name, got, want))
    else:
        print("ok   " + name)


for name, want in {
    "Dune.Part.Two.2024.2160p.UHD.BluRay.REMUX.DV.HDR10.HEVC.TrueHD.7.1.Atmos-FGT": ("Dune Part Two", 2024, -1, 0),
    "2001.A.Space.Odyssey.1968.2160p.UHD.BluRay.x265-GRP": ("2001 A Space Odyssey", 1968, -1, 0),
    "Blade Runner 2049 (2017) 1080p BluRay x264": ("Blade Runner 2049", 2017, -1, 0),
    "1917.2019.1080p.WEB-DL.mkv": ("1917", 2019, -1, 0),
    "Mr. Smith Goes to Washington (1939) 1080p BluRay": ("Mr. Smith Goes to Washington", 1939, -1, 0),
    "The Lord of the Rings The Fellowship of the Ring EXTENDED 2001 2160p BluRay REMUX": ("The Lord of the Rings The Fellowship of the Ring", 2001, -1, 0),
    "\u0411\u0440\u0430\u0442 / Brother (1997) BDRemux 1080p": ("Brother", 1997, -1, 0),
    "Game.of.Thrones.S01.2160p.UHD.BluRay.x265-SCOTLUHD": ("Game of Thrones", 0, 1, 0),
    "The.Office.US.S02E04.720p.WEB-DL": ("The Office US", 0, 2, 4),
    "Ghosts (2021) - S03E10 - Isaac's Book (1080p WEB-DL)": ("Ghosts", 2021, 3, 10),
    "Friends 1x07 The One with the Blackout": ("Friends", 0, 1, 7),
    "Severance Season 2 Complete 2160p WEB": ("Severance", 0, 2, 0),
    "[ www.site.org ] - Some.Show.S01E01.1080p": ("Some Show", 0, 1, 1),
    "[SubsPlease] Sousou no Frieren - 12 (1080p) [ABCD1234].mkv": ("Sousou no Frieren", 0, 1, 12),
    "Dragon Ball Z Complete Series 1080p BluRay x265": ("Dragon Ball Z", 0, 1, 0),
    "Seinfeld (1989) - The Complete Series - 1080p WEB-DL": ("Seinfeld", 1989, 1, 0),
    "The Godfather Trilogy (1972-1990) 2160p UHD BluRay": ("The Godfather", 1972, -1, 0),
    "Harry Potter Complete Collection 2001-2011 1080p": ("Harry Potter", 2001, -1, 0),
    "[Judas] Cowboy Bebop (Season 1) [BD 1080p][HEVC x265 10bit]": ("Cowboy Bebop", 0, 1, 0),
    "Big Buck Bunny [1080p] [Netherlands, 2008, cartoon, BDRemux]": ("Big Buck Bunny", 2008, -1, 0),
    "Big Buck Bunny [2008, comedy, animation, short, BDRip]": ("Big Buck Bunny", 2008, -1, 0),
    "Blade Runner 1080p BluRay x264 (1982)": ("Blade Runner", 1982, -1, 0),
}.items():
    v = a.video_name(name) or {}
    check(name[:60], (v.get("title"), v.get("year"), v.get("season"), v.get("episode")), want)
check("no year, no episode", a.video_name("Ubuntu Desktop amd64"), None)

for name, want in {
    "Miles Davis - Kind of Blue (1959) [FLAC 24-192]": ("Miles Davis", "Kind of Blue", 1959),
    "Miles_Davis-Kind_Of_Blue-Remastered-CD-FLAC-1997-GRP": ("Miles Davis", "Kind Of Blue", 1997),
    "Pink Floyd - The Dark Side of the Moon [50th Anniversary Edition] (2023) FLAC": ("Pink Floyd", "The Dark Side of the Moon", 2023),
    "Kendrick Lamar \u2013 GNX (2024) Mp3 320kbps [PMEDIA] \u2b50\ufe0f": ("Kendrick Lamar", "GNX", 2024),
    "(Jazz) [CD] Miles Davis - Kind of Blue - 1959, FLAC (tracks+.cue), lossless": ("Miles Davis", "Kind of Blue", 1959),
    "Radiohead - Discography 1993-2016 [FLAC]": ("Radiohead", "", 2016),
    "Taylor Swift - 1989 (Taylor's Version) [2023] MP3 320": ("Taylor Swift", "1989 (Taylor's Version)", 2023),
}.items():
    check(name[:60], a.album_name(name), want)

check("adult releases aren't looked up", [a.private(n) for n in ("SomeStudio.24.01.15.Some.Name.XXX.1080p", "Some Studio - 24.01.15 - Name", "Dune.2021.1080p", "Miles Davis - Kind of Blue")], [True, True, False, False])

answers = {}
a.ask = lambda url, body=None: next((v for k, v in answers.items() if k in url), {})
answers["cinemeta"] = {"metas": [{"name": "Dune", "releaseInfo": "1984", "poster": "https://p.example/1984"}, {"name": "Dune", "releaseInfo": "2021", "poster": "https://p.example/2021"}, {"name": "Dune Drifter", "releaseInfo": "2020", "poster": "https://p.example/no"}]}
check("the right Dune", a.match("Dune.2021.2160p.WEB-DL")["picture"], "https://p.example/2021")
check("a film nobody knows", a.match("Dune.1999.2160p.WEB-DL"), None)
answers["search/shows"] = [{"show": {"id": 1, "name": "The Office", "premiered": "2001-07-09", "network": {"country": {"code": "GB"}}, "image": {"original": "https://t.example/gb"}}},
                           {"show": {"id": 2, "name": "The Office", "premiered": "2005-03-24", "network": {"country": {"code": "US"}}, "image": {"original": "https://t.example/us"}}}]
answers["shows/2/episodebynumber"] = {"name": "The Fire", "image": {"original": "https://t.example/fire"}}
check("the episode's own still", a.match("The.Office.US.S02E04.720p.WEB-DL")["picture"], "https://t.example/fire")
check("a season has no still", a.match("The.Office.US.S02.720p.WEB-DL")["picture"], "https://t.example/us")
answers["itunes"] = {"results": [{"artistName": "Tribute Band", "collectionName": "Kind of Blue", "artworkUrl100": "https://i.example/no/100x100bb.jpg"},
                                 {"artistName": "Miles Davis", "collectionName": "Kind of Blue (Legacy Edition)", "releaseDate": "1959-08-17", "artworkUrl100": "https://i.example/yes/100x100bb.jpg"}]}
check("the album, not the tribute", a.match("Miles Davis - Kind of Blue (1959) [FLAC]", True)["picture"], "https://i.example/yes/600x600bb.jpg")
check("another album by them", a.match("Miles Davis - Bitches Brew (1970) [FLAC]", True), None)
answers["itunes"] = {"results": [{"artistName": "Hamilton Tribute", "collectionName": "Songs of Hamilton", "artworkUrl100": "https://i.example/no/100x100bb.jpg"},
                                 {"artistName": "Lin-Manuel Miranda", "collectionName": "Hamilton: An American Musical (Original Broadway Cast Recording)", "releaseDate": "2015-09-25", "artworkUrl100": "https://i.example/ham/100x100bb.jpg"}]}
check("a cast recording", (a.match("Hamilton (Original Broadway Cast Recording) [2015] FLAC", True) or {}).get("picture"), "https://i.example/ham/600x600bb.jpg")
answers["itunes"] = {"results": [{"artistName": "Hans Zimmer", "collectionName": "Interstellar (Original Motion Picture Soundtrack)", "releaseDate": "2014-11-18", "artworkUrl100": "https://i.example/int/100x100bb.jpg"}]}
check("a soundtrack", (a.match("Hans Zimmer - Interstellar (Original Motion Picture Soundtrack) (2014) [FLAC]", True) or {}).get("picture"), "https://i.example/int/600x600bb.jpg")
check("software", a.match("ubuntu-24.04.1-desktop-amd64.iso"), None)
print("%d BAD" % bad)
sys.exit(1 if bad else 0)
