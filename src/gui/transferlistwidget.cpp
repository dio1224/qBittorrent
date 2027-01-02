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

#include "transferlistwidget.h"

#include <algorithm>

#include <QAbstractButton>
#include <QClipboard>
#include <QDateTime>
#include <QDebug>
#include <QDesktopServices>
#include <QFileDialog>
#include <QHeaderView>
#include <QIcon>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QMetaMethod>
#include <QMimeData>
#include <QRegularExpression>
#include <QSet>
#include <QShortcut>
#include <QUrl>
#include <QWheelEvent>

#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/bittorrent/trackerentrystatus.h"
#include "base/global.h"
#include "base/logger.h"
#include "base/path.h"
#include "base/preferences.h"
#include "base/torrentfilter.h"
#include "base/utils/compare.h"
#include "base/utils/fs.h"
#include "base/utils/misc.h"
#include "base/utils/string.h"
#include "autoexpandabledialog.h"
#include "deletionconfirmationdialog.h"
#include "interfaces/iguiapplication.h"
#include "mainwindow.h"
#include "optionsdialog.h"
#include "pictures/listviews.h"
#include "pictures/picturelist.h"
#include "pictures/picturepane.h"
#include "pictures/picturewindow.h"
#include "pictures/picturerow.h"
#include "pictures/pictures.h"
#include "pictures/sample.h"
#include "pictures/titles.h"
#include "properties/aboutpanel.h"
#include "previewselectdialog.h"
#include "search/releaseinfo.h"
#include "speedlimitdialog.h"
#include "tomediawright.h"
#include "torrentcategorydialog.h"
#include "torrentcontentlayoutdialog.h"
#include "torrentcreatordialog.h"
#include "torrentoptionsdialog.h"
#include "trackerentriesdialog.h"
#include "transferlistdelegate.h"
#include "transferlistsortmodel.h"
#include "tristateaction.h"
#include "shell/ask.h"
#include "uithememanager.h"
#include "utils.h"
#include "utils/keysequence.h"

#ifdef Q_OS_MACOS
#include "macosshiftclickhandler.h"
#include "macutilities.h"
#endif

namespace
{
    QList<BitTorrent::TorrentID> extractIDs(const QList<BitTorrent::Torrent *> &torrents)
    {
        QList<BitTorrent::TorrentID> torrentIDs;
        torrentIDs.reserve(torrents.size());
        for (const BitTorrent::Torrent *torrent : torrents)
            torrentIDs << torrent->id();
        return torrentIDs;
    }

    // the ones of them that are still there
    QList<BitTorrent::Torrent *> torrentsOf(const QList<BitTorrent::TorrentID> &ids)
    {
        QList<BitTorrent::Torrent *> torrents;
        torrents.reserve(ids.size());
        for (const BitTorrent::TorrentID &id : ids)
        {
            if (BitTorrent::Torrent *torrent = BitTorrent::Session::instance()->getTorrent(id))
                torrents << torrent;
        }
        return torrents;
    }

    bool torrentContainsPreviewableFiles(const BitTorrent::Torrent *const torrent)
    {
        if (!torrent->hasMetadata())
            return false;

        for (const Path &filePath : asConst(torrent->filePaths()))
        {
            if (Utils::Misc::isPreviewable(filePath))
                return true;
        }

        return false;
    }

    void removeTorrents(const QList<BitTorrent::Torrent *> &torrents, const bool isDeleteFileSelected)
    {
        auto *session = BitTorrent::Session::instance();
        const BitTorrent::TorrentRemoveOption removeOption = isDeleteFileSelected
                ? BitTorrent::TorrentRemoveOption::RemoveContent : BitTorrent::TorrentRemoveOption::KeepContent;
        for (const BitTorrent::Torrent *torrent : torrents)
            session->removeTorrent(torrent->id(), removeOption);
    }
}

