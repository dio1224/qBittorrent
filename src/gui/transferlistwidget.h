/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2023-2026  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2006  Christophe Dumez <chris@qbittorrent.org>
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

#include <functional>

#include <QPointer>
#include <QSet>
#include <QtContainerFwd>
#include <QTreeView>

#include "base/bittorrent/infohash.h"
#include "guiapplicationcomponent.h"
#include "pictures/picturepane.h"
#include "search/morefrom.h"
#include "transferlistmodel.h"

class QMenu;
class AboutPanel;
class ListViews;
class Path;
class PictureList;
class PictureWindow;
class TransferListSortModel;

namespace BitTorrent
{
    class Torrent;
}

enum class CopyInfohashPolicy
{
    Version1,
    Version2
};

class TransferListWidget final : public GUIApplicationComponent<QTreeView>
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TransferListWidget)

public:
    TransferListWidget(IGUIApplication *app, QWidget *parent);
    ~TransferListWidget() override;
    TransferListModel *getSourceModel() const;

    // Dio: what the panel under this list wants done
    void setPanel(AboutPanel *panel);
    bool canSendToMediawright() const;
    // whether there's anything among the selected ones for the buttons to do
    bool canStart() const;
    bool canStop() const;
    // As icons, as this list, or as a gallery
    ListViews *views() const;

public slots:
    void setSelectionCategory(const QString &category);
    void addSelectionTag(const Tag &tag);
    void removeSelectionTag(const Tag &tag);
    void clearSelectionTags();
    void setSelectedTorrentsLocation();
    void pauseSession();
    void resumeSession();
    void startSelectedTorrents();
    void forceStartSelectedTorrents();
    void startVisibleTorrents();
    void forceStartVisibleTorrents();
    void stopSelectedTorrents();
    void stopVisibleTorrents();
    void softDeleteSelectedTorrents();
    void permDeleteSelectedTorrents();
    void deleteSelectedTorrents(bool deleteLocalFiles);
    void deleteVisibleTorrents();
    void increaseQueuePosSelectedTorrents();
    void decreaseQueuePosSelectedTorrents();
    void topQueuePosSelectedTorrents();
    void bottomQueuePosSelectedTorrents();
    void copySelectedMagnetURIs() const;
    void copySelectedNames() const;
    void copyContentPaths() const;
    void copySelectedInfohashes(CopyInfohashPolicy policy) const;
    void copySelectedIDs() const;
    void copySelectedComments() const;
    void openSelectedTorrentsFolder();
    void openDestinationFolder(const BitTorrent::Torrent *torrent);
    void play(const BitTorrent::TorrentID &id);     // the film, or the first track
    void sendToMediawright();                       // what's selected
    void recheckSelectedTorrents();
    void reannounceSelectedTorrents();
    void setTorrentOptions();
    void previewSelectedTorrents();
    void hideQueuePosColumn(bool hide);
    void applyFilter(const QString &name, const TransferListModel::Column &type);
    void applyStatusFilter(int filterIndex);
    void applyCategoryFilter(const QString &category);
    void applyTagFilter(const std::optional<Tag> &tag);
    void applyTrackerFilter(const std::optional<QString> &trackerHost);
    void applyAnnounceStatusFilter(const std::optional<BitTorrent::TorrentAnnounceStatus> &announceStatus);
    void previewFile(const Path &filePath);
    void renameSelectedTorrent();

signals:
    void filesRequested();
    void currentTorrentChanged(BitTorrent::Torrent *torrent);
    void moreRequested(const MoreFrom &more);

protected:
    void keyPressEvent(QKeyEvent *event) override;

private slots:
    void torrentDoubleClicked();
    void displayListMenu();
    void displayColumnHeaderMenu();
    void currentChanged(const QModelIndex &current, const QModelIndex &previous) override;
    void selectionChanged(const QItemSelection &selected, const QItemSelection &deselected) override;
    void setSelectedTorrentsSuperSeeding(bool enabled) const;
    void setSelectedTorrentsSequentialDownload(bool enabled) const;
    void setSelectedFirstLastPiecePrio(bool enabled) const;
    void setSelectedAutoTMMEnabled(bool enabled);
    void askNewCategoryForSelection();
    void saveSettings();

private:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void openPreviewSelectDialog(const BitTorrent::Torrent *torrent);
    QModelIndex mapToSource(const QModelIndex &index) const;
    QModelIndexList mapToSource(const QModelIndexList &indexes) const;
    QModelIndex mapFromSource(const QModelIndex &index) const;
    bool loadSettings();
    QList<BitTorrent::Torrent *> getSelectedTorrents() const;       // while a menu of them is open: the ones it was opened for
    void applyTo(const QList<BitTorrent::TorrentID> &ids, const std::function<void (BitTorrent::Torrent *)> &fn) const;
    void askAddTagsForSelection();
    void editTorrentTrackers();
    void manageTorrentContent();
    void exportTorrent();
    void confirmRemoveAllTagsForSelection();
    TagSet askTagsForSelection(const QString &dialogTitle);
    void applyToSelectedTorrents(const std::function<void (BitTorrent::Torrent *const)> &fn);
    QList<BitTorrent::Torrent *> getVisibleTorrents() const;
    int visibleColumnsCount() const;
    void createPictures();
    QList<Picture> picturesOrArt(const BitTorrent::Torrent *torrent);
    void connectPane(const PicturePane *pane);
    void forCurrent(void (TransferListWidget::*act)(const QList<BitTorrent::TorrentID> &));
    void createViews();
    QModelIndex shownIndex() const;
    BitTorrent::Torrent *currentTorrent() const;
    void showChosen();
    PicturePane::Subject subjectOf(const BitTorrent::Torrent *torrent) const;
    void updateViewer();
    PictureWindow *pictureWindow();
    void showLarge(int picture);            // -1: the artwork
    void playSample();
    void addPictureActions(QMenu *menu);
    void addSendAction(QMenu *menu);
    void makeStills(const QList<BitTorrent::TorrentID> &ids);
    void lookUpPages(const QList<BitTorrent::TorrentID> &ids);
    void openPage(const BitTorrent::TorrentID &id);

    TransferListModel *m_listModel = nullptr;
    TransferListSortModel *m_sortFilterModel = nullptr;
    PictureList *m_pictureList = nullptr;
    PicturePane *m_viewer = nullptr;        // over the gallery
    QPointer<PictureWindow> m_window;       // for one picture, or a sample
    QPointer<AboutPanel> m_panel;
    ListViews *m_views = nullptr;
    const BitTorrent::Torrent *m_shownTorrent = nullptr;
    QList<BitTorrent::TorrentID> m_meant;   // by the menu that's open
    const QObject *m_menu = nullptr;
};
