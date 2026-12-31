# Sharewright (Dio's qBittorrent build)

The app is called Sharewright. `NameTranslator` in `src/app/application.cpp` swaps the name in every text as it is shown, so the
source texts stay as upstream has them. Kept on purpose: the program file, settings folder and bundle id (so settings, torrents and
magnet links carry over), the name told to trackers (some only accept known clients), and qBittorrent's own credits in About.

This is qBittorrent (based on the official release 5.3.2) with a few additions:

- **Filter builder in Search.** Under the results filter box: "Add filter" rows (contains / doesn't
  contain / contains the word / doesn't contain the word) and "match all (AND) / any (OR)". The filters
  stay in place between searches and restarts.
- **Bundled search plugins:** 1337x, EXT Torrents, YTS, Nyaa, FitGirl Repacks, XXXClub, Internet
  Archive and RuTracker (`dio-extras/engines`). The app installs them, and updates them when this
  build carries a newer version, every time it starts.
- **Sorting by several columns** in Search, like a spreadsheet; close sizes and seeder counts count as equal.
- **Downloads that can't finish** are flagged, and moving an unfinished torrent asks first.
- **Blank stretches warning:** before downloading, the add-torrent window warns when the shared file has
  long runs of empty data (a sign the release was already damaged when it was shared).
- **Finished torrents stop instead of seeding** (on by default; setting `Dio/StopWhenFinished`).
- **Keeps looking for seeders.** A stalled download asks its trackers and the DHT again every 5 minutes (every
  15 once it has been stalled for 3 hours), and one under 1 MB/s every 15 minutes. A tracker that answers with an
  error is left alone for an hour, and private torrents keep to their tracker's minimum. Each search is in the
  Execution Log. `src/base/bittorrent/seedersearch*`; setting `Dio/SearchForSeeders` (on by default).
- **Internet Archive downloads finish.** Those torrents often stop at 99.9% because the site rewrites its own small info
  files. When only those are missing for 5 minutes they are set to "Do not download".
  `src/base/bittorrent/archiveinfofiles*`; setting `Dio/SkipArchiveInfoFiles` (on by default).
- **Cloudflare helper** (`dio-extras/cfhelper/cfpass.py`) for the sites behind Cloudflare. Search tab,
  Extras: set up the helper (creates `~/.qbt-cf` with SeleniumBase and curl_cffi), get a fresh
  Cloudflare pass, and set the RuTracker login (saved only in the local RuTracker plugin file).

- **Control from the phone.** Tools > Control From Phone shows a code; the paired phone gets a page with the torrents (add,
  pause, resume, recheck, remove without deleting files). It is its own small server (`src/base/phonecontrol*`, port 8788),
  separate from the Web UI, for home networks and Tailscale only. Off by default; it then listens to this computer alone, for
  Mediawright, which reads its key from `~/.sharewright/link.json`. The page is `dio-extras/phone` (app.js and app.css are
  copies of Mediawright's). Settings `Dio/PhoneControl`, `Dio/PhoneDevices`.
  Its Search part runs the Search tab's own searches (`SearchWidget::answerPhone`, `SearchJobWidget::phoneState/phoneAct`): the same
  sites, filter rules, presets, column filters and sorting. A search made on the phone is an ordinary tab on the computer.
- **Views like the Finder's** for downloads and for search results: Icons, List, Gallery (View menu and toolbar), any picture size
  (slider, or pinching on the trackpad), groups, sorting, View Options (⌘J). `src/gui/pictures/listviews*` lays them over the list, so
  menus, keys and the selection are the list's own; `look*` holds the settings of each (`Dio/Look/...`).
- **Pictures by themselves in Search.** Pages are read for every result as it comes in (`Pictures::readPages`), at most 2 at a time per
  site with a short pause. Every video also gets six stills from the file itself (`resultstills*`: several results at a time, with a time limit
  each; View menu > Stills from the File in Search Results). Only the pieces a still needs are fetched: `src/base/bittorrent/sampleblocks*` and
  `videoindex*` find them for MKV, MP4, AVI, MPEG and videos inside stored zips and RARs. What was saved for a search is deleted when its tab
  closes, except for torrents that were downloaded; theirs goes when the torrent is removed. Sites that check for a robot are read in Chrome by Mediawright's
  extension (`chromereader*`, pair word in `~/.sharewright/chrome.json`, one window, one page after another) until they show their check; from
  then on they're left alone until the next search. The Cloudflare helper isn't used for any of this.
- **Pictures move sideways.** Two fingers, or click, hold and slide, on any picture with more than one (`pictureswipe*`); on the phone a swipe.
- **What a download is.** The General tab is one panel (`src/gui/properties/about*`): artwork, title, story, episodes or tracks, and the figures
  that were picked with a right-click (`Dio/PanelFacts` keeps what differs from the defaults). `titles*` keeps what `dio_titles.py` finds in open
  services: Cinemeta, TVmaze, IMDb's suggestions, AniList, iTunes, Deezer, Audible, Open Library, Steam. Adult releases are never looked up.
- **Stills and details for downloads.** Right-click a download: stills from its video, or its page looked up for screenshots and the uploader.
  When the page isn't known, `pagefinder*` searches the enabled sites for the same torrent, without the Cloudflare helper.
- **More from the same group or uploader** (`src/gui/search/morefrom*`): for a result or a download, as a search in a new tab. Title, Season,
  Episode and User are columns in the results.
- **Ownership knows the NAS** (`naslibrary*`): the folders set in Mediawright, or your own under Extras > NAS library. The files are read in the
  background with ffprobe. The same or better there says Yes; something worse says what there is.
- **Send to Mediawright** (`src/gui/tomediawright*`): a finished video goes through Mediawright to the NAS. Mediawright asks every few seconds
  (`moves` in `phonecontrol.cpp`), confirms the copy, and then has the torrent and all its files removed here.
- **No program update check.** The official app's own update check (startup, daily, menu item and
  setting) is removed, because it offers the official build, which would replace this one.

## Getting a new build

Dio's Mac makes it. On the 5th of each month at 5:43 PM macOS runs `auto-build-qbt.sh` (in the `qBittorrent Plugins` folder, set up
by `Set up monthly qBittorrent build.command`). When the `dio` branch has a commit it hasn't built, it builds
it, checks it, starts it once with a throwaway profile and packs it into `Release/`. `Release/status.txt`
then says `OK <commit> <time> <version>`, or `FAILED ...` with the reason. If the Mac is asleep then, it runs on waking.
`install-latest-qbt.sh --local <Release folder>`
puts the result in Applications. Don't publish that archive: it carries the Mac's user name in its paths.

The "Dio build - macOS app" workflow on GitHub only runs when started by hand, and GitHub often has no free Mac.

## Updating to a new qBittorrent release

Checked once a month by a scheduled task: merge the newest stable `release-x.y.z` tag from upstream into
`dio`, keep every addition above, keep the update check out, change the version at the top of this file, and
push to `dio-staging` and `dio`.

## Before anybody else gets this app

- Samples and stills need `ffmpeg` and `ffprobe`. On this Mac they are found next to Mediawright or in Homebrew; an app for others has to bring its own.
- The search plugins for adults (`xxxclubto.py`, `mypornclub.py`) are for this Mac. Take them out of `dio-extras/dioextras.qrc` for a public build.
- WebP pictures need Qt's `imageformats/libqwebp` in the app; the packaging script on the Mac copies it.
