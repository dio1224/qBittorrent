# Dio's qBittorrent build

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
- **Cloudflare helper** (`dio-extras/cfhelper/cfpass.py`) for the sites behind Cloudflare. Search tab,
  Extras: set up the helper (creates `~/.qbt-cf` with SeleniumBase and curl_cffi), get a fresh
  Cloudflare pass, and set the RuTracker login (saved only in the local RuTracker plugin file).

- **No program update check.** The official app's own update check (startup, daily, menu item and
  setting) is removed, because it offers the official build, which would replace this one.

## Getting a new build

Every push to the `dio` branch runs the "Dio build - macOS app" workflow, which publishes
`qbittorrent.dmg` under Releases. The app is ad-hoc signed, so the first time macOS may refuse to open
it: right-click the app and choose Open, or run `xattr -cr /Applications/qbittorrent.app`.

## Updating to a new qBittorrent release

Checked once a month by a scheduled task: merge the newest stable `release-x.y.z` tag from upstream into
`dio`, keep every addition above, keep the update check out, match the Qt and libtorrent versions in
`dio_build.yaml` to upstream's `ci_macos.yaml`, change the version at the top of this file, and push to
`dio-staging` and `dio`. The workflow builds, checks, starts the app once and publishes the release.

## If GitHub has no free Mac

Open `Build qBittorrent (Dio).command` in the `qBittorrent Plugins` folder on Dio's Mac (about 3 to 15
minutes; the Mac has to be unlocked). Pack the result into `Release/` there as `qbittorrent-macos.tar.gz`
with a `SHA256SUMS.txt`, and install it with `install-latest-qbt.sh --local <Release folder>`. Don't publish
that copy: it carries the Mac's user name in its file paths. The published download comes from GitHub's build.
