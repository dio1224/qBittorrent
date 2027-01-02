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
#pragma once

#include <QCache>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPixmap>
#include <QPointer>
#include <QSet>
#include <QSize>
#include <QStringList>
#include <QThreadPool>

#include "base/bittorrent/infohash.h"
#include "base/path.h"
#include "base/settingvalue.h"
#include "gui/search/morefrom.h"

class QJsonArray;
class QProcess;
class QTimer;

class AddTorrentManager;
class PageFinder;
class Sample;

namespace BitTorrent
{
    class Torrent;
}

struct Picture
{
    QString small;      // for lists: a web address, or file:// for one that was made here
    QString big;        // the full one, when it's known
    QString via;        // the page that knows the full one

    bool operator==(const Picture &other) const = default;
};

// Dio: the pictures of search results and downloads. For a result, only what its own page shows, or stills from the file
// itself. For a download the same, picture files inside the torrent as well, and matched artwork when there's nothing else.
// Pages are read by the script behind "Look up details", in a mode that only makes plain requests: a site that wants to
// check for a robot isn't read by itself.
class Pictures final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(Pictures)

public:
    enum class Page
    {
        Unknown,
        Waiting,
        Read,
        Asks,       // wants to check for a robot, in your own browser, too: it's only read with "Look up details"
        Failed
    };

    static void initInstance(AddTorrentManager *addTorrentManager);
    static void freeInstance();
    static Pictures *instance();
    // How much of what has been made for the screen is kept, in KB: what this Mac has room for. On one with 64 GB nothing that was seen a while ago is made again
    static int roomForPixmaps();
    // Whether this size is here to stay: then pictures are made to fit exactly, and only have to be put on the screen. While the size is being changed a
    // larger one is drawn smaller
    bool isSettled(const QSize &box);

    bool isEnabled() const;
    void setEnabled(bool enabled);
    bool isArtworkEnabled() const;
    void setArtworkEnabled(bool enabled);
    // Of search results: a few from the video itself
    bool areSearchStillsEnabled() const;
    void setSearchStillsEnabled(bool enabled);

    // ---- Search results, by the address of their page

    // The ones that are wanted now, the most important first; those of the list that's in front before all others.
    // What isn't among them any more isn't read
    void readPages(const QObject *who, const QStringList &pages, bool isInFront = false);
    Page pageState(const QString &page) const;
    bool isAsking(const QString &page) const;               // its site wants to check for a robot
    void startAfresh();                                     // for a new search
    QJsonObject pageDetails(const QString &page) const;     // what else it says: HDR, sound and so on
    QList<Picture> ofPage(const QString &page) const;
    void setPage(const QString &page, const QJsonArray &pictures);
    // The page as the browser shows it, so nothing has to be asked of its site
    void readGiven(const QString &page, const QString &html);
    // And its pictures: some sites only hand them to whoever is on their pages
    void takeGiven(const QString &address, const QByteArray &data);
    // All of the page's stills, in this order
    void setStills(const QString &page, const QList<Path> &files);
    Path stillFolder() const;
    // Their search is gone. What was saved of their pictures goes as well, unless a download shows it
    void forgetPages(const QStringList &pages);
    void forgetSearches();                  // all of them, and what else isn't a download's

    // ---- Downloads

    // With: what else the search knew, see SearchJobWidget::comesWith()
    void comesFrom(const QString &source, const QString &page, const QJsonObject &with = {});
    void setPageOf(BitTorrent::Torrent *torrent, const QString &page);
    QList<Picture> ofTorrent(const BitTorrent::TorrentID &id) const;
    bool isMusic(const BitTorrent::TorrentID &id) const;
    QString pageOf(const BitTorrent::TorrentID &id) const;
    QList<MoreFrom::Uploader> uploadersOf(const BitTorrent::TorrentID &id) const;
    // Somebody asked for them: right away, and other ones than those that are there
    void makeStillsOf(BitTorrent::Torrent *torrent);
    static bool canMakeStills(const BitTorrent::Torrent *torrent);
    static bool hasMedia(const BitTorrent::Torrent *torrent);       // something to play
    static bool isVideoFile(const QString &name);
    static bool isSoundFile(const QString &name);
    bool isMakingStills(const BitTorrent::TorrentID &id) const;
    // Its page with screenshots and details. When it isn't known, the search sites are asked
    void lookUp(BitTorrent::Torrent *torrent);
    bool isLookingUp(const BitTorrent::TorrentID &id) const;
    // What of this is going on, or why it didn't work, for half a minute
    QString doing(const BitTorrent::TorrentID &id) const;

    // ---- What a download is, for Titles: the script knows that, too

    void askAbout(const QString &key, const QString &name, const QString &kind, const QStringList &files);
    // The films and shows of a person or a studio: worksKnown() follows
    void askWorks(const QString &person);

    // ---- The pictures themselves

    // Scaled to fit, sharp on this screen. Null while it isn't here: it's fetched, and pictureReady() follows
    QPixmap pixmap(const QString &address, const QSize &box, qreal ratio, bool fill = false);
    Path smallFile(const QString &address) const;
    void fetch(const QString &address);
    void prefetch(const QString &address);      // when there's nothing more urgent
    // The full one: bigReady() follows, also when only the small one could be had
    void fetchBig(const Picture &picture);
    Path bigFile(const Picture &picture) const;

signals:
    void pageRead(const QString &page, const QJsonObject &details);
    void pageChanged(const QString &page);
    void torrentChanged(const BitTorrent::TorrentID &id);
    void pictureReady(const QString &address);
    void bigReady(const QString &small);
    void switched();
    // Nothing: nobody knows it. Not good: it couldn't be asked
    void aboutKnown(const QString &key, const QJsonObject &about, bool isGood);
    void worksKnown(const QString &person, const QJsonArray &works);

