/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2015-2025  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2020, Will Da Silva <will@willdasilva.xyz>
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

#include "searchwidget.h"

#include <QtSystemDetection>

#include <algorithm>
#include <utility>

#include <QAction>
#include <QCompleter>
#include <QDateTime>
#include <QDebug>
#include <QEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QList>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QObject>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QShortcut>
#include <QSortFilterProxyModel>
#include <QStringList>
#include <QStringListModel>
#include <QThread>
#include <QUrl>

#include "base/bittorrent/infohash.h"
#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/global.h"
#include "base/logger.h"
#include "base/phonecontrol.h"
#include "base/preferences.h"
#include "base/profile.h"
#include "base/search/searchhandler.h"
#include "base/search/searchpluginmanager.h"
#include "base/settingsstorage.h"
#include "base/utils/bytearray.h"
#include "base/utils/compare.h"
#include "base/utils/datetime.h"
#include "base/utils/foreignapps.h"
#include "base/utils/fs.h"
#include "base/utils/io.h"
#include "gui/desktopintegration.h"
#include "gui/forget.h"
#include "gui/interfaces/iguiapplication.h"
#include "gui/pictures/chromereader.h"
#include "gui/pictures/pictures.h"
#include "gui/properties/phoneabout.h"
#include "gui/uithememanager.h"
#include "dioextrasmenu.h"
#include "following.h"
#include "lookfor.h"
#include "gui/shell/controls.h"
#include "gui/shell/motion.h"
#include "morefrom.h"
#include "naslibrary.h"
#include "plexlibrary.h"
#include "releaseinfo.h"
#include "searchfilterbuilder.h"
#include "searchjobwidget.h"
#include "searchpluginselectdialog.h"
#include "searchsynonyms.h"
#include "startpage.h"
#include "ui_searchwidget.h"

const int HISTORY_FILE_MAX_SIZE = 10 * 1024 * 1024;
const int SESSION_FILE_MAX_SIZE = 10 * 1024 * 1024;
const int RESULTS_FILE_MAX_SIZE = 10 * 1024 * 1024;

const QString DATA_FOLDER_NAME = u"SearchUI"_s;
const QString HISTORY_FILE_NAME = u"History.txt"_s;
const QString SESSION_FILE_NAME = u"Session.json"_s;

const QString KEY_SESSION_TABS = u"Tabs"_s;
const QString KEY_SESSION_CURRENTTAB = u"CurrentTab"_s;
const QString KEY_TAB_ID = u"ID"_s;
const QString KEY_TAB_SEARCHPATTERN = u"SearchPattern"_s;
const QString KEY_RESULT_FILENAME = u"FileName"_s;
const QString KEY_RESULT_FILEURL = u"FileURL"_s;
const QString KEY_RESULT_FILESIZE = u"FileSize"_s;
const QString KEY_RESULT_SEEDERSCOUNT = u"SeedersCount"_s;
const QString KEY_RESULT_LEECHERSCOUNT = u"LeechersCount"_s;
const QString KEY_RESULT_ENGINENAME = u"EngineName"_s;
const QString KEY_RESULT_SITEURL = u"SiteURL"_s;
const QString KEY_RESULT_DESCRLINK = u"DescrLink"_s;
const QString KEY_RESULT_PUBDATE = u"PubDate"_s;
const QString KEY_RESULT_UPLOADER = u"Uploader"_s;
const QString KEY_RESULT_UPLOADERURL = u"UploaderURL"_s;

namespace
{
    const QString TAB_FILTERS_KEY = u"Search/Dio/TabFilters"_s;
    const QString TAB_PEOPLE_KEY = u"Search/Dio/TabPeople"_s;     // the ones that are for somebody

    class SearchHistorySortModel final : public QSortFilterProxyModel
    {
        Q_OBJECT
        Q_DISABLE_COPY_MOVE(SearchHistorySortModel)

    public:
        using QSortFilterProxyModel::QSortFilterProxyModel;

    private:
        bool lessThan(const QModelIndex &left, const QModelIndex &right) const override
        {
            const int result = m_naturalCompare(left.data(sortRole()).toString(), right.data(sortRole()).toString());
            return result < 0;
        }

        Utils::Compare::NaturalCompare<Qt::CaseInsensitive> m_naturalCompare;
    };

    struct TabData
    {
        QString tabID;
        QString searchPattern;
    };

    struct SessionData
    {
        QList<TabData> tabs;
        QString currentTabID;
    };

    QString statusIconName(const SearchJobWidget::Status st)
    {
        switch (st)
        {
        case SearchJobWidget::Status::Ongoing:
            return u"queued"_s;
        case SearchJobWidget::Status::Finished:
            return u"task-complete"_s;
        case SearchJobWidget::Status::Aborted:
            return u"task-reject"_s;
        case SearchJobWidget::Status::Error:
            return u"error"_s;
        case SearchJobWidget::Status::NoResults:
            return u"dialog-warning"_s;
        default:
            return {};
        }
    }

    Path makeDataFilePath(const QString &fileName)
    {
        return specialFolderLocation(SpecialFolder::Data) / Path(DATA_FOLDER_NAME) / Path(fileName);
    }

    QString makeTabName(SearchJobWidget *searchJobWdget)
    {
        Q_ASSERT(searchJobWdget);
        if (!searchJobWdget) [[unlikely]]
            return {};

        QString tabName = searchJobWdget->searchPattern();
        tabName.replace(QRegularExpression(u"&{1}"_s), u"&&"_s);
        return tabName;
    }

    nonstd::expected<QStringList, QString> loadHistory(const Path &filePath)
    {
        const auto readResult = Utils::IO::readFile(filePath, HISTORY_FILE_MAX_SIZE);
        if (!readResult)
        {
            if (readResult.error().status == Utils::IO::ReadError::NotExist)
                return {};

            return nonstd::make_unexpected(readResult.error().message);
        }

        const QList<QByteArrayView> lines = Utils::ByteArray::splitToViews(readResult.value(), "\n");
        QStringList history;
        history.reserve(lines.size());
        for (const QByteArrayView line : lines)
            history.append(QString::fromUtf8(line));

        return history;
    }

    nonstd::expected<SessionData, QString> loadSession(const Path &filePath)
    {
        const auto readResult = Utils::IO::readFile(filePath, SESSION_FILE_MAX_SIZE);
        if (!readResult)
        {
            if (readResult.error().status == Utils::IO::ReadError::NotExist)
                return {};

            return nonstd::make_unexpected(readResult.error().message);
        }

        const QString formatErrorMsg = SearchWidget::tr("Invalid data format.");
        QJsonParseError jsonError;
        const QJsonDocument sessionDoc = QJsonDocument::fromJson(readResult.value(), &jsonError);
        if (jsonError.error != QJsonParseError::NoError)
            return nonstd::make_unexpected(jsonError.errorString());

        if (!sessionDoc.isObject())
            return nonstd::make_unexpected(formatErrorMsg);

        const QJsonObject sessionObj = sessionDoc.object();
        const QJsonValue tabsVal = sessionObj[KEY_SESSION_TABS];
        if (!tabsVal.isArray())
            return nonstd::make_unexpected(formatErrorMsg);

        QList<TabData> tabs;
        QSet<QString> tabIDs;
        for (const QJsonValue &tabVal : asConst(tabsVal.toArray()))
        {
            if (!tabVal.isObject())
                return nonstd::make_unexpected(formatErrorMsg);

            const QJsonObject tabObj = tabVal.toObject();

            const QJsonValue tabIDVal = tabObj[KEY_TAB_ID];
            if (!tabIDVal.isString())
                return nonstd::make_unexpected(formatErrorMsg);

            const QJsonValue patternVal = tabObj[KEY_TAB_SEARCHPATTERN];
            if (!patternVal.isString())
                return nonstd::make_unexpected(formatErrorMsg);

            const QString tabID = tabIDVal.toString();
            tabIDs.insert(tabID);
            tabs.emplaceBack(TabData {tabID, patternVal.toString()});
            if (tabs.size() != tabIDs.size()) // duplicate ID
                return nonstd::make_unexpected(formatErrorMsg);
        }

        const QJsonValue currentTabVal = sessionObj[KEY_SESSION_CURRENTTAB];
        if (!currentTabVal.isString())
            return nonstd::make_unexpected(formatErrorMsg);

        return SessionData {.tabs = tabs, .currentTabID = currentTabVal.toString()};
    }

