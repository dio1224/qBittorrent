# Pictures and samples: plan

> Worked through in one session, task by task, by the same person who wrote it (superpowers:executing-plans).

**Goal:** see a torrent's own pictures and play a sample before downloading, and recognise downloads by their pictures, on the
Mac and the phone.

**Architecture:** the script behind "Look up details" gets a second, long-running mode that reads open sites' pages and matches
artwork. `Pictures` (src/base) owns that process, the picture files and what belongs to which page or torrent. The lists and the
viewer only ask `Pictures`. `Sample` (src/base) gets parts of a torrent from a hidden torrent in the same session, hands them to
ffmpeg through a small local server, and leaves a short HLS clip that the Mac's and the iPhone's own players show.

**Tech:** Qt 6.6+, libtorrent 2, Python 3 (as for searches), ffmpeg/ffprobe, AVKit on the Mac.

**Spec:** docs/superpowers/specs/2026-12-31-pictures-and-samples-design.md

## Constraints
- The open mode never imports or runs the Cloudflare helper. A page that asks for a check answers `{"check": true}` and its
  site is left alone for the rest of the session.
- Two pages at a time per site, 300 ms between them; after 429/503 the site rests 60 s, then up to 10 min.
- Search results never get matched artwork. Order for downloads: page, picture files in the torrent, stills, artwork.
- Picture addresses must be http(s) and not point into the home network. At most 15 MB each.
- Upstream's lists look as before when pictures are switched off.

## What could bite
1. A page with banners and icons but no screenshots: the row must stay an icon, not show a banner. (T1 test)
2. The same torrent is downloaded while its sample is open: the download starts normally. (T6)
3. A tab is closed or the app quits while pages, stills or a sample are running: no crash. (T4, T6)
4. A torrent whose main file has no index at the front, or is HDR, or has no sound: the sample still plays. (T6)
5. A torrent nobody shares: the sample says so instead of waiting for ever. (T6)

## Tasks

### T1 Page reader: `src/searchengine/nova3/dio_details.py`
- `pictures(url, raw) -> [[small, big, via], ...]`: the page's own pictures, at most 40; `via` is the page that knows the full one.
- one line per page keeps its old fields and adds `"pictures"`.
- `--serve`: reads `{"do":"page","url"}`, `{"do":"full","via","small"}`, `{"do":"art","key","name","audio","files"}` as lines,
  answers each with one line carrying the same `do` and key.
- tests: `dio-extras/tests/test_pages.py`, one saved shape per site (1337x, ext.to, RuTracker, Nyaa, FitGirl, YTS, Archive,
  XXXClub, EZTV, Pirate Bay) plus a page of banners. Then the open sites for real.

### T2 Artwork: `src/searchengine/nova3/dio_artwork.py`
- `match(name, audio, files) -> {"picture","title","from"} | None`. Albums: iTunes, Deezer, Cover Art Archive. Shows: TVmaze
  (the episode's own still when there is one), AniList. Films: Cinemeta, Wikipedia. Title and year have to fit.
- tests: `dio-extras/tests/test_artwork.py` with canned answers, then for real.

### T3 `Pictures` in `src/base/pictures.{h,cpp}`
- `struct Picture { QString small, big, via; }`
- `readPage(page)`, `setPage(page, QJsonArray)`, `ofPage(page)`, `pageState(page)`; `ofTorrent(id)`, `cameFrom(infoHash, page)`;
  `file(address) -> Path`, `fetch(address, referer)`; signals `pageRead(page, QJsonObject)`, `torrentChanged(id)`, `fileReady(address)`.
- which page a torrent came from is kept in `pictures.json` next to the app's other data, the files in its cache folder (400 MB,
  oldest go first).

### T4 Search tab
- `src/gui/picturerows.{h,cpp}`: `PictureRowDelegate` paints picture, count, name, second line; `PictureLoader` scaled pixmaps.
- `src/gui/picturepane.{h,cpp}`: `PicturePane` with `show(title, detail, pictures)`, signals `playRequested`, `downloadRequested`,
  `stillsRequested`; arrows and keys.
- `SearchJobWidget`: reads visible rows (and a page ahead), then the rest slowly; details fill their columns by themselves.

### T5 Downloads
- same delegate and pane next to the transfer list; `Pictures` takes covers and picture files from the torrent and stills.

### T6 Samples: `src/base/bittorrent/sampletorrent.{h,cpp}`, `src/base/sample.{h,cpp}`, `src/gui/sampleview*.{h,mm,cpp}`
- `Session::openSample(TorrentDescriptor) -> SampleTorrent *`: hidden, own temp folder, gone with the object.
- `SampleServer` on 127.0.0.1 hands out byte ranges as they arrive and the finished clip parts.
- `Sample`: `start(file, seconds)`, `stills(count)`, states link/info/loading/ready/failed.

### T7 Phone
- Sharewright: `/api/pic`, `/api/pictures`, `/api/sample`; Mediawright passes them on; `phone/app.js` rows, viewer, player.

### T8 Whole thing
- test copy on the Mac with its own profile: every plugin site that is open, by hand-made pages for the other three; notes in
  DIO-BUILD.md; install after Dio's yes.
