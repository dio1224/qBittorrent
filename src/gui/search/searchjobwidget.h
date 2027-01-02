/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2018-2025  Vladimir Golovnev <glassez@yandex.ru>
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

#include <QElapsedTimer>
#include <QHash>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QWidget>

#include "base/bittorrent/infohash.h"
#include "base/search/searchhandler.h"
#include "base/settingvalue.h"
#include "gui/guiaddtorrentmanager.h"
#include "gui/guiapplicationcomponent.h"
#include "gui/pictures/picturepane.h"
#include "gui/pictures/resultstills.h"
#include "gui/pictures/twinfinder.h"
#include "gui/properties/aboutpanel.h"
#include "morefrom.h"
#include "releaseinfo.h"
#include "searchsortmodel.h"

#define ENGINE_URL_COLUMN 4
#define URL_COLUMN 5

class QFrame;
class QHeaderView;
class QJsonObject;
class QLabel;
class QPushButton;
class QModelIndex;
class QSplitter;
class QStandardItemModel;
class QTimer;

class LineEdit;
class ListViews;
class PictureList;
class PictureWindow;
class ResultPanel;
class Sample;
class SearchHandler;
class SearchSortModel;
class EmptyState;
class FollowBar;
class Pill;
class Popover;
class Shelf;
struct LookFor;
struct Picture;
struct SearchResult;

template <typename T> class SettingValue;

namespace Ui
{
    class SearchJobWidget;
}

class SearchJobWidget final : public GUIApplicationComponent<QWidget>
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(SearchJobWidget)

public:
    enum class NameFilteringMode
    {
        Everywhere,
        OnlyNames
    };
    Q_ENUM(NameFilteringMode)

    enum class Status
    {
        Ready,
        Ongoing,
        Finished,
        Error,
        Aborted,
        NoResults
    };

    SearchJobWidget(const QString &id, const QString &searchPattern, const QList<SearchResult> &searchResults, IGUIApplication *app, QWidget *parent = nullptr);
    SearchJobWidget(const QString &id, IGUIApplication *app, QWidget *parent = nullptr);
    ~SearchJobWidget() override;

    QString id() const;
    QString searchPattern() const;
    QList<SearchResult> searchResults() const;
    Status status() const;
    int visibleResultsCount() const;
    int totalResultsCount() const;
    bool hasSelection() const;
    void downloadSelected();
    QString searchTip() const;          // which searches were made, what couldn't be read
    LineEdit *lineEditSearchResultsFilter() const;

    // Runs several site searches into this tab: the typed search, the search with
    // the filter's words, and synonym variants. A few run at a time.
    // sitesOf: the ones that aren't for every site
    void runSearches(const QString &pattern, const QStringList &queries, const QString &category, const QStringList &plugins
            , const QHash<QString, QStringList> &sitesOf = {});
    // Only what's from this group or person, about this. Before runSearches()
    void setOnlyFrom(const MoreFrom &more);
    MoreFrom onlyFrom() const;
    // The list of somebody who's followed, see following.h. The names are of what's new
    void takeFollowed(const QList<SearchResult> &results, const QStringList &fresh);
    bool isFollowed() const;
    // The search is for somebody: their films and shows stand above the results
    void setPerson(const QString &name);
    QString person() const;
    // What else there is from the ones who made a result, by its row in the list as it came
    QList<std::pair<QString, MoreFrom>> moreOf(int row) const;
    QList<MoreFrom::Who> peopleOf(int row) const;       // and who of them can be followed
    // The synonym list or duplicate merging changed
    void applySearchOptions();

    // This tab's own filters (copied from the filter bar when the search started)
    void setSearchFilters(const QStringList &rows, bool matchAll);
    QStringList searchFilterRows() const;
    bool searchFiltersMatchAll() const;
    QStringList filterWords() const;
    void setFilterRules(const QList<SearchSortModel::FilterRule> &rules, bool matchAll);
    void cancelSearch();

    // The phone page: this tab as it's shown there, and what is changed or picked there
    QJsonObject phoneFiles(int row);
    QJsonObject phoneAbout(int row, const QString &name);
    QJsonObject phoneState(int limit);
    QJsonObject phoneAct(const QString &what, const QJsonObject &request);
    QString category() const;
    QStringList plugins() const;

    // A list of torrents in the browser, taken over into this tab: the panel beside it shows them the way a search is shown.
    // The browser reads the results' own pages, too: phoneState() says which, and gets them with takePage()
    void takeList(const QString &address, const QString &pattern, const QList<SearchResult> &results);
    void takePage(const QString &page, const QString &link, const QString &html, const QJsonObject &pictures = {});
    QString listAddress() const;
    qint64 sinceAsked() const;          // milliseconds since the panel last looked at it
    void becomeSearch();                // from now on it's one like the others

    // As icons, as a list, or as a gallery
    ListViews *views() const;
    ResultPanel *panel() const;         // under the list