    nonstd::expected<QList<SearchResult>, QString> loadSearchResults(const Path &filePath)
    {
        const auto readResult = Utils::IO::readFile(filePath, RESULTS_FILE_MAX_SIZE);
        if (!readResult)
        {
            if (readResult.error().status != Utils::IO::ReadError::NotExist)
            {
                return nonstd::make_unexpected(readResult.error().message);
            }

            return {};
        }

        const QString formatErrorMsg = SearchWidget::tr("Invalid data format.");
        QJsonParseError jsonError;
        const QJsonDocument searchResultsDoc = QJsonDocument::fromJson(readResult.value(), &jsonError);
        if (jsonError.error != QJsonParseError::NoError)
            return nonstd::make_unexpected(jsonError.errorString());

        if (!searchResultsDoc.isArray())
            return nonstd::make_unexpected(formatErrorMsg);

        const QJsonArray resultsList = searchResultsDoc.array();
        QList<SearchResult> searchResults;
        for (const QJsonValue &resultVal : resultsList)
        {
            if (!resultVal.isObject())
                return nonstd::make_unexpected(formatErrorMsg);

            const QJsonObject resultObj = resultVal.toObject();
            SearchResult &searchResult = searchResults.emplaceBack();

            if (const QJsonValue fileNameVal = resultObj[KEY_RESULT_FILENAME]; fileNameVal.isString())
                searchResult.fileName = fileNameVal.toString();
            else
                return nonstd::make_unexpected(formatErrorMsg);

            if (const QJsonValue fileURLVal = resultObj[KEY_RESULT_FILEURL]; fileURLVal.isString())
                searchResult.fileUrl= fileURLVal.toString();
            else
                return nonstd::make_unexpected(formatErrorMsg);

            if (const QJsonValue fileSizeVal = resultObj[KEY_RESULT_FILESIZE]; fileSizeVal.isDouble())
                searchResult.fileSize= fileSizeVal.toInteger();
            else
                return nonstd::make_unexpected(formatErrorMsg);

            if (const QJsonValue seedersCountVal = resultObj[KEY_RESULT_SEEDERSCOUNT]; seedersCountVal.isDouble())
                searchResult.nbSeeders = seedersCountVal.toInteger();
            else
                return nonstd::make_unexpected(formatErrorMsg);

            if (const QJsonValue leechersCountVal = resultObj[KEY_RESULT_LEECHERSCOUNT]; leechersCountVal.isDouble())
                searchResult.nbLeechers = leechersCountVal.toInteger();
            else
                return nonstd::make_unexpected(formatErrorMsg);

            if (const QJsonValue engineNameVal = resultObj[KEY_RESULT_ENGINENAME]; engineNameVal.isString())
                searchResult.engineName= engineNameVal.toString();
            else
                return nonstd::make_unexpected(formatErrorMsg);

            if (const QJsonValue siteURLVal = resultObj[KEY_RESULT_SITEURL]; siteURLVal.isString())
                searchResult.siteUrl= siteURLVal.toString();
            else
                return nonstd::make_unexpected(formatErrorMsg);

            if (const QJsonValue descrLinkVal = resultObj[KEY_RESULT_DESCRLINK]; descrLinkVal.isString())
                searchResult.descrLink= descrLinkVal.toString();
            else
                return nonstd::make_unexpected(formatErrorMsg);

            if (const QJsonValue pubDateVal = resultObj[KEY_RESULT_PUBDATE]; pubDateVal.isDouble())
                searchResult.pubDate = QDateTime::fromSecsSinceEpoch(pubDateVal.toInteger());
            else
                return nonstd::make_unexpected(formatErrorMsg);

            searchResult.uploader = resultObj[KEY_RESULT_UPLOADER].toString();
            searchResult.uploaderUrl = resultObj[KEY_RESULT_UPLOADERURL].toString();
        }

        return searchResults;
    }
}

class SearchWidget::DataStorage final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(DataStorage)

public:
    using QObject::QObject;

    void loadSession(bool withSearchResults);
    void storeSession(const SessionData &sessionData);
    void removeSession();
    void storeTab(const QString &tabID, const QList<SearchResult> &searchResults);
    void removeTab(const QString &tabID);
    void loadHistory();
    void storeHistory(const QStringList &history);
    void removeHistory();

signals:
    void historyLoaded(const QStringList &history);
    void sessionLoaded(const SessionData &sessionData);
    void tabLoaded(const QString &tabID, const QString &searchPattern, const QList<SearchResult> &searchResults);
};

SearchWidget::SearchWidget(IGUIApplication *app, QWidget *parent)
    : GUIApplicationComponent(app, parent)
    , m_ui {new Ui::SearchWidget()}
    , m_ioThread {new QThread}
    , m_dataStorage {new DataStorage}
{
    m_ui->setupUi(this);

    m_ui->stopButton->hide();
    // the sidebar has them
    m_ui->tabWidget->tabBar()->hide();
    m_ui->tabWidget->tabBar()->installEventFilter(this);
    m_ui->verticalLayout_3->setContentsMargins(0, 0, 0, 0);
    m_ui->verticalLayout_3->setSpacing(0);

    const QString searchPatternHint = u"<html><head/><body><p>"
        + tr("A phrase to search for.") + u"<br>"
        + tr("Spaces in a search term may be protected by double quotes.")
        + u"</p><p>"
        + tr("Example:", "Search phrase example")
        + u"<br>"
        + tr("<b>foo bar</b>: search for <b>foo</b> and <b>bar</b>",
                 "Search phrase example, illustrates quotes usage, a pair of "
                 "space delimited words, individual words are highlighted")
        + u"<br>"
        + tr("<b>&quot;foo bar&quot;</b>: search for <b>foo bar</b>",
                 "Search phrase example, illustrates quotes usage, double quoted"
                 "pair of space delimited words, the whole pair is highlighted")
        + u"</p></body></html>";
    m_ui->lineEditSearchPattern->setToolTip(searchPatternHint);

#ifndef Q_OS_MACOS
    // Icons
    m_ui->searchButton->setIcon(UIThemeManager::instance()->getIcon(u"edit-find"_s));
    m_ui->pluginsButton->setIcon(UIThemeManager::instance()->getIcon(u"plugins"_s, u"preferences-system-network"_s));
#else
    // On macOS the icons overlap the text otherwise
    QSize iconSize = m_ui->tabWidget->iconSize();
    iconSize.setWidth(iconSize.width() + 16);
    m_ui->tabWidget->setIconSize(iconSize);
#endif
    connect(m_ui->tabWidget, &QTabWidget::tabCloseRequested, this, qOverload<int>(&SearchWidget::closeTab));
    connect(m_ui->tabWidget, &QTabWidget::currentChanged, this, &SearchWidget::currentTabChanged);
    connect(m_ui->tabWidget, &QTabWidget::currentChanged, this, &SearchWidget::saveSession);
    connect(m_ui->tabWidget->tabBar(), &QTabBar::tabMoved, this, &SearchWidget::saveSession);

    connect(m_ui->tabWidget, &QTabWidget::tabBarDoubleClicked, this, [this](const int tabIndex)
    {
        if (tabIndex < 0)
            return;

        // Reset current search pattern
        auto *searchJobWidget = static_cast<SearchJobWidget *>(m_ui->tabWidget->widget(tabIndex));
        const QString pattern = searchJobWidget->searchPattern();
        if (pattern != m_ui->lineEditSearchPattern->text())
        {
            m_ui->lineEditSearchPattern->setText(pattern);
            m_isNewQueryString = false;
            adjustSearchButton();
        }
    });

    const auto *searchManager = SearchPluginManager::instance();
    const auto onPluginChanged = [this]()
    {
        fillPluginComboBox();
        fillCatCombobox();
        selectActivePage();
    };
    connect(searchManager, &SearchPluginManager::pluginInstalled, this, onPluginChanged);
    connect(searchManager, &SearchPluginManager::pluginUninstalled, this, onPluginChanged);
    connect(searchManager, &SearchPluginManager::pluginUpdated, this, onPluginChanged);
    connect(searchManager, &SearchPluginManager::pluginEnabled, this, onPluginChanged);

    // Fill in category combobox
    onPluginChanged();

    m_ui->pluginsButton->hide();
    auto *sitesButton = new Pill(tr("Search Sites\u2026"), u"puzzlepiece.extension"_s, this);
    sitesButton->setObjectName(u"sitesButton"_s);
    sitesButton->setToolTip(tr("Switch sites on and off, add new ones"));
    connect(sitesButton, &QAbstractButton::clicked, this, &SearchWidget::pluginsButtonClicked);

    // Groups and uploaders who are followed
    auto *following = new Following(this);
    connect(following, &Following::changed, this, [this]
    {
        for (const QString &id : m_tabWidgets.keys())
        {
            if (Following::isOne(id) && !Following::instance()->page(id))
                closeTab(id);
        }
        emit tabsChanged();
    });
    connect(following, &Following::arrived, this, [this](const QString &id)
    {
        if (SearchJobWidget *tab = m_tabWidgets.value(id))
            tab->takeFollowed(Following::instance()->results(id), Following::instance()->page(id)->fresh);
    });

    // Filters for the next search. Each results tab gets its own copy when its search
    // starts, so editing these never changes a search that's already running or done.
    m_filterBuilder = new SearchFilterBuilder(this);
    connect(m_filterBuilder, &SearchFilterBuilder::searchAgainRequested, this, [this]()
    {
        if (!m_ui->lineEditSearchPattern->text().trimmed().isEmpty())
            searchButtonClicked();
    });

    // What's already in Plex (read in the background, at most every few hours)
    QMetaObject::invokeMethod(this, []()
    {
        PlexLibrary::instance()->refreshIfStale();
        NasLibrary::instance()->refreshIfStale();
    }, Qt::QueuedConnection);

    // Extras: Cloudflare helper and RuTracker login for the bundled plugins
    m_extrasMenu = DioExtrasMenu::create(this, [this]() { applySearchOptionsToTabs(); });
    auto *extrasButton = new Pill(tr("Extras"), u"ellipsis.circle"_s, this);
    extrasButton->setObjectName(u"extrasButton"_s);
    extrasButton->setMenu(m_extrasMenu);

    auto *searchButton = new Pill(tr("Search"), {}, this);
    searchButton->setProminent(true);
    searchButton->setFixedSize(92, 42);
    connect(searchButton, &QAbstractButton::clicked, m_ui->searchButton, &QPushButton::click);
    searchButton->setEnabled(!m_ui->lineEditSearchPattern->text().trimmed().isEmpty());
    connect(m_ui->lineEditSearchPattern, &QLineEdit::textChanged, searchButton, [searchButton](const QString &text) { searchButton->setEnabled(!text.trimmed().isEmpty()); });
    m_ui->searchButton->hide();
    m_startPage = new StartPage({.field = m_ui->lineEditSearchPattern, .button = searchButton, .categories = m_ui->comboCategory, .sites = m_ui->selectPlugin
        , .filters = m_filterBuilder, .below = {sitesButton, extrasButton}}, this);
    m_ui->stackedPages->addWidget(m_startPage);
    // the rows above and below the pages have nothing left in them that shows, yet each still took its 12 points
    for (QLayout *row : std::initializer_list<QLayout *> {m_ui->searchBarLayout, m_ui->layout2})
    {
        m_ui->verticalLayout_3->removeItem(row);
        delete row;
    }
    connect(m_startPage, &StartPage::picked, this, &SearchWidget::search);
    connect(Forget::instance(), &Forget::forgotten, this, &SearchWidget::forgetAll);

    m_downloadAction = new QAction(UIThemeManager::instance()->getIcon(u"download"_s), tr("Download"), this);
    m_downloadAction->setToolTip(tr("Download the results that are selected"));
    connect(m_downloadAction, &QAction::triggered, this, [this]
    {
        if (m_currentSearchTab)
            m_currentSearchTab->downloadSelected();
    });
    m_refreshAction = new QAction(tr("Search Again"), this);
    connect(m_refreshAction, &QAction::triggered, this, [this]
    {
        if (!m_currentSearchTab)
            return;
        if (m_currentSearchTab->status() == SearchJobWidget::Status::Ongoing)
            m_currentSearchTab->cancelSearch();
        else
            refreshTab(m_currentSearchTab);
    });
    m_closeAction = new QAction(tr("Close Search"), this);
    connect(m_closeAction, &QAction::triggered, this, [this]
    {
        if (const int index = m_ui->tabWidget->currentIndex(); !m_isNewSearch && (index >= 0))
            closeTab(index);
    });
    QMetaObject::invokeMethod(this, [this]() { DioExtrasMenu::offerHelperSetupOnce(this); }, Qt::QueuedConnection);
    connect(m_ui->searchButton, &QPushButton::clicked, this, &SearchWidget::searchButtonClicked);
    connect(m_ui->stopButton, &QPushButton::clicked, this, &SearchWidget::stopButtonClicked);
    connect(m_ui->lineEditSearchPattern, &LineEdit::returnPressed, m_ui->searchButton, &QPushButton::click);
    connect(m_ui->lineEditSearchPattern, &LineEdit::textEdited, this, &SearchWidget::searchTextEdited);
    connect(m_ui->selectPlugin, qOverload<int>(&QComboBox::currentIndexChanged)
            , this, &SearchWidget::selectMultipleBox);
    connect(m_ui->selectPlugin, qOverload<int>(&QComboBox::currentIndexChanged)
            , this, &SearchWidget::fillCatCombobox);

#ifndef Q_OS_MACOS     // there they're in the menu bar
    const auto *focusSearchHotkey = new QShortcut(QKeySequence::Find, this);
    connect(focusSearchHotkey, &QShortcut::activated, this, &SearchWidget::toggleFocusBetweenLineEdits);
    const auto *focusSearchHotkeyAlternative = new QShortcut((Qt::CTRL | Qt::Key_E), this);
    connect(focusSearchHotkeyAlternative, &QShortcut::activated, this, &SearchWidget::toggleFocusBetweenLineEdits);

    const auto *closeTabHotkey = new QShortcut(QKeySequence::Close, this);
    connect(closeTabHotkey, &QShortcut::activated, m_closeAction, &QAction::trigger);
#endif

    m_historyLength = Preferences::instance()->searchHistoryLength();
    m_storeOpenedTabs = Preferences::instance()->storeSearchJobs();
    m_storeOpenedTabsResults = Preferences::instance()->storeSearchJobResults();
    connect(Preferences::instance(), &Preferences::changed, this, &SearchWidget::onPreferencesChanged);

    m_dataStorage->moveToThread(m_ioThread.get());
    connect(m_ioThread.get(), &QThread::finished, m_dataStorage, &QObject::deleteLater);
    m_ioThread->setObjectName("SearchWidget m_ioThread");
    m_ioThread->start();

    loadHistory();
    restoreSession();

    PhoneControl::setSearchHandler([this](const QJsonObject &request) { return answerPhone(request); });
    SearchPluginManager::browserDoor = [] { return ChromeReader::instance()->door(); };
}

