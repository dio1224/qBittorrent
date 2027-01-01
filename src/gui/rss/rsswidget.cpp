/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2017-2026  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2006  Christophe Dumez <chris@qbittorrent.org>
 * Copyright (C) 2006  Arnaud Demaiziere <arnaud@qbittorrent.org>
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

#include "rsswidget.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDragMoveEvent>
#include <QHeaderView>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QShortcut>
#include <QShowEvent>
#include <QString>

#include "base/global.h"
#include "base/logger.h"
#include "base/net/downloadmanager.h"
#include "base/preferences.h"
#include "base/rss/rss_article.h"
#include "base/rss/rss_feed.h"
#include "base/rss/rss_folder.h"
#include "base/rss/rss_session.h"
#include "base/settingvalue.h"
#include "gui/autoexpandabledialog.h"
#include "gui/interfaces/iguiapplication.h"
#include "gui/lineedit.h"
#include "gui/shell/ask.h"
#include "gui/shell/controls.h"
#include "gui/shell/readerlook.h"
#include "gui/shell/shellstyle.h"
#include "gui/uithememanager.h"
#include "gui/utils/keysequence.h"
#include "articlelistwidget.h"
#include "automatedrssdownloader.h"
#include "feedlistwidget.h"
#include "rssfeeddialog.h"
#include "ui_rsswidget.h"

namespace
{
    void convertRelativeUrlToAbsolute(QString &html, const QString &baseUrl)
    {
        const QRegularExpression rx {uR"(((<a\s+[^>]*?href|<img\s+[^>]*?src)\s*=\s*["'])((https?|ftp|magnet):)?(\/\/[^\/]*)?(\/?[^\/"].*?)(["']))"_s
            , QRegularExpression::CaseInsensitiveOption};

        const QString normalizedBaseUrl = baseUrl.endsWith(u'/') ? baseUrl : (baseUrl + u'/');
        const QUrl url {normalizedBaseUrl};
        const QString defaultScheme = url.scheme();
        QRegularExpressionMatchIterator iter = rx.globalMatch(html);

        while (iter.hasNext())
        {
            const QRegularExpressionMatch match = iter.next();
            const QStringView scheme = match.capturedView(4);
            const QStringView host = match.capturedView(5);
            if (!scheme.isEmpty())
            {
                if (host.isEmpty())
                    break; // invalid URL, should never happen

                // already absolute URL
                continue;
            }

            QStringView relativePath = match.capturedView(6);
            if (relativePath.startsWith(u'/'))
            {
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
                relativePath.slice(1);
#else
                relativePath = relativePath.sliced(1);
#endif
            }

            const QString absoluteUrl = !host.isEmpty()
                    ? QString(defaultScheme + u':' + host) : (normalizedBaseUrl + relativePath);
            const QString fullMatch = match.captured(0);
            const QStringView prefix = match.capturedView(1);
            const QStringView suffix = match.capturedView(7);

            html.replace(fullMatch, (prefix + absoluteUrl + suffix));
        }
    }

    // What a click on the header did, before there was none
    void addSorting(QMenu *menu, QTreeWidget *list)
    {
#ifdef Q_OS_MACOS
        QMenu *order = menu->addMenu(QCoreApplication::translate("RSSWidget", "Sort By"));
        const Qt::SortOrder now = list->header()->sortIndicatorOrder();
        for (const auto &[text, way] : {std::pair(QCoreApplication::translate("RSSWidget", "Name, A to Z"), Qt::AscendingOrder), std::pair(QCoreApplication::translate("RSSWidget", "Name, Z to A"), Qt::DescendingOrder)})
        {
            QAction *action = order->addAction(text, list, [list, way = way] { list->sortByColumn(0, way); });
            action->setCheckable(true);
            action->setChecked(way == now);
        }
#else
        Q_UNUSED(menu)
        Q_UNUSED(list)
#endif
    }
}


