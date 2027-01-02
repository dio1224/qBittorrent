/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  Diossley Rodriguez
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 *
 * In addition, as a special exception, the copyright holders give permission to
 * link this program with the OpenSSL project's "OpenSSL" library (or with
 * modified versions of it that use the same license as the "OpenSSL" library),
 * and distribute the linked executables. You must obey the GNU General Public
 * License in all respects for all of the code used other than "OpenSSL".  If you
 * modify file(s), you may extend this exception to your version of the file(s),
 * but you are not obligated to do so. If you do not wish to do so, delete this
 * exception statement from your version.
 */

#include "wording.h"

#include <cstring>

#include <QAction>
#include <QActionEvent>
#include <QApplication>
#include <QDialog>
#include <QHash>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QSet>

#include "base/global.h"
#include "shellstyle.h"

namespace
{
    // The app's own words and better ones. With the mark for a key only where the same word means something else elsewhere
    const QHash<QByteArray, QString> &words()
    {
        static const QHash<QByteArray, QString> all {
            // what one does with a download
            {"&Start", u"Resume"_s}, {"Sta&rt", u"Resume"_s}, {"Sto&p", u"Pause"_s}, {"Force Start", u"Skip the Queue"_s},
            {"Start torrents", u"Resume All of These"_s}, {"Stop torrents", u"Pause All of These"_s},
            {"Remove torrents", u"Remove All of These\u2026"_s},
            {"&Remove", u"Remove\u2026"_s},
            {"Force recheck", u"Check the Files Again"_s}, {"Force reannounce", u"Ask the Trackers Again"_s},
            {"URL/Announce Endpoint", u"Tracker"_s}, {"Tier", u"Order"_s}, {"BT Protocol", u"Protocol"_s}, {"Times Downloaded", u"Downloaded"_s}, {"Leeches", u"Downloading"_s},
            {"Next Announce", u"Asked Again In"_s}, {"Min Announce", u"At the Earliest In"_s}, {"Peer ID Client", u"Its Own Name"_s}, {"Client", u"App"_s}, {"IP/Address", u"Address"_s},
            {"Country/Region", u"Country"_s},
            {"Force reannounce to selected trackers", u"Ask These Trackers Again"_s}, {"Force reannounce to all trackers", u"Ask All Trackers Again"_s},
            {"Set location...", u"Move\u2026"_s}, {"Torrent options...", u"Limits and Folder\u2026"_s}, {"Export .torrent...", u"Export Torrent File\u2026"_s},
            {"Open destination folder", u"Show in Finder"_s}, {"Open Destination Folder", u"Show in Finder"_s}, {"Open Folder", u"Show in Finder"_s},
            {"Open containing folder", u"Show in Finder"_s},
            {"Preview file...", u"Play\u2026"_s}, {"Manage content...", u"Rename and Move Files\u2026"_s},
            {"Super seeding mode", u"Super Seeding"_s},
            {"Magnet link", u"Magnet Link"_s},
            {"Top of Queue", u"Move to the Top"_s}, {"Bottom of Queue", u"Move to the Bottom"_s}, {"Move Up Queue", u"Move Up"_s}, {"Move Down Queue", u"Move Down"_s},
            {"Do not download", u"Don\u2019t Download"_s}, {"Download Priority", u"Priority"_s},
            {"Copy web seed URL", u"Copy Address"_s}, {"Edit web seed URL...", u"Edit Address\u2026"_s}, {"Add web seed...", u"Add Web Source\u2026"_s}, {"Remove web seed", u"Remove Web Source"_s},
            {"Copy tracker URL", u"Copy Address"_s}, {"Edit tracker URL...", u"Edit Address\u2026"_s},
            {"Resize columns", u"Fit Columns to What\u2019s in Them"_s},

            // states
            {"Stopped", u"Paused"_s}, {"Stalled", u"Waiting"_s}, {"[F] Downloading", u"Downloading"_s}, {"[F] Seeding", u"Seeding"_s},
            {"Downloading metadata", u"Getting Details"_s}, {"[F] Downloading metadata", u"Getting Details"_s}, {"Checking resume data", u"Checking"_s},
            {"Missing Files", u"Files Missing"_s}, {"Errored", u"With Problems"_s}, {"Stalled Uploading", u"Waiting to Upload"_s}, {"Stalled Downloading", u"Waiting to Download"_s},

            // the menu bar
            {"Add Torrent Link...", u"Add from Link\u2026"_s}, {"Open URL", u"Add from Link\u2026"_s}, {"Torrent Creator", u"Create Torrent\u2026"_s},
            {"Options...", u"Settings\u2026"_s}, {"Preferences", u"Settings\u2026"_s}, {"Options", u"Settings"_s},
            {"E&xit", u"Quit Sharewright"_s}, {"&Exit qBittorrent", u"Quit Sharewright"_s}, {"On Downloads Done", u"When Downloads Finish"_s}, {"Do nothing", u"Do Nothing"_s},
            {"Suspend System", u"Put the Mac to Sleep"_s}, {"Shutdown System", u"Shut Down the Mac"_s}, {"Reboot System", u"Restart the Mac"_s},
            {"Pause Session", u"Pause Everything"_s}, {"Resume Session", u"Resume Everything"_s},
            {"Set Global Speed Limits...", u"Speed Limits\u2026"_s}, {"Lock qBittorrent", u"Lock Sharewright"_s},
            {"Set Password", u"Set Password\u2026"_s}, {"Clear Password", u"Remove Password"_s},
            {"Top Toolbar", u"Toolbar"_s}, {"Speed in Title Bar", u"Speed in the Window\u2019s Name"_s}, {"RSS Reader", u"Feeds"_s}, {"Search Engine", u"Search"_s},
            {"Execution Log", u"Log"_s}, {"RSS", u"Feeds"_s}, {"Filter feed items...", u"Filter"_s}, {"Transfers", u"Downloads"_s},
            {"Manage Cookies...", u"Cookies\u2026"_s}, {"Documentation", u"Sharewright Help"_s}, {"Donate!", u"Donate to qBittorrent\u2026"_s},
            {"Control From Phone...", u"Use on Your Phone\u2026"_s},

            // the search
            {"Refresh tab", u"Search Again"_s}, {"Refresh", u"Search Again"_s}, {"Stop search", u"Stop Searching"_s}, {"Close tab", u"Close Search"_s}, {"Close all tabs", u"Close All Searches"_s},
            {"Search plugins...", u"Search Sites\u2026"_s}, {"Search plugins", u"Search Sites"_s},
            {"Open description page", u"Open Its Page"_s}, {"Description page URL", u"Address of Its Page"_s},
            {"Torrent names only", u"Names Only"_s}, {"Seeders", u"Seeds"_s}, {"Leechers", u"Downloading"_s}, {"Published On", u"Date"_s}, {"Engine", u"Site"_s}, {"Engine URL", u"Site\u2019s Address"_s},
            {"Only enabled", u"All Sites in Use"_s}, {"All plugins", u"All Sites"_s}, {"Select...", u"Choose Sites\u2026"_s}, {"All categories", u"All Kinds"_s},

            // other windows
            {"Installed search plugins:", u"Sites that are searched:"_s}, {"Install a new one", u"Add a Site\u2026"_s}, {"Uninstall", u"Remove"_s}, {"Url", u"Address"_s},
            {"You can get new search engine plugins here: <a href=\"https://plugins.qbittorrent.org\">https://plugins.qbittorrent.org</a>", u"More of them: <a href=\"https://plugins.qbittorrent.org\">plugins.qbittorrent.org</a>"_s},
            {"Warning: Be sure to comply with your country's copyright laws when downloading torrents from any of these search engines.", u"What you download is up to you: keep to the copyright laws where you live."_s},
            {"Let my phone control qBittorrent", u"Use Sharewright from my phone"_s}, {"Control From Phone", u"Use on Your Phone"_s},
            {"Torrent Category Properties", u"Category"_s}, {"Add torrent links", u"Links to Add"_s}, {"One link per line (HTTP links, Magnet links and info-hashes are supported)", u"One on each line: web links, magnet links or info hashes."_s},
            {"Select file/folder to share", u"What to Share"_s}, {"Ignore dotfiles", u"Leave out hidden files"_s},
            {"RSS Downloader...", u"Automatic Downloads\u2026"_s}, {"RSS Downloader", u"Automatic Downloads"_s}, {"RSS Feeds", u"Feeds"_s},
            {"Feed options...", u"Edit Feed\u2026"_s}, {"Copy feed URL", u"Copy Address"_s}, {"Mark items read", u"Mark as Read"_s},
            {"RSS Feed Options", u"Feed"_s}, {"URL:", u"Address:"_s}, {"Refresh interval:", u"Update every:"_s},
            {"Please choose a new name for this RSS feed", u"Rename Feed"_s}, {"New feed name:", u"Name:"_s}, {"Please choose a folder name", u"New Folder"_s}, {"Folder name:", u"Name:"_s},
            {"New rule name", u"New Rule"_s}, {"Please type the name of the new download rule.", u"Name:"_s}, {"Rule renaming", u"Rename Rule"_s}, {"Please type the new rule name", u"Name:"_s},
            {"Rule cloning", u"Copy the Rule"_s}, {"Please type the name for the clone of the download rule.", u"Name of the copy:"_s}, {"Rule name conflict", u"That Name Is Taken"_s},
            {"A rule with this name already exists, please choose another name.", u"Another rule is called that. Choose a different name."_s},

            // the settings
            {"Changing Interface settings requires application restart", u"These change the next time the app opens."_s}, {"Transfer List", u"Downloads"_s},
            {"qBittorrent Section", u"Sharewright"_s}, {"libtorrent Section", u"Transfers (libtorrent)"_s}, {"Open documentation", u"What These Do"_s},
            {"Behavior", u"General"_s}, {"WebUI", u"Web Access"_s}, {"Web UI", u"Web Access"_s}, {"Search UI", u"Searches"_s}, {"Store opened tabs", u"Keep searches after quitting"_s},
            {"Also store search results", u"Keep their results, too"_s}, {"History length", u"Searches to remember"_s}, {"Allow closing tabs with middle-click", u"Close a search with the middle mouse button"_s},

            {"Use custom UI Theme", u"Use a theme of my own"_s}, {"UI Theme file:", u"Theme file:"_s}, {"Customize UI Theme...", u"Customize Theme\u2026"_s},
            {"Confirm when deleting torrents", u"Ask before removing a download"_s}, {"Use different text colors by torrent states", u"Color the names by state"_s},
            {"Make progress bars follow text colors", u"Progress bars in the same color"_s}, {"Hide zero and infinity values", u"Hide zeros and infinity"_s},
            {"Stopped torrents only", u"While paused"_s}, {"Action on double-click", u"Double-Click"_s},
            {"Downloading torrents:", u"While it\u2019s downloading:"_s}, {"Completed torrents:", u"When it\u2019s complete:"_s},
            {"Start / stop torrent", u"Pause or resume"_s}, 
            {"Preview file, otherwise open destination folder", u"Play it, or show it in the Finder"_s}, {"Open torrent options dialog", u"Open its options"_s},
            {"No action", u"Do nothing"_s}, {"Auto hide zero status filters", u"Hide groups in the sidebar that are empty"_s},
            {"Use separate \"Tracker status\" filter", u"Tracker problems in a group of their own"_s}, {"Torrent Content View", u"Files of a Download"_s},
            {"Drag content from qBittorrent", u"Drag files out of Sharewright"_s}, {"Show free disk space", u"Show the free space"_s},
            {"Show external IP", u"Show my address on the internet"_s}, {"Desktop", u"Opening and Quitting"_s},
            {"Window state on start up:", u"The window when it opens:"_s},
            {"Confirmation on exit when torrents are active", u"Ask before quitting while something is downloading"_s},
            {"Confirmation on auto-exit when downloads finish", u"Ask before it quits by itself"_s}, {"Show speed in Dock", u"Show the speed in the Dock"_s},
            {"Show qBittorrent in menu bar", u"Show Sharewright in the menu bar"_s}, {"Power Management", u"Sleep"_s},
            {"Inhibit system sleep when torrents are downloading", u"Keep the Mac awake while downloading"_s},
            {"Inhibit system sleep when torrents are seeding", u"Keep the Mac awake while seeding"_s}, {"&Log Files", u"Write a log"_s},
            {"Save path:", u"Folder:"_s}, {"Backup the log file after:", u"Begin a new file after:"_s},
            {"Delete backup logs older than:", u"Delete old files after:"_s}, {"Log performance warnings", u"Log warnings about performance"_s},
            {"Display &torrent content and some options", u"Show the files and options first"_s},
            {"Bring torrent dialog to the front", u"Bring that window to the front"_s}, {"Torrent content layout:", u"A folder for the files:"_s},
            {"Original", u"As in the torrent"_s}, {"Create subfolder", u"Always"_s}, {"Don't create subfolder", u"Never"_s},
            {"Add to top of queue", u"Put it at the top of the queue"_s}, {"Add to top of queue:", u"Put it at the top of the queue:"_s}, {"Do not start the download automatically", u"Don\u2019t start by itself"_s},
            {"Torrent stop condition:", u"Then pause it after:"_s}, {"Metadata received", u"Getting its details"_s}, {"Files checked", u"Checking the files"_s},
            {"When adding a duplicate torrent", u"When it\u2019s already there"_s},
            {"Merge trackers to existing torrent", u"Add its trackers to the one that\u2019s there"_s},
            {"Ask to merge trackers for manually added torrent", u"Ask first when I\u2019m the one who added it"_s},
            {"Store backup .torrent file", u"Copies of torrent files"_s}, {"Store backup in:", u"Keep a copy in:"_s},
            {"When torrent finished move backup to:", u"Move it when finished to:"_s},
            {"Remove backup when removing torrent", u"Delete the copy with the download"_s},
            {"De&lete .torrent file afterwards ", u"Delete the torrent file afterward"_s}, {"Also when addition is cancelled", u"Also when I cancel"_s},
            {"Warning! Data loss possible!", u"The file you opened is deleted."_s},
            {"Pre-allocate disk space for all files", u"Reserve the space for whole files"_s},
            {"Append .!qB extension to incomplete files", u"Mark unfinished files with .!qB"_s},
            {"Keep unselected files in \".unwanted\" folder", u"Keep parts of files I don\u2019t want in \u201C.unwanted\u201D"_s},
            {"Enable recursive download dialog", u"Offer the torrents found in a download"_s}, {"Saving Management", u"Where downloads go"_s},
            {"Default Torrent Management Mode:", u"Folders are chosen:"_s}, {"Torrent Management Mode:", u"The folder is chosen:"_s}, {"Manual", u"By me"_s}, {"Automatic", u"By category"_s},
            {"When Torrent Category changed:", u"When its category changes:"_s},
            {"When Default Save/Incomplete Path changed:", u"When the usual folder changes:"_s},
            {"When Category Save Path changed:", u"When a category\u2019s folder changes:"_s}, {"Relocate torrent", u"Move it"_s},
            {"Switch torrent to Manual Mode", u"Leave it, folder by me"_s}, {"Relocate affected torrents", u"Move what\u2019s in it"_s},
            {"Switch affected torrents to Manual Mode", u"Leave them, folder by me"_s},
            {"Use Category paths in Manual Mode", u"Use the category\u2019s folder when I choose, too"_s}, {"Default Save Path:", u"The usual folder:"_s},
            {"Use another path for incomplete torrents:", u"Another folder while downloading:"_s},
            {"Use another path for incomplete torrent", u"Another folder while downloading"_s},
            {"Automatically add torrents from:", u"Add torrents from these folders"_s}, {"Options..", u"Options\u2026"_s},
            {"Excluded file names", u"Leave out files with these names"_s},
            {"Email notification &upon download completion", u"Email me when a download finishes"_s}, {"SMTP server:", u"Mail server (SMTP):"_s},
            {"SMTP encryption:", u"Encryption:"_s}, {"Send test email", u"Send a Test Email"_s}, {"Run external program", u"Run a program"_s},
            {"Run on torrent added:", u"When a torrent is added"_s}, {"Run on torrent finished:", u"When a download finishes"_s},
            {"Peer connection protocol:", u"Protocol:"_s}, {"Port used for incoming connections:", u"Port for incoming connections:"_s},
            {"Random", u"Random Port"_s}, {"Use UPnP / NAT-PMP port forwarding from my router", u"Open the port on my router (UPnP / NAT-PMP)"_s},
            {"Connections Limits", u"How many connections"_s}, {"Global maximum number of connections:", u"Connections altogether:"_s},
            {"Maximum number of connections per torrent:", u"Connections for each torrent:"_s},
            {"Global maximum number of upload slots:", u"Uploads altogether:"_s}, {"Maximum number of upload slots per torrent:", u"Uploads for each torrent:"_s},
            {"Proxy Server", u"Proxy"_s}, {"Some functions are unavailable with the chosen proxy type!", u"Some things don\u2019t work with this kind of proxy."_s},
            {"Perform hostname lookup via proxy", u"Look up addresses through the proxy"_s}, {"A&uthentication", u"It asks for a name and password"_s},
            {"Note: The password is saved unencrypted", u"The password is saved as plain text."_s}, {"Use proxy for BitTorrent purposes", u"Use it for torrents"_s},
            {"Use proxy for peer connections", u"And for connections to peers"_s}, {"Use proxy for RSS purposes", u"Use it for feeds"_s},
            {"Use proxy for general purposes", u"Use it for everything else"_s}, {"IP Fi&ltering", u"Blocked addresses"_s},
            {"Filter path (.dat, .p2p, .p2b):", u"Block list (.dat, .p2p, .p2b):"_s}, {"Manually banned IP addresses...", u"Addresses I Blocked\u2026"_s},
            {"Apply to trackers", u"Block trackers on it, too"_s}, {"Global Rate Limits", u"Speed limits"_s},
            {"Alternative Rate Limits", u"Alternative speed limits"_s}, {"Schedule &the use of alternative rate limits", u"Use these on a schedule"_s},
            {"When:", u"On:"_s}, {"Every day", u"Every Day"_s}, {"Rate Limits Settings", u"What the limits count"_s},
            {"Apply rate limit to µTP protocol", u"Connections over \u00B5TP"_s}, {"Apply rate limit to transport overhead", u"What the connection itself needs"_s},
            {"Apply rate limit to peers on LAN", u"Peers on my own network"_s}, {"Privacy", u"Finding peers"_s},
            {"Enable DHT (decentralized network) to find more peers", u"Look on the network itself (DHT)"_s},
            {"Enable Peer Exchange (PeX) to find more peers", u"Ask other peers (PeX)"_s},
            {"Enable Local Peer Discovery to find more peers", u"Look on my own network"_s}, {"Encryption mode:", u"Encryption:"_s},
            {"Allow encryption", u"Allowed"_s}, {"Require encryption", u"Required"_s}, {"Disable encryption", u"Off"_s},
            {"Enable anonymous mode", u"Anonymous mode"_s}, {"Maximum active checking torrents:", u"Checked at the same time:"_s},
            {"&Torrent Queueing", u"Only so many at the same time"_s}, {"Maximum active downloads:", u"Downloads:"_s}, {"Maximum active uploads:", u"Uploads:"_s},
            {"Maximum active torrents:", u"Altogether:"_s}, {"Do not count slow torrents in these limits", u"Don\u2019t count slow ones"_s},
            {"Download rate threshold:", u"Downloading slower than:"_s}, {"Upload rate threshold:", u"Uploading slower than:"_s},
            {"Torrent inactivity timer:", u"For at least:"_s}, {"Seeding Limits", u"Stop seeding"_s}, {"When ratio reaches", u"When the ratio reaches"_s},
            {"When total seeding time reaches", u"After seeding for"_s}, {"When inactive seeding time reaches", u"After nobody wanted it for"_s},
            {"Any of the above", u"Any of these"_s}, {"All the above", u"All of these"_s}, {"then", u"Then:"_s}, {"Stop torrent", u"Pause it"_s},
            {"Remove torrent", u"Remove it"_s}, {"Remove torrent and its files", u"Remove it and its files"_s},
            {"Enable super seeding for torrent", u"Turn on super seeding"_s},
            {"A&utomatically append these trackers to new downloads:", u"Add these trackers to new downloads"_s},
            {"Automatically append trackers from URL to new downloads:", u"Add the trackers on a list from the web"_s},
            {"Fetched trackers", u"What\u2019s on it now:"_s}, {"Enable fetching RSS feeds", u"Update feeds by itself"_s}, {"Feeds refresh interval:", u"Every:"_s},
            {"Same host request delay:", u"Time between requests to the same site:"_s},
            {"Maximum number of articles per feed:", u"Articles to keep for each feed:"_s}, {"RSS Torrent Auto Downloader", u"Automatic downloads"_s},
            {"Enable auto downloading of RSS torrents", u"Download what the rules find"_s}, {"Edit auto downloading rules...", u"Rules\u2026"_s},
            {"RSS Smart Episode Filter", u"Episodes"_s}, {"Download REPACK/PROPER episodes", u"Download repaired episodes, too (REPACK, PROPER)"_s},
            {"Filters:", u"How they\u2019re numbered:"_s}, {"Web User Interface (Remote control)", u"Use Sharewright from a browser"_s},
            {"IP address:", u"Address:"_s}, {"Use UPnP / NAT-PMP to forward the port from my router", u"Open the port on my router (UPnP / NAT-PMP)"_s},
            {"&Use HTTPS instead of HTTP", u"Use HTTPS"_s}, {"Bypass authentication for clients on localhost", u"No password on this Mac"_s},
            {"Bypass authentication for clients in whitelisted IP subnets", u"No password from these networks"_s}, {"IP subnet whitelist...", u"Networks\u2026"_s},
            {"Ban client after consecutive failures:", u"Lock out after failed tries:"_s}, {"ban for:", u"For:"_s}, {"Session timeout:", u"Sign out after:"_s},
            {"Sessions count limit:", u"Signed in at the same time:"_s}, {"Use alternative WebUI", u"Use another web page"_s},
            {"Files location:", u"Its folder:"_s}, {"Enable clickjacking protection", u"Clickjacking protection"_s},
            {"Enable Cross-Site Request Forgery (CSRF) protection", u"Cross-site request forgery (CSRF) protection"_s},
            {"Enable cookie Secure flag (requires HTTPS or localhost connection)", u"Secure cookies (needs HTTPS or this Mac)"_s},
            {"Enable Host header validation", u"Check the Host header"_s}, {"Server domains:", u"Domains:"_s},
            {"Enable reverse proxy support", u"Behind a reverse proxy"_s}, {"Trusted proxies list:", u"Proxies I trust:"_s},
            {"Upda&te my dynamic domain name", u"Update my dynamic domain name"_s}, {"Authentication", u"Sign in"_s},
            {"[Drag and drop area]", u"Or drop it on this window."_s}, {"Select file", u"Choose File\u2026"_s}, {"Select folder", u"Choose Folder\u2026"_s},
            {"Torrent format:", u"Format:"_s}, {"Calculate number of pieces:", u"Count the Pieces"_s},
            {"Private torrent (Won't distribute on DHT network)", u"Private (not on the DHT network)"_s},
            {"Start seeding immediately", u"Start seeding right away"_s}, {"Ignore share ratio limits for this torrent", u"Seed it without a limit"_s},
            {"Optimize alignment", u"Align files to pieces"_s}, {"Align to piece boundary for files larger than:", u"Files larger than:"_s},
            {"Fields", u"More about it"_s}, {"Tracker URLs:", u"Trackers:"_s}, {"Web seed URLs:", u"Web sources:"_s}, {"Comments:", u"Comment:"_s},
            {"User statistics", u"Transfers"_s}, {"Cache statistics", u"Cache"_s}, {"Performance statistics", u"Performance"_s},
            {"Tracker statistics", u"Trackers"_s}, {"All-time upload:", u"Uploaded altogether:"_s}, {"All-time download:", u"Downloaded altogether:"_s},
            {"All-time share ratio:", u"Ratio:"_s}, {"Session waste:", u"Discarded this time:"_s}, {"Read cache hits:", u"Found in the cache:"_s},
            {"Total buffer size:", u"Size:"_s}, {"Write cache overload:", u"Writing can\u2019t keep up:"_s}, {"Read cache overload:", u"Reading can\u2019t keep up:"_s},
            {"Queued I/O jobs:", u"Waiting for the disk:"_s}, {"Average time in queue:", u"For about:"_s},
            {"Total queued size:", u"Size of what\u2019s waiting:"_s}, {"Request latency:", u"Delay of a request:"_s},
            {"Queued tracker announces:", u"Waiting to be told:"_s},

            // the options of one download, and of rules
            {"Match any limit", u"any of these"_s}, {"Match all the limits", u"all of these"_s}, {"Click [...] button to add/remove tags.", u"None"_s}, {"Save at", u"Folder"_s}, {"Remember last used save path", u"Use this folder the next time, too"_s}, {"Torrent options", u"Limits and Folder"_s},
            {"Set as default category", u"Use it the next time, too"_s}, {"Start torrent", u"Start right away"_s}, {"Start torrent:", u"Start right away:"_s},
            {"Stop condition:", u"Then pause it after:"_s}, {"Seed mode", u"Skip checking the files"_s},
            {"Download in sequential order", u"Download from beginning to end"_s}, {"Download first and last pieces first", u"First and last pieces first"_s},
            {"Do not delete .torrent file", u"Keep the torrent file"_s}, {"Content layout:", u"A folder for the files:"_s}, {"Torrent information", u"About it"_s},
            {"Never show again", u"Don\u2019t Show This Again"_s}, {"Save as .torrent file...", u"Save Torrent File\u2026"_s}, {"Filter files...", u"Filter"_s},
            {"Torrent parameters", u"What it does with them"_s}, {"Recursive mode", u"Folders in it, too"_s}, {"Torrent share limits", u"Stop seeding"_s},
            {"Torrent Share Limits", u"Stop seeding"_s}, {"Torrent Speed Limits", u"Speed limits"_s},
            {"Disable DHT for this torrent", u"Don\u2019t look for peers on the network itself (DHT)"_s},
            {"Disable PeX for this torrent", u"Don\u2019t ask other peers (PeX)"_s}, {"Disable LSD for this torrent", u"Don\u2019t look on my own network"_s},
            {"These will not exceed the global limits", u"The limits for everything still count."_s},
            {"Automatic Torrent Management", u"The category chooses the folder"_s}, {"Seeding time:", u"After seeding for:"_s},
            {"Inactive seeding time:", u"After nobody wanted it for:"_s}, {"Ratio:", u"When the ratio reaches:"_s}, {"Mode:", u"Stop at:"_s},
            {"Action when the limit is reached:", u"Then:"_s},
            {"Note: the current defaults are displayed for reference.", u"What\u2019s grayed out is what\u2019s set for everything."_s}, {"Set to", u"At"_s},
            {"Use Regular Expressions", u"These are regular expressions"_s}, {"Must Contain:", u"The name has:"_s}, {"Must Not Contain:", u"But not:"_s},
            {"Episode Filter:", u"Episodes:"_s}, {"Use Smart Episode Filter", u"Each episode only once"_s},
            {"Ignore Subsequent Matches for (0 to Disable)", u"Then nothing more for"_s}, {"Apply Rule to Feeds:", u"In these feeds"_s},
            {"Matching RSS Articles", u"What It Finds"_s}, {"Save path for incomplete torrents:", u"While downloading"_s},

            // columns
            {"Down Speed", u"Download Speed"_s}, {"Up Speed", u"Upload Speed"_s}, {"Down Limit", u"Download Limit"_s}, {"Up Limit", u"Upload Limit"_s},
            {"ETA", u"Time Left"_s}, {"Added On", u"Date Added"_s}, {"Completed On", u"Date Completed"_s}, {"Last Seen Complete", u"Last Seen Complete"_s}, {"Save path", u"Folder"_s}, {"Save Path", u"Folder"_s},

            // units: the ones the Finder counts in
            {" KiB/s", u" KB/s"_s}, {" KiB", u" KB"_s}, {" MiB", u" MB"_s}, {" GiB", u" GB"_s}
        };
        return all;
    }