bool SearchWidget::eventFilter(QObject *object, QEvent *event)
{
    if (object == m_ui->tabWidget->tabBar())
    {
        // Close tabs when middle-clicked
        if (event->type() != QEvent::MouseButtonRelease)
            return false;

        const auto *mouseEvent = static_cast<QMouseEvent *>(event);
        const int tabIndex = m_ui->tabWidget->tabBar()->tabAt(mouseEvent->pos());
        if (tabIndex >= 0)
        {
            if (mouseEvent->button() == Qt::MiddleButton)
            {
                if (Preferences::instance()->closeSearchTabWithMiddleClick())
                    closeTab(tabIndex);

                return true;
            }

            if (mouseEvent->button() == Qt::RightButton)
            {
                showTabMenu(tabIndex);
                return true;
            }
        }

        return false;
    }

    return QWidget::eventFilter(object, event);
}

void SearchWidget::onPreferencesChanged()
{
    const auto *pref = Preferences::instance();

    const bool storeOpenedTabs = pref->storeSearchJobs();
    const bool isStoreOpenedTabsChanged = storeOpenedTabs != m_storeOpenedTabs;
    if (isStoreOpenedTabsChanged)
    {
        m_storeOpenedTabs = storeOpenedTabs;
        if (m_storeOpenedTabs)
        {
            saveSession();
        }
        else
        {
            QMetaObject::invokeMethod(m_dataStorage, &SearchWidget::DataStorage::removeSession);
        }
    }


    const bool storeOpenedTabsResults = pref->storeSearchJobResults();
    const bool isStoreOpenedTabsResultsChanged = storeOpenedTabsResults != m_storeOpenedTabsResults;
    if (isStoreOpenedTabsResultsChanged)
        m_storeOpenedTabsResults = storeOpenedTabsResults;

    if (isStoreOpenedTabsResultsChanged || isStoreOpenedTabsChanged)
    {
        if (m_storeOpenedTabsResults)
        {
            for (int tabIndex = (m_ui->tabWidget->count() - 1); tabIndex >= 0; --tabIndex)
            {
                const auto *tab = static_cast<SearchJobWidget *>(m_ui->tabWidget->widget(tabIndex));
                QMetaObject::invokeMethod(m_dataStorage, [this, tabID = tab->id(), searchResults = tab->searchResults()]
                {
                    m_dataStorage->storeTab(tabID, searchResults);
                });
            }
        }
        else
        {
            for (int tabIndex = (m_ui->tabWidget->count() - 1); tabIndex >= 0; --tabIndex)
            {
                const auto *tab = static_cast<SearchJobWidget *>(m_ui->tabWidget->widget(tabIndex));
                QMetaObject::invokeMethod(m_dataStorage, [this, tabID = tab->id()] { m_dataStorage->removeTab(tabID); });
            }
        }
    }

    const int historyLength = pref->searchHistoryLength();
    if (historyLength != m_historyLength)
    {
        if (m_historyLength <= 0)
        {
            createSearchPatternCompleter();
        }
        else
        {
            if (historyLength <= 0)
            {
                m_searchPatternCompleterModel->removeRows(0, m_searchPatternCompleterModel->rowCount());
                QMetaObject::invokeMethod(m_dataStorage, &SearchWidget::DataStorage::removeHistory);
            }
            else if (historyLength < m_historyLength)
            {
                if (const int rowCount = m_searchPatternCompleterModel->rowCount(); rowCount > historyLength)
                {
                    m_searchPatternCompleterModel->removeRows(0, (rowCount - historyLength));
                    QMetaObject::invokeMethod(m_dataStorage, [this]
                    {
                        m_dataStorage->storeHistory(m_searchPatternCompleterModel->stringList());
                    });
                }
            }
        }

        m_historyLength = historyLength;
    }
}

void SearchWidget::fillCatCombobox()
{
    m_ui->comboCategory->clear();
    m_ui->comboCategory->addItem(SearchPluginManager::categoryFullName(u"all"_s), u"all"_s);

    using QStrPair = std::pair<QString, QString>;
    QList<QStrPair> tmpList;
    const auto selectedPlugin = m_ui->selectPlugin->itemData(m_ui->selectPlugin->currentIndex()).toString();
    for (const QString &cat : asConst(SearchPluginManager::instance()->getPluginCategories(selectedPlugin)))
        tmpList << std::make_pair(SearchPluginManager::categoryFullName(cat), cat);
    std::ranges::sort(tmpList, [](const QStrPair &l, const QStrPair &r) { return (QString::localeAwareCompare(l.first, r.first) < 0); });

    for (const QStrPair &p : asConst(tmpList))
    {
        qDebug("Supported category: %s", qUtf8Printable(p.second));
        m_ui->comboCategory->addItem(p.first, p.second);
    }

    if (m_ui->comboCategory->count() > 1)
        m_ui->comboCategory->insertSeparator(1);
}

void SearchWidget::fillPluginComboBox()
{
    m_ui->selectPlugin->clear();
    m_ui->selectPlugin->addItem(tr("Only enabled"), u"enabled"_s);
    m_ui->selectPlugin->addItem(tr("All plugins"), u"all"_s);
    m_ui->selectPlugin->addItem(tr("Select..."), u"multi"_s);

    using QStrPair = std::pair<QString, QString>;
    QList<QStrPair> tmpList;
    for (const QString &name : asConst(SearchPluginManager::instance()->enabledPlugins()))
        tmpList << std::make_pair(SearchPluginManager::instance()->pluginFullName(name), name);
    std::ranges::sort(tmpList, [](const QStrPair &l, const QStrPair &r) { return (QString::localeAwareCompare(l.first, r.first) < 0); });

    for (const QStrPair &p : asConst(tmpList))
        m_ui->selectPlugin->addItem(p.first, p.second);

    if (m_ui->selectPlugin->count() > 3)
        m_ui->selectPlugin->insertSeparator(3);
}

QString SearchWidget::selectedCategory() const
{
    return m_ui->comboCategory->itemData(m_ui->comboCategory->currentIndex()).toString();
}

QStringList SearchWidget::selectedPlugins() const
{
    const auto itemText = m_ui->selectPlugin->itemData(m_ui->selectPlugin->currentIndex()).toString();

    if (itemText == u"all")
        return SearchPluginManager::instance()->allPlugins();

    if ((itemText == u"enabled") || (itemText == u"multi"))
        return SearchPluginManager::instance()->enabledPlugins();

    return {itemText};
}

QString SearchWidget::generateTabID() const
{
    for (;;)
    {
        const QString tabID = QString::number(qHash(QDateTime::currentDateTimeUtc()));
        if (!m_tabWidgets.contains(tabID) && !m_lists.contains(tabID))
            return tabID;
    }

    return {};
}