RSSWidget::RSSWidget(IGUIApplication *app, QWidget *parent)
    : GUIApplicationComponent(app, parent)
    , m_ui {new Ui::RSSWidget}
    , m_rssFilter {new LineEdit(this)}
{
    m_ui->setupUi(this);

    // Icons
    m_ui->actionCopyFeedURL->setIcon(UIThemeManager::instance()->getIcon(u"edit-copy"_s));
    m_ui->actionDelete->setIcon(UIThemeManager::instance()->getIcon(u"edit-clear"_s));
    m_ui->actionDownloadTorrent->setIcon(UIThemeManager::instance()->getIcon(u"downloading"_s, u"download"_s));
    m_ui->actionEditFeed->setIcon(UIThemeManager::instance()->getIcon(u"edit-rename"_s));
    m_ui->actionMarkItemsRead->setIcon(UIThemeManager::instance()->getIcon(u"task-complete"_s, u"mail-mark-read"_s));
    m_ui->actionNewFolder->setIcon(UIThemeManager::instance()->getIcon(u"folder-new"_s));
    m_ui->actionNewSubscription->setIcon(UIThemeManager::instance()->getIcon(u"list-add"_s));
    m_ui->actionOpenNewsURL->setIcon(UIThemeManager::instance()->getIcon(u"application-url"_s));
    m_ui->actionRename->setIcon(UIThemeManager::instance()->getIcon(u"edit-rename"_s));
    m_ui->actionUpdate->setIcon(UIThemeManager::instance()->getIcon(u"view-refresh"_s));
    m_ui->actionUpdateAllFeeds->setIcon(UIThemeManager::instance()->getIcon(u"view-refresh"_s));
#ifndef Q_OS_MACOS
    m_ui->newFeedButton->setIcon(UIThemeManager::instance()->getIcon(u"list-add"_s));
    m_ui->markReadButton->setIcon(UIThemeManager::instance()->getIcon(u"task-complete"_s, u"mail-mark-read"_s));
    m_ui->updateAllButton->setIcon(UIThemeManager::instance()->getIcon(u"view-refresh"_s));
    m_ui->rssDownloaderBtn->setIcon(UIThemeManager::instance()->getIcon(u"downloading"_s, u"download"_s));
#endif

    m_rssFilter->setMaximumWidth(200);
    m_rssFilter->setPlaceholderText(tr("Filter feed items..."));
#ifdef Q_OS_MACOS
    Pill::insteadOf(m_ui->newFeedButton, tr("Subscribe\u2026"), u"plus"_s);
    m_needFeeds = {Pill::insteadOf(m_ui->markReadButton, tr("Mark as Read"), u"checkmark.circle"_s)
        , Pill::insteadOf(m_ui->updateAllButton, tr("Update All"), u"arrow.clockwise"_s), m_rssFilter};
    Pill::insteadOf(m_ui->rssDownloaderBtn, tr("Automatic Downloads\u2026"), u"arrow.down.circle"_s);
    m_rssFilter->setProperty("capsule", true);
    m_rssFilter->setFixedSize(200, 28);
    m_ui->horizontalLayout->setContentsMargins(14, 6, 14, 8);
    m_ui->horizontalLayout->setSpacing(8);
    new TightRow(this, m_ui->horizontalLayout);
    m_ui->feedListWidget->setMinimumWidth(130);
    m_ui->articleListWidget->setMinimumWidth(180);
    m_ui->textBrowser->setMinimumWidth(180);
    m_ui->splitterSide->setChildrenCollapsible(false);
    m_ui->splitterMain->setChildrenCollapsible(false);
    m_ui->verticalLayout_2->setContentsMargins(0, 0, 0, 0);
    m_ui->verticalLayout_2->setSpacing(0);
    m_ui->verticalLayout->setContentsMargins(0, 0, 0, 0);
    m_ui->news_lbl->hide();
    m_ui->articleListWidget->setToolTip(tr("Double-click to download"));
    m_ui->labelWarn->setText(tr("Feeds aren\u2019t being updated. %1").arg(u"<a href=\"#\" style=\"text-decoration: none\">%1</a>"_s.arg(tr("Turn That On in Settings\u2026"))));
    m_ui->labelWarn->setContentsMargins(18, 0, 14, 8);
    QFont font = m_ui->labelWarn->font();
    font.setItalic(false);
    m_ui->labelWarn->setFont(font);
    m_ui->labelWarn->setForegroundRole(QPalette::PlaceholderText);
    m_ui->textBrowser->setFrameShape(QFrame::NoFrame);
    m_ui->feedListWidget->setHeaderHidden(true);
    m_ui->feedListWidget->setItemDelegate(new FeedRows(this));
    m_ui->feedListWidget->setIndentation(14);
    m_ui->articleListWidget->setItemDelegate(new ArticleRows(this));
    m_ui->articleListWidget->setUniformItemSizes(true);
    m_ui->articleListWidget->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);

    m_noArticles = new Blank(m_ui->articleListWidget->viewport());
    m_noArticle = new Blank(m_ui->textBrowser->viewport());
    m_noFeeds = new EmptyState(u"dot.radiowaves.up.forward"_s, tr("No Feeds"), tr("Subscribe to a site\u2019s feed to see what\u2019s new there and to download from it by itself."), this);
    m_noFeeds->setAutoFillBackground(true);
    m_noFeeds->setBackgroundRole(QPalette::Base);
    auto *subscribe = new Pill(tr("Subscribe\u2026"), u"plus"_s);
    subscribe->setProminent(true);
    connect(subscribe, &QAbstractButton::clicked, this, &RSSWidget::on_newFeedButton_clicked);
    m_noFeeds->addButton(subscribe);
    Shell::layOver(m_noFeeds, m_ui->splitterSide);
    const QAbstractItemModel *articles = m_ui->articleListWidget->model();
    connect(articles, &QAbstractItemModel::rowsInserted, this, &RSSWidget::updateBlanks);
    connect(articles, &QAbstractItemModel::rowsRemoved, this, &RSSWidget::updateBlanks);
    connect(articles, &QAbstractItemModel::modelReset, this, &RSSWidget::updateBlanks);
    connect(m_ui->articleListWidget, &QListWidget::currentItemChanged, this, &RSSWidget::updateBlanks);
    connect(RSS::Session::instance(), &RSS::Session::itemAdded, this, &RSSWidget::updateBlanks, Qt::QueuedConnection);
    connect(RSS::Session::instance(), &RSS::Session::itemAboutToBeRemoved, this, &RSSWidget::updateBlanks, Qt::QueuedConnection);
