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
#include <QMenu>
#include <QPushButton>
#include <QSet>

#include "base/global.h"

namespace
{
    // The app's own words and better ones. With the mark for a key only where the same word means something else elsewhere
    const QHash<QByteArray, QString> &words()
    {
        static const QHash<QByteArray, QString> all {
            // what one does with a download
            {"&Start", u"Resume"_s}, {"Sta&rt", u"Resume"_s}, {"Sto&p", u"Pause"_s}, {"Force Start", u"Resume Now"_s},
            {"Start torrents", u"Resume All of These"_s}, {"Stop torrents", u"Pause All of These"_s}, {"Force start torrents", u"Resume All of These Now"_s},
            {"Remove torrents", u"Remove All of These\u2026"_s},
            {"&Remove", u"Remove\u2026"_s},
            {"Force recheck", u"Check the Files Again"_s}, {"Force reannounce", u"Ask the Trackers Again"_s},
            {"Force reannounce to selected trackers", u"Ask These Trackers Again"_s}, {"Force reannounce to all trackers", u"Ask All Trackers Again"_s},
            {"Set location...", u"Move\u2026"_s}, {"Torrent options...", u"Options\u2026"_s}, {"Export .torrent...", u"Export Torrent File\u2026"_s},
            {"Open destination folder", u"Show in Finder"_s}, {"Open Destination Folder", u"Show in Finder"_s}, {"Open Folder", u"Show in Finder"_s},
            {"Open containing folder", u"Show in Finder"_s},
            {"Preview file...", u"Play a File\u2026"_s}, {"Manage content...", u"Choose and Arrange Files\u2026"_s},
            {"Super seeding mode", u"Super Seeding"_s},
            {"Magnet link", u"Magnet Link"_s},
            {"Top of Queue", u"Move to the Top"_s}, {"Bottom of Queue", u"Move to the Bottom"_s}, {"Move Up Queue", u"Move Up"_s}, {"Move Down Queue", u"Move Down"_s},
            {"Do not download", u"Don\u2019t Download"_s},
            {"Copy web seed URL", u"Copy Address"_s}, {"Edit web seed URL...", u"Edit Address\u2026"_s}, {"Add web seed...", u"Add Web Source\u2026"_s}, {"Remove web seed", u"Remove Web Source"_s},
            {"Copy tracker URL", u"Copy Address"_s}, {"Edit tracker URL...", u"Edit Address\u2026"_s},
            {"Resize columns", u"Fit Columns to What\u2019s in Them"_s},

            // states
            {"Stopped", u"Paused"_s}, {"Stalled", u"Waiting"_s}, {"[F] Downloading", u"Downloading Now"_s}, {"[F] Seeding", u"Seeding Now"_s},
            {"Downloading metadata", u"Getting Details"_s}, {"[F] Downloading metadata", u"Getting Details Now"_s}, {"Checking resume data", u"Checking"_s},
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
            {"RSS Downloader...", u"Automatic Downloads\u2026"_s}, {"Rss Downloader", u"Automatic Downloads"_s}, {"RSS Feeds", u"Feeds"_s},

            // the settings
            {"Changing Interface settings requires application restart", u"These change the next time the app opens."_s}, {"Transfer List", u"Downloads"_s},
            {"qBittorrent Section", u"Sharewright"_s}, {"libtorrent Section", u"Transfers (libtorrent)"_s}, {"Open documentation", u"What These Do"_s},
            {"Behavior", u"General"_s}, {"WebUI", u"Web Access"_s}, {"Web UI", u"Web Access"_s}, {"Search UI", u"Searches"_s}, {"Store opened tabs", u"Keep searches after quitting"_s},
            {"Also store search results", u"Keep their results, too"_s}, {"History length", u"Searches to remember"_s}, {"Allow closing tabs with middle-click", u"Close a search with the middle mouse button"_s},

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