int SearchWidget::addTab(const QString &tabID, SearchJobWidget *searchJobWdget)
{
    Q_ASSERT(!m_tabWidgets.contains(tabID));

    connect(searchJobWdget, &SearchJobWidget::statusChanged, this, [this, searchJobWdget]() { tabStatusChanged(searchJobWdget); });
    connect(searchJobWdget, &SearchJobWidget::refreshRequested, this, [this, searchJobWdget]() { refreshTab(searchJobWdget); });
    connect(searchJobWdget, &SearchJobWidget::filtersChanged, this, [searchJobWdget]() { storeTabFilters(searchJobWdget); });
    connect(searchJobWdget, &SearchJobWidget::moreRequested, this, &SearchWidget::showMore);
    connect(searchJobWdget, &SearchJobWidget::followRequested, this, [searchJobWdget](const MoreFrom &more)
    {
        Following::instance()->follow(more, {}, searchJobWdget->searchResults());
    });
    connect(searchJobWdget, &SearchJobWidget::lookRequested, this, &SearchWidget::lookFor);
    connect(searchJobWdget, &SearchJobWidget::panelShown, this, &SearchWidget::currentViewsChanged);
    connect(searchJobWdget, &SearchJobWidget::resultsCountUpdated, this, &SearchWidget::tabsChanged);
    connect(searchJobWdget, &SearchJobWidget::selectionChanged, this, &SearchWidget::updateTabActions);
    m_tabWidgets.insert(tabID, searchJobWdget);
    return m_ui->tabWidget->addTab(searchJobWdget, makeTabName(searchJobWdget));
}

void SearchWidget::updateHistory(const QString &newSearchPattern)
{
    if (m_historyLength <= 0)
        return;

    if (m_searchPatternCompleterModel->stringList().contains(newSearchPattern))
        return;

    const int rowNum = m_searchPatternCompleterModel->rowCount();
    m_searchPatternCompleterModel->insertRow(rowNum);
    m_searchPatternCompleterModel->setData(m_searchPatternCompleterModel->index(rowNum, 0), newSearchPattern);
    if (m_searchPatternCompleterModel->rowCount() > m_historyLength)
        m_searchPatternCompleterModel->removeRow(0);

    QMetaObject::invokeMethod(m_dataStorage, [this, history = m_searchPatternCompleterModel->stringList()]
    {
        m_dataStorage->storeHistory(history);
    });
}

void SearchWidget::loadHistory()
{
    if (m_historyLength <= 0)
        return;

    createSearchPatternCompleter();

    connect(m_dataStorage, &DataStorage::historyLoaded, this, [this](const QStringList &storedHistory)
    {
        if (m_historyLength <= 0)
            return;

        QStringList history = storedHistory;
        for (const QString &newPattern : asConst(m_searchPatternCompleterModel->stringList()))
        {
            if (!history.contains(newPattern))
                history.append(newPattern);
        }

        if (history.size() > m_historyLength)
            history.remove(0, (history.size() - m_historyLength));

        m_searchPatternCompleterModel->setStringList(history);
    });

    QMetaObject::invokeMethod(m_dataStorage, &SearchWidget::DataStorage::loadHistory);
}

void SearchWidget::saveSession()
{
    if (!m_storeOpenedTabs)
        return;

    if (!m_isSessionRestored)
    {
        m_isSessionChanged = true;
        return;
    }

    const int currentIndex = m_ui->tabWidget->currentIndex();
    SessionData sessionData;
    for (int tabIndex = 0; tabIndex < m_ui->tabWidget->count(); ++tabIndex)
    {
        auto *searchJobWidget = static_cast<SearchJobWidget *>(m_ui->tabWidget->widget(tabIndex));
        if (searchJobWidget->isFollowed())
            continue;
        sessionData.tabs.emplaceBack(TabData {searchJobWidget->id(), searchJobWidget->searchPattern()});
        if (currentIndex == tabIndex)
            sessionData.currentTabID = searchJobWidget->id();
    }

    QMetaObject::invokeMethod(m_dataStorage, [this, sessionData] { m_dataStorage->storeSession(sessionData); });
}

void SearchWidget::createSearchPatternCompleter()
{
    Q_ASSERT(!m_ui->lineEditSearchPattern->completer());

    m_searchPatternCompleterModel = new QStringListModel(this);
    auto *sortModel = new SearchHistorySortModel(this);
    sortModel->setSourceModel(m_searchPatternCompleterModel);
    sortModel->sort(0);
    auto *completer = new QCompleter(sortModel, this);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    completer->setModelSorting(QCompleter::CaseInsensitivelySortedModel);
    m_ui->lineEditSearchPattern->setCompleter(completer);
}

void SearchWidget::restoreSession()
{
    if (!m_storeOpenedTabs)
    {
        m_isSessionRestored = true;
        return;
    }

    connect(m_dataStorage, &DataStorage::tabLoaded, this
            , [this](const QString &tabID, const QString &searchPattern, const QList<SearchResult> &searchResults)
    {
        auto *restoredTab = new SearchJobWidget(tabID, searchPattern, searchResults, app(), this);
        const QStringList saved = SettingsStorage::instance()->loadValue<QVariantMap>(TAB_FILTERS_KEY).value(tabID).toStringList();
        if (!saved.isEmpty())
            restoredTab->setSearchFilters(saved.mid(1), (saved.first() == u"1"));
        restoredTab->setPerson(SettingsStorage::instance()->loadValue<QVariantMap>(TAB_PEOPLE_KEY).value(tabID).toString());
        addTab(tabID, restoredTab);
    });

    connect(m_dataStorage, &DataStorage::sessionLoaded, this, [this](const SessionData &sessionData)
    {
        m_ui->tabWidget->setCurrentWidget(m_tabWidgets.value(sessionData.currentTabID));

        m_isSessionRestored = true;
        if (m_isSessionChanged)
            saveSession();
    });

    QMetaObject::invokeMethod(m_dataStorage, [this] { m_dataStorage->loadSession(m_storeOpenedTabsResults); });
}

void SearchWidget::selectActivePage()
{
    if (!m_startPage)
        return;
    if (SearchPluginManager::instance()->allPlugins().isEmpty())
    {
        m_ui->stackedPages->setCurrentWidget(m_ui->emptyPage);
        m_ui->lineEditSearchPattern->setEnabled(false);
        m_ui->comboCategory->setEnabled(false);
        m_ui->selectPlugin->setEnabled(false);
        m_ui->searchButton->setEnabled(false);
    }
    else
    {
        const bool isNew = m_isNewSearch || (m_ui->tabWidget->count() == 0);
        QWidget *page = isNew ? static_cast<QWidget *>(m_startPage) : m_ui->searchPage;
        if (m_ui->stackedPages->currentWidget() != page)
        {
            if (isNew)
                m_startPage->setRecent(recent());
            Motion::crossFade(m_ui->stackedPages, [this, page] { m_ui->stackedPages->setCurrentWidget(page); });
        }
        m_ui->lineEditSearchPattern->setEnabled(true);
        m_ui->comboCategory->setEnabled(true);
        m_ui->selectPlugin->setEnabled(true);
        m_ui->searchButton->setEnabled(true);
    }
}

SearchWidget::~SearchWidget()
{
    PhoneControl::setSearchHandler({});
    qDebug("Search destruction");
    delete m_ui;
}

void SearchWidget::currentTabChanged(const int index)
{
    // when we switch from a tab that is not empty to another that is empty
    // the download button doesn't have to be available
    m_currentSearchTab = (index >= 0)
        ? static_cast<SearchJobWidget *>(m_ui->tabWidget->widget(index))
        : nullptr;

    if (!m_currentSearchTab)
        m_isNewQueryString = true;
    leftTab();

    if (!m_isNewQueryString)
        m_ui->lineEditSearchPattern->setText(m_currentSearchTab->searchPattern());

    adjustSearchButton();
    selectActivePage();
    updateTabActions();
    emit currentViewsChanged();
    emit tabsChanged();
}

QList<SearchWidget::Tab> SearchWidget::tabs() const
{
    QList<Tab> list;
    for (int i = 0; i < m_ui->tabWidget->count(); ++i)
    {
        const auto *tab = static_cast<SearchJobWidget *>(m_ui->tabWidget->widget(i));
        list.append({.id = tab->id(), .pattern = (tab->person().isEmpty() ? tab->searchPattern() : tab->person()), .shown = tab->visibleResultsCount(), .total = tab->totalResultsCount()
            , .isBusy = (tab->status() == SearchJobWidget::Status::Ongoing), .isPerson = !tab->person().isEmpty(), .isFollowed = tab->isFollowed(), .tip = tab->searchTip()});
    }
    return list;
}

QString SearchWidget::currentTab() const
{
    return (m_isNewSearch || !m_currentSearchTab) ? QString() : m_currentSearchTab->id();
}

void SearchWidget::showTab(const QString &id)
{
    SearchJobWidget *tab = m_tabWidgets.value(id);
    m_isNewSearch = !tab;
    if (tab)
        m_ui->tabWidget->setCurrentWidget(tab);
    selectActivePage();
    updateTabActions();
    if (m_isNewSearch)
    {
        m_ui->lineEditSearchPattern->setFocus();
        m_ui->lineEditSearchPattern->selectAll();
    }
    emit currentViewsChanged();
    emit tabsChanged();
}

void SearchWidget::closeTab(const QString &id)
{
    if (SearchJobWidget *tab = m_tabWidgets.value(id))
        closeTab(m_ui->tabWidget->indexOf(tab));
}

void SearchWidget::showTabMenu(const QString &id)
{
    if (SearchJobWidget *tab = m_tabWidgets.value(id))
        showTabMenu(m_ui->tabWidget->indexOf(tab));
}

void SearchWidget::search(const QString &pattern)
{
    m_ui->lineEditSearchPattern->setText(pattern);
    searchButtonClicked();
}