#endif

    const int spacerIndex = m_ui->horizontalLayout->indexOf(m_ui->spacer1);
    m_ui->horizontalLayout->insertWidget((spacerIndex + 1), m_rssFilter);

    connect(m_rssFilter, &QLineEdit::textChanged, this, &RSSWidget::handleRSSFilterTextChanged);
    connect(m_ui->articleListWidget, &ArticleListWidget::customContextMenuRequested, this, &RSSWidget::displayItemsListMenu);
    connect(m_ui->articleListWidget, &ArticleListWidget::currentItemChanged, this, &RSSWidget::handleCurrentArticleItemChanged);
    connect(m_ui->articleListWidget, &ArticleListWidget::itemDoubleClicked, this, &RSSWidget::downloadSelectedTorrents);

    connect(m_ui->feedListWidget, &QAbstractItemView::doubleClicked, this, &RSSWidget::renameSelectedRSSItem);
    connect(m_ui->feedListWidget, &QTreeWidget::currentItemChanged, this, &RSSWidget::handleCurrentFeedItemChanged);
    connect(m_ui->feedListWidget, &QWidget::customContextMenuRequested, this, &RSSWidget::displayRSSListMenu);
    const QByteArray feedListState = Preferences::instance()->getRssFeedListState();
    if (!feedListState.isEmpty())
        m_ui->feedListWidget->header()->restoreState(feedListState);
    connect(m_ui->feedListWidget->header(), &QHeaderView::sortIndicatorChanged, this, &RSSWidget::saveFeedListState);
    loadFoldersOpenState();
    m_ui->feedListWidget->setCurrentItem(m_ui->feedListWidget->stickyItemUnreadArticles());
#ifdef Q_OS_MACOS
    m_ui->feedListWidget->setFocus();
    updateBlanks();
#endif

    const auto *editHotkey = new QShortcut(Qt::Key_F2, m_ui->feedListWidget, nullptr, nullptr, Qt::WidgetShortcut);
    connect(editHotkey, &QShortcut::activated, this, &RSSWidget::renameSelectedRSSItem);
    const auto *deleteHotkey = new QShortcut(Utils::KeySequence::deleteItem(), m_ui->feedListWidget, nullptr, nullptr, Qt::WidgetShortcut);
    connect(deleteHotkey, &QShortcut::activated, this, &RSSWidget::deleteSelectedItems);

    // Feeds list actions
    connect(m_ui->actionDelete, &QAction::triggered, this, &RSSWidget::deleteSelectedItems);
    connect(m_ui->actionRename, &QAction::triggered, this, &RSSWidget::renameSelectedRSSItem);
    connect(m_ui->actionEditFeed, &QAction::triggered, this, &RSSWidget::editSelectedRSSFeed);
    connect(m_ui->actionUpdate, &QAction::triggered, this, &RSSWidget::refreshSelectedItems);
    connect(m_ui->actionNewFolder, &QAction::triggered, this, &RSSWidget::askNewFolder);
    connect(m_ui->actionNewSubscription, &QAction::triggered, this, &RSSWidget::on_newFeedButton_clicked);
    connect(m_ui->actionUpdateAllFeeds, &QAction::triggered, this, &RSSWidget::refreshAllFeeds);
    connect(m_ui->updateAllButton, &QAbstractButton::clicked, this, &RSSWidget::refreshAllFeeds);
    connect(m_ui->actionCopyFeedURL, &QAction::triggered, this, &RSSWidget::copySelectedFeedsURL);
    connect(m_ui->actionMarkItemsRead, &QAction::triggered, this, &RSSWidget::on_markReadButton_clicked);

    // News list actions
    connect(m_ui->actionOpenNewsURL, &QAction::triggered, this, &RSSWidget::openSelectedArticlesUrls);
    connect(m_ui->actionDownloadTorrent, &QAction::triggered, this, &RSSWidget::downloadSelectedTorrents);

#ifdef Q_OS_MACOS
    // most of the room is for reading
    m_ui->splitterSide->setStretchFactor(0, 0);
    m_ui->splitterSide->setStretchFactor(1, 1);
    m_ui->splitterMain->setStretchFactor(0, 0);
    m_ui->splitterMain->setStretchFactor(1, 1);
    m_ui->splitterSide->setSizes({230, 900});
    m_ui->splitterMain->setSizes({340, 560});
    if (SettingValue<bool> isPlaced {u"Dio/FeedsPlaced"_s}; !isPlaced.get(false))
        isPlaced = true;        // what was saved is from another layout
    else
#endif
    // Restore sliders position
    restoreSlidersPosition();
    // Bind saveSliders slots
    connect(m_ui->splitterMain, &QSplitter::splitterMoved, this, &RSSWidget::saveSlidersPosition);
    connect(m_ui->splitterSide, &QSplitter::splitterMoved, this, &RSSWidget::saveSlidersPosition);

    connect(m_ui->labelWarn, &QLabel::linkActivated, this, &RSSWidget::openRSSSettingsLinkActivated);

    if (RSS::Session::instance()->isProcessingEnabled())
        m_ui->labelWarn->hide();
    connect(RSS::Session::instance(), &RSS::Session::processingStateChanged
            , this, &RSSWidget::handleSessionProcessingStateChanged);
    connect(RSS::Session::instance()->rootFolder(), &RSS::Folder::unreadCountChanged
            , this, &RSSWidget::handleUnreadCountChanged);

    m_ui->textBrowser->installEventFilter(this);
    m_ui->textBrowser->setOpenLinks(false);

    connect(m_ui->textBrowser, &QTextBrowser::anchorClicked, this, [app](const QUrl &link)
    {
        const QString urlStr = link.toString();
        if ((Net::DownloadManager::hasSupportedScheme(urlStr) && link.path().endsWith(u".torrent"))
                || (link.scheme() == u"magnet"))
        {
            app->addTorrentManager()->addTorrent(urlStr);
        }
        else
        {
            QDesktopServices::openUrl(link);
        }
    });
}