TransferListWidget::TransferListWidget(IGUIApplication *app, QWidget *parent)
    : GUIApplicationComponent(app, parent)
    , m_listModel {new TransferListModel(this)}
    , m_sortFilterModel {new TransferListSortModel(this)}
{
    // Load settings
    const bool columnLoaded = loadSettings();

    // Create and apply delegate
    setItemDelegate(new TransferListDelegate(this));

    m_sortFilterModel->setDynamicSortFilter(true);
    m_sortFilterModel->setSourceModel(m_listModel);
    m_sortFilterModel->setFilterKeyColumn(TransferListModel::TR_NAME);
    m_sortFilterModel->setFilterRole(Qt::DisplayRole);
    m_sortFilterModel->setSortCaseSensitivity(Qt::CaseInsensitive);
    m_sortFilterModel->setSortRole(TransferListModel::UnderlyingDataRole);
    setModel(m_sortFilterModel);

    // Visual settings
    setUniformRowHeights(true);
    setRootIsDecorated(false);
    setAllColumnsShowFocus(true);
    setSortingEnabled(true);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setItemsExpandable(false);
    setAutoScroll(true);
    setAcceptDrops(true);
    setDragDropMode(QAbstractItemView::DropOnly);
    setDropIndicatorShown(true);
#if defined(Q_OS_MACOS)
    setAttribute(Qt::WA_MacShowFocusRect, false);
    new MacOSShiftClickHandler(this);
#endif
    header()->setFirstSectionMovable(true);
    header()->setStretchLastSection(false);
    header()->setTextElideMode(Qt::ElideRight);

    // Default hidden columns
    if (!columnLoaded)
    {
        setColumnHidden(TransferListModel::TR_CREATE_DATE, true);
        setColumnHidden(TransferListModel::TR_ADD_DATE, true);
        setColumnHidden(TransferListModel::TR_SEED_DATE, true);
        setColumnHidden(TransferListModel::TR_UPLIMIT, true);
        setColumnHidden(TransferListModel::TR_DLLIMIT, true);
        setColumnHidden(TransferListModel::TR_TRACKER, true);
        setColumnHidden(TransferListModel::TR_AMOUNT_DOWNLOADED, true);
        setColumnHidden(TransferListModel::TR_AMOUNT_UPLOADED, true);
        setColumnHidden(TransferListModel::TR_AMOUNT_DOWNLOADED_SESSION, true);
        setColumnHidden(TransferListModel::TR_AMOUNT_UPLOADED_SESSION, true);
        setColumnHidden(TransferListModel::TR_AMOUNT_LEFT, true);
        setColumnHidden(TransferListModel::TR_TIME_ELAPSED, true);
        setColumnHidden(TransferListModel::TR_SAVE_PATH, true);
        setColumnHidden(TransferListModel::TR_DOWNLOAD_PATH, true);
        setColumnHidden(TransferListModel::TR_INFOHASH_V1, true);
        setColumnHidden(TransferListModel::TR_INFOHASH_V2, true);
        setColumnHidden(TransferListModel::TR_COMPLETED, true);
        setColumnHidden(TransferListModel::TR_RATIO_LIMIT, true);
        setColumnHidden(TransferListModel::TR_POPULARITY, true);
        setColumnHidden(TransferListModel::TR_SEEN_COMPLETE_DATE, true);
        setColumnHidden(TransferListModel::TR_LAST_ACTIVITY, true);
        setColumnHidden(TransferListModel::TR_TOTAL_SIZE, true);
        setColumnHidden(TransferListModel::TR_REANNOUNCE, true);
        setColumnHidden(TransferListModel::TR_PRIVATE, true);
    }

    //Ensure that at least one column is visible at all times
    bool atLeastOne = false;
    for (int i = 0; i < TransferListModel::NB_COLUMNS; ++i)
    {
        if (!isColumnHidden(i))
        {
            atLeastOne = true;
            break;
        }
    }
    if (!atLeastOne)
        setColumnHidden(TransferListModel::TR_NAME, false);

    //When adding/removing columns between versions some may
    //end up being size 0 when the new version is launched with
    //a conf file from the previous version.
    for (int i = 0; i < TransferListModel::NB_COLUMNS; ++i)
    {
        if ((columnWidth(i) <= 0) && (!isColumnHidden(i)))
            resizeColumnToContents(i);
    }

    setContextMenuPolicy(Qt::CustomContextMenu);

    // Listen for list events
    connect(this, &QAbstractItemView::doubleClicked, this, &TransferListWidget::torrentDoubleClicked);
    connect(this, &QWidget::customContextMenuRequested, this, &TransferListWidget::displayListMenu);
    header()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(header(), &QWidget::customContextMenuRequested, this, &TransferListWidget::displayColumnHeaderMenu);
    connect(header(), &QHeaderView::sectionMoved, this, &TransferListWidget::saveSettings);
    connect(header(), &QHeaderView::sectionResized, this, &TransferListWidget::saveSettings);
    connect(header(), &QHeaderView::sortIndicatorChanged, this, &TransferListWidget::saveSettings);

    const auto *editHotkey = new QShortcut(Qt::Key_F2, this, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
    connect(editHotkey, &QShortcut::activated, this, &TransferListWidget::renameSelectedTorrent);
    const auto *deleteHotkey = new QShortcut(Utils::KeySequence::deleteItem(), this, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
    connect(deleteHotkey, &QShortcut::activated, this, &TransferListWidget::softDeleteSelectedTorrents);
    const auto *permDeleteHotkey = new QShortcut(Utils::KeySequence::permanentlyDeleteItem(), this, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
    connect(permDeleteHotkey, &QShortcut::activated, this, &TransferListWidget::permDeleteSelectedTorrents);
    const auto *doubleClickHotkeyReturn = new QShortcut(Qt::Key_Return, this, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
    connect(doubleClickHotkeyReturn, &QShortcut::activated, this, &TransferListWidget::torrentDoubleClicked);
    const auto *doubleClickHotkeyEnter = new QShortcut(Qt::Key_Enter, this, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
    connect(doubleClickHotkeyEnter, &QShortcut::activated, this, &TransferListWidget::torrentDoubleClicked);
    const auto *recheckHotkey = new QShortcut((Qt::CTRL | Qt::Key_R), this, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
    connect(recheckHotkey, &QShortcut::activated, this, &TransferListWidget::recheckSelectedTorrents);
    const auto *forceStartHotkey = new QShortcut((Qt::CTRL | Qt::Key_M), this, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
    connect(forceStartHotkey, &QShortcut::activated, this, &TransferListWidget::forceStartSelectedTorrents);

    createPictures();
}

TransferListWidget::~TransferListWidget()
{
    // Save settings
    saveSettings();
}

TransferListModel *TransferListWidget::getSourceModel() const
{
    return m_listModel;
}

void TransferListWidget::previewFile(const Path &filePath)
{
    Utils::Gui::openPath(filePath);
}

QModelIndex TransferListWidget::mapToSource(const QModelIndex &index) const
{
    Q_ASSERT(index.isValid());
    if (index.model() == m_sortFilterModel)
        return m_sortFilterModel->mapToSource(index);
    return index;
}

QModelIndexList TransferListWidget::mapToSource(const QModelIndexList &indexes) const
{
    QModelIndexList result;
    result.reserve(indexes.size());
    for (const QModelIndex &index : indexes)
        result.append(mapToSource(index));

    return result;
}

QModelIndex TransferListWidget::mapFromSource(const QModelIndex &index) const
{
    Q_ASSERT(index.isValid());
    Q_ASSERT(index.model() == m_sortFilterModel);
    return m_sortFilterModel->mapFromSource(index);
}

void TransferListWidget::torrentDoubleClicked()
{
    const QModelIndexList selectedIndexes = selectionModel()->selectedRows();
    if ((selectedIndexes.size() != 1) || !selectedIndexes.first().isValid())
        return;

    const QModelIndex index = m_listModel->index(mapToSource(selectedIndexes.first()).row());
    BitTorrent::Torrent *const torrent = m_listModel->torrentHandle(index);
    if (!torrent)
        return;

    int action;
    if (torrent->isFinished())
        action = Preferences::instance()->getActionOnDblClOnTorrentFn();
    else
        action = Preferences::instance()->getActionOnDblClOnTorrentDl();

    switch (action)
    {
    case TOGGLE_STOP:
        if (torrent->isStopped())
            torrent->start();
        else
            torrent->stop();
        break;
    case PREVIEW_FILE:
        if (torrentContainsPreviewableFiles(torrent))
        {
            openPreviewSelectDialog(torrent);
        }
        else
        {
            openDestinationFolder(torrent);
        }
        break;
    case OPEN_DEST:
        openDestinationFolder(torrent);
        break;
    case SHOW_OPTIONS:
        setTorrentOptions();
        break;
    }
}

QList<BitTorrent::Torrent *> TransferListWidget::getSelectedTorrents() const
{
    // One may leave the list while the menu is open, or another be selected: what's chosen there is still about the same ones
    if (m_menu)
        return torrentsOf(m_meant);

    const QModelIndexList selectedRows = selectionModel()->selectedRows();

    QList<BitTorrent::Torrent *> torrents;
    torrents.reserve(selectedRows.size());
    for (const QModelIndex &index : selectedRows)
        torrents << m_listModel->torrentHandle(mapToSource(index));
    return torrents;
}

QList<BitTorrent::Torrent *> TransferListWidget::getVisibleTorrents() const
{
    const int visibleTorrentsCount = m_sortFilterModel->rowCount();

    QList<BitTorrent::Torrent *> torrents;
    torrents.reserve(visibleTorrentsCount);
    for (int i = 0; i < visibleTorrentsCount; ++i)
        torrents << m_listModel->torrentHandle(mapToSource(m_sortFilterModel->index(i, 0)));
    return torrents;
}

void TransferListWidget::setSelectedTorrentsLocation()
{
    const QList<BitTorrent::Torrent *> torrents = getSelectedTorrents();
    if (torrents.isEmpty())
        return;

    // what's asked below is about these, whatever is selected by the time it's answered
    const QList<BitTorrent::TorrentID> ids = extractIDs(torrents);

    // Dio: moving an unfinished download is how half-downloaded movies end up on the NAS
    QStringList unfinished;
    for (const BitTorrent::Torrent *torrent : torrents)
    {
        if (!torrent->isFinished())
            unfinished.append(u"%1 (%2%)"_s.arg(torrent->name(), QString::number(torrent->progress() * 100, 'f', 1)));
    }
    if (!unfinished.isEmpty())
    {
        QMessageBox box {QMessageBox::Warning
                , tr("Not finished downloading", "", unfinished.size())
                , ((torrents.size() == 1) ? tr("\u201c%1\u201d isn't finished yet.").arg(torrents.first()->name()) : tr("%n of the selected downloads isn't finished yet.", "", unfinished.size()))
                , (QMessageBox::Cancel | QMessageBox::Yes), this};
        box.setInformativeText(tr("It will keep downloading in the new place, but parts of it are still missing. "
                "Don't copy or watch it until qBittorrent says it's finished.") + ((torrents.size() == 1) ? QString() : (u"\n\n"_s + unfinished.join(u'\n'))));
        box.button(QMessageBox::Yes)->setText(tr("Move Anyway"));
        box.setDefaultButton(QMessageBox::Cancel);
        if (box.exec() != QMessageBox::Yes)
            return;
    }

    const QList<BitTorrent::Torrent *> stillThere = torrentsOf(ids);
    if (stillThere.isEmpty())
        return;

    const Path oldLocation = stillThere[0]->savePath();

    auto *fileDialog = new QFileDialog(this, tr("Choose save path"), oldLocation.data());
    fileDialog->setAttribute(Qt::WA_DeleteOnClose);
    fileDialog->setFileMode(QFileDialog::Directory);
    fileDialog->setOptions(QFileDialog::DontConfirmOverwrite | QFileDialog::ShowDirsOnly | QFileDialog::HideNameFilterDetails);
    connect(fileDialog, &QDialog::accepted, this, [ids, fileDialog]()
    {
        const Path newLocation {fileDialog->selectedFiles().constFirst()};
        if (!newLocation.exists())
            return;

        // Actually move storage
        for (BitTorrent::Torrent *const torrent : asConst(torrentsOf(ids)))
        {
            torrent->setAutoTMMEnabled(false);
            torrent->setSavePath(newLocation);
        }
    });

    fileDialog->open();
}

void TransferListWidget::pauseSession()
{
    BitTorrent::Session::instance()->pause();
}

void TransferListWidget::resumeSession()
{
    BitTorrent::Session::instance()->resume();
}

void TransferListWidget::startSelectedTorrents()
{
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
        torrent->start();
}

void TransferListWidget::forceStartSelectedTorrents()
{
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
        torrent->start(BitTorrent::TorrentOperatingMode::Forced);
}

void TransferListWidget::startVisibleTorrents()
{
    for (BitTorrent::Torrent *const torrent : asConst(getVisibleTorrents()))
        torrent->start();
}

void TransferListWidget::forceStartVisibleTorrents()
{
    for (BitTorrent::Torrent *const torrent : asConst(getVisibleTorrents()))
        torrent->start(BitTorrent::TorrentOperatingMode::Forced);
}

void TransferListWidget::stopSelectedTorrents()
{
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
        torrent->stop();
}

void TransferListWidget::stopVisibleTorrents()
{
    for (BitTorrent::Torrent *const torrent : asConst(getVisibleTorrents()))
        torrent->stop();
}

void TransferListWidget::softDeleteSelectedTorrents()
{
    deleteSelectedTorrents(false);
}

void TransferListWidget::permDeleteSelectedTorrents()
{
    deleteSelectedTorrents(true);
}

void TransferListWidget::deleteSelectedTorrents(const bool deleteLocalFiles)
{
    if (app()->mainWindow()->currentTabWidget() != this) return;

    const QList<BitTorrent::Torrent *> torrents = getSelectedTorrents();
    if (torrents.empty()) return;

    if (Preferences::instance()->confirmTorrentDeletion())
    {
        auto *dialog = new DeletionConfirmationDialog(this, torrents.size(), torrents[0]->name(), deleteLocalFiles);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        // the ones it names, and no others that came to be selected while it waited
        connect(dialog, &DeletionConfirmationDialog::accepted, this, [ids = extractIDs(torrents), dialog]()
        {
            removeTorrents(torrentsOf(ids), dialog->isRemoveContentSelected());
        });
        dialog->open();
    }
    else
    {
        removeTorrents(torrents, deleteLocalFiles);
    }
}

void TransferListWidget::deleteVisibleTorrents()
{
    const QList<BitTorrent::Torrent *> torrents = getVisibleTorrents();
    if (torrents.empty()) return;

    if (Preferences::instance()->confirmTorrentDeletion())
    {
        auto *dialog = new DeletionConfirmationDialog(this, torrents.size(), torrents[0]->name(), false);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        connect(dialog, &DeletionConfirmationDialog::accepted, this, [this, dialog]()
        {
            // Some torrents might be removed when waiting for user input, so refetch the torrent list
            // NOTE: this will only work when dialog is modal
            removeTorrents(getVisibleTorrents(), dialog->isRemoveContentSelected());
        });
        dialog->open();
    }
    else
    {
        removeTorrents(torrents, false);
    }
}

void TransferListWidget::increaseQueuePosSelectedTorrents()
{
    qDebug() << Q_FUNC_INFO;
    if (app()->mainWindow()->currentTabWidget() == this)
        BitTorrent::Session::instance()->increaseTorrentsQueuePos(extractIDs(getSelectedTorrents()));
}

void TransferListWidget::decreaseQueuePosSelectedTorrents()
{
    qDebug() << Q_FUNC_INFO;
    if (app()->mainWindow()->currentTabWidget() == this)
        BitTorrent::Session::instance()->decreaseTorrentsQueuePos(extractIDs(getSelectedTorrents()));
}

void TransferListWidget::topQueuePosSelectedTorrents()
{
    if (app()->mainWindow()->currentTabWidget() == this)
        BitTorrent::Session::instance()->topTorrentsQueuePos(extractIDs(getSelectedTorrents()));
}

void TransferListWidget::bottomQueuePosSelectedTorrents()
{
    if (app()->mainWindow()->currentTabWidget() == this)
        BitTorrent::Session::instance()->bottomTorrentsQueuePos(extractIDs(getSelectedTorrents()));
}

void TransferListWidget::copySelectedMagnetURIs() const
{
    QStringList magnetUris;
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
        magnetUris << torrent->createMagnetURI();

    qApp->clipboard()->setText(magnetUris.join(u'\n'));
}

void TransferListWidget::copySelectedNames() const
{
    QStringList torrentNames;
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
        torrentNames << torrent->name();

    qApp->clipboard()->setText(torrentNames.join(u'\n'));
}

void TransferListWidget::copyContentPaths() const
{
    QStringList contentPaths;
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
    {
        const Path contentPath = torrent->contentPath();
        if (!contentPath.isEmpty())
            contentPaths << contentPath.toString();
    }

    qApp->clipboard()->setText(contentPaths.join(u'\n'));
}

void TransferListWidget::copySelectedInfohashes(const CopyInfohashPolicy policy) const
{
    const auto selectedTorrents = getSelectedTorrents();
    QStringList infoHashes;
    infoHashes.reserve(selectedTorrents.size());
    switch (policy)
    {
    case CopyInfohashPolicy::Version1:
        for (const BitTorrent::Torrent *torrent : selectedTorrents)
        {
            if (const auto infoHash = torrent->infoHash().v1(); infoHash.isValid())
                infoHashes << infoHash.toString();
        }
        break;
    case CopyInfohashPolicy::Version2:
        for (const BitTorrent::Torrent *torrent : selectedTorrents)
        {
            if (const auto infoHash = torrent->infoHash().v2(); infoHash.isValid())
                infoHashes << infoHash.toString();
        }
        break;
    }

    qApp->clipboard()->setText(infoHashes.join(u'\n'));
}

void TransferListWidget::copySelectedIDs() const
{
    QStringList torrentIDs;
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
        torrentIDs << torrent->id().toString();

    qApp->clipboard()->setText(torrentIDs.join(u'\n'));
}

void TransferListWidget::copySelectedComments() const
{
    QStringList torrentComments;
    for (const BitTorrent::Torrent *torrent : asConst(getSelectedTorrents()))
    {
        if (!torrent->comment().isEmpty())
            torrentComments << torrent->comment();
    }

    qApp->clipboard()->setText(torrentComments.join(u"\n---------\n"));
}

void TransferListWidget::hideQueuePosColumn(bool hide)
{
    setColumnHidden(TransferListModel::TR_QUEUE_POSITION, hide);
    if (!hide && (columnWidth(TransferListModel::TR_QUEUE_POSITION) == 0))
        resizeColumnToContents(TransferListModel::TR_QUEUE_POSITION);
}

void TransferListWidget::openSelectedTorrentsFolder()
{
    QSet<Path> paths;
#ifdef Q_OS_MACOS
    // On macOS you expect both the files and folders to be opened in their parent
    // folders prehilighted for opening, so we use a custom method.
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
    {
        const Path contentPath = torrent->contentPath();
        paths.insert(!contentPath.isEmpty() ? contentPath : torrent->savePath());
    }
    MacUtils::openFiles(PathList(paths.cbegin(), paths.cend()));
#else
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
    {
        const Path contentPath = torrent->contentPath();
        const Path openedPath = (!contentPath.isEmpty() ? contentPath : torrent->savePath());
        if (!paths.contains(openedPath))
        {
            if (torrent->filesCount() == 1)
                Utils::Gui::openFolderSelect(openedPath);
            else
                Utils::Gui::openPath(openedPath);
        }
        paths.insert(openedPath);
    }
#endif // Q_OS_MACOS
}

void TransferListWidget::openDestinationFolder(const BitTorrent::Torrent *const torrent)
{
    const Path contentPath = torrent->contentPath();
    const Path openedPath = (!contentPath.isEmpty() ? contentPath : torrent->savePath());
#ifdef Q_OS_MACOS
    MacUtils::openFiles({openedPath});
#else
    if (torrent->filesCount() == 1)
        Utils::Gui::openFolderSelect(openedPath);
    else
        Utils::Gui::openPath(openedPath);
#endif
}

void TransferListWidget::previewSelectedTorrents()
{
    for (const BitTorrent::Torrent *torrent : asConst(getSelectedTorrents()))
    {
        if (torrentContainsPreviewableFiles(torrent))
        {
            openPreviewSelectDialog(torrent);
        }
        else
        {
            QMessageBox::critical(this, tr("Unable to preview"), tr("The selected torrent \"%1\" does not contain previewable files")
                .arg(torrent->name()));
        }
    }
}

void TransferListWidget::setTorrentOptions()
{
    const QList<BitTorrent::Torrent *> selectedTorrents = getSelectedTorrents();
    if (selectedTorrents.empty()) return;

    auto *dialog = new TorrentOptionsDialog {this, selectedTorrents};
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->open();
}

void TransferListWidget::recheckSelectedTorrents()
{
    const QList<BitTorrent::TorrentID> ids = extractIDs(getSelectedTorrents());
    if (Preferences::instance()->confirmTorrentRecheck())
    {
        bool isAlways = false;
        if (!Shell::ask(this, tr("Check the files again?"), tr("It reads everything that's on this Mac already, which takes a while for large downloads. What's missing or damaged is downloaded again."), tr("Check"), false, &isAlways))
            return;
        if (isAlways)
            Preferences::instance()->setConfirmTorrentRecheck(false);
    }

    for (BitTorrent::Torrent *const torrent : asConst(torrentsOf(ids)))
        torrent->forceRecheck();
}

void TransferListWidget::reannounceSelectedTorrents()
{
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
    {
        torrent->forceReannounce();
        torrent->forceDHTAnnounce();
    }
}

int TransferListWidget::visibleColumnsCount() const
{
    int count = 0;
    for (int i = 0, iMax = header()->count(); i < iMax; ++i)
    {
        if (!isColumnHidden(i))
            ++count;
    }

    return count;
}

// hide/show columns menu
void TransferListWidget::displayColumnHeaderMenu()
{
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->setTitle(tr("Column visibility"));
    menu->setToolTipsVisible(true);

    for (int i = 0; i < TransferListModel::NB_COLUMNS; ++i)
    {
        if (!BitTorrent::Session::instance()->isQueueingSystemEnabled() && (i == TransferListModel::TR_QUEUE_POSITION))
            continue;

        const auto columnName = m_listModel->headerData(i, Qt::Horizontal, Qt::DisplayRole).toString();
        const QVariant columnToolTip = m_listModel->headerData(i, Qt::Horizontal, Qt::ToolTipRole);
        QAction *action = menu->addAction(columnName, this, [this, i](const bool checked)
        {
            if (!checked && (visibleColumnsCount() <= 1))
                return;

            setColumnHidden(i, !checked);

            if (checked && (columnWidth(i) <= 5))
                resizeColumnToContents(i);

            saveSettings();
        });
        action->setCheckable(true);
        action->setChecked(!isColumnHidden(i));
        if (!columnToolTip.isNull())
            action->setToolTip(columnToolTip.toString());
    }

    menu->addSeparator();
    QAction *resizeAction = menu->addAction(tr("Resize columns"), this, [this]()
    {
        for (int i = 0, count = header()->count(); i < count; ++i)
        {
            if (!isColumnHidden(i))
                resizeColumnToContents(i);
        }
        saveSettings();
    });
    resizeAction->setToolTip(tr("Resize all non-hidden columns to the size of their contents"));

    menu->popup(QCursor::pos());
}

void TransferListWidget::setSelectedTorrentsSuperSeeding(const bool enabled) const
{
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
    {
        if (torrent->hasMetadata())
            torrent->setSuperSeeding(enabled);
    }
}

void TransferListWidget::setSelectedTorrentsSequentialDownload(const bool enabled) const
{
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
        torrent->setSequentialDownload(enabled);
}

void TransferListWidget::setSelectedFirstLastPiecePrio(const bool enabled) const
{
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
        torrent->setFirstLastPiecePriority(enabled);
}

void TransferListWidget::setSelectedAutoTMMEnabled(const bool enabled)
{
    const QList<BitTorrent::TorrentID> ids = extractIDs(getSelectedTorrents());
    if (enabled && !Shell::ask(this, tr("Let the category choose the folder?"), tr("The files are moved there if they're somewhere else now."), tr("Move Them")))
        return;

    for (BitTorrent::Torrent *const torrent : asConst(torrentsOf(ids)))
        torrent->setAutoTMMEnabled(enabled);
}

void TransferListWidget::askNewCategoryForSelection()
{
    const QList<BitTorrent::TorrentID> ids = extractIDs(getSelectedTorrents());
    const QString newCategoryName = TorrentCategoryDialog::createCategory(this);
    if (!newCategoryName.isEmpty())
        applyTo(ids, [&newCategoryName](BitTorrent::Torrent *torrent) { torrent->setCategory(newCategoryName); });
}

void TransferListWidget::askAddTagsForSelection()
{
    const QList<BitTorrent::TorrentID> ids = extractIDs(getSelectedTorrents());
    const TagSet tags = askTagsForSelection(tr("Add tags"));
    for (const Tag &tag : tags)
        applyTo(ids, [&tag](BitTorrent::Torrent *torrent) { torrent->addTag(tag); });
}

void TransferListWidget::editTorrentTrackers()
{
    const QList<BitTorrent::Torrent *> torrents = getSelectedTorrents();
    QList<BitTorrent::TrackerEntry> commonTrackers;

    if (!torrents.empty())
    {
        for (const BitTorrent::TrackerEntryStatus &status : asConst(torrents[0]->trackers()))
            commonTrackers.append({.url = status.url, .tier = status.tier});

        for (const BitTorrent::Torrent *torrent : torrents)
        {
            QSet<BitTorrent::TrackerEntry> trackerSet;
            for (const BitTorrent::TrackerEntryStatus &status : asConst(torrent->trackers()))
                trackerSet.insert({.url = status.url, .tier = status.tier});

            commonTrackers.removeIf([&trackerSet](const BitTorrent::TrackerEntry &entry)
            {
                return !trackerSet.contains(entry);
            });
        }
    }

    auto *trackerDialog = new TrackerEntriesDialog(this);
    trackerDialog->setAttribute(Qt::WA_DeleteOnClose);
    trackerDialog->setTrackers(commonTrackers);

    connect(trackerDialog, &QDialog::accepted, this, [ids = extractIDs(torrents), trackerDialog]()
    {
        for (BitTorrent::Torrent *torrent : asConst(torrentsOf(ids)))
            torrent->replaceTrackers(trackerDialog->trackers());
    });

    trackerDialog->open();
}

void TransferListWidget::manageTorrentContent()
{
    const QList<BitTorrent::Torrent *> torrents = getSelectedTorrents();
    if (torrents.size() != 1)
        return;

    BitTorrent::Torrent *const torrent = torrents.first();
    auto *dialog = new TorrentContentLayoutDialog(torrent, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(torrent, &QObject::destroyed, dialog, &QDialog::reject);
    dialog->open();
}

void TransferListWidget::exportTorrent()
{
    const QList<BitTorrent::TorrentID> ids = extractIDs(getSelectedTorrents());
    if (ids.isEmpty())
        return;

    auto *fileDialog = new QFileDialog(this, tr("Choose folder to save exported .torrent files"));
    fileDialog->setAttribute(Qt::WA_DeleteOnClose);
    fileDialog->setFileMode(QFileDialog::Directory);
    fileDialog->setOptions(QFileDialog::ShowDirsOnly);
    connect(fileDialog, &QFileDialog::fileSelected, this, [this, ids](const QString &dir)
    {
        const QList<BitTorrent::Torrent *> torrents = torrentsOf(ids);
        if (torrents.isEmpty())
            return;

        const Path savePath {dir};
        if (!savePath.exists())
            return;

        const QString errorMsg = tr("Export .torrent file failed. Torrent: \"%1\". Save path: \"%2\". Reason: \"%3\"");

        bool hasError = false;
        for (const BitTorrent::Torrent *torrent : torrents)
        {
            const QString validName = Utils::Fs::toValidFileName(torrent->name());
            QString torrentExportFilename = u"%1.torrent"_s.arg(validName);
            Path newTorrentPath = savePath / Path(torrentExportFilename);
            int counter = 0;
            while (newTorrentPath.exists())
            {
                // Append number to torrent name to make it unique
                torrentExportFilename = u"%1 (%2).torrent"_s.arg(validName).arg(++counter);
                newTorrentPath = savePath / Path(torrentExportFilename);
            }

            if (const nonstd::expected<void, QString> result = torrent->exportToFile(newTorrentPath); !result)
            {
                LogMsg(errorMsg.arg(torrent->name(), newTorrentPath.toString(), result.error()) , Log::WARNING);
                hasError = true;
            }
        }

        if (hasError)
        {
            QMessageBox::warning(this, tr("Export .torrent file error")
                , tr("Errors occurred when exporting .torrent files. Check execution log for details."));
        }
    });

    fileDialog->open();
}

void TransferListWidget::confirmRemoveAllTagsForSelection()
{
    const QList<BitTorrent::TorrentID> ids = extractIDs(getSelectedTorrents());
    if (Shell::ask(this, tr("Remove all tags from the selected downloads?"), {}, tr("Remove Tags")))
        applyTo(ids, [](BitTorrent::Torrent *torrent) { torrent->clearTags(); });
}

TagSet TransferListWidget::askTagsForSelection(const QString &dialogTitle)
{
    TagSet tags;
    bool invalid = true;
    while (invalid)
    {
        bool ok = false;
        invalid = false;
        const QString tagsInput = AutoExpandableDialog::getText(
            this, dialogTitle, tr("Tags, with commas between them:"), QLineEdit::Normal, {}, &ok).trimmed();
        if (!ok || tagsInput.isEmpty())
            return {};

        const QStringList tagStrings = tagsInput.split(u',', Qt::SkipEmptyParts);
        tags.clear();
        for (const QString &tagStr : tagStrings)
        {
            const Tag tag {tagStr};
            if (!tag.isValid())
            {
                QMessageBox::warning(this, tr("Invalid tag"), tr("Tag name: '%1' is invalid").arg(tag.toString()));
                invalid = true;
            }

            if (!invalid)
                tags.insert(tag);
        }
    }

    return tags;
}

void TransferListWidget::applyToSelectedTorrents(const std::function<void (BitTorrent::Torrent *const)> &fn)
{
    applyTo(extractIDs(getSelectedTorrents()), fn);
}

void TransferListWidget::applyTo(const QList<BitTorrent::TorrentID> &ids, const std::function<void (BitTorrent::Torrent *)> &fn) const
{
    for (BitTorrent::Torrent *torrent : asConst(torrentsOf(ids)))
        fn(torrent);
}

void TransferListWidget::renameSelectedTorrent()
{
    const QList<BitTorrent::Torrent *> torrents = getSelectedTorrents();
    if (torrents.size() != 1)
        return;

    // Ask for a new Name
    const BitTorrent::TorrentID id = torrents.first()->id();
    bool ok = false;
    QString name = AutoExpandableDialog::getText(this, tr("Rename"), tr("New name:"), QLineEdit::Normal, torrents.first()->name(), &ok);
    if (ok && !name.isEmpty())
    {
        name.replace(QRegularExpression(u"\r?\n|\r"_s), u" "_s);
        applyTo({id}, [&name](BitTorrent::Torrent *torrent) { torrent->setName(name); });
    }
}

void TransferListWidget::setSelectionCategory(const QString &category)
{
    applyToSelectedTorrents([&category](BitTorrent::Torrent *torrent) { torrent->setCategory(category); });
}

void TransferListWidget::addSelectionTag(const Tag &tag)
{
    applyToSelectedTorrents([&tag](BitTorrent::Torrent *const torrent) { torrent->addTag(tag); });
}

void TransferListWidget::removeSelectionTag(const Tag &tag)
{
    applyToSelectedTorrents([&tag](BitTorrent::Torrent *const torrent) { torrent->removeTag(tag); });
}

void TransferListWidget::clearSelectionTags()
{
    applyToSelectedTorrents([](BitTorrent::Torrent *const torrent) { torrent->clearTags(); });
}

void TransferListWidget::displayListMenu()
{
    const QModelIndexList selectedIndexes = selectionModel()->selectedRows();
    if (selectedIndexes.isEmpty())
        return;

    auto *listMenu = new QMenu(this);
    listMenu->setAttribute(Qt::WA_DeleteOnClose);
    listMenu->setToolTipsVisible(true);
    m_menu = nullptr;
    m_meant = extractIDs(getSelectedTorrents());
    m_menu = listMenu;
    connect(listMenu, &QObject::destroyed, this, [this](const QObject *menu)
    {
        if (menu == m_menu)
            m_menu = nullptr;
    });

    // Create actions

    auto *actionStart = new QAction(UIThemeManager::instance()->getIcon(u"torrent-start"_s, u"media-playback-start"_s), tr("&Start", "Resume/start the torrent"), listMenu);
    connect(actionStart, &QAction::triggered, this, &TransferListWidget::startSelectedTorrents);
    auto *actionStop = new QAction(UIThemeManager::instance()->getIcon(u"torrent-stop"_s, u"media-playback-pause"_s), tr("Sto&p", "Stop the torrent"), listMenu);
    connect(actionStop, &QAction::triggered, this, &TransferListWidget::stopSelectedTorrents);
    auto *actionForceStart = new QAction(UIThemeManager::instance()->getIcon(u"torrent-start-forced"_s, u"media-playback-start"_s), tr("Force Star&t", "Force Resume/start the torrent"), listMenu);
    actionForceStart->setToolTip(tr("Starts even when as many as allowed are running already"));
    connect(actionForceStart, &QAction::triggered, this, &TransferListWidget::forceStartSelectedTorrents);
    auto *actionLineUp = new QAction(tr("Back in the Queue"), listMenu);
    connect(actionLineUp, &QAction::triggered, this, &TransferListWidget::startSelectedTorrents);
    auto *actionDelete = new QAction(UIThemeManager::instance()->getIcon(u"list-remove"_s), tr("&Remove", "Remove the torrent"), listMenu);
    connect(actionDelete, &QAction::triggered, this, &TransferListWidget::softDeleteSelectedTorrents);
    auto *actionPreviewFile = new QAction(UIThemeManager::instance()->getIcon(u"view-preview"_s), tr("Pre&view file..."), listMenu);
    connect(actionPreviewFile, &QAction::triggered, this, &TransferListWidget::previewSelectedTorrents);
    auto *actionTorrentOptions = new QAction(UIThemeManager::instance()->getIcon(u"configure"_s), tr("Torrent &options..."), listMenu);
    connect(actionTorrentOptions, &QAction::triggered, this, &TransferListWidget::setTorrentOptions);
    auto *actionOpenDestinationFolder = new QAction(UIThemeManager::instance()->getIcon(u"directory"_s), tr("Open destination &folder"), listMenu);
    connect(actionOpenDestinationFolder, &QAction::triggered, this, &TransferListWidget::openSelectedTorrentsFolder);
    auto *actionIncreaseQueuePos = new QAction(UIThemeManager::instance()->getIcon(u"go-up"_s), tr("Move &up", "i.e. move up in the queue"), listMenu);
    connect(actionIncreaseQueuePos, &QAction::triggered, this, &TransferListWidget::increaseQueuePosSelectedTorrents);
    auto *actionDecreaseQueuePos = new QAction(UIThemeManager::instance()->getIcon(u"go-down"_s), tr("Move &down", "i.e. Move down in the queue"), listMenu);
    connect(actionDecreaseQueuePos, &QAction::triggered, this, &TransferListWidget::decreaseQueuePosSelectedTorrents);
    auto *actionTopQueuePos = new QAction(UIThemeManager::instance()->getIcon(u"go-top"_s), tr("Move to &top", "i.e. Move to top of the queue"), listMenu);
    connect(actionTopQueuePos, &QAction::triggered, this, &TransferListWidget::topQueuePosSelectedTorrents);
    auto *actionBottomQueuePos = new QAction(UIThemeManager::instance()->getIcon(u"go-bottom"_s), tr("Move to &bottom", "i.e. Move to bottom of the queue"), listMenu);
    connect(actionBottomQueuePos, &QAction::triggered, this, &TransferListWidget::bottomQueuePosSelectedTorrents);
    auto *actionSetTorrentPath = new QAction(UIThemeManager::instance()->getIcon(u"set-location"_s, u"inode-directory"_s), tr("Set loc&ation..."), listMenu);
    connect(actionSetTorrentPath, &QAction::triggered, this, &TransferListWidget::setSelectedTorrentsLocation);
    auto *actionForceRecheck = new QAction(UIThemeManager::instance()->getIcon(u"force-recheck"_s, u"document-edit-verify"_s), tr("Force rec&heck"), listMenu);
    connect(actionForceRecheck, &QAction::triggered, this, &TransferListWidget::recheckSelectedTorrents);
    auto *actionForceReannounce = new QAction(UIThemeManager::instance()->getIcon(u"reannounce"_s, u"document-edit-verify"_s), tr("Force r&eannounce"), listMenu);
    connect(actionForceReannounce, &QAction::triggered, this, &TransferListWidget::reannounceSelectedTorrents);
    auto *actionCopyMagnetLink = new QAction(UIThemeManager::instance()->getIcon(u"torrent-magnet"_s, u"kt-magnet"_s), tr("&Magnet link"), listMenu);
    connect(actionCopyMagnetLink, &QAction::triggered, this, &TransferListWidget::copySelectedMagnetURIs);
    auto *actionCopyID = new QAction(UIThemeManager::instance()->getIcon(u"help-about"_s, u"edit-copy"_s), tr("Torrent &ID"), listMenu);
    connect(actionCopyID, &QAction::triggered, this, &TransferListWidget::copySelectedIDs);
    auto *actionCopyComment = new QAction(UIThemeManager::instance()->getIcon(u"edit-copy"_s), tr("&Comment"), listMenu);
    connect(actionCopyComment, &QAction::triggered, this, &TransferListWidget::copySelectedComments);
    auto *actionCopyName = new QAction(UIThemeManager::instance()->getIcon(u"name"_s, u"edit-copy"_s), tr("&Name"), listMenu);
    connect(actionCopyName, &QAction::triggered, this, &TransferListWidget::copySelectedNames);
    auto *actionCopyHash1 = new QAction(UIThemeManager::instance()->getIcon(u"hash"_s, u"edit-copy"_s), tr("Info &hash v1"), listMenu);
    connect(actionCopyHash1, &QAction::triggered, this, [this]() { copySelectedInfohashes(CopyInfohashPolicy::Version1); });
    auto *actionCopyHash2 = new QAction(UIThemeManager::instance()->getIcon(u"hash"_s, u"edit-copy"_s), tr("Info h&ash v2"), listMenu);
    connect(actionCopyHash2, &QAction::triggered, this, [this]() { copySelectedInfohashes(CopyInfohashPolicy::Version2); });
    auto *actionCopyContentPath = new QAction(UIThemeManager::instance()->getIcon(u"directory"_s, u"edit-copy"_s), tr("Content &Path"), listMenu);
    connect(actionCopyContentPath, &QAction::triggered, this, &TransferListWidget::copyContentPaths);
    auto *actionSuperSeedingMode = new TriStateAction(tr("Super seeding mode"), listMenu);
    connect(actionSuperSeedingMode, &QAction::triggered, this, &TransferListWidget::setSelectedTorrentsSuperSeeding);
    auto *actionRename = new QAction(UIThemeManager::instance()->getIcon(u"edit-rename"_s), tr("Re&name..."), listMenu);
    connect(actionRename, &QAction::triggered, this, &TransferListWidget::renameSelectedTorrent);
    auto *actionManageContent = new QAction(UIThemeManager::instance()->getIcon(u"edit-rename"_s), tr("Manage content..."), listMenu);
    connect(actionManageContent, &QAction::triggered, this, &TransferListWidget::manageTorrentContent);
    auto *actionSequentialDownload = new TriStateAction(tr("Download in sequential order"), listMenu);
    connect(actionSequentialDownload, &QAction::triggered, this, &TransferListWidget::setSelectedTorrentsSequentialDownload);
    auto *actionFirstLastPiecePrio = new TriStateAction(tr("Download first and last pieces first"), listMenu);
    connect(actionFirstLastPiecePrio, &QAction::triggered, this, &TransferListWidget::setSelectedFirstLastPiecePrio);
    auto *actionAutoTMM = new TriStateAction(tr("Automatic Torrent Management"), listMenu);
    actionAutoTMM->setToolTip(tr("Automatic mode means that various torrent properties (e.g. save path) will be decided by the associated category"));
    connect(actionAutoTMM, &QAction::triggered, this, &TransferListWidget::setSelectedAutoTMMEnabled);
    auto *actionEditTracker = new QAction(UIThemeManager::instance()->getIcon(u"edit-rename"_s), tr("Edit trac&kers..."), listMenu);
    connect(actionEditTracker, &QAction::triggered, this, &TransferListWidget::editTorrentTrackers);
    auto *actionExportTorrent = new QAction(UIThemeManager::instance()->getIcon(u"edit-copy"_s), tr("E&xport .torrent..."), listMenu);
    connect(actionExportTorrent, &QAction::triggered, this, &TransferListWidget::exportTorrent);
    // End of actions

    // Enable/disable stop/start action given the DL state
    bool needsStop = false, needsStart = false, needsPreview = false;
    bool oneForced = false, oneLinedUp = false;
    bool allSameSuperSeeding = true;
    bool superSeedingMode = false;
    bool allSameSequentialDownloadMode = true, allSamePrioFirstlast = true;
    bool sequentialDownloadMode = false, prioritizeFirstLast = false;
    bool oneHasMetadata = false, oneNotFinished = false;
    bool allSameCategory = true;
    bool allSameAutoTMM = true;
    bool firstAutoTMM = false;
    QString firstCategory;
    bool first = true;
    TagSet tagsInAny;
    TagSet tagsInAll;
    bool hasInfohashV1 = false, hasInfohashV2 = false;
    bool oneCanForceReannounce = false;

    for (const QModelIndex &index : selectedIndexes)
    {
        const BitTorrent::Torrent *torrent = m_listModel->torrentHandle(mapToSource(index));
        if (!torrent)
            continue;

        if (firstCategory.isEmpty() && first)
            firstCategory = torrent->category();
        if (firstCategory != torrent->category())
            allSameCategory = false;

        const TagSet torrentTags = torrent->tags();
        tagsInAny.unite(torrentTags);

        if (first)
        {
            firstAutoTMM = torrent->isAutoTMMEnabled();
            tagsInAll = torrentTags;
        }
        else
        {
            tagsInAll.intersect(torrentTags);
        }

        if (firstAutoTMM != torrent->isAutoTMMEnabled())
             allSameAutoTMM = false;

        if (torrent->hasMetadata())
            oneHasMetadata = true;
        if (!torrent->isFinished())
        {
            oneNotFinished = true;
            if (first)
            {
                sequentialDownloadMode = torrent->isSequentialDownload();
                prioritizeFirstLast = torrent->hasFirstLastPiecePriority();
            }
            else
            {
                if (sequentialDownloadMode != torrent->isSequentialDownload())
                    allSameSequentialDownloadMode = false;
                if (prioritizeFirstLast != torrent->hasFirstLastPiecePriority())
                    allSamePrioFirstlast = false;
            }
        }
        else
        {
            if (!oneNotFinished && allSameSuperSeeding && torrent->hasMetadata())
            {
                if (first)
                    superSeedingMode = torrent->superSeeding();
                else if (superSeedingMode != torrent->superSeeding())
                    allSameSuperSeeding = false;
            }
        }

        (torrent->isForced() ? oneForced : oneLinedUp) = true;
        // each of them can be resumed or paused, never both. One in trouble has to be resumed to go on
        const bool isStopped = torrent->isStopped();
        (isStopped || torrent->isErrored() || torrent->hasMissingFiles() ? needsStart : needsStop) = true;

        if (torrent->hasMetadata())
            needsPreview = true;

        if (!hasInfohashV1 && torrent->infoHash().v1().isValid())
            hasInfohashV1 = true;
        if (!hasInfohashV2 && torrent->infoHash().v2().isValid())
            hasInfohashV2 = true;

        first = false;

        const bool rechecking = torrent->isChecking();
        const bool queued = torrent->isQueued();
        if (!isStopped && !rechecking && !queued)
            oneCanForceReannounce = true;

        if (oneHasMetadata && oneNotFinished && !allSameSequentialDownloadMode
            && !allSamePrioFirstlast && !allSameSuperSeeding && !allSameCategory
            && needsStart && needsStop && oneForced && oneLinedUp && needsPreview && !allSameAutoTMM
            && hasInfohashV1 && hasInfohashV2 && oneCanForceReannounce)
        {
            break;
        }
    }

    // What's wanted most comes first. What only says something to somebody who knows torrents has a menu of its own (Dio, Jan 1: "what is the
    // difference between Resume and Resume Now?")
    // one that's finished only goes on for others
    if (!oneNotFinished && oneHasMetadata)
    {
        actionStart->setText(tr("Seed"));
        actionStart->setToolTip(tr("Shares it with others"));
        actionStop->setText(tr("Stop Seeding"));
    }
    if (needsStart)
        listMenu->addAction(actionStart);
    if (needsStop)
        listMenu->addAction(actionStop);
    if (needsPreview)
        listMenu->addAction(actionPreviewFile);
    addSendAction(listMenu);
    listMenu->addAction(actionOpenDestinationFolder);
    listMenu->addSeparator();
    addPictureActions(listMenu);
    listMenu->addSeparator();
    if (selectedIndexes.size() == 1)
    {
        // where they can be ticked
        if (oneHasMetadata)
            listMenu->addAction(UIThemeManager::instance()->getIcon(u"checked-completed"_s), tr("Choose Files\u2026"), this, &TransferListWidget::filesRequested);
        listMenu->addAction(actionRename);
    }
    listMenu->addAction(actionSetTorrentPath);

    // Category Menu
    QStringList categories = BitTorrent::Session::instance()->categories();
    std::ranges::sort(categories, Utils::Compare::NaturalLessThan<Qt::CaseInsensitive>());

    QMenu *categoryMenu = listMenu->addMenu(UIThemeManager::instance()->getIcon(u"view-categories"_s), tr("Categor&y"));

    categoryMenu->addAction(UIThemeManager::instance()->getIcon(u"list-add"_s), tr("&New...", "New category...")
        , this, &TransferListWidget::askNewCategoryForSelection);
    QAction *noCategory = categoryMenu->addAction(tr("No Category"), this, [this]() { setSelectionCategory(u""_s); });
    noCategory->setCheckable(true);
    noCategory->setChecked(allSameCategory && firstCategory.isEmpty());
    categoryMenu->addSeparator();

    for (const QString &category : asConst(categories))
    {
        const QString escapedCategory = QString(category).replace(u'&', u"&&"_s);  // avoid '&' becomes accelerator key
        QAction *categoryAction = categoryMenu->addAction(UIThemeManager::instance()->getIcon(u"view-categories"_s), escapedCategory
            , this, [this, category]() { setSelectionCategory(category); });

        if (allSameCategory && (category == firstCategory))
        {
            categoryAction->setCheckable(true);
            categoryAction->setChecked(true);
        }
    }

    // Tag Menu
    QMenu *tagsMenu = listMenu->addMenu(UIThemeManager::instance()->getIcon(u"tags"_s, u"view-categories"_s), tr("Ta&gs"));

    tagsMenu->addAction(UIThemeManager::instance()->getIcon(u"list-add"_s), tr("&Add...", "Add / assign multiple tags...")
        , this, &TransferListWidget::askAddTagsForSelection);
    QAction *noTags = tagsMenu->addAction(UIThemeManager::instance()->getIcon(u"edit-clear"_s), tr("&Remove All", "Remove all tags")
        , this, [this]()
    {
        if (Preferences::instance()->confirmRemoveAllTags())
            confirmRemoveAllTagsForSelection();
        else
            clearSelectionTags();
    });
    noTags->setEnabled(!tagsInAny.isEmpty());
    tagsMenu->addSeparator();

    const TagSet tags = BitTorrent::Session::instance()->tags();
    for (const Tag &tag : asConst(tags))
    {
        auto *action = new TriStateAction(Utils::Gui::tagToWidgetText(tag), tagsMenu);
        action->setCloseOnInteraction(false);

        const Qt::CheckState initialState = tagsInAll.contains(tag) ? Qt::Checked
                                            : tagsInAny.contains(tag) ? Qt::PartiallyChecked : Qt::Unchecked;
        action->setCheckState(initialState);

        connect(action, &QAction::toggled, this, [this, tag](const bool checked)
        {
            if (checked)
                addSelectionTag(tag);
            else
                removeSelectionTag(tag);
        });

        tagsMenu->addAction(action);
    }

    listMenu->addSeparator();
    QMenu *expertMenu = listMenu->addMenu(tr("Advanced"));
    expertMenu->setToolTipsVisible(true);
    if (BitTorrent::Session::instance()->isQueueingSystemEnabled() && oneNotFinished)
    {
        expertMenu->addAction(actionTopQueuePos);
        expertMenu->addAction(actionIncreaseQueuePos);
        expertMenu->addAction(actionDecreaseQueuePos);
        expertMenu->addAction(actionBottomQueuePos);
        if (oneLinedUp)
            expertMenu->addAction(actionForceStart);
        if (oneForced)
            expertMenu->addAction(actionLineUp);
        expertMenu->addSeparator();
    }
    if (oneHasMetadata)
        expertMenu->addAction(actionForceRecheck);
    // We can not force reannounce torrents that are stopped/errored/checking/missing files/queued.
    // We may already have the tracker list from magnet url. So we can force reannounce torrents without metadata anyway.
    actionForceReannounce->setEnabled(oneCanForceReannounce);
    if (!oneCanForceReannounce)
        actionForceReannounce->setToolTip(tr("Only while it's running"));
    expertMenu->addAction(actionForceReannounce);
    expertMenu->addSeparator();
    expertMenu->addAction(actionTorrentOptions);
    expertMenu->addAction(actionEditTracker);
    if ((selectedIndexes.size() == 1) && oneHasMetadata)
        expertMenu->addAction(actionManageContent);
    expertMenu->addSeparator();
    if (oneNotFinished)
    {
        actionSequentialDownload->setCheckState(allSameSequentialDownloadMode
            ? (sequentialDownloadMode ? Qt::Checked : Qt::Unchecked)
            : Qt::PartiallyChecked);
        expertMenu->addAction(actionSequentialDownload);

        actionFirstLastPiecePrio->setCheckState(allSamePrioFirstlast
            ? (prioritizeFirstLast ? Qt::Checked : Qt::Unchecked)
            : Qt::PartiallyChecked);
        expertMenu->addAction(actionFirstLastPiecePrio);
    }
    else if (oneHasMetadata)
    {
        actionSuperSeedingMode->setCheckState(allSameSuperSeeding
            ? (superSeedingMode ? Qt::Checked : Qt::Unchecked)
            : Qt::PartiallyChecked);
        expertMenu->addAction(actionSuperSeedingMode);
    }
    actionAutoTMM->setCheckState(allSameAutoTMM
        ? (firstAutoTMM ? Qt::Checked : Qt::Unchecked)
        : Qt::PartiallyChecked);
    expertMenu->addAction(actionAutoTMM);
    expertMenu->addSeparator();

    QMenu *copySubMenu = expertMenu->addMenu(UIThemeManager::instance()->getIcon(u"edit-copy"_s), tr("&Copy"));
    copySubMenu->addAction(actionCopyName);
    copySubMenu->addAction(actionCopyHash1);
    actionCopyHash1->setEnabled(hasInfohashV1);
    copySubMenu->addAction(actionCopyHash2);
    actionCopyHash2->setEnabled(hasInfohashV2);
    copySubMenu->addAction(actionCopyMagnetLink);
    copySubMenu->addAction(actionCopyID);
    copySubMenu->addAction(actionCopyComment);
    copySubMenu->addAction(actionCopyContentPath);

    actionExportTorrent->setToolTip(tr("Exported torrent is not necessarily the same as the imported"));
    expertMenu->addAction(actionExportTorrent);

    listMenu->addSeparator();
    listMenu->addAction(actionDelete);

    listMenu->popup(QCursor::pos());
}

void TransferListWidget::currentChanged(const QModelIndex &current, const QModelIndex &previous)
{
    qDebug("CURRENT CHANGED");

    // Call base class to ensure Qt's accessibility system is notified of focus changes.
    // This is critical for screen readers to announce the currently selected torrent.
    // Without this call, users relying on assistive technologies cannot effectively
    // navigate the torrent list with keyboard arrow keys.
    QTreeView::currentChanged(current, previous);

    // Fix scrolling to the lowermost visible torrent
    if (current.isValid())
        QMetaObject::invokeMethod(this, [this, current] { scrollTo(current); }, Qt::QueuedConnection);
    showChosen();
}

void TransferListWidget::selectionChanged(const QItemSelection &selected, const QItemSelection &deselected)
{
    QTreeView::selectionChanged(selected, deselected);
    showChosen();
}

void TransferListWidget::showChosen()
{
    // both of them come with one click, and the lists in the panel start over each time
    if (BitTorrent::Torrent *torrent = currentTorrent(); torrent != m_shownTorrent)
    {
        m_shownTorrent = torrent;
        emit currentTorrentChanged(torrent);
    }
    // the list may still be busy changing
    QMetaObject::invokeMethod(this, &TransferListWidget::updateViewer, Qt::QueuedConnection);
}

void TransferListWidget::applyCategoryFilter(const QString &category)
{
    if (category.isNull())
        m_sortFilterModel->disableCategoryFilter();
    else
        m_sortFilterModel->setCategoryFilter(category);
}

void TransferListWidget::applyTagFilter(const std::optional<Tag> &tag)
{
    if (!tag)
        m_sortFilterModel->disableTagFilter();
    else
        m_sortFilterModel->setTagFilter(*tag);
}

void TransferListWidget::applyTrackerFilter(const std::optional<QString> &trackerHost)
{
    m_sortFilterModel->setTrackerFilter(trackerHost);
}

void TransferListWidget::applyAnnounceStatusFilter(const std::optional<BitTorrent::TorrentAnnounceStatus> &announceStatus)
{
    m_sortFilterModel->setAnnounceStatusFilter(announceStatus);
}

void TransferListWidget::applyFilter(const QString &name, const TransferListModel::Column &type)
{
    m_sortFilterModel->setFilterKeyColumn(type);
    const QString pattern = (Preferences::instance()->getRegexAsFilteringPatternForTransferList()
                ? name : Utils::String::wildcardToRegexPattern(name));
    m_sortFilterModel->setFilterRegularExpression(QRegularExpression(pattern, QRegularExpression::CaseInsensitiveOption));
    if (m_views)
        m_views->showBeginning();
}

void TransferListWidget::applyStatusFilter(const int filterIndex)
{
    const auto filterType = static_cast<TorrentFilter::Status>(filterIndex);
    m_sortFilterModel->setStatusFilter(((filterType >= TorrentFilter::All) && (filterType < TorrentFilter::_Count)) ? filterType : TorrentFilter::All);
    // Select first item if nothing is selected
    if (selectionModel()->selectedRows(0).empty() && (m_sortFilterModel->rowCount() > 0))
    {
        qDebug("Nothing is selected, selecting first row: %s", qUtf8Printable(m_sortFilterModel->index(0, TransferListModel::TR_NAME).data().toString()));
        selectionModel()->setCurrentIndex(m_sortFilterModel->index(0, TransferListModel::TR_NAME), QItemSelectionModel::SelectCurrent | QItemSelectionModel::Rows);
    }
}

void TransferListWidget::saveSettings()
{
    Preferences::instance()->setTransHeaderState(header()->saveState());
}

bool TransferListWidget::loadSettings()
{
    return header()->restoreState(Preferences::instance()->getTransHeaderState());
}

void TransferListWidget::dragEnterEvent(QDragEnterEvent *event)
{
    if (const QMimeData *data = event->mimeData(); data->hasText() || data->hasUrls())
    {
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
}

void TransferListWidget::dragMoveEvent(QDragMoveEvent *event)
{
    event->acceptProposedAction();  // required, otherwise we won't get `dropEvent`
}

void TransferListWidget::dropEvent(QDropEvent *event)
{
    event->acceptProposedAction();

    QStringList files;

    const QMimeData *mimeData = event->mimeData();
    if (mimeData->hasText())
    {
        const QString text = mimeData->text();
        const QList<QStringView> parts = QStringView(text).split(u'\n', Qt::SkipEmptyParts);
        files.reserve(parts.size());

        for (const QStringView part : parts)
        {
            const QStringView partTrimmed = part.trimmed();
            if (partTrimmed.isEmpty())
                continue;

            const QString file = partTrimmed.toString();
            const QUrl url {file};
            files.append(url.isLocalFile() ? url.toLocalFile() : file);
        }
    }
    else if (mimeData->hasUrls())
    {
        const QList<QUrl> urls = mimeData->urls();
        files.reserve(urls.size());

        for (const QUrl &url : urls)
        {
            if (url.isEmpty())
                continue;

            files.append(url.isLocalFile()
                ? url.toLocalFile()
                : url.toString(QUrl::EncodeSpaces));  // otherwise it will decode spaces
        }
    }

    // differentiate ".torrent" files/links & magnet links from others
    QStringList torrentFiles, otherFiles;
    torrentFiles.reserve(files.size());
    otherFiles.reserve(files.size());
    for (const QString &file : asConst(files))
    {
        if (Utils::Misc::isTorrentLink(file))
            torrentFiles << file;
        else
            otherFiles << file;
    }

    // Download torrents
    if (!torrentFiles.isEmpty())
    {
        for (const QString &file : asConst(torrentFiles))
            app()->addTorrentManager()->addTorrent(file);

        return;
    }

    // Create torrent
    for (const QString &file : asConst(otherFiles))
    {
        auto torrentCreator = new TorrentCreatorDialog(this, Path(file));
        torrentCreator->setAttribute(Qt::WA_DeleteOnClose);
        torrentCreator->show();

        // currently only handle the first entry
        // this is a stub that can be expanded later to create many torrents at once
        break;
    }
}

void TransferListWidget::wheelEvent(QWheelEvent *event)
{
    if (event->modifiers() & Qt::ShiftModifier)
    {
        // Shift + scroll = horizontal scroll
        event->accept();
        QWheelEvent scrollHEvent {event->position(), event->globalPosition()
            , event->pixelDelta(), event->angleDelta().transposed(), event->buttons()
            , event->modifiers(), event->phase(), event->inverted(), event->source()};
        QTreeView::wheelEvent(&scrollHEvent);
        return;
    }

    QTreeView::wheelEvent(event);  // event delegated to base class
}

void TransferListWidget::openPreviewSelectDialog(const BitTorrent::Torrent *torrent)
{
    auto *dialog = new PreviewSelectDialog(this, torrent);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    // Qt::QueuedConnection is required to prevent a bug on wayland compositors where the preview won't open.
    // It occurs when the window focus shifts immediately after TransferListWidget::previewFile has been called.
    connect(dialog, &PreviewSelectDialog::readyToPreviewFile, this, &TransferListWidget::previewFile, Qt::QueuedConnection);
    dialog->show();
}

// ---- Pictures and samples

void TransferListWidget::createPictures()
{
    const auto torrentOf = [this](const QModelIndex &index) { return m_listModel->torrentHandle(m_sortFilterModel->mapToSource(index)); };
    m_pictureList = new PictureList(this, TransferListModel::TR_NAME, [this, torrentOf](const QModelIndex &index) -> PictureList::Entry
    {
        const BitTorrent::Torrent *torrent = torrentOf(index);
        if (!torrent)
            return {};
        return {.key = torrent->id().toString(), .pictures = picturesOrArt(torrent)};
    });
    static_cast<TransferListDelegate *>(itemDelegate())->setPictures(m_pictureList);
    // the first time there's a picture in front of the name
    if (SettingValue<bool> isPlaced {u"Dio/DownloadPicturesPlaced"_s}; !isPlaced.get(false))
    {
        setColumnWidth(TransferListModel::TR_NAME, std::max(420, (columnWidth(TransferListModel::TR_NAME) + PictureRow::BOX.width() + 16)));
        isPlaced = true;
    }

    m_viewer = new PicturePane(PicturePane::Place::Gallery, this);
    m_viewer->hide();
    connectPane(m_viewer);
    connect(m_viewer, &QWidget::customContextMenuRequested, this, &TransferListWidget::displayListMenu);
    const auto choose = [this, torrentOf](const QModelIndex &index, const int picture) -> bool
    {
        const BitTorrent::Torrent *torrent = torrentOf(index);
        if (!torrent)
            return false;
        selectionModel()->setCurrentIndex(index, (selectionModel()->isRowSelected(index.row(), index.parent()) ? QItemSelectionModel::NoUpdate
            : (QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows)));
        m_pictureList->setCurrent(torrent->id().toString(), picture);
        return true;
    };
    // the panel under the list turns to it. Without the panel it opens large
    connect(m_pictureList, &PictureList::opened, this, [this, choose](const QModelIndex &index, const int picture)
    {
        if (!choose(index, picture))
            return;
        if (m_panel && m_panel->isVisible())
            QMetaObject::invokeMethod(m_panel.data(), [panel = m_panel, picture] { panel->showPicture(picture); }, Qt::QueuedConnection);
        else
            showLarge(picture);
    });
    connect(m_pictureList, &PictureList::enlarged, this, [this, choose](const QModelIndex &index, const int picture)
    {
        if (choose(index, picture))
            showLarge(picture);
    });
    connect(Pictures::instance(), &Pictures::torrentChanged, this, [this](const BitTorrent::TorrentID &id)
    {
        viewport()->update();
        if (const BitTorrent::Torrent *torrent = currentTorrent(); torrent && (torrent->id() == id))
            updateViewer();
    });
    connect(Titles::instance(), &Titles::artReady, this, [this](const BitTorrent::TorrentID &id)
    {
        if (!Titles::instance()->isArtAsked(id))
            return;
        viewport()->update();
        if (const BitTorrent::Torrent *torrent = currentTorrent(); torrent && (torrent->id() == id))
            updateViewer();
    });
    createViews();
    connect(Pictures::instance(), &Pictures::switched, this, &TransferListWidget::updateViewer);
}

// Its stills, or the artwork of what it is for as long as there are none. Asked for when it's painted, so only what's looked at is looked up
QList<Picture> TransferListWidget::picturesOrArt(const BitTorrent::Torrent *torrent)
{
    if (const QList<Picture> stills = Pictures::instance()->ofTorrent(torrent->id()); !stills.isEmpty())
        return stills;
    return Titles::instance()->artOf(torrent);
}

// What the buttons of a large view do
void TransferListWidget::connectPane(const PicturePane *pane)
{
    connect(pane, &PicturePane::currentChanged, m_pictureList, &PictureList::setCurrent);
    connect(pane, &PicturePane::sampleRequested, this, &TransferListWidget::playSample);
    connect(pane, &PicturePane::stillsRequested, this, [this] { forCurrent(&TransferListWidget::makeStills); });
    connect(pane, &PicturePane::lookUpRequested, this, [this] { forCurrent(&TransferListWidget::lookUpPages); });
    connect(pane, &PicturePane::pageRequested, this, [this]
    {
        if (const BitTorrent::Torrent *torrent = currentTorrent())
            openPage(torrent->id());
    });
}

void TransferListWidget::forCurrent(void (TransferListWidget::*act)(const QList<BitTorrent::TorrentID> &))
{
    if (const BitTorrent::Torrent *torrent = currentTorrent())
        (this->*act)({torrent->id()});
}

void TransferListWidget::setPanel(AboutPanel *panel)
{
    m_panel = panel;
    connect(panel, &AboutPanel::playRequested, this, &TransferListWidget::play);
    connect(panel, &AboutPanel::folderRequested, this, [this](const BitTorrent::TorrentID &id)
    {
        if (const BitTorrent::Torrent *torrent = BitTorrent::Session::instance()->getTorrent(id))
            openDestinationFolder(torrent);
    });
    connect(panel, &AboutPanel::moreRequested, this, &TransferListWidget::moreRequested);
    connect(panel, &AboutPanel::sampleRequested, this, &TransferListWidget::playSample);
    connect(panel, &AboutPanel::stillsRequested, this, [this] { forCurrent(&TransferListWidget::makeStills); });
    connect(panel, &AboutPanel::lookUpRequested, this, [this] { forCurrent(&TransferListWidget::lookUpPages); });
    connect(panel, &AboutPanel::pageRequested, this, [this]
    {
        if (const BitTorrent::Torrent *torrent = currentTorrent())
            openPage(torrent->id());
    });
    connect(panel, &AboutPanel::pictureRequested, this, &TransferListWidget::showLarge);
    connect(panel, &AboutPanel::pictureTurned, this, [this](const int picture)
    {
        if (const BitTorrent::Torrent *torrent = currentTorrent(); torrent && (picture >= 0))
            m_pictureList->setCurrent(torrent->id().toString(), picture);
    });
}

void TransferListWidget::createViews()
{
    using Column = TransferListModel::Column;
    const auto value = [](const QModelIndex &index, const Column column) { return index.siblingAtColumn(column).data(TransferListModel::UnderlyingDataRole); };

    m_views = new ListViews(this, TransferListModel::TR_NAME, m_pictureList, m_viewer, Look::of(Look::Where::Downloads));
    m_views->setSortColumns({TransferListModel::TR_NAME, TransferListModel::TR_SIZE, TransferListModel::TR_PROGRESS, TransferListModel::TR_STATUS, TransferListModel::TR_SEEDS
        , TransferListModel::TR_DLSPEED, TransferListModel::TR_ETA, TransferListModel::TR_RATIO, TransferListModel::TR_ADD_DATE, TransferListModel::TR_SEED_DATE});
    m_views->setGroupings({
        {u"status"_s, tr("Status"), [value](const QModelIndex &index)
        {
            using BitTorrent::TorrentState;
            const auto state = value(index, TransferListModel::TR_STATUS).value<TorrentState>();
            const bool isThere = value(index, TransferListModel::TR_PROGRESS).toDouble() >= 100;
            switch (state)
            {
            case TorrentState::Downloading:
            case TorrentState::ForcedDownloading:
            case TorrentState::DownloadingMetadata:
            case TorrentState::ForcedDownloadingMetadata:
                return PictureGrid::Place {0, tr("Downloading")};
            case TorrentState::StalledDownloading:
                return PictureGrid::Place {1, tr("Waiting for Sources")};
            case TorrentState::QueuedDownloading:
            case TorrentState::QueuedUploading:
                return PictureGrid::Place {2, tr("Queued")};
            case TorrentState::Error:
            case TorrentState::MissingFiles:
                return PictureGrid::Place {3, tr("With Errors")};
            case TorrentState::CheckingDownloading:
            case TorrentState::CheckingUploading:
            case TorrentState::CheckingResumeData:
            case TorrentState::Moving:
                return PictureGrid::Place {4, tr("Checking and Moving")};
            case TorrentState::StoppedDownloading:
                return PictureGrid::Place {5, tr("Stopped")};
            case TorrentState::Uploading:
            case TorrentState::ForcedUploading:
            case TorrentState::StalledUploading:
                return PictureGrid::Place {6, tr("Seeding")};
            default:
                return isThere ? PictureGrid::Place {7, tr("Completed")} : PictureGrid::Place {8, tr("Other")};
            }
        }},
        {u"category"_s, tr("Category"), [](const QModelIndex &index)
        {
            const QString category = index.siblingAtColumn(TransferListModel::TR_CATEGORY).data().toString();
            return category.isEmpty() ? PictureGrid::Place {1, tr("Uncategorized")} : PictureGrid::Place {0, category};
        }},
        {u"kind"_s, tr("Kind"), [](const QModelIndex &index)
        {
            return ListViews::byKind(PictureRow::kindOf(index.siblingAtColumn(TransferListModel::TR_NAME).data().toString()));
        }},
        {u"date"_s, tr("Date Added"), [value](const QModelIndex &index) { return ListViews::byDate(value(index, TransferListModel::TR_ADD_DATE).toDateTime()); }},
        {u"size"_s, tr("Size"), [value](const QModelIndex &index) { return ListViews::bySize(value(index, TransferListModel::TR_SIZE).toLongLong()); }}
    });
    m_views->setEmptyText(tr("Nothing here"));
    const auto torrentOf = [this](const QModelIndex &index) { return m_listModel->torrentHandle(m_sortFilterModel->mapToSource(index)); };
    m_views->setTiles([value, torrentOf](const QModelIndex &index)
    {
        QStringList detail;
        const PictureRow::Content content = TransferListDelegate::contentOf(index, detail);
        const bool isWhole = (content.progress < 0) || (content.progress >= 1);
        PictureGrid::Tile tile;
        tile.title = content.title;
        tile.kind = content.kind;
        tile.mark = index.siblingAtColumn(TransferListModel::TR_NAME).data(Qt::DecorationRole).value<QIcon>();
        tile.progress = content.progress;
        if (isWhole)
        {
            tile.detail = detail.join(u" \u00B7 "_s);
            const QDateTime added = value(index, TransferListModel::TR_ADD_DATE).toDateTime();
            tile.more = added.isValid() ? QLocale().toString(added.date(), QLocale::ShortFormat) : QString();
        }
        else
        {
            tile.detail = detail.takeFirst();
            tile.more = detail.join(u" \u00B7 "_s);
        }
        if (const BitTorrent::Torrent *torrent = torrentOf(index))
        {
            if (const QString doing = Pictures::instance()->doing(torrent->id()); !doing.isEmpty())
                tile.more = doing;
        }
        return tile;
    });
    connect(m_views, &ListViews::shown, this, &TransferListWidget::updateViewer);
}

ListViews *TransferListWidget::views() const
{
    return m_views;
}

// The one that the panel is about. A list makes its first line the current one when it gets the keyboard, without choosing it
QModelIndex TransferListWidget::shownIndex() const
{
    const QModelIndex index = currentIndex();
    if ((m_views && m_views->isGallery()) || (index.isValid() && selectionModel()->isRowSelected(index.row(), index.parent())))
        return index;
    return selectionModel()->selectedRows().value(0);
}

BitTorrent::Torrent *TransferListWidget::currentTorrent() const
{
    const QModelIndex index = shownIndex();
    return index.isValid() ? m_listModel->torrentHandle(m_sortFilterModel->mapToSource(index)) : nullptr;
}

PicturePane::Subject TransferListWidget::subjectOf(const BitTorrent::Torrent *torrent) const
{
    const auto *pictures = Pictures::instance();
    const QModelIndex row = m_sortFilterModel->mapToSource(shownIndex());
    PicturePane::Subject subject;
    subject.key = torrent->id().toString();
    subject.title = torrent->name();
    subject.detail = QStringList {row.siblingAtColumn(TransferListModel::TR_SIZE).data().toString(), row.siblingAtColumn(TransferListModel::TR_STATUS).data().toString()}.join(u" \u00B7 "_s);
    subject.pictures = pictures->ofTorrent(torrent->id());
    subject.current = m_pictureList->current(subject.key);
    subject.note = torrent->hasMetadata() ? tr("No pictures yet. They're taken from the video as soon as enough of it is here") : tr("Getting its details...");
    subject.isMusic = pictures->isMusic(torrent->id());
    subject.canSample = Sample::isPossible() && torrentContainsPreviewableFiles(torrent);
    if (!subject.canSample && torrent->hasMetadata())
        subject.note = tr("There are no pictures of this one");
    subject.canMakeStills = Pictures::canMakeStills(torrent) && !pictures->isMakingStills(torrent->id());
    subject.canLookUp = !pictures->isLookingUp(torrent->id());
    subject.canOpenPage = !pictures->pageOf(torrent->id()).isEmpty();
    return subject;
}

void TransferListWidget::updateViewer()
{
    const BitTorrent::Torrent *torrent = currentTorrent();
    const QString doing = torrent ? Pictures::instance()->doing(torrent->id()) : QString();
    if (m_views->isGallery())
    {
        PicturePane::Subject subject = torrent ? subjectOf(torrent) : PicturePane::Subject {.key = {}, .title = {}, .detail = {}, .note = tr("Nothing here"), .pictures = {}};
        if (torrent && subject.pictures.isEmpty())
            subject.pictures = picturesOrArt(torrent);
        m_viewer->show(subject);
        if (!doing.isEmpty())
            m_viewer->setBusy(doing);
    }
    // new pictures of the one that's open large
    if (torrent && m_window && m_window->isOpenFor(torrent->id().toString()) && !m_window->pane()->isArtwork())
        m_window->pane()->show(subjectOf(torrent));
}

PictureWindow *TransferListWidget::pictureWindow()
{
    if (!m_window)
    {
        m_window = new PictureWindow(window());
        connectPane(m_window->pane());
    }
    return m_window;
}

void TransferListWidget::showLarge(const int picture)
{
    const BitTorrent::Torrent *torrent = currentTorrent();
    if (!torrent)
        return;
    PicturePane::Subject subject = subjectOf(torrent);
    if (picture < 0)
    {
        const auto *titles = Titles::instance();
        const Path file = titles ? titles->artFile(torrent->id(), Titles::Art::Poster) : Path();
        if (!file.isEmpty())
        {
            subject.pictures = {Picture {.small = QUrl::fromLocalFile(file.data()).toString(), .big = {}, .via = {}}};
            subject.isArtwork = true;
        }
    }
    if (!subject.pictures.isEmpty())
        pictureWindow()->open(subject, picture);
}

// What a right-click offers besides the usual
void TransferListWidget::addSendAction(QMenu *menu)
{
    const ToMediawright *moves = ToMediawright::instance();
    if (!moves || !moves->isThere() || !std::ranges::any_of(asConst(getSelectedTorrents()), &ToMediawright::isFit))
        return;
    QAction *send = menu->addAction(UIThemeManager::instance()->getIcon(u"upload"_s), tr("Send to Mediawright"), this, &TransferListWidget::sendToMediawright);
    send->setToolTip(tr("It's checked, finished and copied to the NAS. Then the torrent and its files are deleted from this Mac"));
    send->setEnabled(canSendToMediawright());
}

void TransferListWidget::addPictureActions(QMenu *menu)
{
    auto *pictures = Pictures::instance();
    const QList<BitTorrent::Torrent *> torrents = getSelectedTorrents();
    if (torrents.isEmpty())
        return;

    const auto icon = [](const QString &name) { return UIThemeManager::instance()->getIcon(name); };
    const BitTorrent::Torrent *single = (torrents.size() == 1) ? torrents.first() : nullptr;
    if (pictures->isEnabled())
    {
        QList<BitTorrent::TorrentID> videos;
        QList<BitTorrent::TorrentID> all;
        for (const BitTorrent::Torrent *torrent : torrents)
        {
            if (Pictures::canMakeStills(torrent) && !pictures->isMakingStills(torrent->id()))
                videos.append(torrent->id());
            if (!pictures->isLookingUp(torrent->id()))
                all.append(torrent->id());
        }
        QAction *stills = menu->addAction(icon(u"view-preview"_s), tr("Get Stills from the Video"), this, [this, videos] { makeStills(videos); });
        stills->setToolTip(tr("Loads just enough of the video for six pictures of it. Again gets other ones"));
        stills->setEnabled(!videos.isEmpty());
        QAction *lookUp = menu->addAction(icon(u"edit-find"_s), tr("Look Up Screenshots and Details"), this, [this, all] { lookUpPages(all); });
        lookUp->setToolTip(tr("Reads its page on the site it's from. When that isn't known, the search sites are asked for it"));
        lookUp->setEnabled(!all.isEmpty());
    }
    if (!single)
        return;

    const BitTorrent::TorrentID id = single->id();
    if (!single->isFinished() && Sample::isPossible() && torrentContainsPreviewableFiles(single))
    {
        QAction *sample = menu->addAction(icon(u"torrent-start-forced"_s), tr("Play a Sample"), this, &TransferListWidget::playSample);
        sample->setToolTip(tr("Loads and plays up to a minute of it, without waiting for the rest"));
    }
    if (!pictures->pageOf(id).isEmpty())
        menu->addAction(icon(u"application-url"_s), tr("Open Its Page"), this, [this, id] { openPage(id); });
    if (isSignalConnected(QMetaMethod::fromSignal(&TransferListWidget::moreRequested)))
    {
        QMenu *moreMenu = menu->addMenu(icon(u"peers"_s), tr("More From"));
        MoreFrom::fillMenu(moreMenu, parseRelease(single->name()).names, pictures->uploadersOf(id), [this](const MoreFrom &more) { emit moreRequested(more); });
        if (pictures->uploadersOf(id).isEmpty() && pictures->isEnabled())
        {
            if (!moreMenu->isEmpty())
                moreMenu->addSeparator();
            moreMenu->addAction(tr("Find Out Who Uploaded It"), this, [this, id] { lookUpPages({id}); })->setEnabled(!pictures->isLookingUp(id));
        }
    }
}

bool TransferListWidget::canSendToMediawright() const
{
    const ToMediawright *moves = ToMediawright::instance();
    return moves && std::ranges::any_of(getSelectedTorrents(), [moves](const BitTorrent::Torrent *torrent) { return moves->isPossible(torrent); });
}

bool TransferListWidget::canStart() const
{
    return std::ranges::any_of(getSelectedTorrents(), [](const BitTorrent::Torrent *torrent) { return torrent->isStopped(); });
}

bool TransferListWidget::canStop() const
{
    return std::ranges::any_of(getSelectedTorrents(), [](const BitTorrent::Torrent *torrent) { return !torrent->isStopped(); });
}

void TransferListWidget::sendToMediawright()
{
    QList<BitTorrent::TorrentID> ids;
    for (const BitTorrent::Torrent *torrent : asConst(getSelectedTorrents()))
        ids.append(torrent->id());
    if (ToMediawright *moves = ToMediawright::instance())
        moves->send(ids, window());
}

void TransferListWidget::play(const BitTorrent::TorrentID &id)
{
    const BitTorrent::Torrent *torrent = BitTorrent::Session::instance()->getTorrent(id);
    if (!torrent || !torrent->hasMetadata())
        return;
    const QList<qreal> progress = torrent->filesProgress();
    int best = -1;
    bool isBestVideo = false;
    for (int i = 0; i < torrent->filesCount(); ++i)
    {
        const QString name = torrent->filePath(i).toString();
        const bool isVideo = Pictures::isVideoFile(name);
        if ((!isVideo && !Pictures::isSoundFile(name)) || (progress.value(i) < 1))
            continue;
        // the largest video, but the first track
        const bool isBetter = (best < 0) || (isVideo && (!isBestVideo || (torrent->fileSize(i) > torrent->fileSize(best))))
            || (!isVideo && !isBestVideo && (Utils::Compare::naturalCompare(name, torrent->filePath(best).toString(), Qt::CaseInsensitive) < 0));
        if (isBetter)
        {
            best = i;
            isBestVideo = isVideo;
        }
    }
    if (best >= 0)
        Utils::Gui::openPath(torrent->actualStorageLocation() / torrent->actualFilePath(best));
}

void TransferListWidget::makeStills(const QList<BitTorrent::TorrentID> &ids)
{
    for (const BitTorrent::TorrentID &id : ids)
    {
        if (BitTorrent::Torrent *torrent = BitTorrent::Session::instance()->getTorrent(id))
            Pictures::instance()->makeStillsOf(torrent);
    }
}

void TransferListWidget::lookUpPages(const QList<BitTorrent::TorrentID> &ids)
{
    for (const BitTorrent::TorrentID &id : ids)
    {
        if (BitTorrent::Torrent *torrent = BitTorrent::Session::instance()->getTorrent(id))
            Pictures::instance()->lookUp(torrent);
    }
}

void TransferListWidget::openPage(const BitTorrent::TorrentID &id)
{
    if (const QString page = Pictures::instance()->pageOf(id); !page.isEmpty())
        QDesktopServices::openUrl(QUrl(page));
}

void TransferListWidget::playSample()
{
    const BitTorrent::Torrent *torrent = currentTorrent();
    if (!torrent)
        return;
    auto *sample = new Sample(this);
    sample->openTorrent(torrent);
    sample->play();
    if (m_views->isGallery())
        m_viewer->play(sample);
    else
        pictureWindow()->play(subjectOf(torrent), sample);
}

void TransferListWidget::keyPressEvent(QKeyEvent *event)
{
    if (Pictures::instance()->isEnabled() && !(event->modifiers() & ~Qt::KeypadModifier))
    {
        if (m_views->isGallery())
        {
            if (m_viewer->handleKey(event))
                return;
        }
        else if (const BitTorrent::Torrent *torrent = currentTorrent())
        {
            // like a quick look in the Finder
            if (event->key() == Qt::Key_Space)
                return showLarge(m_pictureList->current(torrent->id().toString()));
            if (((event->key() == Qt::Key_Left) || (event->key() == Qt::Key_Right)) && m_panel && m_panel->isVisible())
                return m_panel->stepPicture((event->key() == Qt::Key_Left) ? -1 : 1);
        }
    }
    QTreeView::keyPressEvent(event);
}