QStringList SearchWidget::recent() const
{
    QStringList list = m_searchPatternCompleterModel ? m_searchPatternCompleterModel->stringList() : QStringList();
    std::ranges::reverse(list);
    return list;
}

QList<QAction *> SearchWidget::tabActions() const
{
    return {m_downloadAction, m_refreshAction, m_closeAction};
}

QMenu *SearchWidget::createExtrasMenu(QWidget *parent)
{
    return DioExtrasMenu::create(parent, [this] { applySearchOptionsToTabs(); });
}

QMenu *SearchWidget::extrasMenu() const
{
    return m_extrasMenu;
}

void SearchWidget::updateTabActions()
{
    if (!m_closeAction)
        return;
    const bool isTab = m_currentSearchTab && !m_isNewSearch;
    const bool isBusy = isTab && (m_currentSearchTab->status() == SearchJobWidget::Status::Ongoing);
    m_refreshAction->setText(isBusy ? tr("Stop Searching") : tr("Search Again"));
    m_refreshAction->setToolTip(m_refreshAction->text());
    m_refreshAction->setEnabled(isTab);
    m_closeAction->setEnabled(isTab);
    m_downloadAction->setEnabled(isTab && m_currentSearchTab->hasSelection());
}

ListViews *SearchWidget::currentViews() const
{
    return m_currentSearchTab ? m_currentSearchTab->views() : nullptr;
}

ResultPanel *SearchWidget::currentPanel() const
{
    return m_currentSearchTab ? m_currentSearchTab->panel() : nullptr;
}

void SearchWidget::selectMultipleBox([[maybe_unused]] const int index)
{
    const auto itemText = m_ui->selectPlugin->itemData(m_ui->selectPlugin->currentIndex()).toString();
    if (itemText == u"multi")
        pluginsButtonClicked();
}

void SearchWidget::focusFilter()
{
    if (!m_currentSearchTab)
        return;
    m_currentSearchTab->lineEditSearchResultsFilter()->setFocus(Qt::ShortcutFocusReason);
    m_currentSearchTab->lineEditSearchResultsFilter()->selectAll();
}

void SearchWidget::toggleFocusBetweenLineEdits()
{
    if (m_ui->lineEditSearchPattern->hasFocus() && m_currentSearchTab)
    {
        m_currentSearchTab->lineEditSearchResultsFilter()->setFocus();
        m_currentSearchTab->lineEditSearchResultsFilter()->selectAll();
    }
    else
    {
        m_ui->lineEditSearchPattern->setFocus();
        m_ui->lineEditSearchPattern->selectAll();
    }
}

void SearchWidget::adjustSearchButton()
{
    if (!m_isNewQueryString
            && (m_currentSearchTab && (m_currentSearchTab->status() == SearchJobWidget::Status::Ongoing)))
    {
        if (m_ui->searchButton->isVisible())
        {
            m_ui->searchButton->hide();
            m_ui->stopButton->show();
        }
    }
    else
    {
        if (m_ui->stopButton->isVisible())
        {
            m_ui->stopButton->hide();
            m_ui->searchButton->show();
        }
    }
}

void SearchWidget::showTabMenu(const int index)
{
    QMenu *menu = new QMenu(this);

    if (auto *searchJobWidget = static_cast<SearchJobWidget *>(m_ui->tabWidget->widget(index)); searchJobWidget->isFollowed())
    {
        menu->addAction(tr("Check Now"), this, [this, searchJobWidget] { refreshTab(searchJobWidget); });
    }
    else if (searchJobWidget->status() != SearchJobWidget::Status::Ongoing)
    {
        menu->addAction(tr("Refresh tab"), this, [this, searchJobWidget] { refreshTab(searchJobWidget); });
    }
    else
    {
        menu->addAction(tr("Stop search"), this, [searchJobWidget] { searchJobWidget->cancelSearch(); });
    }

    menu->addSeparator();
    menu->addAction(tr("Close tab"), this, [this, index] { closeTab(index); });
    menu->addAction(tr("Close all tabs"), this, &SearchWidget::closeAllTabs);

    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->popup(QCursor::pos());
}