RSSWidget::~RSSWidget()
{
    // we need it here to properly mark latest article
    // as read without having additional code
    m_ui->articleListWidget->clear();

    saveFoldersOpenState();
    saveFeedListState();

    // the lists go after this does, and tell it that they're empty now: switching Feeds off ended the app
    disconnect(m_ui->articleListWidget->model(), nullptr, this, nullptr);
    disconnect(m_ui->articleListWidget, nullptr, this, nullptr);
    disconnect(m_ui->feedListWidget, nullptr, this, nullptr);

    delete m_ui;
}

// display a right-click menu
void RSSWidget::displayRSSListMenu(const QPoint &pos)
{
    if (!m_ui->feedListWidget->indexAt(pos).isValid())
        // No item under the mouse, clear selection
        m_ui->feedListWidget->clearSelection();

    QMenu *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);

    const QList<QTreeWidgetItem *> selectedItems = m_ui->feedListWidget->selectedItems();
    if (!selectedItems.isEmpty())
    {
        menu->addAction(m_ui->actionUpdate);
        menu->addAction(m_ui->actionMarkItemsRead);
        menu->addSeparator();

        if (selectedItems.size() == 1)
        {
            QTreeWidgetItem *selectedItem = selectedItems.first();
            if (!m_ui->feedListWidget->isStickyItem(selectedItem))
            {
                menu->addAction(m_ui->actionRename);
                if (m_ui->feedListWidget->isFeed(selectedItem))
                    menu->addAction(m_ui->actionEditFeed);
                menu->addAction(m_ui->actionDelete);
                menu->addSeparator();
                if (m_ui->feedListWidget->isFolder(selectedItem))
                    menu->addAction(m_ui->actionNewFolder);
            }
        }
        else
        {
            menu->addAction(m_ui->actionDelete);
            menu->addSeparator();
        }

        menu->addAction(m_ui->actionNewSubscription);
        addSorting(menu, m_ui->feedListWidget);

        if (m_ui->feedListWidget->isFeed(selectedItems.first()))
        {
            menu->addSeparator();
            menu->addAction(m_ui->actionCopyFeedURL);
        }
    }
    else
    {
        menu->addAction(m_ui->actionNewSubscription);
        menu->addAction(m_ui->actionNewFolder);
        addSorting(menu, m_ui->feedListWidget);
        menu->addSeparator();
        menu->addAction(m_ui->actionUpdateAllFeeds);
    }

    menu->popup(QCursor::pos());
}

void RSSWidget::displayItemsListMenu()
{
    bool hasTorrent = false;
    bool hasLink = false;
    for (const QListWidgetItem *item : asConst(m_ui->articleListWidget->selectedItems()))
    {
        auto *article = item->data(Qt::UserRole).value<RSS::Article *>();
        Q_ASSERT(article);

        if (!article->torrentUrl().isEmpty())
            hasTorrent = true;
        if (!article->link().isEmpty())
            hasLink = true;
        if (hasTorrent && hasLink)
            break;
    }

    QMenu *myItemListMenu = new QMenu(this);
    myItemListMenu->setAttribute(Qt::WA_DeleteOnClose);

    if (hasTorrent)
        myItemListMenu->addAction(m_ui->actionDownloadTorrent);
    if (hasLink)
        myItemListMenu->addAction(m_ui->actionOpenNewsURL);

    if (!myItemListMenu->isEmpty())
        myItemListMenu->popup(QCursor::pos());
}

void RSSWidget::askNewFolder()
{
    bool ok = false;
    QString newName = AutoExpandableDialog::getText(
                this, tr("Please choose a folder name"), tr("Folder name:"), QLineEdit::Normal
                , tr("New folder"), &ok);
    if (!ok) return;

    newName = newName.trimmed();
    if (newName.isEmpty()) return;

    // Determine destination folder for new item
    QTreeWidgetItem *destItem = nullptr;
    QList<QTreeWidgetItem *> selectedItems = m_ui->feedListWidget->selectedItems();
    if (!selectedItems.empty())
    {
        destItem = selectedItems.first();
        if (!m_ui->feedListWidget->isFolder(destItem))
            destItem = destItem->parent();
    }
    // Consider the case where the user clicked on All/Unread item
    RSS::Folder *rssDestFolder = ((!destItem || m_ui->feedListWidget->isStickyItem(destItem))
            ? RSS::Session::instance()->rootFolder()
            : qobject_cast<RSS::Folder *>(m_ui->feedListWidget->getRSSItem(destItem)));

    const QString newFolderPath = RSS::Item::joinPath(rssDestFolder->path(), newName);
    const nonstd::expected<RSS::Folder *, QString> result = RSS::Session::instance()->addFolder(newFolderPath);
    if (!result)
    {
        QMessageBox::warning(this, u"qBittorrent"_s, result.error(), QMessageBox::Ok);
        return;
    }

    RSS::Folder *newFolder = result.value();

    // Expand destination folder to display new feed
    if (destItem && !m_ui->feedListWidget->isStickyItem(destItem))
        destItem->setExpanded(true);
    // As new RSS items are added synchronously, we can do the following here.
    m_ui->feedListWidget->setCurrentItem(m_ui->feedListWidget->mapRSSItem(newFolder));
}

