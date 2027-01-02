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

#include <QImage>
#include <QList>
#include <QPixmap>
#include <QString>
#include <QWidget>

#include "base/bittorrent/infohash.h"
#include "gui/pictures/pictures.h"
#include "gui/search/lookfor.h"
#include "gui/search/morefrom.h"
#include "gui/search/releaseinfo.h"
#include "aboutfacts.h"

class QMenu;
class QTimer;
class QVariantAnimation;
class ArtStage;
class PanelButton;
class PanelScroller;

namespace BitTorrent
{
    class Torrent;
}

// Dio: what a download is and how far it has come, on one page like that of a film or an album in the store: a wide picture, the
// title's own lettering, what it's about, and only the figures that somebody wants to see. A right-click chooses those. The artwork
// turns into the other pictures of it with its arrows. A search result has the same page, with what's known of it.
class AboutPanel final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(AboutPanel)

public:
    // A search result, by whoever found it
    struct Result
    {
        QString key;                // empty: none
        QString name;
        BitTorrent::TorrentID title;        // where its artwork is, see Titles::idOf()
        ReleaseInfo release;
        QList<MoreFrom::Uploader> uploaders;
        AboutFacts::Head head;
        QList<AboutFacts::Fact> facts;
        QList<Picture> pictures;
        QString note;               // what's going on
        bool isMusic = false;
        bool isHere = false;        // it's among the downloads already
        bool canSample = false;
        bool canMakeStills = false;
        bool canLookUp = false;
        bool canOpenPage = false;
    };

    explicit AboutPanel(QWidget *parent = nullptr);
    ~AboutPanel() override;

    void setTorrent(BitTorrent::Torrent *torrent);
    void refresh();         // figures change while it's downloaded
    void setResult(const Result &result);
    void setEmptyText(const QString &text);

    int picture() const;                // that's shown, of its pictures. -1: the artwork
    void showPicture(int picture);
    void stepPicture(int by);

signals:
    void playRequested(const BitTorrent::TorrentID &id);
    void folderRequested(const BitTorrent::TorrentID &id);
    void downloadRequested();
    void sampleRequested();
    void stillsRequested();
    void lookUpRequested();
    void pageRequested();
    void pictureRequested(int picture);     // large. -1: the artwork
    void pictureTurned(int picture);
    void moreRequested(const MoreFrom &more);
    void lookRequested(const LookFor &look);

protected:
    bool event(QEvent *event) override;
    void changeEvent(QEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    // What's under everything
    enum class Ground
    {
        Plain,              // the window's own
        Dark,               // until the picture is there
        Picture,
        Blurred             // the cover or poster, out of focus
    };

    struct Ink
    {
        QColor strong;
        QColor soft;
        QColor faint;
        QColor line;
        QColor accent;
    };

    struct Column
    {
        QList<int> facts;
        int height = 0;
    };

    BitTorrent::Torrent *torrent() const;
    BitTorrent::TorrentID artID() const;
    bool isThere() const;
    QString key() const;
    QList<Picture> pictures() const;
    QList<PanelButton *> buttons() const;
    void fillMore(QMenu *menu);
    void startOver();
    void readContent();
    void readPictures();
    void arrange();
    void makeGround();
    void showGround(const QPixmap &pixmap, Ground kind);
    void updateButtons();
    void say();
    bool isOnPicture() const;
    Ink ink() const;

    int paintTitle(QPainter *painter, const QRect &area, QRect *place = nullptr) const;     // place: where it is, for a click
    void paintHead(QPainter &painter) const;
    void paintGround(QPainter &painter) const;
    void paintArt(QPainter &painter) const;
    void paintFacts(QPainter &painter, int width) const;
    void paintParts(QPainter &painter, int width) const;
    int factHeight(const AboutFacts::Fact &fact, int width) const;
    int scoreAt(const QPoint &pos) const;
    int factAt(const QPoint &pos, int *spot = nullptr) const;       // in the facts' own coordinates
    // What a click there looks for, in the panel's own coordinates or in the list's
    LookFor lookAt(const QPoint &pos, int *place = nullptr) const;
    int partAt(const QPoint &pos) const;
    void openLink(const AboutFacts::Fact &fact, const QPoint &globalPos);
    void showStory(const QPoint &globalPos);

    BitTorrent::TorrentID m_id;
    Result m_result;
    QString m_emptyText;
    ReleaseInfo m_release;
    AboutFacts::Head m_head;
    QList<AboutFacts::Fact> m_facts;

    QImage m_poster;
    QImage m_logo;
    qint64 m_logoKey = 0;
    QString m_ownFile;                  // a cover that came with it
    QImage m_own;
    QString m_groundKey;                // what the ground was made of, and for which size
    Ground m_ground = Ground::Plain;
    QPixmap m_groundPixmap;
    Ground m_oldGround = Ground::Plain;
    QPixmap m_oldGroundPixmap;
    QVariantAnimation *m_fade = nullptr;
    QTimer *m_groundTimer = nullptr;
    ArtStage *m_stage = nullptr;
    int m_firstPicture = 0;             // the ones before are the artwork itself

    QRect m_artRect;
    QRect m_textRect;
    QRect m_partsTitleRect;
    mutable QRect m_storyRect;
    mutable bool m_isStoryCut = false;
    mutable QRect m_titleRect;
    mutable QList<QRect> m_secondRects;     // of the names in the second line
    mutable QList<QRect> m_scoreRects;      // of what others thought of it
    int m_hoveredPlace = -1;                // 0: the title, 1: the heading of the list, 2 and up: names in the second line, 100 and up: the scores
    int m_hoveredPart = -1;
    int m_hoveredSpot = -1;                 // of the fact below
    QList<Column> m_columns;
    int m_columnWidth = 0;
    int m_hovered = -1;

    PanelScroller *m_factsView = nullptr;
    PanelScroller *m_partsView = nullptr;
    PanelButton *m_playButton = nullptr;
    PanelButton *m_downloadButton = nullptr;
    PanelButton *m_sampleButton = nullptr;
    PanelButton *m_sendButton = nullptr;
    PanelButton *m_folderButton = nullptr;
    PanelButton *m_moreButton = nullptr;
    QString m_note;                     // how far Mediawright is with it
};