private:
    struct Wanted
    {
        QStringList pages;
        bool isInFront = false;
    };

    struct PageInfo
    {
        Page state = Page::Unknown;
        QList<Picture> pictures;
        QJsonObject details;
        int rests = 0;              // how often its site wanted to be left alone for a while
    };

    struct TorrentPictures
    {
        QString page;
        QList<Picture> fromPage;
        QStringList own;            // picture files of the torrent, as they're called here
        QStringList stills;
        QString artwork;
        bool isMusic = false;
        bool ownDone = false;
        bool stillsDone = false;
        bool raised = false;
        int stillTries = 0;
        qint64 artworkAsked = 0;
        QJsonObject with;
    };

    struct Origin
    {
        QString page;
        QJsonObject with;
    };

    struct Note
    {
        QString text;
        qint64 until = 0;           // 0: as long as it goes on
    };

    struct LookUp
    {
        QStringList pages;          // still to be read
        QString page;               // that is being read
        QString best;               // read, without pictures
        PageFinder *finder = nullptr;
        bool isSearched = false;
        QString asks;               // wants to check for a robot first
        QHash<QString, QJsonObject> uploaders;
    };

    explicit Pictures(AddTorrentManager *addTorrentManager, QObject *parent = nullptr);
    ~Pictures() override;

    // the script
    void ask(const QJsonObject &question);
    void readAnswers();
    void handleAnswer(const QJsonObject &answer);
    void readNext();

    // files
    QString fileName(const QString &address) const;
    void fetchSoon();
    void fetchNext();
    void store(const QString &address, const QByteArray &data, const Path &file);
    void stored(const QString &address, bool isPicture);
    QByteArray contentOf(const QString &address);
    bool isStandIn(const QString &address, const QByteArray &content);
    void compareMore(const QString &address);
    void checkStandIns(QList<Picture> pictures);
    void dropStandIns(const QByteArray &content);
    void tryBig(const QString &small);
    QSet<QString> neededFiles() const;
    void deleteUnused(const QSet<QString> &addresses);

    // downloads
    void consider(BitTorrent::Torrent *torrent);
    void lookAgain();
    bool takeOwn(BitTorrent::Torrent *torrent, TorrentPictures &entry);
    void takeCover(BitTorrent::Torrent *torrent);
    void makeStills();
    void beginStills(BitTorrent::Torrent *torrent, bool isAsked);
    void readNextPage(const BitTorrent::TorrentID &id);
    void pageArrived(const QString &page);
    void endLookUp(const BitTorrent::TorrentID &id, const QString &why);
    void addUploader(TorrentPictures &entry, const QJsonObject &uploader) const;
    void setNote(const BitTorrent::TorrentID &id, const QString &text, bool isOver = false);
    void takeStills(const BitTorrent::TorrentID &id, TorrentPictures &entry);
    void askForArtwork(BitTorrent::Torrent *torrent, TorrentPictures &entry);
    void forget(const BitTorrent::TorrentID &id);
    bool hasOwn(const TorrentPictures &entry) const;
    void load();
    void save();
    void changed(const BitTorrent::TorrentID &id);

    static Pictures *m_instance;

    AddTorrentManager *m_addTorrentManager = nullptr;
    SettingValue<bool> m_storeEnabled;
    SettingValue<bool> m_storeArtwork;
    SettingValue<bool> m_storeSearchStills;
    Path m_folder;
    QThreadPool m_pool;

    QProcess *m_reader = nullptr;
    QByteArray m_answers;
    QHash<QString, PageInfo> m_pages;
    QHash<const QObject *, Wanted> m_wanted;
    QSet<QString> m_reading;
    QSet<QString> m_asking;             // sites that want to check for a robot
    QHash<QString, qint64> m_resting;   // sites that want a pause, and until when
    QTimer *m_restTimer = nullptr;
    int m_readerCrashes = 0;

    QCache<QString, QPixmap> m_pixmaps;
    QTimer *m_settle = nullptr;
    QHash<int, qint64> m_askedWidths;
    QSet<int> m_settledWidths;
    QStringList m_toFetch;
    QSet<QString> m_queued;             // the same, to look something up in
    bool m_isFetchDue = false;
    QSet<QString> m_fetching;
    QSet<QString> m_missing;            // couldn't be had, or isn't a picture of anything
    QHash<QString, QByteArray> m_contents;      // of the ones from the web: a fingerprint
    QSet<QByteArray> m_standIns;                // what a site hands out for every picture that it no longer has
    QHash<QString, Picture> m_bigWanted;
    QHash<QString, QStringList> m_bigTries;
    QHash<QString, QString> m_bigFound; // small address -> the address that worked

    QHash<BitTorrent::TorrentID, TorrentPictures> m_torrents;
    QHash<QString, Origin> m_sources;   // a link that was just added
    QTimer *m_lookTimer = nullptr;
    QTimer *m_saveTimer = nullptr;
    QList<BitTorrent::TorrentID> m_stillQueue;
    QHash<BitTorrent::TorrentID, Sample *> m_stillMakers;
    QSet<BitTorrent::TorrentID> m_stillsAsked;  // of those
    QSet<QString> m_emptyStills;                // names of files with nothing to see, like the black between two scenes
    QHash<BitTorrent::TorrentID, LookUp> m_lookUps;
    QObject m_lookUpAsk;                // wants their pages
    QHash<BitTorrent::TorrentID, Note> m_notes;
    QSet<QString> m_abouts;             // that are being asked about
};