void SearchWidget::pluginsButtonClicked()
{
    auto *dlg = new SearchPluginSelectDialog(SearchPluginManager::instance(), this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->show();
}

void SearchWidget::searchTextEdited(const QString &text)
{
    if (m_currentSearchTab && !m_isNewSearch)
    {
        m_isNewQueryString = m_currentSearchTab->searchPattern() != text;
        adjustSearchButton();
    }
}

void SearchWidget::giveFocusToSearchInput()
{
    m_ui->lineEditSearchPattern->setFocus();
}

// Function called when we click on search button
void SearchWidget::searchButtonClicked()
{
    m_isNewQueryString = false;

    const QString pattern = m_ui->lineEditSearchPattern->text().trimmed();
    // No search pattern entered
    if (pattern.isEmpty())
    {
        m_ui->lineEditSearchPattern->setFocus(Qt::OtherFocusReason);
        return;
    }

    if (!Utils::ForeignApps::pythonInfo().isValid())
    {
        app()->desktopIntegration()->showNotification(tr("Search Engine"), tr("Please install Python to use the Search Engine."));
        return;
    }

    qDebug("Search with category: %s", qUtf8Printable(selectedCategory()));

    // Tab Addition
    const QString newTabID = generateTabID();
    auto *newTab = new SearchJobWidget(newTabID, app(), this);
    newTab->setSearchFilters(m_filterBuilder->serializedRows(), m_filterBuilder->matchAll());
    newTab->setOnlyFrom(MoreFrom::fromPattern(pattern));
    runTab(newTab, pattern, m_filterBuilder->searchWords(), selectedCategory(), selectedPlugins());
    const int tabIndex = addTab(newTabID, newTab);
    storeTabFilters(newTab);
    m_ui->tabWidget->setTabToolTip(tabIndex, newTab->statusTip());
    m_ui->tabWidget->setTabIcon(tabIndex, UIThemeManager::instance()->getIcon(statusIconName(newTab->status())));
    m_isNewSearch = false;
    m_ui->tabWidget->setCurrentWidget(newTab);
    selectActivePage();
    adjustSearchButton();
    updateHistory(pattern);
    saveSession();
}

QJsonObject SearchWidget::answerPhone(const QJsonObject &request)
{
    const auto no = [](const QString &why) { return QJsonObject {{u"ok"_s, false}, {u"why"_s, why}}; };
    const auto texts = [&request](const QString &key)
    {
        QStringList list;
        for (const QJsonValue &value : request[key].toArray())
            list.append(value.toString());
        return list;
    };
    auto *plugins = SearchPluginManager::instance();
    const QString what = request[u"do"_s].toString();

    if (what == u"start")
    {
        const QString pattern = request[u"text"_s].toString().trimmed();
        if (pattern.isEmpty())
            return no(tr("Type something to search for"));
        if (!Utils::ForeignApps::pythonInfo().isValid())
            return no(tr("Please install Python to use the Search Engine."));

        QStringList sites;
        for (const QString &name : texts(u"sites"_s))
        {
            if (plugins->allPlugins().contains(name))
                sites.append(name);
        }
        if (sites.isEmpty())
            sites = plugins->enabledPlugins();
        if (sites.isEmpty())
            return no(tr("No search sites are switched on. Add some on your computer under Search plugins"));

        const QString category = request[u"category"_s].toString();
        const bool matchAll = request[u"all"_s].toBool(true);
        const QString tabID = generateTabID();
        auto *tab = new SearchJobWidget(tabID, app(), this);
        tab->setSearchFilters(texts(u"rows"_s), matchAll);
        const QStringList words = request[u"send"_s].toBool(true) ? tab->filterWords() : QStringList();
        tab->setOnlyFrom(MoreFrom::fromPattern(pattern));
        runTab(tab, pattern, words, (category.isEmpty() ? u"all"_s : category), sites);
        const int index = addTab(tabID, tab);
        storeTabFilters(tab);
        m_ui->tabWidget->setTabToolTip(index, tab->statusTip());
        m_ui->tabWidget->setTabIcon(index, UIThemeManager::instance()->getIcon(statusIconName(tab->status())));
        updateHistory(pattern);
        saveSession();
        return {{u"ok"_s, true}, {u"id"_s, tabID}};
    }

    if (what == u"preset")
    {
        const QString name = request[u"name"_s].toString().trimmed().left(80);
        if (name.isEmpty())
            return no(tr("Type a name for these filters"));
        SearchFilterBuilder::setPreset(name, texts(u"rows"_s), request[u"all"_s].toBool(true));
        return {{u"ok"_s, true}};
    }

    // The filters for the next search, as they stand on the phone now. What was taken away there came back with the next visit,
    // because only the page knew (Jan 1)
    if (what == u"rules")
    {
        if (request.contains(u"send"_s))
            m_filterBuilder->setSendsWordsToSites(request[u"send"_s].toBool(true));
        m_filterBuilder->setRows(texts(u"rows"_s), request[u"all"_s].toBool(true));
        return {{u"ok"_s, true}};
    }

    if (what == u"home")
    {
        QJsonArray sites;
        for (const QString &name : asConst(plugins->allPlugins()))
            sites.append(QJsonArray {name, plugins->pluginFullName(name), plugins->enabledPlugins().contains(name)});
        QJsonArray categories {QJsonArray {u"all"_s, SearchPluginManager::categoryFullName(u"all"_s)}};
        for (const QString &category : asConst(plugins->getPluginCategories(u"enabled"_s)))
        {
            if (category != u"all")
                categories.append(QJsonArray {category, SearchPluginManager::categoryFullName(category)});
        }
        QJsonArray follows;
        for (const Following::Page &page : Following::instance()->pages())
        {
            follows.append(QJsonObject {{u"id"_s, page.id}, {u"name"_s, page.user}, {u"site"_s, (page.isPerson() ? plugins->pluginFullName(page.site) : QString())}
                , {u"count"_s, page.count}, {u"fresh"_s, page.fresh.size()}, {u"busy"_s, page.isLooking}, {u"looked"_s, page.looked}});
        }
        QJsonArray tabs;
        for (int i = m_ui->tabWidget->count() - 1; i >= 0; --i)
        {
            const auto *tab = static_cast<SearchJobWidget *>(m_ui->tabWidget->widget(i));
            if (tab->isFollowed())
                continue;
            tabs.append(QJsonObject {{u"id"_s, tab->id()}, {u"pattern"_s, tab->searchPattern()}
                , {u"busy"_s, (tab->status() == SearchJobWidget::Status::Ongoing)}, {u"shown"_s, tab->visibleResultsCount()}});
        }
        return {
            {u"ok"_s, true}, {u"sites"_s, sites}, {u"categories"_s, categories}, {u"tabs"_s, tabs}, {u"follows"_s, follows},
            {u"presets"_s, SearchFilterBuilder::presets()}, {u"words"_s, SearchFilterBuilder::vocabulary()},
            {u"rows"_s, QJsonArray::fromStringList(m_filterBuilder->serializedRows())}, {u"all"_s, m_filterBuilder->matchAll()},
            {u"send"_s, m_filterBuilder->sendsWordsToSites()}
        };
    }

    // A name was tapped, and what a download is
    if (what == u"find")
    {
        const LookFor look = LookFor::fromJson(request[u"look"_s].toObject());
        if (look.isEmpty())
            return no(tr("There's nothing to search for"));
        if (!Utils::ForeignApps::pythonInfo().isValid())
            return no(tr("Please install Python to use the Search Engine."));
        return {{u"ok"_s, true}, {u"id"_s, openLook(look)->id()}};
    }
    if ((what == u"about") && request.contains(u"hash"_s))
    {
        const BitTorrent::Torrent *torrent = BitTorrent::Session::instance()->getTorrent(BitTorrent::TorrentID::fromString(request[u"hash"_s].toString()));
        return torrent ? PhoneAbout::of(torrent) : no(tr("That torrent isn't in the list any more"));
    }

    // More like a download
    if ((what == u"who") || ((what == u"more") && request.contains(u"hash"_s)))
    {
        const BitTorrent::Torrent *torrent = BitTorrent::Session::instance()->getTorrent(BitTorrent::TorrentID::fromString(request[u"hash"_s].toString()));
        if (!torrent)
            return no(tr("That torrent isn't in the list any more"));
        const auto choices = MoreFrom::choices(parseRelease(torrent->name()).names, Pictures::instance()->uploadersOf(torrent->id()));
        QJsonArray labels;
        for (const auto &[label, more] : choices)
        {
            if ((what == u"more") && (label == request[u"which"_s].toString()))
                return {{u"ok"_s, true}, {u"id"_s, openMore(more)->id()}};
            labels.append(label);
        }
        for (const MoreFrom::Who &who : MoreFrom::people(parseRelease(torrent->name()).names, Pictures::instance()->uploadersOf(torrent->id())))
        {
            if ((what == u"more") && (who.label() == request[u"which"_s].toString()))
                return {{u"ok"_s, true}, {u"said"_s, who.turn()}};
            labels.append(who.label());
        }
        return (what == u"who") ? QJsonObject {{u"ok"_s, true}, {u"more"_s, labels}} : no(tr("That changed. Try again"));
    }

    // The torrents of a web page, for the panel in the browser: shown, matched and added the way a search's are
    if (what == u"take")
        return takeList(request);

    // A page about one torrent: the group that its name tells and whoever uploaded it, and following them from there
    if (what == u"one")
    {
        QList<MoreFrom::Uploader> uploaders;
        if (const QString user = request[u"user"_s].toString().trimmed(); !user.isEmpty())
        {
            const QString page = request[u"userPage"_s].toString();
            uploaders.append({.name = user, .page = page, .site = MoreFrom::Uploader::siteOf(page.isEmpty() ? request[u"address"_s].toString() : page)});
        }
        const ReleaseInfo release = parseRelease(request[u"name"_s].toString().left(400));
        const QString which = request[u"which"_s].toString();
        QJsonArray from;
        for (const MoreFrom::Who &who : MoreFrom::people(release.names, uploaders))
        {
            bool isOn = who.isFollowed();
            if (who.label() == which)
            {
                who.turn();
                isOn = !isOn;               // a list only goes away in a moment
            }
            from.append(QJsonObject {{u"name"_s, who.more.user}, {u"on"_s, isOn}, {u"kind"_s, (who.more.site.isEmpty() ? tr("group") : tr("uploader"))}
                , {u"label"_s, (isOn ? tr("Stop Following %1") : tr("Follow %1")).arg(who.name)}
                , {u"detail"_s, (who.more.site.isEmpty() ? tr("Release group") : tr("Uploader on %1").arg(SearchPluginManager::instance()->pluginFullName(who.more.site)))}});
        }
        return {{u"ok"_s, true}, {u"from"_s, from}};
    }

    // What a page in the browser is about, or lists: is it here already?
    if (what == u"have")
    {
        const auto *library = PlexLibrary::instance();
        QJsonArray answers;
        for (const QJsonValue &value : request[u"names"_s].toArray())
        {
            if (answers.size() >= 400)
                break;
            const QJsonObject asked = value.toObject();
            const QString name = asked[u"n"_s].toString().left(400);
            QJsonObject answer;
            if (asked[u"show"_s].toBool())
            {
                const PlexLibrary::Show show = library->lookupShow(name, asked[u"y"_s].toInt());
                if (show.episodes > 0)
                {
                    answer[u"rank"_s] = show.isDownloading ? 4 : 5;
                    answer[u"have"_s] = (show.episodes == 1) ? tr("1 episode") : (show.seasons == 1) ? tr("%1 episodes").arg(show.episodes)
                        : tr("%1 seasons, %2 episodes").arg(show.seasons).arg(show.episodes);
                }
            }
            else
            {
                const PlexLibrary::Match match = library->lookup(name, parseRelease(name));
                answer = {{u"rank"_s, match.rank}, {u"have"_s, match.copy}, {u"says"_s, match.phrase}, {u"tip"_s, match.tooltip}};
                if (const QString hash = asked[u"h"_s].toString().toLower(); hash.size() == 40)
                    answer[u"mine"_s] = (BitTorrent::Session::instance()->findTorrent(BitTorrent::InfoHash(SHA1Hash::fromString(hash), SHA256Hash())) != nullptr);
            }
            answers.append(answer);
        }
        return {{u"ok"_s, true}, {u"list"_s, answers}};
    }

    const QString tabID = request[u"id"_s].toString();
    if (Following::isOne(tabID))
    {
        auto *following = Following::instance();
        if ((what == u"stop") || (what == u"close"))
        {
            following->stop(tabID);
            return {{u"ok"_s, true}};
        }
        if (what == u"again")
        {
            following->look(tabID, true);
            return {{u"ok"_s, true}};
        }
        if (what == u"seen")
        {
            following->seen(tabID);
            return {{u"ok"_s, true}};
        }
    }
    SearchJobWidget *tab = m_tabWidgets.value(tabID, m_lists.value(tabID));
    if (!tab && Following::isOne(tabID))
    {
        tab = followedTab(tabID);
        Following::instance()->lookIfOld(tabID);
    }
    if (!tab)
        return {{u"ok"_s, false}, {u"gone"_s, true}, {u"why"_s, tr("That search was closed")}};

    if (what == u"read")
    {
        tab->takePage(request[u"page"_s].toString(), request[u"link"_s].toString(), request[u"html"_s].toString(), request[u"pics"_s].toObject());
        return {{u"ok"_s, true}};
    }
    if (m_lists.contains(tabID))
    {
        if (what == u"close")
        {
            delete m_lists.take(tabID);
            return {{u"ok"_s, true}};
        }
        if (what == u"keep")
        {
            // from now on it's a search like the others
            m_lists.remove(tabID);
            tab->becomeSearch();
            const int index = addTab(tabID, tab);
            m_ui->tabWidget->setTabToolTip(index, tab->statusTip());
            m_ui->tabWidget->setTabIcon(index, UIThemeManager::instance()->getIcon(statusIconName(tab->status())));
            m_ui->tabWidget->setCurrentIndex(index);
            tabStatusChanged(tab);
            saveSession();
            return {{u"ok"_s, true}};
        }
    }

    if (what == u"files")
        return tab->phoneFiles(request[u"row"_s].toInt(-1));
    if (what == u"about")
        return tab->phoneAbout(request[u"row"_s].toInt(-1), request[u"name"_s].toString());
    if (what == u"tab")
        return tab->phoneState(std::clamp(request[u"limit"_s].toInt(50), 1, 1000));
    if (what == u"stop")
    {
        tab->cancelSearch();
        return {{u"ok"_s, true}};
    }
    if (what == u"close")
    {
        closeTab(m_ui->tabWidget->indexOf(tab));
        return {{u"ok"_s, true}};
    }
    if (what == u"again")
    {
        const QStringList words = request[u"send"_s].toBool(true) ? tab->filterWords() : QStringList();
        const QStringList sites = tab->plugins().isEmpty() ? plugins->enabledPlugins() : tab->plugins();
        runTab(tab, tab->searchPattern(), words, (tab->category().isEmpty() ? u"all"_s : tab->category()), sites);
        return {{u"ok"_s, true}};
    }
    if (what == u"more")
    {
        for (const auto &choice : tab->moreOf(request[u"row"_s].toInt(-1)))
        {
            if (choice.first == request[u"which"_s].toString())
                return {{u"ok"_s, true}, {u"id"_s, openMore(choice.second)->id()}};
        }
        for (const MoreFrom::Who &who : tab->peopleOf(request[u"row"_s].toInt(-1)))
        {
            if (who.label() == request[u"which"_s].toString())
                return {{u"ok"_s, true}, {u"said"_s, who.turn()}};
        }
        return no(tr("The results changed. Try again"));
    }
    return tab->phoneAct(what, request);
}

QJsonObject SearchWidget::takeList(const QJsonObject &request)
{
    const QUrl address {request[u"address"_s].toString()};
    if (!address.scheme().startsWith(u"http"))
        return {{u"ok"_s, false}, {u"why"_s, tr("That isn't a web page")}};

    // nobody has looked at these for a while
    for (auto it = m_lists.begin(); it != m_lists.end();)
    {
        if (it.value()->sinceAsked() > (20 * 60 * 1000))
        {
            delete it.value();
            it = m_lists.erase(it);
        }
        else
        {
            ++it;
        }
    }

    QString host = address.host().toLower();
    if (host.startsWith(u"www."))
        host.remove(0, 4);
    const QString plugin = MoreFrom::Uploader::siteOf(address.toString());
    QList<SearchResult> results;
    for (const QJsonValue &value : request[u"rows"_s].toArray())
    {
        const QJsonObject row = value.toObject();
        SearchResult result;
        result.fileName = row[u"name"_s].toString().trimmed();
        result.descrLink = row[u"page"_s].toString();
        result.fileUrl = row[u"link"_s].toString();
        if (result.fileUrl.isEmpty())
            result.fileUrl = result.descrLink;          // its page knows where it is, and is read next
        if (result.fileName.isEmpty() || result.fileUrl.isEmpty())
            continue;
        const auto number = [&row](const QString &key) { return row[key].isDouble() ? static_cast<qlonglong>(row[key].toDouble()) : -1; };
        result.fileSize = (number(u"size"_s) > 0) ? number(u"size"_s) : -1;
        result.nbSeeders = number(u"seeds"_s);
        result.nbLeechers = number(u"leech"_s);
        result.engineName = plugin.isEmpty() ? host : plugin;
        result.siteUrl = address.scheme() + u"://" + address.authority();
        result.pubDate = QDateTime::fromString(row[u"date"_s].toString(), Qt::ISODateWithMs);
        result.uploader = row[u"user"_s].toString();
        result.uploaderUrl = row[u"userPage"_s].toString();
        results.append(result);
        if (results.size() >= 500)
            break;
    }

    // the same page again, or the next one of the same list
    QString tabID = request[u"id"_s].toString();
    SearchJobWidget *tab = m_lists.value(tabID);
    if (!tab)
    {
        tabID = generateTabID();
        tab = new SearchJobWidget(tabID, app(), this);
        tab->hide();                                    // and it stays hidden, whatever happens to this window
        m_lists.insert(tabID, tab);
    }
    NasLibrary::instance()->refreshIfStale();
    const QString pattern = request[u"pattern"_s].toString().simplified();
    tab->takeList(address.toString(), (pattern.isEmpty() ? host : pattern), results);
    return {{u"ok"_s, true}, {u"id"_s, tabID}};
}

void SearchWidget::stopButtonClicked()
{
    m_currentSearchTab->cancelSearch();
}

void SearchWidget::tabStatusChanged(SearchJobWidget *tab)
{
    const int tabIndex = m_ui->tabWidget->indexOf(tab);
    m_ui->tabWidget->setTabToolTip(tabIndex, tab->statusTip());
    m_ui->tabWidget->setTabIcon(tabIndex, UIThemeManager::instance()->getIcon(
            statusIconName(static_cast<SearchJobWidget *>(tab)->status())));

    updateTabActions();
    emit tabsChanged();
    if (tab->status() != SearchJobWidget::Status::Ongoing)
    {
        if (tab == m_currentSearchTab)
            adjustSearchButton();

        emit searchFinished(tab->status() == SearchJobWidget::Status::Error);

        if (m_storeOpenedTabsResults && !Following::isOne(tab->id()))
        {
            QMetaObject::invokeMethod(m_dataStorage, [this, tabID = tab->id(), searchResults = tab->searchResults()]
            {
                m_dataStorage->storeTab(tabID, searchResults);
            });
        }
    }
}

void SearchWidget::closeTab(const int index)
{
    const auto *tab = static_cast<SearchJobWidget *>(m_ui->tabWidget->widget(index));
    const QString tabID = tab->id();
    delete m_tabWidgets.take(tabID);
    forgetTabFilters(tabID);

    QMetaObject::invokeMethod(m_dataStorage, [this, tabID] { m_dataStorage->removeTab(tabID); });
    saveSession();
}

void SearchWidget::closeAllTabs()
{
    for (int tabIndex = (m_ui->tabWidget->count() - 1); tabIndex >= 0; --tabIndex)
    {
        const auto *tab = static_cast<SearchJobWidget *>(m_ui->tabWidget->widget(tabIndex));
        const QString tabID = tab->id();
        delete m_tabWidgets.take(tabID);
        forgetTabFilters(tabID);
        QMetaObject::invokeMethod(m_dataStorage, [this, tabID] { m_dataStorage->removeTab(tabID); });
    }

    saveSession();
}

// Everything that was searched for, see Forget
void SearchWidget::forgetAll()
{
    closeAllTabs();
    qDeleteAll(std::exchange(m_lists, {}));
    if (m_searchPatternCompleterModel)
        m_searchPatternCompleterModel->setStringList({});
    QMetaObject::invokeMethod(m_dataStorage, &SearchWidget::DataStorage::removeHistory);
    m_ui->lineEditSearchPattern->clear();
    if (m_startPage)
        m_startPage->setRecent({});
    emit tabsChanged();
}

void SearchWidget::refreshTab(SearchJobWidget *searchJobWidget)
{
    if (!Utils::ForeignApps::pythonInfo().isValid())
    {
        app()->desktopIntegration()->showNotification(tr("Search Engine"), tr("Please install Python to use the Search Engine."));
        return;
    }

    if (searchJobWidget->isFollowed())
    {
        Following::instance()->look(searchJobWidget->id(), true);
        return;
    }

    // Re-launch search, with this tab's own filters
    const QString pattern = searchJobWidget->searchPattern();
    const QStringList words = m_filterBuilder->sendsWordsToSites() ? searchJobWidget->filterWords() : QStringList();
    runTab(searchJobWidget, pattern, words, selectedCategory(), selectedPlugins());
}

void SearchWidget::runTab(SearchJobWidget *tab, const QString &pattern, const QStringList &words, const QString &category, const QStringList &plugins) const
{
    NasLibrary::instance()->refreshIfStale();
    if (const MoreFrom more = tab->onlyFrom(); !more.isEmpty())
    {
        const MoreFrom::Plan plan = more.plan(plugins);
        tab->runSearches(pattern, plan.queries, category, plan.plugins, plan.sitesOf);
        return;
    }
    tab->runSearches(pattern, planQueries(pattern, words, tab->searchFiltersMatchAll()), category, plugins);
}

SearchJobWidget *SearchWidget::openMore(const MoreFrom &more)
{
    const QString tabID = generateTabID();
    auto *tab = new SearchJobWidget(tabID, app(), this);
    tab->setOnlyFrom(more);
    runTab(tab, more.pattern(), {}, u"all"_s, SearchPluginManager::instance()->enabledPlugins());
    const int index = addTab(tabID, tab);
    m_ui->tabWidget->setTabToolTip(index, tab->statusTip());
    m_ui->tabWidget->setTabIcon(index, UIThemeManager::instance()->getIcon(statusIconName(tab->status())));
    updateHistory(more.pattern());
    saveSession();
    return tab;
}

void SearchWidget::showMore(const MoreFrom &more)
{
    if (!Utils::ForeignApps::pythonInfo().isValid())
    {
        app()->desktopIntegration()->showNotification(tr("Search Engine"), tr("Please install Python to use the Search Engine."));
        return;
    }
    m_isNewSearch = false;
    m_ui->tabWidget->setCurrentWidget(openMore(more));
    selectActivePage();
    // to change it from here, when a name was read wrong
    m_ui->lineEditSearchPattern->setText(more.pattern());
    m_isNewQueryString = false;
    adjustSearchButton();
}

SearchJobWidget *SearchWidget::followedTab(const QString &id)
{
    if (SearchJobWidget *tab = m_tabWidgets.value(id))
        return tab;
    const auto *following = Following::instance();
    const Following::Page *page = following->page(id);
    if (!page)
        return nullptr;
    auto *tab = new SearchJobWidget(id, page->more().pattern(), {}, app(), this);
    tab->setOnlyFrom(page->more());
    tab->takeFollowed(following->results(id), page->fresh);
    addTab(id, tab);
    return tab;
}

void SearchWidget::showFollowed(const QString &id)
{
    SearchJobWidget *tab = followedTab(id);
    if (!tab)
        return;
    m_isNewSearch = false;
    m_ui->tabWidget->setCurrentWidget(tab);
    selectActivePage();
    m_ui->lineEditSearchPattern->setText(tab->searchPattern());
    m_isNewQueryString = false;
    adjustSearchButton();
    emit currentViewsChanged();
    emit tabsChanged();
    Following::instance()->lookIfOld(id);
}

// What was new there has been seen
void SearchWidget::leftTab()
{
    const QString tab = currentTab();
    if (m_lastTab == tab)
        return;
    if (Following::isOne(m_lastTab))
        Following::instance()->seen(m_lastTab);
    m_lastTab = tab;
}

void SearchWidget::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    if (!event->spontaneous() && Following::isOne(m_lastTab))
        Following::instance()->seen(m_lastTab);
}