    QSet<QString> &ours()
    {
        static QSet<QString> texts;
        return texts;
    }

    QString plain(QString text)
    {
        text.replace(u"&&"_s, u"\u0001"_s).remove(u'&').replace(u'\u0001', u'&');
        if (const qsizetype tab = text.indexOf(u'\t'); tab >= 0)
            text.truncate(tab);
        return text;
    }

    bool isWanted = false;

    class Titles final : public QObject
    {
        Q_DISABLE_COPY_MOVE(Titles)

    public:
        explicit Titles(QObject *parent)
            : QObject(parent)
        {
        }

    protected:
        bool eventFilter(QObject *watched, QEvent *event) override
        {
            switch (event->type())
            {
            case QEvent::ActionAdded:
            case QEvent::ActionChanged:
                if (qobject_cast<QMenu *>(watched))
                {
                    QAction *action = static_cast<QActionEvent *>(event)->action();
                    if (const QString text = Wording::titleOfOurs(action->text()); text != action->text())
                        action->setText(text);
                }
                break;
            case QEvent::Polish:
            case QEvent::Show:
                if (auto *button = qobject_cast<QPushButton *>(watched))
                {
                    if (const QString text = Wording::titleOfOurs(button->text()); text != button->text())
                        button->setText(text);
                }
                else if (auto *dialog = qobject_cast<QDialog *>(watched))
                {
                    QString text = Wording::titleOfOurs(dialog->windowTitle());
                    // what opened it asks for more; it doesn't itself
                    if (text.endsWith(u'\u2026'))
                        text.chop(1);
                    if (text != dialog->windowTitle())
                        dialog->setWindowTitle(text);
                    // a note is said more quietly, not at a slant
                    for (QLabel *label : dialog->findChildren<QLabel *>())
                    {
                        if (!label->font().italic())
                            continue;
                        label->setFont(Shell::font(11.5));
                        label->setForegroundRole(QPalette::PlaceholderText);
                    }
                }
                break;
            default:
                break;
            }
            return QObject::eventFilter(watched, event);
        }
    };
}