// add a stream by a button
void RSSWidget::on_newFeedButton_clicked()
{
    // Determine destination folder for new item
    QTreeWidgetItem *destItem = nullptr;
    QList<QTreeWidgetItem *> selectedItems = m_ui->feedListWidget->selectedItems();
    if (!selectedItems.empty())
    {
        destItem = selectedItems.first();
        if (!m_ui->feedListWidget->isFolder(destItem))
            destItem = destItem->parent();
    }
    // Consider the case where the user clicked on All/Unread item
    RSS::Folder *destFolder = ((!destItem || m_ui->feedListWidget->isStickyItem(destItem))
            ? RSS::Session::instance()->rootFolder()
            : qobject_cast<RSS::Folder *>(m_ui->feedListWidget->getRSSItem(destItem)));

    // Ask for feed URL
    const QString clipText = qApp->clipboard()->text();
    const QString defaultURL = Net::DownloadManager::hasSupportedScheme(clipText) ? clipText : u"https://"_s;

    RSS::Feed *newFeed = nullptr;
    RSSFeedDialog dialog {this};
    dialog.setFeedURL(defaultURL);
    dialog.setWindowTitle(tr("Subscribe to a Feed"));
    if (auto *buttons = dialog.findChild<QDialogButtonBox *>())
        buttons->button(QDialogButtonBox::Ok)->setText(tr("Subscribe"));
    while (!newFeed && (dialog.exec() == RSSFeedDialog::Accepted))
    {
        const QString feedURL = dialog.feedURL().trimmed();
        const std::chrono::seconds refreshInterval = dialog.refreshInterval();

        const QString feedPath = RSS::Item::joinPath(destFolder->path(), feedURL);
        const nonstd::expected<RSS::Feed *, QString> result = RSS::Session::instance()->addFeed(feedURL, feedPath, refreshInterval);
        if (result)
            newFeed = result.value();
        else
            QMessageBox::warning(&dialog, u"qBittorrent"_s, result.error(), QMessageBox::Ok);
    }

    if (!newFeed)
        return;

    // Expand destination folder to display new feed
    if (destItem && !m_ui->feedListWidget->isStickyItem(destItem))
        destItem->setExpanded(true);
    // As new RSS items are added synchronously, we can do the following here.
    m_ui->feedListWidget->setCurrentItem(m_ui->feedListWidget->mapRSSItem(newFeed));
}

void RSSWidget::deleteSelectedItems()
{
    const QList<QTreeWidgetItem *> selectedItems = m_ui->feedListWidget->selectedItems();
    if (selectedItems.isEmpty())
        return;
    if ((selectedItems.size() == 1) && m_ui->feedListWidget->isStickyItem(selectedItems.first()))
        return;

    if (!Shell::ask(this, ((selectedItems.size() == 1) ? tr("Delete \u201C%1\u201D?").arg(selectedItems.first()->text(0)) : tr("Delete the selected feeds?"))
        , tr("Its articles are deleted with it. Nothing you've downloaded is touched."), tr("Delete"), true))
    {
        return;
    }

    for (QTreeWidgetItem *item : selectedItems)
    {
        if (!m_ui->feedListWidget->isStickyItem(item))
            std::ignore = RSS::Session::instance()->removeItem(m_ui->feedListWidget->itemPath(item));
    }
}

void RSSWidget::loadFoldersOpenState()
{
    const QStringList openedFolders = Preferences::instance()->getRssOpenFolders();
    for (const QString &varPath : openedFolders)
    {
        QTreeWidgetItem *parent = nullptr;
        for (const QString &name : asConst(varPath.split(u'\\')))
        {
            int nbChildren = (parent ? parent->childCount() : m_ui->feedListWidget->topLevelItemCount());
            for (int i = 0; i < nbChildren; ++i)
            {
                QTreeWidgetItem *child = (parent ? parent->child(i) : m_ui->feedListWidget->topLevelItem(i));
                if (m_ui->feedListWidget->getRSSItem(child)->name() == name)
                {
                    parent = child;
                    parent->setExpanded(true);
                    break;
                }
            }
        }
    }
}

void RSSWidget::saveFoldersOpenState()
{
    QStringList openedFolders;
    for (QTreeWidgetItem *item : asConst(m_ui->feedListWidget->getAllOpenedFolders()))
        openedFolders << m_ui->feedListWidget->itemPath(item);
    Preferences::instance()->setRssOpenFolders(openedFolders);
}

void RSSWidget::refreshAllFeeds()
{
    RSS::Session::instance()->rootFolder()->refresh();
}

void RSSWidget::downloadSelectedTorrents()
{
    qsizetype badURLCount = 0;
    QString articleTitle;
    for (QListWidgetItem *item : asConst(m_ui->articleListWidget->selectedItems()))
    {
        auto *article = item->data(Qt::UserRole).value<RSS::Article *>();
        Q_ASSERT(article);

        // Mark as read
        article->markAsRead();

        const QString torrentURL = article->torrentUrl();
        if (!RSS::Article::isSupportedTorrentURL(torrentURL))
        {
            if (badURLCount == 0)
                articleTitle = article->title();
            ++badURLCount;

            LogMsg(tr("Blocked adding torrent from RSS article. Unsupported torrent URL."
                      " Only HTTP(S) URLs, magnet URIs and info hashes are supported."
                      " Article: \"%1\". URL: \"%2\".")
                    .arg(article->title(), torrentURL), Log::WARNING);
            continue;
        }

        app()->addTorrentManager()->addTorrent(torrentURL);
    }

    if (badURLCount > 0)
    {
        QString message = tr("Blocked adding torrent from RSS article. The following article has an unsupported torrent URL and it may be malicious behaviour:\n%1").arg(articleTitle);
        if (badURLCount > 1)
            message.append(u"\n" + tr("There are %1 more articles with the same issue.").arg(badURLCount - 1));
        QMessageBox::warning(this, u"qBittorrent"_s, message, QMessageBox::Ok);
    }
}