SearchJobWidget *SearchWidget::openLook(const LookFor &look)
{
    const QString tabID = generateTabID();
    auto *tab = new SearchJobWidget(tabID, app(), this);
    tab->setSearchFilters(look.filterRows(), true);
    if (look.isPerson)
    {
        tab->setPerson(look.name);
        auto *storage = SettingsStorage::instance();
        QVariantMap people = storage->loadValue<QVariantMap>(TAB_PEOPLE_KEY);
        people.insert(tabID, look.name);
        storage->storeValue(TAB_PEOPLE_KEY, people);
    }
    runTab(tab, look.pattern, look.quality, u"all"_s, SearchPluginManager::instance()->enabledPlugins());
    const int index = addTab(tabID, tab);
    storeTabFilters(tab);
    m_ui->tabWidget->setTabToolTip(index, tab->statusTip());
    m_ui->tabWidget->setTabIcon(index, UIThemeManager::instance()->getIcon(statusIconName(tab->status())));
    updateHistory(look.pattern);
    saveSession();
    return tab;
}

void SearchWidget::lookFor(const LookFor &look)
{
    if (!Utils::ForeignApps::pythonInfo().isValid())
    {
        app()->desktopIntegration()->showNotification(tr("Search Engine"), tr("Please install Python to use the Search Engine."));
        return;
    }
    m_isNewSearch = false;
    m_ui->tabWidget->setCurrentWidget(openLook(look));
    selectActivePage();
    m_ui->lineEditSearchPattern->setText(look.pattern);
    m_isNewQueryString = false;
    adjustSearchButton();
}

