# Pictures and samples in Sharewright

Approved by Dio in chat on Dec 31 2026 ("Perfect!!" to the mockup, then the corrections marked D below).

## Why

A torrent's name says little. Dio wants to see what he is about to download, and to recognise what is already
downloading, on the Mac and on his phone.

## What it does

**Search results**
- Every row shows a small picture. Clicking it opens the viewer: one large picture, arrows (keys on the Mac, swipe on the
  phone), a strip of all pictures, "Play a Sample" and "Download". (D)
- Only the torrent's own pictures, never matched artwork. A row without any shows a plain icon for its kind. (D)
- Sites that can be read without a robot check load by themselves: details (Dolby Vision, Atmos...) and pictures, the rows
  on screen first. (D)
- 1337x, ext.to and RuTracker ask for a robot check. Nothing is read there by itself. "Look up details" on the selected
  rows, which already reads those pages, brings their pictures too. (D)
- "Pictures From the File" and "Play a Sample" work for any result that somebody shares.

**Downloads**
- Every row shows a picture, in a taller, calmer row: name, then state, speed and time left, and a slim bar. (D)
- Own pictures first: the page's, then picture files or covers inside the torrent, then stills from the video. Matched
  artwork (album covers, posters) only when there is nothing of its own. (D)
- The same viewer, to flip through all of them. (D)

**Samples**
- Plays up to a minute of a video or a track before downloading, from any spot on a bar. Nothing is kept afterwards.
- For a torrent that is already in the list it plays what is there.

**Phone**: all of the above, in Mediawright's and Sharewright's own phone page. (D)

## Rules

- No going around robot checks, and no new use of the Cloudflare helper: only the page that "Look up details" or a
  download already loads is used.
- Pages: two at a time per site, a pause between them, and a site that says "too many" is left alone for a while.
- Pictures are fetched by the Mac and kept there; the phone gets them from the Mac. Addresses inside the home network are
  refused.
- Samples go through the same torrent engine, so a VPN binding, proxy and speed limits apply to them.
- Switches: pictures in lists, the viewer, matched artwork. Off means nothing is fetched.

## Not included

Subtitles in samples, saving a sample, thumbnails for the add-torrent window, artwork for games and books.

## Approaches

1. **Everything in the app** (chosen). The page reader is the script behind "Look up details", which gets a second mode that
   stays running. Samples: a hidden torrent fetches only the parts that are needed, a small local server hands them to
   ffmpeg, and ffmpeg turns them into something both the Mac's and the iPhone's own player can show.
2. Samples through VLC: less to build, but nothing for the phone, and a second app has to be installed.
3. A separate helper app for pictures and samples: easier to test, but another thing to install, sign and keep running.

## Left to the builder

Names of classes, exact sizes and spacing, cache limits, which spots the stills are taken from.
