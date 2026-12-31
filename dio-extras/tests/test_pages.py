#!/usr/bin/env python3
"""The pictures dio_details.py finds on torrent pages. One shape per site, cut down from how each one writes its page.
   python3 dio-extras/tests/test_pages.py"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "../../src/searchengine/nova3"))
import dio_details as d  # noqa: E402

bad = 0


def check(name, got, want):
    global bad
    if got != want:
        bad += 1
        print("BAD  %s\n     got  %s\n     want %s" % (name, got, want))
    else:
        print("ok   " + name)


# 1337x: pictures load late, the real address is in data-original; the small one links to the host's page
page = "https://1337x.to/torrent/1/Some-Film-2020/"
check("1337x", d.pictures(page, '''
<html><body><header><img src="/images/logo.svg"></header><div class="torrent-image-wrap"><div class="torrent-image"><img src="//cdn.example.org/poster/abc.jpg" alt="x"></div></div>
<ul class="list"><li><img src="/images/flags/us.png"></li></ul>
<div role="tabpanel" class="tab-pane active" id="description"><p class="align-center">
<a href="http://imgtraffic.com/i-1/2020/06/19/5eec.jpeg.html" target="_blank" rel="nofollow"><img src="/images/profile-load.svg" data-original="https://imgtraffic.com/1s/2020/06/19/5eec.jpeg" alt="" class="img-responsive descrimg lazy" /></a>
<img class="img-responsive descrimg lazy" data-original="https://i.imgur.com/AbCdEfGl.jpg" src="/images/profile-load.svg">
<img src="https://1337x.to/images/smilies/smile.gif"></p></div>
<div id="comments"><img data-original="https://i.imgur.com/ZZZZZZZ.jpg"></div></body></html>'''), [
    ["https://imgtraffic.com/1s/2020/06/19/5eec.jpeg", "https://imgtraffic.com/1/2020/06/19/5eec.jpeg", "http://imgtraffic.com/i-1/2020/06/19/5eec.jpeg.html"],
    ["https://i.imgur.com/AbCdEfGl.jpg", "https://i.imgur.com/AbCdEfG.jpg", ""]])

# ext.to: one cover next to the name, and a stand-in when there is none
ext = '''<div class="row pt-3"><div class="col-lg-1"><img class="detail-torrent-image" src="%s" alt="x"/></div></div>
<img src="/static/img/source/1337x.png" alt="1337x.to" /><div id="torrent_description"><img src="/static/img/ext.png"></div>'''
check("ext.to", d.pictures("https://ext.to/some-film-123/", ext % "https://image.example.org/t/p/w300/abc.jpg"), [["https://image.example.org/t/p/w300/abc.jpg", "", ""]])
check("ext.to without a cover", d.pictures("https://ext.to/some-film-123/", ext % "/static/img/no-torrent-image.png"), [])

# RuTracker: pictures are written by script from <var>; only the first post is the release
ru = '''<table class="topic"><tbody id="post_1"><tr><td class="poster_info"><img src="https://static.rutracker.cc/avatars/1.png"></td><td><div class="post_wrap"><div class="post_body" id="p-1">
<var class="postImg postImgAligned img-right" title="https://i5.imageban.ru/out/2024/01/02/cover1.jpg">&#10;</var>
<div class="sp-wrap"><div class="sp-body"><a href="https://imageban.ru/show/2024/01/02/aaa111/png" class="postLink"><var class="postImg" title="https://i5.imageban.ru/thumbs/2024.01.02/aaa111.png">&#10;</var></a>
<a href="https://fastpic.org/view/123/2024/0102/_bbb222.png.html" class="postLink"><var class="postImg" title="https://i123.fastpic.org/thumb/2024/0102/22/_bbb222.jpeg">&#10;</var></a></div></div>
<a class="postLink" href="viewtopic.php?t=555"><var class="postImg" title="https://i5.imageban.ru/out/2020/01/01/other.jpg">&#10;</var></a>
</div></div></td></tr></tbody><tbody id="post_2"><tr><td><div class="post_body" id="p-2"><var class="postImg" title="https://i5.imageban.ru/out/2024/01/02/reply.jpg">&#10;</var></div></td></tr></tbody></table>'''
check("RuTracker", d.pictures("https://rutracker.org/forum/viewtopic.php?t=6", ru), [
    ["https://i5.imageban.ru/out/2024/01/02/cover1.jpg", "", ""],
    ["https://i5.imageban.ru/thumbs/2024.01.02/aaa111.png", "https://i5.imageban.ru/out/2024/01/02/aaa111.png", "https://imageban.ru/show/2024/01/02/aaa111/png"],
    ["https://i123.fastpic.org/thumb/2024/0102/22/_bbb222.jpeg", "", "https://fastpic.org/view/123/2024/0102/_bbb222.png.html"]])

# Nyaa: the description is Markdown, written as plain text in the page
check("Nyaa", d.pictures("https://nyaa.si/view/1", '''<div class="panel"><img src="/static/img/avatar/default.png"></div>
<div markdown-text class="panel-body" id="torrent-description">**Release** &#10;[![shot](https://i.ibb.co/aa/one.th.png)](https://ibb.co/aa)&#10;![two](https://files.example.org/two.jpg &#34;title&#34;)&#10;
https://i.slow.pics/three.webp &#10;[our server](https://discord.gg/x) ![](https://files.example.org/discord-banner.png)</div>
<div id="comments"><div class="panel">![](https://files.example.org/comment.jpg)</div></div>'''), [
    ["https://i.ibb.co/aa/one.th.png", "https://i.ibb.co/aa/one.png", "https://ibb.co/aa"],
    ["https://files.example.org/two.jpg", "", ""], ["https://i.slow.pics/three.webp", "", ""]])

# FitGirl: a cover that links to another site, screenshots, and the site's own counters and buttons
check("FitGirl", d.pictures("https://fitgirl-repacks.site/some-game/", '''<div class="entry-content"><p><a target="_blank" href="https://en.riotpixels.com/games/some-game/"><img decoding="async" class="alignleft" width="150" src="https://i3.imageban.ru/out/2026/12/29/5dd0.jpg" /></a></p>
<img decoding="async" src="https://torrent-stats.info/2999/ec2e.png" style="display:block">
<img decoding="async" width="178" height="100" border="0" src="http://s01.riotpixels.net/data/6a/66/6a66.jpg.240p.jpg">
<img src="http://fitgirl-repacks.site/wp-content/uploads/2016/08/cropped-icon-192x192.jpg" width="64" height="64"></div>
<div class="widget-area"><a href="https://fitgirl-repacks.site/donations/"><img src="https://fitgirl-repacks.site/wp-content/uploads/2024/05/support2.jpg" width="229" height="154"></a></div>'''), [
    ["https://i3.imageban.ru/out/2026/12/29/5dd0.jpg", "", "https://en.riotpixels.com/games/some-game/"],
    ["http://s01.riotpixels.net/data/6a/66/6a66.jpg.240p.jpg", "http://s01.riotpixels.net/data/6a/66/6a66.jpg", ""]])

# YTS: other films' covers are links to their own pages
check("YTS", d.pictures("https://yts.pw/movies/one-2025", '''<img src="https://yts.pw/assets/images/website/ajax-spinner.gif" alt="loading" />
<div id="movie-poster"><img class="img-responsive" itemprop="image" src="https://img.yts.pw/assets/images/movies/one_2025/medium-cover.jpg" /></div>
<div id="movie-related"><a href="https://yts.pw/movies/two-2010" title="Two"><img src="https://img.yts.pw/assets/images/movies/Two_2010/medium-cover.jpg"></a></div>
<div id="screenshots"><div class="screenshot"><a class="screenshot-group" href="https://img.yts.pw/assets/images/movies/one_2025/large-screenshot1.jpg"><img src="https://img.yts.pw/assets/images/movies/one_2025/medium-screenshot1.jpg"></a></div>
<div class="screenshot"><img src="https://img.yts.pw/assets/images/movies/one_2025/medium-screenshot2.jpg"></div></div>'''), [
    ["https://img.yts.pw/assets/images/movies/one_2025/medium-cover.jpg", "https://img.yts.pw/assets/images/movies/one_2025/large-cover.jpg", ""],
    ["https://img.yts.pw/assets/images/movies/one_2025/medium-screenshot1.jpg", "https://img.yts.pw/assets/images/movies/one_2025/large-screenshot1.jpg", ""],
    ["https://img.yts.pw/assets/images/movies/one_2025/medium-screenshot2.jpg", "https://img.yts.pw/assets/images/movies/one_2025/large-screenshot2.jpg", ""]])

# Internet Archive: a list of files
archive = "https://archive.org/metadata/film1"
check("Archive film", d.pictures(archive, json.dumps({"files": [{"name": "film.mp4", "source": "original"}, {"name": "__ia_thumb.jpg", "format": "Item Tile"}] +
      [{"name": "film1.thumbs/film_%06d.jpg" % i, "format": "Thumbnail"} for i in range(1, 25)]}))[::11], [
    ["https://archive.org/download/film1/film1.thumbs/film_000001.jpg"] * 2 + [""], ["https://archive.org/download/film1/film1.thumbs/film_000024.jpg"] * 2 + [""]])
check("Archive album", d.pictures(archive, json.dumps({"files": [{"name": "01 a.flac"}, {"name": "back.jpg", "format": "JPEG", "source": "original"}, {"name": "back_thumb.jpg", "format": "JPEG Thumb"},
      {"name": "a cover.jpg", "format": "JPEG", "source": "original"}]})), [
    ["https://archive.org/download/film1/a%20cover.jpg"] * 2 + [""], ["https://archive.org/download/film1/back_thumb.jpg", "https://archive.org/download/film1/back.jpg", ""]])

# Pirate Bay: plain text from its API
check("Pirate Bay", d.pictures("https://apibay.org/t.php?id=1", json.dumps({"descr": "Shots:\nhttps://i.imgur.com/AbCdEfG.png\n[img]https://pics.example.org/2.jpg[/img]\nhttps://www.imdb.com/title/tt1/"})), [
    ["https://pics.example.org/2.jpg", "", ""], ["https://i.imgur.com/AbCdEfG.png", "", ""]])

# EZTV: one shot, linked to its big version
check("EZTV", d.pictures("https://eztvx.to/ep/1/some-show/", '''<a href="/shows/9/some-show/"><img src="/ezimg/show/small/9.jpg"></a><table><tr><td align="center"><a href="//ezimg.ch/s/1/3/some-show-s01e01-large.jpg"><img src="//ezimg.ch/thumbs/some-show-s01e01-small.jpg" border="0"></a></td></tr></table>'''), [
    ["https://ezimg.ch/thumbs/some-show-s01e01-small.jpg", "https://ezimg.ch/s/1/3/some-show-s01e01-large.jpg", ""]])

# a page with nothing but decoration
check("only banners", d.pictures("https://site.example/t/1", '''<img src="/logo.png"><img src="https://cdn.site.example/header.jpg" width="980"><a href="https://site.example/vpn"><img src="https://ads.example.net/ads/banner1.jpg"></a>
<img src="https://ads.example.net/get-vpn-banner.gif"><img src="data:image/png;base64,AAAA"><img src="https://img.shields.io/x.png"><div class="description">No pictures here. See https://example.org/readme.html</div>'''), [])
# a name that only looks like decoration
check("a film called Logo's Star", [d.is_junk("https://i.example.org/" + n) for n in ("star-wars-cover.jpg", "Flags.of.Our.Fathers.2006.png", "Iconic.2020.jpg", "Banners.jpg", "site-logo.png", "vpn_banner.jpg")], [False, False, False, False, True, True])
# ends without a start, starts without an end, an address that isn't one, and a page cut off in the middle
check("broken page", d.pictures("https://site.example/t/1", '''<div class="description"><p>Hello</p></p></span><ul><li>one<li>two</ul></b></p><a href="http://[bad"><img src="https://a.example/x.jpg"></a>
<p><b>Shots</p><img src="https://a.example/y.jpg"></div><img src="https://b.example/outside.jpg"><div class="description"><img src="https://a.example/z.j'''), [["https://a.example/x.jpg", "", ""], ["https://a.example/y.jpg", "", ""]])

# the full picture on a host's own page
check("host page", d.picked_from("https://fastpic.org/view/123/_bbb222.png.html", '''<img src="/img/logo.png"><a href="https://i123.fastpic.org/big/2024/0102/22/_bbb222.png?md5=x&expires=1"><img src="https://i123.fastpic.org/big/2024/0102/22/_bbb222.png?md5=x&amp;expires=1" class="image img-fluid"></a>''',
      "https://i123.fastpic.org/thumb/2024/0102/22/_bbb222.jpeg"), "https://i123.fastpic.org/big/2024/0102/22/_bbb222.png?md5=x&expires=1")
check("host page, og:image", d.picked_from("https://ibb.co/aa", '<meta property="og:image" content="https://i.ibb.co/bb/one.png" />', "https://i.ibb.co/aa/one.th.png"), "https://i.ibb.co/bb/one.png")

# details still come out as before
text, strict = d.page_text("https://archive.org/metadata/x", json.dumps({"metadata": {"description": "A <b>2160p</b> film, Dolby Vision"}, "files": [{"name": "a.hevc.mkv", "source": "original"}]}))
got = d.analyse(text, strict)
check("Archive details", (got.get("resolution"), got.get("hdrText"), got.get("codec")), (2160, "DV", "HEVC"))
print("%d BAD" % bad)
sys.exit(1 if bad else 0)