signals:
    void resultsCountUpdated();
    void statusChanged();
    void refreshRequested();
    void filtersChanged();
    void moreRequested(const MoreFrom &more);
    void followRequested(const MoreFrom &more);
    void lookRequested(const LookFor &look);
    void selectionChanged();
    void panelShown(bool isShown);

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void displayColumnHeaderMenu(const QPoint &pos);
    void showSortDialog();
    void onSortIndicatorChanged(int column, Qt::SortOrder order);
    void applySortKeys(const QList<SearchSortModel::SortKey> &keys);

private:
    struct RowInfo
    {
        QString normName;           // lowercase, punctuation folded to spaces
        QString infoHash;
        qlonglong size = 0;
        qlonglong seeds = -1;       // of the listing used for downloading
        QString engine;             // the listing used for downloading
        QStringList sources;        // site of every distinct listing
        QList<qlonglong> sourceSeeds;
        QSet<QString> listings;     // site + download link, to spot the same listing found by several searches
        ReleaseInfo release;
        QStringList extraWarnings;
        QSet<int> fromPage;         // columns filled in from the torrent's page
        QStringList pages;          // of every listing, the one used for downloading first; "link:..." when a site has none
        QHash<QString, QString> siteOfPage;
        QList<MoreFrom::Uploader> uploaders;
        bool isLinkMissing = false; // only its page has it, and that wasn't read yet
        BitTorrent::TorrentID art;  // whose artwork it shows, see Titles::idOf()
    };

    void loadSettings();
    void saveSettings() const;
    void updateNameFilter();
    void updateSeedsFilter();
    void updateSizeFilter();
    void filterSearchResults(const QString &name);
    void showFilterContextMenu();
    void contextMenuEvent(QContextMenuEvent *event) override;
    void onItemDoubleClicked(const QModelIndex &index);
    void startPendingSearches();
    void onSearchDone(SearchHandler *handler, bool failed);
    void appendSearchResults(const QList<SearchResult> &results);
    void addResultsToModel(const QList<SearchResult> &results);
    void addResultRow(const SearchResult &result, const QString &normName, const QString &infoHash);
    int findDuplicateRow(const QString &normName, const QString &infoHash, qlonglong size) const;
    void mergeIntoRow(int row, const SearchResult &result, const QString &normName, const QString &infoHash);
    void updateSourcesDisplay(int row);
    void clearResults();
    void setCell(int row, int column, const QString &display, const QVariant &underlying, const QString &tooltip = {});
    void updateQualityColumns(int row);
    void updateNameColumns(int row);
    void updateUserColumn(int row);
    bool addUploader(int row, const MoreFrom::Uploader &uploader);
    void findUploader(int row);
    void uploaderFound(const QString &page);
    QJsonObject comesWith(int row) const;       // what a download of it should remember
    void updateWarningColumn(int row);
    void updatePlexColumn(int row);
    void updateAllPlexColumns();
    void checkSameNameSizes(int row);
    void placeQualityColumns();
    void placeNameColumns();
    void onEngineStatuses(const QList<SearchEngineStatus> &statuses);
    void updateSiteStatus(bool searchFinished);
    void retryFailedSites();
    void updateColumnFilterTitles();
    QList<std::pair<QString, int>> valuesOf(int column) const;     // and how many rows have each
    void lookUpDetails();
    void lookUpRows(const QList<int> &rows);
    void sayDetails(const QString &text, bool isOver);
    void sayProgress();
    void readDetailsOutput();
    void applyDetails(const class QJsonObject &details);
    void stopDetailsLookup();
    bool addDetails(int row, const QJsonObject &details, const QString &page);
    void updateResultsCount();
    void createLimits();
    void updateLimits();
    void updateEmptyState();
    void placeEmptyState();

    // Pictures and samples. A row is one of the source model here
    void createPictures();
    void createViews();
    void rememberPage(int row, const QString &page, bool isMain);
    QString bestPage(int row) const;
    QList<Picture> picturesOf(int row) const;
    QList<Picture> picturesOrArt(int row) const;    // the film's artwork until there's something from the torrent
    int rowThatKnows(int row) const;    // which of them says what film this one is: itself, or another with the same title
    void wantArt(int row);
    // The same torrent on other sites
    TwinFinder::Wish twinWish(int row) const;
    void getElsewhere(const TwinFinder::Wish &wish, const std::function<void (const TwinFinder::Twin &twin)> &then);
    void takeTwin(const QString &page, bool isOver);
    QString pageToRead(int row) const;
    void setLink(int row, const QString &link);
    bool hasStills(int row) const;                  // it's a video, so they can come from the file
    ResultStills::Wish filesOf(int row) const;
    void findFiles(int row);
    ResultStills::Wish stillsOf(int row) const;     // without a link and a hash there's no way to them yet
    void forgetPictures();
    QString pictureHint(int row) const;
    void readPagesSoon();
    void readPages();
    QModelIndex shownIndex() const;
    int currentRow() const;
    PicturePane::Subject subjectOf(int row) const;
    void updatePanel();                             // what's under the list, and the large pictures
    void fillAbout(int row);
    AboutPanel::Result aboutOf(int row);
    void openPageOfCurrent();
    void connectPane(const PicturePane *pane);
    PictureWindow *pictureWindow();
    void showLarge(int picture);
    void showFiles();
    void playSample(int file = -1);
    void makeStills(int row);
    bool canSample(int row) const;
    Sample *openSample(int row);
    void setStatus(Status value);
    void downloadTorrent(const QModelIndex &rowIndex, AddTorrentOption option = AddTorrentOption::Default);
    void addTorrentToSession(const QString &source, AddTorrentOption option = AddTorrentOption::Default);
    void fillFilterComboBoxes();
    QHeaderView *header() const;
    int visibleColumnsCount() const;
    void setRowColor(int row, const QColor &color);
    void setRowVisited(int row);
    void onUIThemeChanged();

    void downloadTorrents(AddTorrentOption option = AddTorrentOption::Default);
    void openTorrentPages();
    void copyTorrentURLs() const;
    void copyTorrentDownloadLinks() const;
    void copyTorrentNames() const;
    void copyField(int column) const;

    SettingValue<NameFilteringMode> m_nameFilteringMode;

    QString m_id;
    QHash<QString, QString> m_phoneAdded;       // download link -> how adding it from the phone went
    QStringList m_askedPlugins;                 // the sites the search was for (a retry only asks some of them)
    QString m_searchPattern;
    QString m_listAddress;                      // of the page in the browser it was taken from
    QHash<QString, QList<std::function<void (const TwinFinder::Twin &twin)>>> m_elsewhere;     // page -> who waits for it
    QSet<BitTorrent::TorrentID> m_artAsked;     // see Titles::idOf()
    QStringList m_wantedPages;                  // for the browser to read, the most important first
    QSet<QString> m_takenPages;                 // the ones it has read
    QList<SearchResult> m_searchResults;
    Ui::SearchJobWidget *m_ui = nullptr;
    QList<SearchHandler *> m_searchHandlers;    // running
    QStringList m_pendingQueries;
    QStringList m_queries;
    QString m_category;
    QStringList m_plugins;
    int m_failedSearches = 0;
    bool m_searchCancelled = false;
    QList<RowInfo> m_rowInfo;                   // one per source-model row
    QHash<QString, int> m_rowByHash;
    QHash<QString, QList<int>> m_rowsByNameKey;  // first 20 chars of the normalized name
    QHash<QString, int> m_filmRows;     // by title, one that says from which year it is. -1: there are films from several years
    QHash<QString, QString> m_titles;           // normalized -> as it's written in this tab
    MoreFrom m_onlyFrom;
    FollowBar *m_followBar = nullptr;
    bool m_isFollowed = false;
    QSet<QString> m_fresh;                      // by RowInfo::normName
    Shelf *m_shelf = nullptr;
    QHash<QString, QStringList> m_sitesOf;      // query -> plugins
    QString m_uploaderWanted;                   // the page that is read to find out who it is
    QObject m_uploaderAsk;                      // wants that page
    int m_mergedCount = 0;

    QHash<QString, SearchEngineStatus> m_siteStatus;   // plugin -> best status across this tab's searches
    bool m_retrying = false;
    bool m_applyingSort = false;
    bool m_siteStatusCounted = false;
    Popover *m_limits = nullptr;
    Pill *m_limitsPill = nullptr;
    EmptyState *m_empty = nullptr;
    Pill *m_clearButton = nullptr;
    QFrame *m_siteStatusBar = nullptr;
    QLabel *m_siteStatusLabel = nullptr;
    Pill *m_retrySitesButton = nullptr;
    Pill *m_cloudflareButton = nullptr;
    Pill *m_askButton = nullptr;
    Pill *m_turnOffButton = nullptr;
    QStringList m_turnOffCandidates;
    QHash<int, QString> m_columnTitles;

    // "Look up details": reads the selected results' own pages
    class QProcess *m_detailsProcess = nullptr;
    QHash<QString, QList<int>> m_detailsRows;   // page address -> source rows
    QByteArray m_detailsBuffer;
    int m_detailsTotal = 0;
    int m_detailsDone = 0;
    int m_detailsImproved = 0;
    QStringList m_detailsFailures;
    QString m_detailsStatus;                    // shown on the results line

    PictureList *m_pictureList = nullptr;
    PicturePane *m_viewer = nullptr;            // over the gallery
    QPointer<PictureWindow> m_window;           // for one picture, or a sample
    ResultPanel *m_panel = nullptr;
    QTimer *m_panelTimer = nullptr;
    QTimer *m_filesTimer = nullptr;
    QTimer *m_titleTimer = nullptr;
    ListViews *m_views = nullptr;
    QSplitter *m_splitter = nullptr;
    QTimer *m_pagesTimer = nullptr;
    bool m_isFresh = false;                 // searched for just now, not left from the last time
    QHash<QString, QList<int>> m_rowsByPage;
    QElapsedTimer m_phoneAsked;             // for this tab, and how much of it
    int m_phoneRows = 0;

    QStandardItemModel *m_searchListModel = nullptr;
    SearchSortModel *m_proxyModel = nullptr;
    LineEdit *m_lineEditSearchResultsFilter = nullptr;
    class SearchFilterBuilder *m_resultsFilterBuilder = nullptr;
    Status m_status = Status::Ready;
    bool m_noSearchResults = true;
};

Q_DECLARE_METATYPE(SearchJobWidget::NameFilteringMode)