// open the url of the selected RSS articles in the Web browser
void RSSWidget::openSelectedArticlesUrls()
{
    qsizetype emptyLinkCount = 0;
    qsizetype badLinkCount = 0;
    QString articleTitle;
    for (QListWidgetItem *item : asConst(m_ui->articleListWidget->selectedItems()))
    {
        auto *article = item->data(Qt::UserRole).value<RSS::Article *>();
        Q_ASSERT(article);

        article->markAsRead();

        const QString articleLink = article->link();
        const QUrl articleLinkURL {articleLink};
        if (articleLinkURL.isEmpty()) [[unlikely]]
        {
            if (articleTitle.isEmpty())
                articleTitle = article->title();
            ++emptyLinkCount;
        }
        else if (articleLinkURL.isLocalFile()) [[unlikely]]
        {
            if (badLinkCount == 0)
                articleTitle = article->title();
            ++badLinkCount;

            LogMsg(tr("Blocked opening RSS article URL. URL pointing to local file might be malicious behaviour. Article: \"%1\". URL: \"%2\".")
                    .arg(article->title(), articleLink), Log::WARNING);
        }
        else [[likely]]
        {
            QDesktopServices::openUrl(articleLinkURL);
        }
    }

    if (badLinkCount > 0)
    {
        QString message = tr("Blocked opening RSS article URL. The following article URL is pointing to local file and it may be malicious behaviour:\n%1").arg(articleTitle);
        if (badLinkCount > 1)
            message.append(u"\n" + tr("There are %1 more articles with the same issue.").arg(badLinkCount - 1));
        QMessageBox::warning(this, u"qBittorrent"_s, message, QMessageBox::Ok);
    }
    else if (emptyLinkCount > 0)
    {
        QString message = tr("The following article has no news URL provided:\n%1").arg(articleTitle);
        if (emptyLinkCount > 1)
            message.append(u"\n" + tr("There are %1 more articles with the same issue.").arg(emptyLinkCount - 1));
        QMessageBox::warning(this, u"qBittorrent"_s, message, QMessageBox::Ok);
    }
}

void RSSWidget::renameSelectedRSSItem()
{
    QList<QTreeWidgetItem *> selectedItems = m_ui->feedListWidget->selectedItems();
    if (selectedItems.size() != 1) return;

    QTreeWidgetItem *item = selectedItems.first();
    if (m_ui->feedListWidget->isStickyItem(item))
        return;

    RSS::Item *rssItem = m_ui->feedListWidget->getRSSItem(item);
    const QString parentPath = RSS::Item::parentPath(rssItem->path());
    bool ok = false;
    do
    {
        QString newName = AutoExpandableDialog::getText(
                    this, tr("Please choose a new name for this RSS feed"), tr("New feed name:")
                    , QLineEdit::Normal, rssItem->name(), &ok);
        // Check if name is already taken
        if (!ok) return;

        const nonstd::expected<void, QString> result = RSS::Session::instance()->moveItem(rssItem, RSS::Item::joinPath(parentPath, newName));
        if (!result)
        {
            QMessageBox::warning(nullptr, tr("Rename failed"), result.error());
            ok = false;
        }
    } while (!ok);
}

void RSSWidget::editSelectedRSSFeed()
{
    QList<QTreeWidgetItem *> selectedItems = m_ui->feedListWidget->selectedItems();
    if (selectedItems.size() != 1)
        return;

    QTreeWidgetItem *item = selectedItems.first();
    RSS::Feed *rssFeed = qobject_cast<RSS::Feed *>(m_ui->feedListWidget->getRSSItem(item));
    Q_ASSERT(rssFeed);
    if (!rssFeed) [[unlikely]]
        return;

    auto *dialog = new RSSFeedDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setFeedURL(rssFeed->url());
    dialog->setRefreshInterval(rssFeed->refreshInterval());
    connect(dialog, &RSSFeedDialog::accepted, this, [this, dialog, rssFeed]
    {
        rssFeed->setRefreshInterval(dialog->refreshInterval());

        const QString newURL = dialog->feedURL();
        const nonstd::expected<void, QString> result = RSS::Session::instance()->setFeedURL(rssFeed, newURL);
        if (!result)
            QMessageBox::warning(this, u"qBittorrent"_s, result.error(), QMessageBox::Ok);
    });
    dialog->open();
}

void RSSWidget::refreshSelectedItems()
{
    for (QTreeWidgetItem *item : asConst(m_ui->feedListWidget->selectedItems()))
    {
        if ((item == m_ui->feedListWidget->stickyItemAllArticles())
            || (item == m_ui->feedListWidget->stickyItemUnreadArticles()))
        {
            refreshAllFeeds();
            return;
        }

        m_ui->feedListWidget->getRSSItem(item)->refresh();
    }
}