void SearchWidget::storeTabFilters(const SearchJobWidget *tab)
{
    auto *storage = SettingsStorage::instance();
    QVariantMap all = storage->loadValue<QVariantMap>(TAB_FILTERS_KEY);
    const QStringList rows = tab->searchFilterRows();
    if (rows.isEmpty())
        all.remove(tab->id());
    else
        all.insert(tab->id(), QStringList {(tab->searchFiltersMatchAll() ? u"1"_s : u"0"_s)} + rows);
    storage->storeValue(TAB_FILTERS_KEY, all);
}

void SearchWidget::forgetTabFilters(const QString &tabID)
{
    auto *storage = SettingsStorage::instance();
    QVariantMap all = storage->loadValue<QVariantMap>(TAB_FILTERS_KEY);
    if (all.remove(tabID) > 0)
        storage->storeValue(TAB_FILTERS_KEY, all);
    if (QVariantMap people = storage->loadValue<QVariantMap>(TAB_PEOPLE_KEY); people.remove(tabID) > 0)
        storage->storeValue(TAB_PEOPLE_KEY, people);
}

QStringList SearchWidget::planQueries(const QString &pattern, const QStringList &words, const bool matchAll) const
{
    const QStringList baseTerms = SearchSynonyms::splitTerms(pattern);

    // "all rules": the words go together; "any rule": one search per word
    QList<QStringList> wordSets;
    if (!words.isEmpty())
    {
        if (matchAll || (words.size() == 1))
        {
            wordSets.append(words);
        }
        else
        {
            for (const QString &word : words)
                wordSets.append(QStringList {word});
        }
    }

    const auto hasTerm = [](const QStringList &terms, const QString &term)
    {
        const QString key = SearchSynonyms::normalize(term);
        for (const QString &t : terms)
        {
            if (SearchSynonyms::normalize(t) == key)
                return true;
        }
        return false;
    };

    QList<QStringList> specific;
    for (const QStringList &wordSet : asConst(wordSets))
    {
        QStringList terms = baseTerms;
        for (const QString &word : wordSet)
        {
            for (const QString &wordTerm : SearchSynonyms::splitTerms(word))
            {
                if (!hasTerm(terms, wordTerm))
                    terms.append(wordTerm);
            }
        }
        specific.append(terms);
    }

    const int maxSearches = SearchSynonyms::maxSearches();
    QStringList queries;
    QSet<QString> seen;
    const auto add = [&](const QStringList &terms)
    {
        if (queries.size() >= maxSearches)
            return;
        // word order doesn't matter to the sites, so "a b" and "b a" count once
        QStringList key;
        for (const QString &term : terms)
            key.append(SearchSynonyms::normalize(term));
        key.sort();
        const QString keyText = key.join(u' ');
        if (keyText.isEmpty() || seen.contains(keyText))
            return;
        seen.insert(keyText);
        queries.append(terms.join(u' '));
    };

    // 1. the search with the filter's words, 2. the typed search (catches sites that
    // match whole words only, so "blacked" misses "BlackedRaw"), 3. synonym variants
    for (const QStringList &terms : asConst(specific))
        add(terms);
    add(baseTerms);

    QList<QStringList> variantSources = specific;
    variantSources.append(baseTerms);
    const QList<SearchSynonyms::Group> &groups = SearchSynonyms::groups();
    for (const QStringList &terms : asConst(variantSources))
    {
        for (qsizetype i = 0; i < terms.size(); ++i)
        {
            const int group = SearchSynonyms::groupOf(terms[i]);
            if (group < 0)
                continue;
            for (const QString &variant : groups[group].variants)
            {
                if (SearchSynonyms::normalize(variant) == SearchSynonyms::normalize(terms[i]))
                    continue;
                QStringList changed = terms;
                changed[i] = variant;
                add(changed);
            }
        }
    }
    return queries;
}

void SearchWidget::applySearchOptionsToTabs()
{
    for (SearchJobWidget *tab : asConst(m_tabWidgets))
        tab->applySearchOptions();
}

void SearchWidget::DataStorage::loadSession(const bool withSearchResults)
{
    const Path sessionFilePath = makeDataFilePath(SESSION_FILE_NAME);
    const auto loadResult = ::loadSession(sessionFilePath);
    if (!loadResult)
    {
        LogMsg(tr("Failed to load Search UI saved state data. File: \"%1\". Error: \"%2\"")
                .arg(sessionFilePath.toString(), loadResult.error()), Log::WARNING);
        emit sessionLoaded({});
        return;
    }

    const SessionData &sessionData = loadResult.value();

    for (const auto &[tabID, searchPattern] : sessionData.tabs)
    {
        QList<SearchResult> searchResults;

        if (withSearchResults)
        {
            const Path tabStateFilePath = makeDataFilePath(tabID + u".json");
            if (const auto loadTabStateResult = loadSearchResults(tabStateFilePath))
            {
                searchResults = loadTabStateResult.value();
            }
            else
            {
                LogMsg(tr("Failed to load saved search results. Tab: \"%1\". File: \"%2\". Error: \"%3\"")
                        .arg(searchPattern, tabStateFilePath.toString(), loadTabStateResult.error()), Log::WARNING);
            }
        }

        emit tabLoaded(tabID, searchPattern, searchResults);
    }

    emit sessionLoaded(sessionData);
}

void SearchWidget::DataStorage::storeSession(const SessionData &sessionData)
{
    QJsonArray tabsList;
    for (const auto &[tabID, searchPattern] : sessionData.tabs)
    {
        const QJsonObject tabObj {
            {u"ID"_s, tabID},
            {u"SearchPattern"_s, searchPattern}
        };
        tabsList.append(tabObj);
    }

    const QJsonObject sessionObj {
        {u"Tabs"_s, tabsList},
        {u"CurrentTab"_s, sessionData.currentTabID}
    };

    const Path sessionFilePath = makeDataFilePath(SESSION_FILE_NAME);
    const auto saveResult = Utils::IO::saveToFile(sessionFilePath, QJsonDocument(sessionObj).toJson(QJsonDocument::Compact));
    if (!saveResult)
    {
        LogMsg(tr("Failed to save Search UI state. File: \"%1\". Error: \"%2\"")
                .arg(sessionFilePath.toString(), saveResult.error()), Log::WARNING);
    }
}

void SearchWidget::DataStorage::removeSession()
{
    std::ignore = Utils::Fs::removeFile(makeDataFilePath(SESSION_FILE_NAME));
}

void SearchWidget::DataStorage::storeTab(const QString &tabID, const QList<SearchResult> &searchResults)
{
    QJsonArray searchResultsArray;
    for (const SearchResult &searchResult : searchResults)
    {
        searchResultsArray.append(QJsonObject {
            {KEY_RESULT_FILENAME, searchResult.fileName},
            {KEY_RESULT_FILEURL, searchResult.fileUrl},
            {KEY_RESULT_FILESIZE, searchResult.fileSize},
            {KEY_RESULT_SEEDERSCOUNT, searchResult.nbSeeders},
            {KEY_RESULT_LEECHERSCOUNT, searchResult.nbLeechers},
            {KEY_RESULT_ENGINENAME, searchResult.engineName},
            {KEY_RESULT_SITEURL, searchResult.siteUrl},
            {KEY_RESULT_DESCRLINK, searchResult.descrLink},
            {KEY_RESULT_PUBDATE, Utils::DateTime::toSecsSinceEpoch(searchResult.pubDate)},
            {KEY_RESULT_UPLOADER, searchResult.uploader},
            {KEY_RESULT_UPLOADERURL, searchResult.uploaderUrl}
        });
    }

    const Path filePath = makeDataFilePath(tabID + u".json");
    const auto saveResult = Utils::IO::saveToFile(filePath, QJsonDocument(searchResultsArray).toJson(QJsonDocument::Compact));
    if (!saveResult)
    {
        LogMsg(tr("Failed to save search results. Tab: \"%1\". File: \"%2\". Error: \"%3\"")
                .arg(tabID, filePath.toString(), saveResult.error()), Log::WARNING);
    }
}

void SearchWidget::DataStorage::removeTab(const QString &tabID)
{
    std::ignore = Utils::Fs::removeFile(makeDataFilePath(tabID + u".json"));
}

void SearchWidget::DataStorage::loadHistory()
{
    const Path historyFilePath = makeDataFilePath(HISTORY_FILE_NAME);
    const auto loadResult = ::loadHistory(historyFilePath);
    if (!loadResult)
    {
        LogMsg(tr("Failed to load Search UI history. File: \"%1\". Error: \"%2\"")
                .arg(historyFilePath.toString(), loadResult.error()), Log::WARNING);
        return;
    }

    emit historyLoaded(loadResult.value());
}

void SearchWidget::DataStorage::storeHistory(const QStringList &history)
{
    const Path filePath = makeDataFilePath(HISTORY_FILE_NAME);
    const auto saveResult = Utils::IO::saveToFile(filePath, history.join(u'\n').toUtf8());
    if (!saveResult)
    {
        LogMsg(tr("Failed to save search history. File: \"%1\". Error: \"%2\"")
                .arg(filePath.toString(), saveResult.error()), Log::WARNING);
    }
}

void SearchWidget::DataStorage::removeHistory()
{
    std::ignore = Utils::Fs::removeFile(makeDataFilePath(HISTORY_FILE_NAME));
}

#include "searchwidget.moc"