void Wording::setOn(const bool isOn)
{
    isWanted = isOn;
}

bool Wording::isOn()
{
    return isWanted;
}

QString Wording::of(const char *context, const char *source)
{
    if (!source || !*source || (context && (std::strcmp(context, "AboutDialog") == 0)))
        return {};
    QString text = QString::fromUtf8(source);
    const QString key = plain(text);
    QString better = words().value(source);
    if (better.isEmpty())
        better = words().value(key.toUtf8());
    // the same with a number behind it
    for (const QString &number : {u" (0)"_s, u" (%1)"_s})
    {
        if (better.isEmpty() && key.endsWith(number))
        {
            better = words().value(key.chopped(number.size()).toUtf8());
            if (!better.isEmpty())
                better += number;
        }
    }
    if (better.isEmpty())
    {
        better = text;
        if (better.contains(u"..."))
            better.replace(u"..."_s, u"\u2026"_s);
        if (better.contains(u'\'') && !better.contains(u'<'))
        {
            for (qsizetype i = 1; (i + 1) < better.size(); ++i)
            {
                if ((better[i] == u'\'') && better[i - 1].isLetter() && better[i + 1].isLetter())
                    better[i] = u'\u2019';
            }
        }
        if (better.contains(u"qBittorrent"))
            better.replace(u"qBittorrent"_s, u"Sharewright"_s);
    }
    if ((better.size() < 70) && !better.contains(u'\n'))
        ours().insert(plain(better));
    return (better == text) ? QString() : better;
}