void RSSWidget::copySelectedFeedsURL()
{
    QStringList URLs;
    for (QTreeWidgetItem *item : asConst(m_ui->feedListWidget->selectedItems()))
    {
        if (auto *feed = qobject_cast<RSS::Feed *>(m_ui->feedListWidget->getRSSItem(item)))
            URLs << feed->url();
    }
    qApp->clipboard()->setText(URLs.join(u'\n'));
}

void RSSWidget::handleCurrentFeedItemChanged(QTreeWidgetItem *currentItem)
{
    m_ui->articleListWidget->setRSSItem(m_ui->feedListWidget->getRSSItem(currentItem)
        , (currentItem == m_ui->feedListWidget->stickyItemUnreadArticles())
        , m_rssFilter->text());
}

void RSSWidget::on_markReadButton_clicked()
{
    for (QTreeWidgetItem *item : asConst(m_ui->feedListWidget->selectedItems()))
    {
        m_ui->feedListWidget->getRSSItem(item)->markAsRead();
        if ((item == m_ui->feedListWidget->stickyItemAllArticles())
            || (item == m_ui->feedListWidget->stickyItemUnreadArticles()))
        {
            break; // all items was read
        }
    }
}

// display a news
void RSSWidget::handleCurrentArticleItemChanged(QListWidgetItem *currentItem, QListWidgetItem *previousItem)
{
    m_ui->textBrowser->clear();

    if (previousItem)
    {
        auto *article = m_ui->articleListWidget->getRSSArticle(previousItem);
        Q_ASSERT(article);
        article->markAsRead();
    }

    if (!currentItem)
        return;

    auto *article = m_ui->articleListWidget->getRSSArticle(currentItem);
    renderArticle(article);
}

void RSSWidget::saveSlidersPosition()
{
    // Remember sliders positions
    Preferences *const pref = Preferences::instance();
    pref->setRssSideSplitterState(m_ui->splitterSide->saveState());
    pref->setRssMainSplitterState(m_ui->splitterMain->saveState());
}

void RSSWidget::restoreSlidersPosition()
{
    const Preferences *const pref = Preferences::instance();
    const QByteArray stateSide = pref->getRssSideSplitterState();
    if (!stateSide.isEmpty())
        m_ui->splitterSide->restoreState(stateSide);
    const QByteArray stateMain = pref->getRssMainSplitterState();
    if (!stateMain.isEmpty())
        m_ui->splitterMain->restoreState(stateMain);
}

void RSSWidget::saveFeedListState()
{
    Preferences::instance()->setRssFeedListState(m_ui->feedListWidget->header()->saveState());
}

void RSSWidget::updateRefreshInterval(int val) const
{
    RSS::Session::instance()->setRefreshInterval(val);
}

void RSSWidget::on_rssDownloaderBtn_clicked()
{
    auto *downloader = new AutomatedRssDownloader(this);
    downloader->setAttribute(Qt::WA_DeleteOnClose);
    downloader->open();
}

void RSSWidget::handleSessionProcessingStateChanged(bool enabled)
{
    m_ui->labelWarn->setVisible(!enabled);
}

void RSSWidget::updateBlanks()
{
    if (!m_noFeeds)
        return;
    const bool hasFeeds = !RSS::Session::instance()->rootFolder()->items().isEmpty();
    m_noFeeds->setVisible(!hasFeeds);
    if (!hasFeeds)
        m_noFeeds->raise();
    for (QWidget *widget : asConst(m_needFeeds))
        widget->setEnabled(hasFeeds);
    const bool hasArticles = m_ui->articleListWidget->count() > 0;
    const bool isUnread = m_ui->feedListWidget->currentItem() == m_ui->feedListWidget->stickyItemUnreadArticles();
    m_noArticles->setText(hasArticles ? QString() : !m_rssFilter->text().isEmpty() ? tr("No Results") : isUnread ? tr("No Unread Articles") : tr("No Articles"));
    m_noArticle->setText((m_ui->articleListWidget->currentItem() || !hasArticles) ? QString() : tr("No Article Selected"));
}

void RSSWidget::handleUnreadCountChanged()
{
    emit unreadCountUpdated(RSS::Session::instance()->rootFolder()->unreadCount());
}

void RSSWidget::handleRSSFilterTextChanged(const QString &newFilter)
{
    QTreeWidgetItem *currentItem = m_ui->feedListWidget->currentItem();
    m_ui->articleListWidget->setRSSItem(m_ui->feedListWidget->getRSSItem(currentItem)
        , (currentItem == m_ui->feedListWidget->stickyItemUnreadArticles())
        , newFilter);
}

void RSSWidget::showEvent(QShowEvent *event)
{
    GUIApplicationComponent<QWidget>::showEvent(event);
    // the list, not the first field there is
    if (!event->spontaneous())
        QMetaObject::invokeMethod(m_ui->feedListWidget, [this] { m_ui->feedListWidget->setFocus(); }, Qt::QueuedConnection);
}

bool RSSWidget::eventFilter(QObject *obj, QEvent *event)
{
    if ((obj == m_ui->textBrowser) && (event->type() == QEvent::PaletteChange))
    {
        QListWidgetItem *currentItem = m_ui->articleListWidget->currentItem();
        if (currentItem)
        {
            const RSS::Article *article = m_ui->articleListWidget->getRSSArticle(currentItem);
            renderArticle(article);
        }
    }

    return false;
}

void RSSWidget::renderArticle(const RSS::Article *article) const
{
    Q_ASSERT(article);

    const QString articleLink = article->link();
#ifdef Q_OS_MACOS
    const auto colorName = [](const QColor &color) { return u"rgba(%1, %2, %3, %4)"_s.arg(QString::number(color.red()), QString::number(color.green()), QString::number(color.blue()), QString::number(color.alphaF(), 'f', 2)); };
    QStringList facts {(article->feed()->title().isEmpty() ? article->feed()->name() : article->feed()->title()).toHtmlEscaped()};
    if (!article->author().isEmpty())
        facts += article->author().toHtmlEscaped();
    if (const QDateTime articleDate = article->date(); articleDate.isValid())
        facts += QLocale().toString(articleDate.toLocalTime(), QLocale::ShortFormat);
    if (!articleLink.isEmpty())
        facts += u"<a href=\"%1\" style=\"text-decoration: none\">%2</a>"_s.arg(articleLink.toHtmlEscaped(), tr("Open in Browser").replace(u' ', QChar(QChar::Nbsp)));
    QString html = u"<div style='margin: 14px 18px 2px 18px; font-size: 20px; font-weight: 600;'>%1</div>"
        u"<div style='margin: 0px 18px 12px 18px; color: %2;'>%3</div>"
        u"<div style='margin-left: 18px; margin-right: 18px;'>"_s.arg(article->title().toHtmlEscaped(), colorName(Shell::quiet(m_ui->textBrowser->palette())), facts.join(u" \u00B7 "_s));
#else
    const QString highlightedBaseColor = m_ui->textBrowser->palette().color(QPalette::Active, QPalette::Highlight).name();
    const QString highlightedBaseTextColor = m_ui->textBrowser->palette().color(QPalette::Active, QPalette::HighlightedText).name();
    const QString alternateBaseColor = m_ui->textBrowser->palette().color(QPalette::Active, QPalette::AlternateBase).name();

    QString html = u"<div style='border: 2px solid red; margin-left: 5px; margin-right: 5px; margin-bottom: 5px;'>"
        + u"<div style='background-color: \"%1\"; font-weight: bold; color: \"%2\";'>%3</div>"_s.arg(highlightedBaseColor, highlightedBaseTextColor, article->title());
    if (const QDateTime articleDate = article->date(); articleDate.isValid())
        html += u"<div style='background-color: \"%1\";'><b>%2</b>%3</div>"_s.arg(alternateBaseColor, tr("Date: "), QLocale::system().toString(articleDate.toLocalTime(), QLocale::ShortFormat));
    if (m_ui->feedListWidget->isStickyItem(m_ui->feedListWidget->currentItem()))
        html += u"<div style='background-color: \"%1\";'><b>%2</b>%3</div>"_s.arg(alternateBaseColor, tr("Feed: "), article->feed()->title());
    if (const QString articleAuthor = article->author(); !articleAuthor.isEmpty())
        html += u"<div style='background-color: \"%1\";'><b>%2</b>%3</div>"_s.arg(alternateBaseColor, tr("Author: "), articleAuthor);
    if (!articleLink.isEmpty())
        html += u"<div style='background-color: \"%1\";'><a href='%2' target='_blank'><b>%3</b></a></div>"_s.arg(alternateBaseColor, articleLink, tr("Open link"));
    html += u"</div>"
            u"<div style='margin-left: 5px; margin-right: 5px;'>";
#endif
    if (QString description = article->description(); Qt::mightBeRichText(description))
    {
        html += description;
    }
    else
    {
        QRegularExpression rx;
        // If description is plain text, replace BBCode tags with HTML and wrap everything in <pre></pre> so it looks nice
        rx.setPatternOptions(QRegularExpression::InvertedGreedinessOption
                             | QRegularExpression::CaseInsensitiveOption);

        rx.setPattern(u"\\[img\\](.+)\\[/img\\]"_s);
        description.replace(rx, u"<img src=\"\\1\">"_s);

        rx.setPattern(u"\\[url=(\")?(.+)\\1\\]"_s);
        description.replace(rx, u"<a href=\"\\2\">"_s)
            .replace(u"[/url]"_s, u"</a>"_s, Qt::CaseInsensitive);

        rx.setPattern(u"\\[(/)?([bius])\\]"_s);
        description.replace(rx, u"<\\1\\2>"_s);

        rx.setPattern(u"\\[color=(\")?(.+)\\1\\]"_s);
        description.replace(rx, u"<span style=\"color:\\2\">"_s)
            .replace(u"[/color]"_s, u"</span>"_s, Qt::CaseInsensitive);

        rx.setPattern(u"\\[size=(\")?(.+)\\d\\1\\]"_s);
        description.replace(rx, u"<span style=\"font-size:\\2px\">"_s)
            .replace(u"[/size]"_s, u"</span>"_s, Qt::CaseInsensitive);

#ifdef Q_OS_MACOS
        html += u"<p style='white-space: pre-wrap;'>" + description + u"</p>";
#else
        html += u"<pre>" + description + u"</pre>";
#endif
    }
    html += u"</div>";

    // Supplement relative URLs to absolute ones
    const QUrl url {articleLink};
    const QString baseUrl = url.toString(QUrl::RemovePath | QUrl::RemoveQuery);
    convertRelativeUrlToAbsolute(html, baseUrl);

    m_ui->textBrowser->setHtml(html);
}