QString Wording::title(const QString &text)
{
    static const QSet<QString> small {u"a"_s, u"an"_s, u"the"_s, u"and"_s, u"or"_s, u"but"_s, u"nor"_s, u"as"_s, u"at"_s, u"by"_s, u"for"_s, u"from"_s, u"in"_s
        , u"into"_s, u"of"_s, u"on"_s, u"onto"_s, u"over"_s, u"to"_s, u"with"_s, u"via"_s, u"per"_s};
    // "turn on" and the like are one word in two parts
    static const QSet<QString> verbs {u"turn"_s, u"log"_s, u"sign"_s, u"check"_s, u"fill"_s, u"zoom"_s, u"switch"_s};

    QStringList list = text.split(u' ');
    const auto letters = [](const QString &word)
    {
        QString result = word;
        result.remove(u'&');
        while (!result.isEmpty() && !result.back().isLetterOrNumber())
            result.chop(1);
        while (!result.isEmpty() && !result.front().isLetterOrNumber())
            result.remove(0, 1);
        return result;
    };
    qsizetype last = -1;
    for (qsizetype i = 0; i < list.size(); ++i)
    {
        if (!letters(list[i]).isEmpty())
            last = i;
    }
    bool isFirst = true;
    QString before;
    for (qsizetype i = 0; i < list.size(); ++i)
    {
        const QString word = letters(list[i]);
        if (word.isEmpty())
            continue;
        const bool hasCapitals = (word != word.toLower());
        const bool isSmall = small.contains(word) && !isFirst && (i != last) && !(verbs.contains(before) && ((word == u"on") || (word == u"in")));
        const bool isName = word.contains(u'.') || word.contains(u'/') || word.contains(u'@');      // .torrent, a path
        if (!hasCapitals && !isSmall && !isName)
        {
            for (QChar &letter : list[i])
            {
                if (letter.isLetter())
                {
                    letter = letter.toUpper();
                    break;
                }
                if (letter.isNumber())
                    break;
            }
        }
        isFirst = false;
        before = word.toLower();
    }
    return list.join(u' ');
}

QString Wording::titleOfOurs(const QString &text)
{
    return (isWanted && !text.isEmpty() && ours().contains(plain(text))) ? title(text) : text;
}

void Wording::install()
{
    if (isWanted)
        qApp->installEventFilter(new Titles(qApp));
}
