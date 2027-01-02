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

#include "searchjobwidget.h"

#include <algorithm>
#include <cstdlib>

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QSpinBox>
#include <QDesktopServices>
#include <QFile>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QKeyEvent>
#include <QMenu>
#include <QPushButton>
#include <QRegularExpression>
#include <QMessageBox>
#include <QPainter>
#include <QPalette>
#include <QScrollBar>
#include <QSpacerItem>
#include <QSplitter>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QTemporaryFile>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QProcess>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QUrl>

#include "base/bittorrent/infohash.h"
#include "base/bittorrent/session.h"
#include "base/bittorrent/torrentdescriptor.h"
#include "base/logger.h"
#include "base/path.h"
#include "base/search/dioextras.h"
#include "base/phonecontrol.h"
#include "base/preferences.h"
#include "base/search/searchdownloadhandler.h"
#include "base/search/searchhandler.h"
#include "base/search/searchpluginmanager.h"
#include "base/settingsstorage.h"
#include "base/utils/compare.h"
#include "base/utils/foreignapps.h"
#include "base/utils/fs.h"
#include "base/utils/misc.h"
#include "gui/desktopintegration.h"
#include "gui/interfaces/iguiapplication.h"
#include "gui/lineedit.h"
#include "gui/pictures/chromereader.h"
#include "gui/pictures/phonepictures.h"
#include "gui/pictures/listviews.h"
#include "gui/pictures/picturelist.h"
#include "gui/pictures/picturepane.h"
#include "gui/pictures/picturerow.h"
#include "gui/pictures/pictures.h"
#include "gui/pictures/contents.h"
#include "gui/pictures/filetree.h"
#include "gui/pictures/picturewindow.h"
#include "gui/pictures/sample.h"
#include "gui/pictures/titles.h"
#include "gui/properties/aboutpanel.h"
#include "gui/properties/phoneabout.h"
#include "gui/shell/controls.h"
#include "gui/shell/symbols.h"
#include "gui/uithememanager.h"
#include "dioextrasmenu.h"
#include "followbar.h"
#include "following.h"
#include "listing.h"
#include "lookfor.h"
#include "resultpanel.h"
#include "plexlibrary.h"
#include "searchfilterbuilder.h"
#include "searchsynonyms.h"
#include "searchsortmodel.h"
#include "shelf.h"
#include "ui_searchjobwidget.h"

namespace
{
    // Sites that don't say are left open
    QString peers(const int count)
    {
        return (count < 0) ? u"\u2013"_s : QString::number(count);
    }


    // The last multi-column sort used, so new tabs open sorted the same way
    const QString SORT_KEYS_KEY = u"Search/Dio/SortKeys"_s;

    // The columns that can be limited to some of their values, like in a spreadsheet
    const QList<int> VALUE_COLUMNS
    {
        SearchSortModel::RESOLUTION, SearchSortModel::HDR_FORMAT, SearchSortModel::SOURCE, SearchSortModel::AUDIO,
        SearchSortModel::CODEC, SearchSortModel::IN_PLEX, SearchSortModel::WARNING, SearchSortModel::ENGINE_NAME,
        SearchSortModel::USER, SearchSortModel::TITLE, SearchSortModel::SEASON, SearchSortModel::EPISODE,
        SearchSortModel::YEAR, SearchSortModel::ARTIST
    };
    const qsizetype MOST_VALUES = 60;

    // "internetarchive" is the name of its file
    QString siteName(const QString &engine)
    {
        const QString name = SearchPluginManager::instance()->pluginFullName(engine);
        return name.isEmpty() ? engine : name;
    }

    bool isTextColumn(const int column)
    {
        return (column == SearchSortModel::NAME) || (column == SearchSortModel::ENGINE_NAME)
            || (column == SearchSortModel::ENGINE_URL) || (column == SearchSortModel::CODEC)
            || (column == SearchSortModel::USER) || (column == SearchSortModel::TITLE) || (column == SearchSortModel::ARTIST);
    }

    // What the two directions mean for a column, in words
    QString orderLabel(const int column, const Qt::SortOrder order)
    {
        const bool asc = (order == Qt::AscendingOrder);
        if (isTextColumn(column))
            return asc ? SearchJobWidget::tr("A to Z") : SearchJobWidget::tr("Z to A");
        if ((column == SearchSortModel::PUB_DATE) || (column == SearchSortModel::YEAR))
            return asc ? SearchJobWidget::tr("Oldest first") : SearchJobWidget::tr("Newest first");
        if ((column == SearchSortModel::SIZE) || (column == SearchSortModel::SEEDS) || (column == SearchSortModel::LEECHES))
            return asc ? SearchJobWidget::tr("Smallest to largest") : SearchJobWidget::tr("Largest to smallest");
        return asc ? SearchJobWidget::tr("Lowest first") : SearchJobWidget::tr("Highest first");
    }

    // Excel-style "Sort" dialog: Sort by, Then by, Then by...
    QList<SearchJobWidget *> &openTabs()
    {
        static QList<SearchJobWidget *> tabs;
        return tabs;
    }

    class SortDialog final : public QDialog
    {
    public:
        SortDialog(const QList<SearchSortModel::SortKey> &keys, const QList<std::pair<int, QString>> &columns, QWidget *parent)
            : QDialog(parent)
            , m_columns {columns}
        {
            setWindowTitle(SearchJobWidget::tr("Sort results"));
            auto *layout = new QVBoxLayout(this);
            auto *hint = new QLabel(SearchJobWidget::tr("Rows are sorted by the first column; the next ones only decide the order of rows that tie."), this);
            hint->setWordWrap(true);
            layout->addWidget(hint);
            m_rowsLayout = new QVBoxLayout;
            layout->addLayout(m_rowsLayout);

            auto *addButton = new QPushButton(SearchJobWidget::tr("Add level"), this);
            connect(addButton, &QPushButton::clicked, this, [this]()
            {
                // the first column not used yet
                for (const auto &[column, title] : m_columns)
                {
                    if (!usedColumns().contains(column))
                    {
                        addRow({column, isTextColumn(column) ? Qt::AscendingOrder : Qt::DescendingOrder,
                            SearchSortModel::supportsTolerance(column) ? SearchSortModel::DEFAULT_TOLERANCE : 0});
                        return;
                    }
                }
            });
            auto *addRowLayout = new QHBoxLayout;
            addRowLayout->addWidget(addButton);
            addRowLayout->addStretch();
            layout->addLayout(addRowLayout);

            auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
            connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
            connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
            layout->addWidget(buttons);

            for (const SearchSortModel::SortKey &key : keys)
                addRow(key);
            if (m_rows.isEmpty())
                addRow({SearchSortModel::SEEDS, Qt::DescendingOrder, SearchSortModel::DEFAULT_TOLERANCE});
            setMinimumWidth(520);
        }

        QList<SearchSortModel::SortKey> keys() const
        {
            QList<SearchSortModel::SortKey> result;
            QSet<int> seen;
            for (const Row &row : m_rows)
            {
                const int column = row.column->currentData().toInt();
                if (seen.contains(column))
                    continue;  // a column used twice only counts the first time
                seen.insert(column);
                const double tolerance = SearchSortModel::supportsTolerance(column) ? (row.close->value() / 100.0) : 0;
                result.append({column, static_cast<Qt::SortOrder>(row.order->currentData().toInt()), tolerance});
            }
            return result;
        }

    private:
        struct Row
        {
            QWidget *widget = nullptr;
            QLabel *label = nullptr;
            QComboBox *column = nullptr;
            QComboBox *order = nullptr;
            QWidget *closeBox = nullptr;
            QSpinBox *close = nullptr;
        };

        QSet<int> usedColumns() const
        {
            QSet<int> used;
            for (const Row &row : m_rows)
                used.insert(row.column->currentData().toInt());
            return used;
        }

        void fillOrders(const Row &row, const Qt::SortOrder order)
        {
            const int column = row.column->currentData().toInt();
            row.order->clear();
            row.order->addItem(orderLabel(column, Qt::AscendingOrder), static_cast<int>(Qt::AscendingOrder));
            row.order->addItem(orderLabel(column, Qt::DescendingOrder), static_cast<int>(Qt::DescendingOrder));
            row.order->setCurrentIndex((order == Qt::AscendingOrder) ? 0 : 1);
        }

        void addRow(const SearchSortModel::SortKey &key)
        {
            Row row;
            row.widget = new QWidget(this);
            auto *rowLayout = new QHBoxLayout(row.widget);
            rowLayout->setContentsMargins(0, 0, 0, 0);
            row.label = new QLabel(row.widget);
            row.label->setMinimumWidth(60);
            row.column = new QComboBox(row.widget);
            for (const auto &[column, title] : m_columns)
                row.column->addItem(title, column);
            row.column->setCurrentIndex(std::max(0, row.column->findData(key.column)));
            row.order = new QComboBox(row.widget);
            fillOrders(row, key.order);
            row.closeBox = new QWidget(row.widget);
            auto *closeLayout = new QHBoxLayout(row.closeBox);
            closeLayout->setContentsMargins(0, 0, 0, 0);
            closeLayout->addWidget(new QLabel(SearchJobWidget::tr("same if within"), row.closeBox));
            row.close = new QSpinBox(row.closeBox);
            row.close->setRange(0, 50);
            row.close->setSuffix(u"%"_s);
            row.close->setValue(qRound(key.tolerance * 100));
            row.close->setToolTip(SearchJobWidget::tr("Values this close to each other count as equal here, so the next level decides their order.\n0% means only exact ties."));
            closeLayout->addWidget(row.close);
            auto *up = new QToolButton(row.widget);
            up->setText(u"\u25B2"_s);
            up->setToolTip(SearchJobWidget::tr("Move up"));
            auto *down = new QToolButton(row.widget);
            down->setText(u"\u25BC"_s);
            down->setToolTip(SearchJobWidget::tr("Move down"));
            auto *remove = new QToolButton(row.widget);
            remove->setText(u"\u2715"_s);
            remove->setToolTip(SearchJobWidget::tr("Delete level"));
            rowLayout->addWidget(row.label);
            rowLayout->addWidget(row.column, 2);
            rowLayout->addWidget(row.order, 2);
            rowLayout->addWidget(row.closeBox);
            rowLayout->addWidget(up);
            rowLayout->addWidget(down);
            rowLayout->addWidget(remove);
            m_rowsLayout->addWidget(row.widget);
            m_rows.append(row);

            QWidget *widget = row.widget;
            connect(row.column, &QComboBox::currentIndexChanged, this, [this, widget]()
            {
                const Row &r = m_rows[indexOf(widget)];
                // keep the direction, relabelled for the new column
                fillOrders(r, static_cast<Qt::SortOrder>(r.order->currentData().toInt()));
                if (r.close->value() == 0)
                    r.close->setValue(qRound(SearchSortModel::DEFAULT_TOLERANCE * 100));
                refreshLabels();
            });
            connect(up, &QToolButton::clicked, this, [this, widget]() { swapRows(indexOf(widget), indexOf(widget) - 1); });
            connect(down, &QToolButton::clicked, this, [this, widget]() { swapRows(indexOf(widget), indexOf(widget) + 1); });
            connect(remove, &QToolButton::clicked, this, [this, widget]()
            {
                if (m_rows.size() <= 1)
                    return;
                const int i = indexOf(widget);
                m_rows.takeAt(i).widget->deleteLater();
                refreshLabels();
            });
            refreshLabels();
        }

        int indexOf(const QWidget *widget) const
        {
            for (int i = 0; i < m_rows.size(); ++i)
            {
                if (m_rows[i].widget == widget)
                    return i;
            }
            return -1;
        }

        void swapRows(const int a, const int b)
        {
            if ((a < 0) || (b < 0) || (a >= m_rows.size()) || (b >= m_rows.size()))
                return;
            const int columnA = m_rows[a].column->currentData().toInt();
            const auto orderA = static_cast<Qt::SortOrder>(m_rows[a].order->currentData().toInt());
            const int columnB = m_rows[b].column->currentData().toInt();
            const auto orderB = static_cast<Qt::SortOrder>(m_rows[b].order->currentData().toInt());
            const int closeA = m_rows[a].close->value();
            m_rows[a].close->setValue(m_rows[b].close->value());
            m_rows[b].close->setValue(closeA);
            m_rows[a].column->setCurrentIndex(m_rows[a].column->findData(columnB));
            fillOrders(m_rows[a], orderB);
            m_rows[b].column->setCurrentIndex(m_rows[b].column->findData(columnA));
            fillOrders(m_rows[b], orderA);
        }

        void refreshLabels()
        {
            for (int i = 0; i < m_rows.size(); ++i)
            {
                m_rows[i].label->setText((i == 0) ? SearchJobWidget::tr("Sort by") : SearchJobWidget::tr("Then by"));
                // "close enough" only matters when a later level breaks the ties
                const bool numeric = SearchSortModel::supportsTolerance(m_rows[i].column->currentData().toInt());
                m_rows[i].closeBox->setVisible(numeric);
                m_rows[i].closeBox->setEnabled(i < (m_rows.size() - 1));
            }
        }

        QList<std::pair<int, QString>> m_columns;
        QVBoxLayout *m_rowsLayout = nullptr;
        QList<Row> m_rows;
    };

    // Results with a shorter (normalized) name than this are never merged by name
    const int MIN_MERGE_NAME_LENGTH = 8;
    const int NAME_KEY_LENGTH = 20;

    // The Jackett plugin reports a missing API key or unreachable server as a fake result row
    bool isPluginErrorRow(const SearchResult &result)
    {
        return result.fileName.startsWith(u"Jackett: ") && (result.nbSeeders < 0)
            && result.descrLink.contains(u"Jackett", Qt::CaseInsensitive);
    }

    enum DataRole
    {
        LinkVisitedRole = Qt::UserRole + 100,
        PhraseRole,
        FreshRole
    };

    QColor visitedRowColor()
    {
        return QApplication::palette().color(QPalette::Disabled, QPalette::WindowText);
    }

    QString statusText(const SearchJobWidget::Status st)
    {
        switch (st)
        {
        case SearchJobWidget::Status::Ready:
            break;
        case SearchJobWidget::Status::Ongoing:
            return SearchJobWidget::tr("Searching...");
        case SearchJobWidget::Status::Finished:
            return SearchJobWidget::tr("Search has finished");
        case SearchJobWidget::Status::Aborted:
            return SearchJobWidget::tr("Search aborted");
        case SearchJobWidget::Status::Error:
            return SearchJobWidget::tr("An error occurred during search...");
        case SearchJobWidget::Status::NoResults:
            return SearchJobWidget::tr("Search returned no results");
        }
        return {};
    }

    bool isWebPage(const QString &page)
    {
        return page.startsWith(u"http", Qt::CaseInsensitive);
    }

    // Is it among the torrents already?
    bool inSession(const QString &infoHash)
    {
        const auto *session = BitTorrent::Session::instance();
        if (!session || (infoHash.size() != 40))
            return false;
        return session->findTorrent(BitTorrent::InfoHash(SHA1Hash::fromString(infoHash), SHA256Hash())) != nullptr;
    }

    // A result: its picture, and its whole name on two lines
    class ResultDelegate final : public QStyledItemDelegate
    {
    public:
        ResultDelegate(const PictureList *pictures, QObject *parent)
            : QStyledItemDelegate(parent)
            , m_pictures {pictures}
        {
        }

        void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
        {
            if ((index.column() != SearchSortModel::NAME) || !Pictures::instance()->isEnabled())
                return QStyledItemDelegate::paint(painter, option, index);

            QStyleOptionViewItem own {option};
            initStyleOption(&own, index);
            PictureRow::Content content;
            content.title = index.data().toString();
            content.kind = PictureRow::kindOf(content.title);
            content.mark = own.icon;
            if (index.data(FreshRole).toBool())
                content.flag = SearchJobWidget::tr("New");
            m_pictures->fill(content, index, painter->device()->devicePixelRatioF());
            PictureRow::paint(painter, own, content);
        }

        QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
        {
            QSize size = QStyledItemDelegate::sizeHint(option, index);
            if ((index.column() == SearchSortModel::NAME) && Pictures::instance()->isEnabled())
                size = {(size.width() + m_pictures->box().width() + 24), PictureRow::height(m_pictures->box())};
            return size;
        }

    protected:
        void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override
        {
            QStyledItemDelegate::initStyleOption(option, index);
            // rows are tall now
            if (!(option->displayAlignment & Qt::AlignVertical_Mask))
                option->displayAlignment |= Qt::AlignVCenter;
        }

    private:
        const PictureList *m_pictures = nullptr;
    };

    // What these have is nobody else's business: no other site and no service is asked about it
    bool isPrivateSite(const QString &site)
    {
        static const QRegularExpression names {u"xxx|porn|adult|hentai|sukebei"_s, QRegularExpression::CaseInsensitiveOption};
        return names.match(site).hasMatch();
    }
}

using Listing::infoHashOf;
using Listing::normalizedName;
using Listing::sizesClose;
using Utils::Misc::SizeUnit;
using namespace std::chrono_literals;

SearchJobWidget::SearchJobWidget(const QString &id, IGUIApplication *app, QWidget *parent)
    : GUIApplicationComponent(app, parent)
    , m_nameFilteringMode {u"Search/FilteringMode"_s}
    , m_id {id}
    , m_ui {new Ui::SearchJobWidget}
{
    m_ui->setupUi(this);
    openTabs().append(this);

    loadSettings();

    header()->setFirstSectionMovable(true);
    header()->setStretchLastSection(false);
    header()->setTextElideMode(Qt::ElideRight);

    fillFilterComboBoxes();

    // Set Search results list model
    m_searchListModel = new QStandardItemModel(0, SearchSortModel::NB_SEARCH_COLUMNS, this);
    m_searchListModel->setHeaderData(SearchSortModel::NAME, Qt::Horizontal, tr("Name", "i.e: file name"));
    m_searchListModel->setHeaderData(SearchSortModel::SIZE, Qt::Horizontal, tr("Size", "i.e: file size"));
    m_searchListModel->setHeaderData(SearchSortModel::SEEDS, Qt::Horizontal, tr("Seeders", "i.e: Number of full sources"));
    m_searchListModel->setHeaderData(SearchSortModel::LEECHES, Qt::Horizontal, tr("Leechers", "i.e: Number of partial sources"));
    m_searchListModel->setHeaderData(SearchSortModel::ENGINE_NAME, Qt::Horizontal, tr("Engine"));
    m_searchListModel->setHeaderData(SearchSortModel::ENGINE_URL, Qt::Horizontal, tr("Engine URL"));
    m_searchListModel->setHeaderData(SearchSortModel::PUB_DATE, Qt::Horizontal, tr("Published On"));
    m_searchListModel->setHeaderData(SearchSortModel::RESOLUTION, Qt::Horizontal, tr("Resolution"));
    m_searchListModel->setHeaderData(SearchSortModel::HDR_FORMAT, Qt::Horizontal, tr("HDR"));
    m_searchListModel->setHeaderData(SearchSortModel::SOURCE, Qt::Horizontal, tr("Source"));
    m_searchListModel->setHeaderData(SearchSortModel::AUDIO, Qt::Horizontal, tr("Audio"));
    m_searchListModel->setHeaderData(SearchSortModel::CODEC, Qt::Horizontal, tr("Codec"));
    m_searchListModel->setHeaderData(SearchSortModel::IN_PLEX, Qt::Horizontal, tr("Ownership"));
    m_searchListModel->setHeaderData(SearchSortModel::WARNING, Qt::Horizontal, tr("Warning"));
    m_searchListModel->setHeaderData(SearchSortModel::USER, Qt::Horizontal, tr("User"));
    m_searchListModel->setHeaderData(SearchSortModel::TITLE, Qt::Horizontal, tr("Title"));
    m_searchListModel->setHeaderData(SearchSortModel::SEASON, Qt::Horizontal, tr("Season"));
    m_searchListModel->setHeaderData(SearchSortModel::EPISODE, Qt::Horizontal, tr("Episode"));
    m_searchListModel->setHeaderData(SearchSortModel::YEAR, Qt::Horizontal, tr("Year"));
    m_searchListModel->setHeaderData(SearchSortModel::ARTIST, Qt::Horizontal, tr("Artist or Author"));
    // the first click on one of these brings the most, the newest or the best to the top
    for (int column = 0; column < SearchSortModel::NB_SEARCH_COLUMNS; ++column)
    {
        if (!isTextColumn(column) && (column != SearchSortModel::SEASON) && (column != SearchSortModel::EPISODE))
            m_searchListModel->setHeaderData(column, Qt::Horizontal, static_cast<int>(Qt::DescendingOrder), Qt::InitialSortOrderRole);
    }
    m_searchListModel->setHeaderData(SearchSortModel::USER, Qt::Horizontal, tr("The group that released it, and who uploaded it to the site"), Qt::ToolTipRole);
    for (int column = 0; column < SearchSortModel::NB_SEARCH_COLUMNS; ++column)
        m_columnTitles.insert(column, m_searchListModel->headerData(column, Qt::Horizontal, Qt::DisplayRole).toString());
    // Set columns text alignment
    m_searchListModel->setHeaderData(SearchSortModel::SIZE, Qt::Horizontal, QVariant(Qt::AlignRight | Qt::AlignVCenter), Qt::TextAlignmentRole);
    m_searchListModel->setHeaderData(SearchSortModel::SEEDS, Qt::Horizontal, QVariant(Qt::AlignRight | Qt::AlignVCenter), Qt::TextAlignmentRole);
    m_searchListModel->setHeaderData(SearchSortModel::LEECHES, Qt::Horizontal, QVariant(Qt::AlignRight | Qt::AlignVCenter), Qt::TextAlignmentRole);

    m_proxyModel = new SearchSortModel(this);
    m_proxyModel->setDynamicSortFilter(true);
    m_proxyModel->setSourceModel(m_searchListModel);
    m_proxyModel->enableNameFilter(m_nameFilteringMode.get(NameFilteringMode::OnlyNames) == NameFilteringMode::OnlyNames);
    m_proxyModel->setSeedsFilter(m_ui->minSeeds->value(), m_ui->maxSeeds->value());
    m_proxyModel->setSizeFilter(sizeInBytes(m_ui->minSize->value(), static_cast<SizeUnit>(m_ui->minSizeUnit->currentIndex()))
        , sizeInBytes(m_ui->maxSize->value(), static_cast<SizeUnit>(m_ui->maxSizeUnit->currentIndex())));

    updateResultsCount();

    m_ui->resultsBrowser->setModel(m_proxyModel);

    m_ui->resultsBrowser->hideColumn(SearchSortModel::DL_LINK); // Hide url column
    m_ui->resultsBrowser->hideColumn(SearchSortModel::DESC_LINK);
    placeQualityColumns();
    placeNameColumns();

    m_ui->resultsBrowser->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_ui->resultsBrowser->setRootIsDecorated(false);
    m_ui->resultsBrowser->setAllColumnsShowFocus(true);
    m_ui->resultsBrowser->setSortingEnabled(true);
    m_ui->resultsBrowser->setEditTriggers(QAbstractItemView::NoEditTriggers);

    // Ensure that at least one column is visible at all times
    bool atLeastOne = false;
    for (int i = 0; i < SearchSortModel::DL_LINK; ++i)
    {
        if (!m_ui->resultsBrowser->isColumnHidden(i))
        {
            atLeastOne = true;
            break;
        }
    }
    if (!atLeastOne)
        m_ui->resultsBrowser->setColumnHidden(SearchSortModel::NAME, false);
    // To also mitigate the above issue, we have to resize each column when
    // its size is 0, because explicitly 'showing' the column isn't enough
    // in the above scenario.
    for (int i = 0; i < SearchSortModel::DL_LINK; ++i)
    {
        if ((m_ui->resultsBrowser->columnWidth(i) <= 0) && !m_ui->resultsBrowser->isColumnHidden(i))
            m_ui->resultsBrowser->resizeColumnToContents(i);
    }

    header()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(header(), &QWidget::customContextMenuRequested, this, &SearchJobWidget::displayColumnHeaderMenu);
    connect(header(), &QHeaderView::sectionResized, this, &SearchJobWidget::saveSettings);
    connect(header(), &QHeaderView::sectionMoved, this, &SearchJobWidget::saveSettings);
    connect(header(), &QHeaderView::sortIndicatorChanged, this, &SearchJobWidget::saveSettings);
    connect(header(), &QHeaderView::sortIndicatorChanged, this, &SearchJobWidget::onSortIndicatorChanged);
    if (const QList<SearchSortModel::SortKey> savedKeys = SearchSortModel::sortKeysFromString(
            SettingsStorage::instance()->loadValue<QString>(SORT_KEYS_KEY)); savedKeys.size() > 1)
    {
        applySortKeys(savedKeys);
    }
    else if (header()->sortIndicatorSection() >= 0)
    {
        m_proxyModel->setSortKeys({{header()->sortIndicatorSection(), header()->sortIndicatorOrder()}});
    }

    m_lineEditSearchResultsFilter = new LineEdit(this);
    m_lineEditSearchResultsFilter->setPlaceholderText(tr("Filter Results"));
    m_lineEditSearchResultsFilter->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_lineEditSearchResultsFilter, &QWidget::customContextMenuRequested, this, &SearchJobWidget::showFilterContextMenu);
    connect(m_lineEditSearchResultsFilter, &LineEdit::textUpdated, this, &SearchJobWidget::filterSearchResults);
    m_lineEditSearchResultsFilter->setProperty("capsule", true);
    m_lineEditSearchResultsFilter->setFixedSize(210, 28);

    // Extra filter rules for just this tab's results, on top of the search's rules
    m_resultsFilterBuilder = new SearchFilterBuilder(this, SearchFilterBuilder::Mode::Results);
    m_resultsFilterBuilder->addWidget(m_lineEditSearchResultsFilter, true);
    createLimits();
    auto *head = new QWidget(this);
    auto *headLayout = new QVBoxLayout(head);
    headLayout->setContentsMargins(14, 6, 14, 10);
    headLayout->setSpacing(8);
    headLayout->addWidget(m_resultsFilterBuilder);
    m_ui->resultsLbl->setParent(head);
    m_ui->resultsLbl->setForegroundRole(QPalette::PlaceholderText);
    headLayout->addWidget(m_ui->resultsLbl);
    m_ui->verticalLayout->setContentsMargins(0, 0, 0, 0);
    m_ui->verticalLayout->setSpacing(0);
    m_ui->verticalLayout->insertWidget(0, head);
    for (QSpacerItem *spacer : {m_ui->horizontalSpacer, m_ui->horizontalSpacer_2, m_ui->horizontalSpacer_3})
        spacer->changeSize(0, 0);
    m_ui->horizontalLayout->invalidate();
    connect(m_resultsFilterBuilder, &SearchFilterBuilder::rulesChanged, this, [this]()
    {
        m_proxyModel->setLocalFilterRules(m_resultsFilterBuilder->rules(), m_resultsFilterBuilder->matchAll());
        updateResultsCount();
        emit filtersChanged();
    });
    connect(m_resultsFilterBuilder, &SearchFilterBuilder::searchAgainRequested, this, &SearchJobWidget::refreshRequested);

    // Sites that failed in this tab's searches, with fixes
    m_siteStatusBar = new Banner(this);
    auto *statusLayout = new QHBoxLayout(m_siteStatusBar);
    statusLayout->setContentsMargins(12, 7, 7, 7);
    statusLayout->setSpacing(8);
    auto *statusIcon = new QLabel(m_siteStatusBar);
    statusIcon->setPixmap(Symbols::icon(u"exclamationmark.triangle.fill"_s, Symbols::Tint::Orange).pixmap(QSize(16, 16), devicePixelRatio()));
    statusLayout->addWidget(statusIcon);
    m_siteStatusLabel = new QLabel(m_siteStatusBar);
    m_siteStatusLabel->setWordWrap(true);
    statusLayout->addWidget(m_siteStatusLabel, 1);
    m_retrySitesButton = new Pill(tr("Try Again"), {}, m_siteStatusBar);
    connect(m_retrySitesButton, &QAbstractButton::clicked, this, &SearchJobWidget::retryFailedSites);
    statusLayout->addWidget(m_retrySitesButton);
    m_cloudflareButton = new Pill({}, {}, m_siteStatusBar);
    connect(m_cloudflareButton, &QAbstractButton::clicked, this, [this]()
    {
        if (!DioExtras::isHelperInstalled())
        {
            DioExtrasMenu::setUpHelper(this);
            return;
        }
        // a fresh pass for exactly the sites that were blocked, then search them again
        QList<std::pair<QString, QString>> blocked;
        for (const SearchEngineStatus &status : asConst(m_siteStatus))
        {
            if (status.state != u"blocked")
                continue;
            if (const SearchPluginInfo *info = SearchPluginManager::instance()->pluginInfo(status.plugin); info && !info->url.isEmpty())
                blocked.append({status.name, info->url});
        }
        if (!blocked.isEmpty() && DioExtrasMenu::refreshPassForSites(this, blocked))
            retryFailedSites();
    });
    statusLayout->addWidget(m_cloudflareButton);
    // a site that shows your own browser its check as well: that one is for you to answer
    m_askButton = new Pill(tr("Open in Chrome"), {}, m_siteStatusBar);
    connect(m_askButton, &QAbstractButton::clicked, this, [this]()
    {
        for (const SearchEngineStatus &status : asConst(m_siteStatus))
        {
            if (status.state != u"asks")
                continue;
            if (const SearchPluginInfo *info = SearchPluginManager::instance()->pluginInfo(status.plugin); info && !info->url.isEmpty())
                ChromeReader::show(info->url);
        }
    });
    statusLayout->addWidget(m_askButton);
    m_turnOffButton = new Pill({}, {}, m_siteStatusBar);
    connect(m_turnOffButton, &QAbstractButton::clicked, this, [this]()
    {
        for (const QString &plugin : asConst(m_turnOffCandidates))
            SearchPluginManager::instance()->enablePlugin(plugin, false);
        m_turnOffButton->hide();
        m_siteStatusLabel->setText(tr("%1 is off. You can turn it back on in Search Sites.")
            .arg(m_turnOffButton->property("names").toString()));
    });
    statusLayout->addWidget(m_turnOffButton);
    m_siteStatusBar->hide();
    headLayout->addWidget(m_siteStatusBar);

    connect(PlexLibrary::instance(), &PlexLibrary::indexChanged, this, &SearchJobWidget::updateAllPlexColumns);

    connect(m_ui->filterMode, qOverload<int>(&QComboBox::currentIndexChanged), this, &SearchJobWidget::updateNameFilter);
    connect(m_ui->minSeeds, &QAbstractSpinBox::editingFinished, this, &SearchJobWidget::updateSeedsFilter);
    connect(m_ui->minSeeds, qOverload<int>(&QSpinBox::valueChanged), this, &SearchJobWidget::updateSeedsFilter);
    connect(m_ui->maxSeeds, &QAbstractSpinBox::editingFinished, this, &SearchJobWidget::updateSeedsFilter);
    connect(m_ui->maxSeeds, qOverload<int>(&QSpinBox::valueChanged), this, &SearchJobWidget::updateSeedsFilter);
    connect(m_ui->minSize, &QAbstractSpinBox::editingFinished, this, &SearchJobWidget::updateSizeFilter);
    connect(m_ui->minSize, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &SearchJobWidget::updateSizeFilter);
    connect(m_ui->maxSize, &QAbstractSpinBox::editingFinished, this, &SearchJobWidget::updateSizeFilter);
    connect(m_ui->maxSize, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &SearchJobWidget::updateSizeFilter);
    connect(m_ui->minSizeUnit, qOverload<int>(&QComboBox::currentIndexChanged), this, &SearchJobWidget::updateSizeFilter);
    connect(m_ui->maxSizeUnit, qOverload<int>(&QComboBox::currentIndexChanged), this, &SearchJobWidget::updateSizeFilter);

    connect(m_ui->resultsBrowser, &QAbstractItemView::doubleClicked, this, &SearchJobWidget::onItemDoubleClicked);

    createPictures();
    updatePanel();          // nothing is selected yet

    connect(UIThemeManager::instance(), &UIThemeManager::themeChanged, this, &SearchJobWidget::onUIThemeChanged);
}

SearchJobWidget::SearchJobWidget(const QString &id, const QString &searchPattern
        , const QList<SearchResult> &searchResults, IGUIApplication *app, QWidget *parent)
    : SearchJobWidget(id, app, parent)
{
    m_searchPattern = searchPattern;
    m_proxyModel->setNameFilter(m_searchPattern);
    setOnlyFrom(MoreFrom::fromPattern(searchPattern));

    appendSearchResults(searchResults);
}

SearchJobWidget::~SearchJobWidget()
{
    // QWidget deletes its child objects only after this destructor has run, and a process that is
    // still running emits finished() while it is being deleted. Detach the running processes first,
    // so they can't call back into this tab after its members are gone (closing a tab during
    // "Look up details" crashed the app).
    stopDetailsLookup();
    for (SearchHandler *handler : asConst(m_searchHandlers))
    {
        handler->disconnect(this);
        handler->cancelSearch();
    }
    m_searchHandlers.clear();
    m_pendingQueries.clear();
    openTabs().removeOne(this);
    forgetPictures();
    delete m_viewer;
    m_ui->resultsBrowser->removeEventFilter(this);

    saveSettings();
    delete m_ui;
}

QString SearchJobWidget::id() const
{
    return m_id;
}

QString SearchJobWidget::searchPattern() const
{
    return m_searchPattern;
}

QList<SearchResult> SearchJobWidget::searchResults() const
{
    return m_searchResults;
}

void SearchJobWidget::onItemDoubleClicked(const QModelIndex &index)
{
    downloadTorrent(index);
}

QHeaderView *SearchJobWidget::header() const
{
    return m_ui->resultsBrowser->header();
}

// Set the color of a row in data model
void SearchJobWidget::setRowColor(int row, const QColor &color)
{
    for (int i = 0; i < m_proxyModel->columnCount(); ++i)
        m_proxyModel->setData(m_proxyModel->index(row, i), color, Qt::ForegroundRole);
}

void SearchJobWidget::setRowVisited(const int row)
{
    m_proxyModel->setDynamicSortFilter(false);

    m_proxyModel->setData(m_proxyModel->index(row, 0), true, LinkVisitedRole);
    setRowColor(row, visitedRowColor());

    m_proxyModel->setDynamicSortFilter(true);
}

void SearchJobWidget::onUIThemeChanged()
{
    m_proxyModel->setDynamicSortFilter(false);

    for (int row = 0; row < m_proxyModel->rowCount(); ++row)
    {
        const QVariant userData = m_proxyModel->data(m_proxyModel->index(row, 0), LinkVisitedRole);
        const bool isVisited = userData.toBool();
        if (isVisited)
            setRowColor(row, visitedRowColor());
    }

    m_proxyModel->setDynamicSortFilter(true);
}

SearchJobWidget::Status SearchJobWidget::status() const
{
    return m_status;
}

int SearchJobWidget::visibleResultsCount() const
{
    return m_proxyModel->rowCount();
}

int SearchJobWidget::totalResultsCount() const
{
    return m_searchListModel->rowCount();
}

bool SearchJobWidget::hasSelection() const
{
    return m_ui->resultsBrowser->selectionModel()->hasSelection();
}

void SearchJobWidget::downloadSelected()
{
    downloadTorrents();
}

LineEdit *SearchJobWidget::lineEditSearchResultsFilter() const
{
    return m_lineEditSearchResultsFilter;
}

void SearchJobWidget::setOnlyFrom(const MoreFrom &more)
{
    m_onlyFrom = more;
    m_proxyModel->setUserFilter(more.user, more.subject);
    // what's typed says who it is, too, and that isn't part of any name
    m_proxyModel->setNameFilter(more.isEmpty() ? m_searchPattern : more.subject);
    delete std::exchange(m_followBar, nullptr);
    if (Following::isPossible(more))
    {
        m_followBar = new FollowBar(more, this);
        m_ui->verticalLayout->insertWidget(0, m_followBar);
        connect(m_followBar, &FollowBar::followRequested, this, [this] { emit followRequested(m_onlyFrom); });
    }
}

void SearchJobWidget::takeFollowed(const QList<SearchResult> &results, const QStringList &fresh)
{
    m_fresh = QSet<QString>(fresh.cbegin(), fresh.cend());
    if (!m_isFollowed)
    {
        m_isFollowed = true;
        applySortKeys({{SearchSortModel::PUB_DATE, Qt::DescendingOrder, 0}});
        // when it came out is what counts here
        header()->setSectionHidden(SearchSortModel::PUB_DATE, false);
        header()->moveSection(header()->visualIndex(SearchSortModel::PUB_DATE), (header()->visualIndex(SearchSortModel::NAME) + 1));
        if (header()->sectionSize(SearchSortModel::PUB_DATE) < 60)
            header()->resizeSection(SearchSortModel::PUB_DATE, 130);
    }
    // what's there stays as it is, so nobody loses his place
    QSet<QString> had;
    for (const SearchResult &result : asConst(m_searchResults))
        had.insert(Following::listing(result));
    QList<SearchResult> added;
    for (const SearchResult &result : results)
    {
        if (!had.contains(Following::listing(result)))
            added.append(result);
    }
    appendSearchResults(added);
    setStatus(m_searchResults.isEmpty() ? Status::NoResults : Status::Finished);
    updateResultsCount();
}

bool SearchJobWidget::isFollowed() const
{
    return m_isFollowed;
}

MoreFrom SearchJobWidget::onlyFrom() const
{
    return m_onlyFrom;
}

void SearchJobWidget::setPerson(const QString &name)
{
    delete std::exchange(m_shelf, nullptr);
    if (name.isEmpty())
        return;
    m_shelf = new Shelf(name, this);
    m_ui->verticalLayout->insertWidget(0, m_shelf);
    connect(m_shelf, &Shelf::picked, this, [this](const QString &title, const int year, const bool isShow)
    {
        emit lookRequested(isShow ? LookFor::show(title, -1, -1, {}, filterWords()) : LookFor::movie(title, year, filterWords()));
    });
}

QString SearchJobWidget::person() const
{
    return m_shelf ? m_shelf->person() : QString();
}

QList<std::pair<QString, MoreFrom>> SearchJobWidget::moreOf(const int row) const
{
    if ((row < 0) || (row >= m_rowInfo.size()))
        return {};
    return MoreFrom::choices(m_rowInfo.at(row).release.names, m_rowInfo.at(row).uploaders);
}

QList<MoreFrom::Who> SearchJobWidget::peopleOf(const int row) const
{
    if ((row < 0) || (row >= m_rowInfo.size()))
        return {};
    return MoreFrom::people(m_rowInfo.at(row).release.names, m_rowInfo.at(row).uploaders);
}

void SearchJobWidget::runSearches(const QString &pattern, const QStringList &queries
        , const QString &category, const QStringList &plugins, const QHash<QString, QStringList> &sitesOf)
{
    // stop whatever this tab was running
    m_pendingQueries.clear();
    for (SearchHandler *handler : asConst(m_searchHandlers))
    {
        handler->disconnect(this);
        handler->cancelSearch();
        handler->deleteLater();
    }
    m_searchHandlers.clear();

    m_searchResults.clear();
    clearResults();
    m_isFresh = true;
    Pictures::instance()->startAfresh();

    m_searchPattern = pattern;
    setOnlyFrom(m_onlyFrom);
    m_listAddress.clear();
    m_wantedPages.clear();
    m_takenPages.clear();

    m_sitesOf = sitesOf;
    m_queries = queries.isEmpty() ? QStringList {pattern} : queries;
    m_pendingQueries = m_queries;
    m_category = category;
    m_plugins = plugins;
    m_askedPlugins = plugins;
    m_failedSearches = 0;
    m_searchCancelled = false;
    m_siteStatus.clear();
    m_retrying = false;
    m_siteStatusCounted = false;
    m_siteStatusBar->hide();

    updateResultsCount();
    setStatus(Status::Ongoing);
    startPendingSearches();
    if (m_searchHandlers.isEmpty())
        setStatus(Status::NoResults);
}

void SearchJobWidget::startPendingSearches()
{
    // A few at a time, so the sites (and Cloudflare) aren't hit with every variant at once
    const int maxRunning = 3;
    while (!m_searchCancelled && !m_pendingQueries.isEmpty() && (m_searchHandlers.size() < maxRunning))
    {
        const QString query = m_pendingQueries.takeFirst();
        QStringList plugins = m_plugins;
        if (const auto iter = m_sitesOf.constFind(query); iter != m_sitesOf.cend())
            plugins.removeIf([&iter](const QString &plugin) { return !iter->contains(plugin); });
        if (plugins.isEmpty())
            continue;
        SearchHandler *handler = SearchPluginManager::instance()->startSearch(query, m_category, plugins);
        handler->setParent(this);
        m_searchHandlers.append(handler);
        connect(handler, &SearchHandler::newSearchResults, this, &SearchJobWidget::appendSearchResults);
        connect(handler, &SearchHandler::engineStatusesReported, this, &SearchJobWidget::onEngineStatuses);
        connect(handler, &SearchHandler::searchFinished, this, [this, handler]() { onSearchDone(handler, false); });
        connect(handler, &SearchHandler::searchFailed, this, [this, handler]() { onSearchDone(handler, true); });
    }
}

void SearchJobWidget::onSearchDone(SearchHandler *handler, const bool failed)
{
    // a failing process can report both "failed" and "finished"
    if (!m_searchHandlers.removeOne(handler))
        return;

    handler->disconnect(this);
    handler->deleteLater();
    if (failed)
        ++m_failedSearches;

    startPendingSearches();

    const bool isOver = m_searchHandlers.isEmpty() && m_pendingQueries.isEmpty();
    if (!m_searchCancelled)
        updateSiteStatus(isOver);
    if (isOver)
    {
        if (m_searchCancelled)
            setStatus(Status::Aborted);
        else if (m_failedSearches >= m_queries.size())
            setStatus(Status::Error);
        else if (m_noSearchResults)
            setStatus(Status::NoResults);
        else
            setStatus(Status::Finished);
    }
    updateResultsCount();
}

void SearchJobWidget::cancelSearch()
{
    if (m_searchHandlers.isEmpty() && m_pendingQueries.isEmpty())
        return;

    m_searchCancelled = true;
    m_pendingQueries.clear();
    const QList<SearchHandler *> running = m_searchHandlers;
    for (SearchHandler *handler : running)
        handler->cancelSearch();
    setStatus(Status::Aborted);
}

void SearchJobWidget::applySearchOptions()
{
    m_proxyModel->refreshSynonyms();
    clearResults();
    addResultsToModel(m_searchResults);
}

void SearchJobWidget::downloadTorrents(const AddTorrentOption option)
{
    const QModelIndexList rows = m_ui->resultsBrowser->selectionModel()->selectedRows();
    for (const QModelIndex &rowIndex : rows)
        downloadTorrent(rowIndex, option);
}

void SearchJobWidget::openTorrentPages()
{
    const QModelIndexList rows = m_ui->resultsBrowser->selectionModel()->selectedRows();
    qsizetype emptyLinkCount = 0;
    qsizetype badLinkCount = 0;
    QString warningEntryName;
    for (const QModelIndex &rowIndex : rows)
    {
        const QString entryName = m_proxyModel->index(rowIndex.row(), SearchSortModel::NAME).data().toString();
        const QString descrLink = m_proxyModel->index(rowIndex.row(), SearchSortModel::DESC_LINK).data().toString();

        const QUrl descrLinkURL {descrLink};
        if (descrLinkURL.isEmpty()) [[unlikely]]
        {
            if (warningEntryName.isEmpty())
                warningEntryName = entryName;
            ++emptyLinkCount;
        }
        else if (descrLinkURL.isLocalFile()) [[unlikely]]
        {
            if (badLinkCount == 0)
                warningEntryName = entryName;
            ++badLinkCount;

            LogMsg(tr("Blocked opening search result description page URL. URL pointing to local file might be malicious behaviour. Name: \"%1\". URL: \"%2\".")
                    .arg(entryName, descrLink), Log::WARNING);
        }
        else [[likely]]
        {
            QDesktopServices::openUrl(descrLinkURL);
        }
    }

    if (badLinkCount > 0)
    {
        QString message = tr("Blocked opening search result description page URL. The following result URL is pointing to local file and it may be malicious behaviour:\n%1").arg(warningEntryName);
        if (badLinkCount > 1)
            message.append(u"\n" + tr("There are %1 more results with the same issue.").arg(badLinkCount - 1));
        QMessageBox::warning(this, u"qBittorrent"_s, message, QMessageBox::Ok);
    }
    else if (emptyLinkCount > 0)
    {
        QString message = tr("Entry \"%1\" has no description page URL provided.").arg(warningEntryName);
        if (emptyLinkCount > 1)
            message.append(u"\n" + tr("There are %1 more entries with the same issue.").arg(emptyLinkCount - 1));
        QMessageBox::warning(this, u"qBittorrent"_s, message, QMessageBox::Ok);
    }
}

void SearchJobWidget::copyTorrentURLs() const
{
    copyField(SearchSortModel::DESC_LINK);
}

void SearchJobWidget::copyTorrentDownloadLinks() const
{
    copyField(SearchSortModel::DL_LINK);
}

void SearchJobWidget::copyTorrentNames() const
{
    copyField(SearchSortModel::NAME);
}

void SearchJobWidget::copyField(const int column) const
{
    const QModelIndexList rows {m_ui->resultsBrowser->selectionModel()->selectedRows()};
    QStringList list;

    for (const QModelIndex &rowIndex : rows)
    {
        const QString field = m_proxyModel->data(
            m_proxyModel->index(rowIndex.row(), column)).toString();
        if (!field.isEmpty())
            list << field;
    }

    if (!list.empty())
        QApplication::clipboard()->setText(list.join(u'\n'));
}

void SearchJobWidget::setStatus(const Status value)
{
    if (m_status == value)
        return;

    m_status = value;
    updateEmptyState();
    setStatusTip(statusText(value));
    emit statusChanged();
}

void SearchJobWidget::downloadTorrent(const QModelIndex &rowIndex, const AddTorrentOption option)
{
    const QString torrentUrl = m_proxyModel->data(
                m_proxyModel->index(rowIndex.row(), SearchSortModel::DL_LINK)).toString();
    const QString engineName = m_proxyModel->data(
                m_proxyModel->index(rowIndex.row(), SearchSortModel::ENGINE_NAME), SearchSortModel::UnderlyingDataRole).toString();
    const int row = m_proxyModel->mapToSource(rowIndex).row();
    const QString page = bestPage(row);
    const QJsonObject with = comesWith(row);

    const auto elsewhere = [this, option, page, with, wish = twinWish(row)](const QString &why)
    {
        getElsewhere(wish, [this, option, page, with, name = wish.name, why](const TwinFinder::Twin &twin)
        {
            if (!twin.isSame)
            {
                app()->desktopIntegration()->showNotification(tr("Not Downloaded: %1").arg(name)
                    , (why.isEmpty() ? tr("The site didn't hand over the torrent, and no other site has the same one.") : tr("%1. No other site has the same one.").arg(why)));
                return;
            }
            Pictures::instance()->comesFrom(twin.link, page, with);
            addTorrentToSession(twin.link, option);
        });
    };
    if (torrentUrl.startsWith(u"magnet:", Qt::CaseInsensitive))
    {
        Pictures::instance()->comesFrom(torrentUrl, page, with);
        addTorrentToSession(torrentUrl, option);
    }
    else if (m_rowInfo.at(row).isLinkMissing)
    {
        elsewhere({});
    }
    else
    {
        SearchDownloadHandler *downloadHandler = SearchPluginManager::instance()->downloadTorrent(engineName, torrentUrl);
        connect(downloadHandler, &SearchDownloadHandler::picturesFound, Pictures::instance()
            , [page](const QJsonArray &pictures) { Pictures::instance()->setPage(page, pictures); });
        connect(downloadHandler, &SearchDownloadHandler::downloadFinished, this
            , [this, downloadHandler, option, page, with, elsewhere](const QString &source, const QString &errorMessage)
        {
            downloadHandler->deleteLater();
            if (source.isEmpty())
                return elsewhere(errorMessage.trimmed().left(160));
            Pictures::instance()->comesFrom(source, page, with);
            addTorrentToSession(source, option);
        });
    }

    setRowVisited(rowIndex.row());
}

void SearchJobWidget::addTorrentToSession(const QString &source, const AddTorrentOption option)
{
    app()->addTorrentManager()->addTorrent(source, {}, option);
}

// Seeds, size and where the words have to be: behind one button that says what's set
void SearchJobWidget::createLimits()
{
    m_limits = new Popover(this);
    auto *form = new QGridLayout;
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(10);
    m_limits->content()->addLayout(form);
    const auto addLine = [this, form](const int row, const QString &name, const QList<QWidget *> &widgets)
    {
        auto *label = new QLabel(name, m_limits);
        form->addWidget(label, row, 0, Qt::AlignRight);
        auto *line = new QHBoxLayout;
        line->setSpacing(6);
        for (QWidget *widget : widgets)
        {
            widget->setParent(m_limits);
            line->addWidget(widget);
            widget->show();
        }
        line->addStretch();
        form->addLayout(line, row, 1);
    };
    addLine(0, tr("Seeds"), {m_ui->minSeeds, m_ui->label_4, m_ui->maxSeeds});
    addLine(1, tr("Size"), {m_ui->minSize, m_ui->minSizeUnit, m_ui->label_2, m_ui->maxSize, m_ui->maxSizeUnit});
    addLine(2, tr("The words are in"), {m_ui->filterMode});
    for (QWidget *widget : {static_cast<QWidget *>(m_ui->label), static_cast<QWidget *>(m_ui->label_3), static_cast<QWidget *>(m_ui->label_5)})
        widget->hide();

    m_limitsPill = new Pill(tr("Seeds and Size"), u"slider.horizontal.3"_s, this);
    m_limitsPill->setObjectName(u"limitsPill"_s);
    m_limitsPill->setArrow(true);
    m_resultsFilterBuilder->addWidget(m_limitsPill);
    connect(m_limitsPill, &QAbstractButton::clicked, this, [this] { m_limits->popUp(m_limitsPill); });
    connect(m_limitsPill, &Pill::closeClicked, this, [this]
    {
        m_ui->minSeeds->setValue(0);
        m_ui->maxSeeds->setValue(m_ui->maxSeeds->minimum());
        m_ui->minSize->setValue(0);
        m_ui->maxSize->setValue(m_ui->maxSize->minimum());
    });
}

void SearchJobWidget::updateLimits()
{
    if (!m_limitsPill)
        return;
    const auto range = [](const QString &least, const QString &most)
    {
        return most.isEmpty() ? (least.isEmpty() ? QString() : (u"\u2265 "_s + least)) : least.isEmpty() ? (u"\u2264 "_s + most) : u"%1\u2013%2"_s.arg(least, most);
    };
    const auto number = [](const QSpinBox *box) { return (box->value() > 0) ? QString::number(box->value()) : QString(); };
    const auto sized = [](const QDoubleSpinBox *box, const QComboBox *unit) { return (box->value() > 0) ? (QString::number(box->value()) + u' ' + unit->currentText()) : QString(); };
    const QString seeds = range(number(m_ui->minSeeds), number(m_ui->maxSeeds));
    const QString size = range(sized(m_ui->minSize, m_ui->minSizeUnit), sized(m_ui->maxSize, m_ui->maxSizeUnit));
    QStringList facts;
    if (!seeds.isEmpty())
        facts.append(tr("%1 Seeds").arg(seeds));
    if (!size.isEmpty())
        facts.append(size);
    m_limitsPill->setText(facts.isEmpty() ? tr("Seeds and Size") : facts.join(u" \u00B7 "_s));
    m_limitsPill->setOn(!facts.isEmpty());
    m_limitsPill->setClosable(!facts.isEmpty());
}

// What stands in the middle when there's nothing to list
void SearchJobWidget::updateEmptyState()
{
    if (!m_searchListModel || !m_proxyModel)
        return;
    const int total = m_searchListModel->rowCount();
    const int shown = m_proxyModel->rowCount();
    const bool isEmpty = (shown == 0) && ((m_status != Status::Ready) || (total > 0));
    if (!isEmpty)
    {
        if (m_empty)
            m_empty->hide();
        return;
    }
    if (!m_empty)
    {
        m_empty = new EmptyState(u"magnifyingglass"_s, {}, {}, m_ui->resultsBrowser);
        m_clearButton = new Pill(tr("Clear Filters"), {}, m_empty);
        m_empty->addButton(m_clearButton);
        connect(m_clearButton, &QAbstractButton::clicked, this, [this]
        {
            m_resultsFilterBuilder->setRows({}, true);
            m_lineEditSearchResultsFilter->clear();
            emit m_limitsPill->closeClicked();
        });
    }
    const bool isBusy = (m_status == Status::Ongoing);
    m_clearButton->setVisible(!isBusy && (total > 0));
    m_empty->setBusy(isBusy);
    if (isBusy)
        m_empty->setTexts(tr("Searching"), ((total > 0) ? tr("%1 found so far, none of them fits the filters").arg(total) : tr("Asking %1 sites").arg(m_askedPlugins.size())));
    else if (total > 0)
        m_empty->setTexts(tr("Nothing Fits the Filters"), tr("%1 results are hidden. Take a filter away to see more.").arg(total));
    else if (m_status == Status::Error)
        m_empty->setTexts(tr("The Search Didn\u2019t Work"), tr("None of the sites answered. Try it again in a moment."));
    else
        m_empty->setTexts(tr("No Results for \u201C%1\u201D").arg(m_shelf ? m_shelf->person() : m_searchPattern), tr("Check the spelling, or search for fewer words."));
    placeEmptyState();
    m_empty->show();
    m_empty->raise();
}

void SearchJobWidget::placeEmptyState()
{
    if (m_empty)
        m_empty->setGeometry(m_ui->resultsBrowser->rect().adjusted(0, m_ui->resultsBrowser->header()->height(), 0, 0));
}

QString SearchJobWidget::searchTip() const
{
    return m_ui->resultsLbl->toolTip();
}

void SearchJobWidget::updateResultsCount()
{
    const int totalResults = m_searchListModel->rowCount();
    const int filteredResults = m_proxyModel->rowCount();
    // how many there are is said in the title
    m_ui->resultsLbl->setText(m_detailsStatus);
    m_ui->resultsLbl->setVisible(!m_detailsStatus.isEmpty());
    updateEmptyState();
    QStringList tip;
    if (!m_detailsFailures.isEmpty())
        tip.append(tr("Pages that couldn't be read:") + u'\n' + m_detailsFailures.join(u'\n'));
    if (m_queries.size() > 1)
    {
        tip.append(tr("Searches sent to the sites:"));
        for (const QString &query : asConst(m_queries))
            tip.append(u"  \u2022 "_s + query);
    }
    if (m_mergedCount > 0)
        tip.append(tr("%1 repeat listings combined (the same release found by more than one search or site)").arg(m_mergedCount));
    if ((filteredResults == 0) && (totalResults > 0))
        tip.append(tr("None of the results match this tab's filters. Synonyms count: \"2160p\" also matches 4K and UHD."));
    m_ui->resultsLbl->setToolTip(tip.join(u'\n'));

    m_noSearchResults = (totalResults == 0);
    emit resultsCountUpdated();
}

void SearchJobWidget::updateNameFilter()
{
    const auto filteringMode = static_cast<NameFilteringMode>(m_ui->filterMode->itemData(m_ui->filterMode->currentIndex()).toInt());
    m_proxyModel->enableNameFilter(filteringMode == NameFilteringMode::OnlyNames);
    m_nameFilteringMode = filteringMode;

    updateResultsCount();
    if (m_views)
        m_views->showBeginning();
}

void SearchJobWidget::setFilterRules(const QList<SearchSortModel::FilterRule> &rules, const bool matchAll)
{
    m_proxyModel->setFilterRules(rules, matchAll);
    updateResultsCount();
    if (m_views)
        m_views->showBeginning();
}

void SearchJobWidget::updateSeedsFilter()
{
    // we update size and seeds filter parameters in the model even if they are disabled
    m_proxyModel->setSeedsFilter(m_ui->minSeeds->value(), m_ui->maxSeeds->value());

    updateLimits();
    updateResultsCount();
    if (m_views)
        m_views->showBeginning();
}

void SearchJobWidget::updateSizeFilter()
{
    updateLimits();
    // we update size and seeds filter parameters in the model even if they are disabled
    m_proxyModel->setSizeFilter(sizeInBytes(m_ui->minSize->value(), static_cast<SizeUnit>(m_ui->minSizeUnit->currentIndex()))
        , sizeInBytes(m_ui->maxSize->value(), static_cast<SizeUnit>(m_ui->maxSizeUnit->currentIndex())));

    updateResultsCount();
    if (m_views)
        m_views->showBeginning();
}

void SearchJobWidget::fillFilterComboBoxes()
{
    using Utils::Misc::unitString;

    QStringList unitStrings;
    unitStrings.append(unitString(SizeUnit::Byte));
    unitStrings.append(unitString(SizeUnit::KibiByte));
    unitStrings.append(unitString(SizeUnit::MebiByte));
    unitStrings.append(unitString(SizeUnit::GibiByte));
    unitStrings.append(unitString(SizeUnit::TebiByte));
    unitStrings.append(unitString(SizeUnit::PebiByte));
    unitStrings.append(unitString(SizeUnit::ExbiByte));

    m_ui->minSizeUnit->clear();
    m_ui->maxSizeUnit->clear();
    m_ui->minSizeUnit->addItems(unitStrings);
    m_ui->maxSizeUnit->addItems(unitStrings);

    m_ui->minSize->setValue(0);
    m_ui->minSizeUnit->setCurrentIndex(static_cast<int>(SizeUnit::MebiByte));

    m_ui->maxSize->setValue(-1);
    m_ui->maxSizeUnit->setCurrentIndex(static_cast<int>(SizeUnit::GibiByte));

    m_ui->filterMode->clear();

    m_ui->filterMode->addItem(tr("Torrent names only"), static_cast<int>(NameFilteringMode::OnlyNames));
    m_ui->filterMode->addItem(tr("Everywhere"), static_cast<int>(NameFilteringMode::Everywhere));
    const auto selectedFilteringMode = static_cast<int>(m_nameFilteringMode.get(NameFilteringMode::OnlyNames));
    const int index = m_ui->filterMode->findData(selectedFilteringMode);
    m_ui->filterMode->setCurrentIndex((index == -1) ? 0 : index);
}

void SearchJobWidget::filterSearchResults(const QString &name)
{
    const QString pattern = (Preferences::instance()->getRegexAsFilteringPatternForSearchJob()
        ? name : Utils::String::wildcardToRegexPattern(name));
    m_proxyModel->setFilterRegularExpression(QRegularExpression(pattern, QRegularExpression::CaseInsensitiveOption));
    updateResultsCount();
    if (m_views)
        m_views->showBeginning();
}

void SearchJobWidget::showFilterContextMenu()
{
    const Preferences *pref = Preferences::instance();

    QMenu *menu = m_lineEditSearchResultsFilter->createStandardContextMenu();
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->addSeparator();

    QAction *useRegexAct = menu->addAction(tr("Use regular expressions"));
    useRegexAct->setCheckable(true);
    useRegexAct->setChecked(pref->getRegexAsFilteringPatternForSearchJob());
    connect(useRegexAct, &QAction::toggled, pref, &Preferences::setRegexAsFilteringPatternForSearchJob);
    connect(useRegexAct, &QAction::toggled, this, [this]() { filterSearchResults(m_lineEditSearchResultsFilter->text()); });

    menu->popup(QCursor::pos());
}

void SearchJobWidget::contextMenuEvent(QContextMenuEvent *event)
{
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);

    menu->addAction(UIThemeManager::instance()->getIcon(u"download"_s)
        , tr("Open download window"), this, [this]() { downloadTorrents(AddTorrentOption::ShowDialog); });
    menu->addAction(UIThemeManager::instance()->getIcon(u"downloading"_s, u"download"_s)
        , tr("Download"), this, [this]() { downloadTorrents(AddTorrentOption::SkipDialog); });
    menu->addSeparator();
    menu->addAction(UIThemeManager::instance()->getIcon(u"application-url"_s), tr("Open description page")
        , this, &SearchJobWidget::openTorrentPages);
    QAction *detailsAction = menu->addAction(UIThemeManager::instance()->getIcon(u"edit-find"_s), tr("Look up details")
        , this, &SearchJobWidget::lookUpDetails);
    detailsAction->setToolTip(tr("Reads the selected results' own pages for details the names leave out, such as Dolby Vision or Atmos"));
    detailsAction->setEnabled(!m_detailsProcess && m_ui->resultsBrowser->selectionModel()->hasSelection());
    const bool canPlay = Sample::isPossible() && (currentRow() >= 0);
    QAction *sampleAction = menu->addAction(UIThemeManager::instance()->getIcon(u"torrent-start-forced"_s), tr("Play a sample")
        , this, [this] { playSample(); });
    sampleAction->setToolTip(tr("Loads and plays up to a minute of it, without downloading the rest"));
    sampleAction->setEnabled(canPlay);
    QAction *filesAction = menu->addAction(Symbols::icon(u"list.bullet.indent"_s), tr("Show Files"), this, &SearchJobWidget::showFiles);
    filesAction->setToolTip(tr("What's in it, before it's downloaded"));
    filesAction->setEnabled(currentRow() >= 0);
    QAction *stillsAction = menu->addAction(UIThemeManager::instance()->getIcon(u"view-preview"_s), tr("Get stills from the file")
        , this, [this] { makeStills(currentRow()); });
    stillsAction->setToolTip(tr("Loads just enough of the video for six pictures of it"));
    stillsAction->setEnabled(canPlay && !ResultStills::instance()->isAskedFor(m_rowInfo.at(currentRow()).pages.value(0)));
    menu->setToolTipsVisible(true);
    if (const int row = currentRow(); row >= 0)
    {
        const RowInfo &info = m_rowInfo.at(row);
        QMenu *moreMenu = menu->addMenu(UIThemeManager::instance()->getIcon(u"peers"_s), tr("More From"));
        MoreFrom::fillMenu(moreMenu, info.release.names, info.uploaders, [this](const MoreFrom &more) { emit moreRequested(more); });
        if (info.uploaders.isEmpty())
        {
            const bool hasPage = std::ranges::any_of(info.pages, isWebPage);
            const bool isRead = std::ranges::any_of(info.pages, [](const QString &page) { return Pictures::instance()->pageState(page) == Pictures::Page::Read; });
            if (!moreMenu->isEmpty())
                moreMenu->addSeparator();
            QAction *who = moreMenu->addAction((hasPage && isRead) ? tr("Its Page Doesn't Say Who Uploaded It") : tr("Find Out Who Uploaded It"), this, [this, row] { findUploader(row); });
            who->setEnabled(hasPage && !isRead && m_uploaderWanted.isEmpty());
        }
    }

    QMenu *copySubMenu = menu->addMenu(
        UIThemeManager::instance()->getIcon(u"edit-copy"_s), tr("Copy"));

    copySubMenu->addAction(UIThemeManager::instance()->getIcon(u"name"_s, u"edit-copy"_s), tr("Name")
        , this, &SearchJobWidget::copyTorrentNames);
    copySubMenu->addAction(UIThemeManager::instance()->getIcon(u"insert-link"_s, u"edit-copy"_s), tr("Download link")
        , this, &SearchJobWidget::copyTorrentDownloadLinks);
    copySubMenu->addAction(UIThemeManager::instance()->getIcon(u"application-url"_s, u"edit-copy"_s), tr("Description page URL")
        , this, &SearchJobWidget::copyTorrentURLs);

    menu->popup(event->globalPos());
}

void SearchJobWidget::loadSettings()
{
    header()->restoreState(Preferences::instance()->getSearchTabHeaderState());
}

void SearchJobWidget::saveSettings() const
{
    if (m_isFollowed)
        return;
    Preferences::instance()->setSearchTabHeaderState(header()->saveState());
}

int SearchJobWidget::visibleColumnsCount() const
{
    int count = 0;
    for (int i = 0, iMax = m_ui->resultsBrowser->header()->count(); i < iMax; ++i)
    {
        if (!m_ui->resultsBrowser->isColumnHidden(i))
            ++count;
    }

    return count;
}

void SearchJobWidget::displayColumnHeaderMenu(const QPoint &pos)
{
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->setToolTipsVisible(true);

    QAction *sortAction = menu->addAction(tr("Sort by several columns..."), this, &SearchJobWidget::showSortDialog);
    sortAction->setToolTip(tr("Like a spreadsheet: sort by one column, then by another for rows that tie.\nTip: Shift-click a column header to add it as the next sort level."));
    if (m_proxyModel->sortKeys().size() > 1)
    {
        menu->addAction(tr("Sort by one column only"), this, [this]()
        {
            applySortKeys({m_proxyModel->sortKeys().first()});
        });
    }
    menu->addSeparator();

    // Spreadsheet-style filter for the column that was clicked: show only some of its values
    const int column = header()->logicalIndexAt(pos);
    if (VALUE_COLUMNS.contains(column))
    {
        const QSet<QString> current = m_proxyModel->columnValueFilter(column);
        menu->addSection(tr("Show only (%1)").arg(m_columnTitles.value(column)));
        QAction *allAction = menu->addAction(tr("All"), this, [this, column]()
        {
            m_proxyModel->setColumnValueFilter(column, {});
            updateColumnFilterTitles();
            updateResultsCount();
        });
        allAction->setCheckable(true);
        allAction->setChecked(current.isEmpty());
        for (const auto &[value, count] : valuesOf(column))
        {
            const QString label = (value.isEmpty() ? tr("(blank)") : QString(value).replace(u'&', u"&&"_s)) + u"  (%1)"_s.arg(count);
            QAction *action = menu->addAction(label, this, [this, column, value = value]()
            {
                QSet<QString> selected = m_proxyModel->columnValueFilter(column);
                if (selected.contains(value))
                    selected.remove(value);
                else
                    selected.insert(value);
                m_proxyModel->setColumnValueFilter(column, selected);
                updateColumnFilterTitles();
                updateResultsCount();
            });
            action->setCheckable(true);
            action->setChecked(current.contains(value));
        }
        menu->addSeparator();
    }
    if (m_proxyModel->hasColumnValueFilters())
    {
        menu->addAction(tr("Clear all column filters"), this, [this]()
        {
            m_proxyModel->clearColumnValueFilters();
            updateColumnFilterTitles();
            updateResultsCount();
        });
        menu->addSeparator();
    }

    QMenu *columnsMenu = VALUE_COLUMNS.contains(column) ? menu->addMenu(tr("Columns")) : menu;
    columnsMenu->setTitle(tr("Column visibility"));
    for (int i = 0; i < SearchSortModel::NB_SEARCH_COLUMNS; ++i)
    {
        if ((i == SearchSortModel::DL_LINK) || (i == SearchSortModel::DESC_LINK))
            continue;
        QAction *action = columnsMenu->addAction(m_columnTitles.value(i), this, [this, i](const bool checked)
        {
            if (!checked && (visibleColumnsCount() <= 1))
                return;

            m_ui->resultsBrowser->setColumnHidden(i, !checked);

            if (checked && (m_ui->resultsBrowser->columnWidth(i) <= 5))
                m_ui->resultsBrowser->resizeColumnToContents(i);

            saveSettings();
        });
        action->setCheckable(true);
        action->setChecked(!m_ui->resultsBrowser->isColumnHidden(i));
    }

    columnsMenu->addSeparator();
    QAction *resizeAction = columnsMenu->addAction(tr("Resize columns"), this, [this]()
    {
        for (int i = 0, count = m_ui->resultsBrowser->header()->count(); i < count; ++i)
        {
            if (!m_ui->resultsBrowser->isColumnHidden(i))
                m_ui->resultsBrowser->resizeColumnToContents(i);
        }
        saveSettings();
    });
    resizeAction->setToolTip(tr("Resize all non-hidden columns to the size of their contents"));

    menu->popup(QCursor::pos());
}

void SearchJobWidget::showSortDialog()
{
    QList<std::pair<int, QString>> columns;
    for (int i = 0; i < SearchSortModel::NB_SEARCH_COLUMNS; ++i)
    {
        if ((i == SearchSortModel::DL_LINK) || (i == SearchSortModel::DESC_LINK))
            continue;
        columns.append({i, m_columnTitles.value(i)});
    }
    QList<SearchSortModel::SortKey> current = m_proxyModel->sortKeys();
    if (current.isEmpty() && (header()->sortIndicatorSection() >= 0))
    {
        const int column = header()->sortIndicatorSection();
        current.append({column, header()->sortIndicatorOrder(),
            SearchSortModel::supportsTolerance(column) ? SearchSortModel::DEFAULT_TOLERANCE : 0});
    }

    SortDialog dialog(current, columns, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    applySortKeys(dialog.keys());
}

void SearchJobWidget::applySortKeys(const QList<SearchSortModel::SortKey> &keys)
{
    if (keys.isEmpty())
        return;
    m_applyingSort = true;
    m_proxyModel->setSortKeys(keys);
    header()->setSortIndicator(keys.first().column, keys.first().order);
    m_applyingSort = false;
    // the newest first is only for the lists of who's followed
    if (!m_isFollowed)
        SettingsStorage::instance()->storeValue(SORT_KEYS_KEY, SearchSortModel::sortKeysToString(keys));
    updateColumnFilterTitles();
}

void SearchJobWidget::onSortIndicatorChanged(const int column, const Qt::SortOrder order)
{
    if (m_applyingSort || (column < 0))
        return;

    QList<SearchSortModel::SortKey> keys = m_proxyModel->sortKeys();
    if (QApplication::keyboardModifiers().testFlag(Qt::ShiftModifier) && !keys.isEmpty())
    {
        // Shift-click: add the column as the next level, or flip it if it's already a level
        auto it = std::find_if(keys.begin(), keys.end(), [column](const SearchSortModel::SortKey &key) { return key.column == column; });
        if (it == keys.begin())
            it->order = order;
        else if (it != keys.end())
            it->order = (it->order == Qt::AscendingOrder) ? Qt::DescendingOrder : Qt::AscendingOrder;
        else
            keys.append({column, isTextColumn(column) ? Qt::AscendingOrder : Qt::DescendingOrder,
                SearchSortModel::supportsTolerance(column) ? SearchSortModel::DEFAULT_TOLERANCE : 0});
    }
    else if (!keys.isEmpty() && (keys.first().column == column))
    {
        // clicking the main sort column flips it and keeps the tie-break levels
        keys.first().order = order;
    }
    else
    {
        // a plain click on another column sorts by that one column, like a spreadsheet
        keys = {{column, order, SearchSortModel::supportsTolerance(column) ? SearchSortModel::DEFAULT_TOLERANCE : 0}};
    }
    // a key added as the next level makes the one before it a tie-break level, where "close enough" applies
    applySortKeys(keys);
}

void SearchJobWidget::updateColumnFilterTitles()
{
    // a filtered column shows what it's limited to: "Source: REMUX", "Audio: 2 kinds"
    for (auto it = m_columnTitles.cbegin(); it != m_columnTitles.cend(); ++it)
    {
        const QSet<QString> selected = m_proxyModel->columnValueFilter(it.key());
        QString title = it.value();
        if (selected.size() == 1)
        {
            const QString value = *selected.cbegin();
            title += u": "_s + (value.isEmpty() ? tr("(blank)") : value);
        }
        else if (selected.size() > 1)
        {
            title += u": "_s + tr("%1 kinds").arg(selected.size());
        }
        // with a multi-column sort, every sort column shows its level and direction: "Seeders (2 \u2193)"
        if (const QList<SearchSortModel::SortKey> keys = m_proxyModel->sortKeys(); keys.size() > 1)
        {
            for (int level = 0; level < keys.size(); ++level)
            {
                if (keys[level].column == it.key())
                {
                    title += u" (%1 %2%3)"_s.arg(level + 1)
                        .arg((keys[level].order == Qt::AscendingOrder) ? u"\u2191"_s : u"\u2193"_s,
                            ((keys[level].tolerance > 0) && (level < (keys.size() - 1)))
                                ? u" \u00B1%1%"_s.arg(qRound(keys[level].tolerance * 100)) : QString());
                }
            }
        }
        if (m_searchListModel->headerData(it.key(), Qt::Horizontal, Qt::DisplayRole).toString() != title)
            m_searchListModel->setHeaderData(it.key(), Qt::Horizontal, title);
    }
}

void SearchJobWidget::appendSearchResults(const QList<SearchResult> &results)
{
    QList<SearchResult> kept;
    kept.reserve(results.size());
    for (const SearchResult &result : results)
    {
        if (!isPluginErrorRow(result))
            kept.append(result);
    }
    m_searchResults.append(kept);
    addResultsToModel(kept);
    TwinFinder::instance()->learn(kept);
}

void SearchJobWidget::addResultsToModel(const QList<SearchResult> &results)
{
    const bool merge = m_isFollowed || SearchSynonyms::mergeDuplicates();
    for (const SearchResult &result : results)
    {
        const QString normName = normalizedName(result.fileName);
        const QString infoHash = infoHashOf(result.fileUrl);
        if (merge)
        {
            if (const int row = findDuplicateRow(normName, infoHash, result.fileSize); row >= 0)
            {
                mergeIntoRow(row, result, normName, infoHash);
                continue;
            }
        }
        addResultRow(result, normName, infoHash);
    }
    updateResultsCount();
}

void SearchJobWidget::addResultRow(const SearchResult &result, const QString &normName, const QString &infoHash)
{
    const int row = m_searchListModel->rowCount();
    m_searchListModel->insertRow(row);

    const auto setModelData = [this, row] (const int column, const QString &displayData
            , const QVariant &underlyingData, const Qt::Alignment textAlignmentData = {})
    {
        const QMap<int, QVariant> data =
        {
            {Qt::DisplayRole, displayData},
            {SearchSortModel::UnderlyingDataRole, underlyingData},
            {Qt::TextAlignmentRole, QVariant {textAlignmentData}}
        };
        m_searchListModel->setItemData(m_searchListModel->index(row, column), data);
    };

    setModelData(SearchSortModel::NAME, result.fileName, result.fileName);
    setModelData(SearchSortModel::DL_LINK, result.fileUrl, result.fileUrl);
    setModelData(SearchSortModel::ENGINE_NAME, siteName(result.engineName), result.engineName);
    setModelData(SearchSortModel::ENGINE_URL, result.siteUrl, result.siteUrl);
    setModelData(SearchSortModel::DESC_LINK, result.descrLink, result.descrLink);
    setModelData(SearchSortModel::SIZE, Utils::Misc::friendlyUnit(result.fileSize), result.fileSize, (Qt::AlignRight | Qt::AlignVCenter));
    setModelData(SearchSortModel::SEEDS, peers(result.nbSeeders), result.nbSeeders, (Qt::AlignRight | Qt::AlignVCenter));
    setModelData(SearchSortModel::LEECHES, peers(result.nbLeechers), result.nbLeechers, (Qt::AlignRight | Qt::AlignVCenter));
    setModelData(SearchSortModel::PUB_DATE, QLocale().toString(result.pubDate.toLocalTime(), QLocale::ShortFormat), result.pubDate);

    RowInfo info;
    info.normName = normName;
    info.infoHash = infoHash;
    info.size = result.fileSize;
    info.seeds = result.nbSeeders;
    info.engine = result.engineName;
    info.sources = {result.engineName};
    info.sourceSeeds = {result.nbSeeders};
    info.listings = {result.engineName + u'\n' + result.fileUrl};
    info.release = parseRelease(result.fileName);
    info.isLinkMissing = !m_listAddress.isEmpty() && (result.fileUrl == result.descrLink);
    m_rowInfo.append(info);
    if (m_fresh.contains(normName))
        m_searchListModel->setData(m_searchListModel->index(row, SearchSortModel::NAME), true, FreshRole);
    rememberPage(row, (isWebPage(result.descrLink) ? result.descrLink : (u"link:"_s + result.fileUrl)), true);

    if (!infoHash.isEmpty())
        m_rowByHash.insert(infoHash, row);
    if (normName.size() >= MIN_MERGE_NAME_LENGTH)
        m_rowsByNameKey[normName.left(NAME_KEY_LENGTH)].append(row);
    if (const ReleaseInfo::Names &names = m_rowInfo.at(row).release.names; (names.kind == ReleaseInfo::Kind::Video) && (names.season < 0) && (names.year > 0) && !names.title.isEmpty())
    {
        const auto film = m_filmRows.find(normalizedName(names.title));
        if (film == m_filmRows.end())
            m_filmRows.insert(normalizedName(names.title), row);
        else if ((*film >= 0) && (std::abs(m_rowInfo.at(*film).release.names.year - names.year) > 1))
            *film = -1;
    }

    m_rowInfo[row].siteOfPage.insert(result.descrLink, result.engineName);
    addUploader(row, {.name = result.uploader, .page = result.uploaderUrl, .site = result.engineName});

    updateNameColumns(row);
    updateUserColumn(row);
    updateQualityColumns(row);
    checkSameNameSizes(row);
    updateWarningColumn(row);
    updatePlexColumn(row);
    // its page may have been read for another tab
    if (const QJsonObject details = Pictures::instance()->pageDetails(result.descrLink); !details.isEmpty() && (m_rowsByPage.value(result.descrLink).size() == 1))
    {
        addDetails(row, details, result.descrLink);
        setLink(row, details[u"magnet"_s].toString());
    }
}

// Its page said where the torrent is
void SearchJobWidget::setLink(const int row, const QString &link)
{
    RowInfo &info = m_rowInfo[row];
    if (!info.isLinkMissing || link.isEmpty())
        return;
    info.isLinkMissing = false;
    info.listings.insert(info.engine + u'\n' + link);
    m_searchListModel->setData(m_searchListModel->index(row, SearchSortModel::DL_LINK), link, Qt::DisplayRole);
    m_searchListModel->setData(m_searchListModel->index(row, SearchSortModel::DL_LINK), link, SearchSortModel::UnderlyingDataRole);
    if (const QString hash = infoHashOf(link); !hash.isEmpty() && info.infoHash.isEmpty())
    {
        info.infoHash = hash;
        if (!m_rowByHash.contains(hash))
            m_rowByHash.insert(hash, row);
    }
}

void SearchJobWidget::takeList(const QString &address, const QString &pattern, const QList<SearchResult> &results)
{
    m_listAddress = address;
    m_searchPattern = pattern;
    m_queries = {pattern};
    m_isFresh = true;
    m_noSearchResults = results.isEmpty();
    m_phoneAsked.start();

    // the list may be read again, or go on with its next page
    QSet<QString> had;
    for (const SearchResult &result : asConst(m_searchResults))
        had.insert(result.descrLink + u'\n' + result.fileName);
    QList<SearchResult> added;
    for (const SearchResult &result : results)
    {
        if (!had.contains(result.descrLink + u'\n' + result.fileName))
            added.append(result);
    }
    appendSearchResults(added);
    setStatus(m_searchResults.isEmpty() ? Status::NoResults : Status::Finished);
    updateResultsCount();
    readPagesSoon();
}

void SearchJobWidget::takePage(const QString &page, const QString &link, const QString &html, const QJsonObject &pictures)
{
    // with nothing but the link the rest of the page is still to come
    if (!html.isEmpty() || link.isEmpty())
    {
        m_takenPages.insert(page);
        m_wantedPages.removeAll(page);
    }
    for (const int row : m_rowsByPage.value(page))
        setLink(row, link);
    for (auto iter = pictures.constBegin(); iter != pictures.constEnd(); ++iter)
        Pictures::instance()->takeGiven(iter.key(), QByteArray::fromBase64(iter.value().toString().toLatin1()));
    if (!html.isEmpty())
        Pictures::instance()->readGiven(page, html);
    readPagesSoon();
}

QString SearchJobWidget::listAddress() const
{
    return m_listAddress;
}

qint64 SearchJobWidget::sinceAsked() const
{
    return m_phoneAsked.isValid() ? m_phoneAsked.elapsed() : 0;
}

void SearchJobWidget::becomeSearch()
{
    m_listAddress.clear();
    m_wantedPages.clear();
    readPagesSoon();
}

int SearchJobWidget::findDuplicateRow(const QString &normName, const QString &infoHash, const qlonglong size) const
{
    if (!infoHash.isEmpty())
    {
        if (const auto it = m_rowByHash.constFind(infoHash); it != m_rowByHash.cend())
            return it.value();
    }

    if (normName.size() < MIN_MERGE_NAME_LENGTH)
        return -1;

    for (const int row : m_rowsByNameKey.value(normName.left(NAME_KEY_LENGTH)))
    {
        const RowInfo &info = m_rowInfo.at(row);
        // Different torrent files are kept apart, even under the same name (fakes copy names). Somebody who's followed has put it out once,
        // however many have uploaded it since
        if (!m_isFollowed && !infoHash.isEmpty() && !info.infoHash.isEmpty() && (info.infoHash != infoHash))
            continue;

        if (info.normName == normName)
        {
            if ((size <= 0) || (info.size <= 0) || sizesClose(info.size, size, 0.08))
                return row;
            continue;
        }

        // one site cut the name short: "...MP4-P2P [X" vs "...MP4-P2P [XC]"
        const bool newIsShorter = (normName.size() < info.normName.size());
        const QString &shorter = newIsShorter ? normName : info.normName;
        const QString &longer = newIsShorter ? info.normName : normName;
        if ((shorter.size() >= 25) && ((shorter.size() * 10) >= (longer.size() * 6))
            && longer.startsWith(shorter) && sizesClose(info.size, size, 0.03))
        {
            return row;
        }
    }
    return -1;
}

void SearchJobWidget::mergeIntoRow(const int row, const SearchResult &result, const QString &normName, const QString &infoHash)
{
    RowInfo &info = m_rowInfo[row];
    ++m_mergedCount;

    // the same listing, found again by another of this tab's searches
    const QString listingKey = result.engineName + u'\n' + result.fileUrl;
    if (info.listings.contains(listingKey))
        return;
    info.listings.insert(listingKey);
    info.sources.append(result.engineName);
    info.sourceSeeds.append(result.nbSeeders);

    if (!infoHash.isEmpty() && info.infoHash.isEmpty())
    {
        info.infoHash = infoHash;
        m_rowByHash.insert(infoHash, row);
    }

    const auto setData = [this, row](const int column, const QString &display, const QVariant &underlying)
    {
        const QModelIndex index = m_searchListModel->index(row, column);
        m_searchListModel->setData(index, display, Qt::DisplayRole);
        m_searchListModel->setData(index, underlying, SearchSortModel::UnderlyingDataRole);
    };

    // keep the complete name when a site cut it short
    bool nameChanged = false;
    if ((normName.size() > info.normName.size()) && normName.startsWith(info.normName))
    {
        setData(SearchSortModel::NAME, result.fileName, result.fileName);
        info.normName = normName;
        info.release = parseRelease(result.fileName);
        nameChanged = true;
    }

    if (isWebPage(result.descrLink))
        rememberPage(row, result.descrLink, (result.nbSeeders > info.seeds));
    info.siteOfPage.insert(result.descrLink, result.engineName);
    const bool isUserNew = addUploader(row, {.name = result.uploader, .page = result.uploaderUrl, .site = result.engineName});

    // the best-seeded listing is the one used for downloading
    if (result.nbSeeders > info.seeds)
    {
        info.seeds = result.nbSeeders;
        info.engine = result.engineName;
        setData(SearchSortModel::DL_LINK, result.fileUrl, result.fileUrl);
        setData(SearchSortModel::ENGINE_URL, result.siteUrl, result.siteUrl);
        setData(SearchSortModel::DESC_LINK, result.descrLink, result.descrLink);
        setData(SearchSortModel::SEEDS, peers(result.nbSeeders), result.nbSeeders);
        setData(SearchSortModel::LEECHES, peers(result.nbLeechers), result.nbLeechers);
        if (result.fileSize > 0)
        {
            info.size = result.fileSize;
            setData(SearchSortModel::SIZE, Utils::Misc::friendlyUnit(result.fileSize), result.fileSize);
        }
        if (result.pubDate.isValid())
            setData(SearchSortModel::PUB_DATE, QLocale().toString(result.pubDate.toLocalTime(), QLocale::ShortFormat), result.pubDate);
    }

    updateSourcesDisplay(row);
    if (nameChanged)
    {
        updateNameColumns(row);
        updateQualityColumns(row);
        updatePlexColumn(row);
    }
    if (nameChanged || isUserNew)
        updateUserColumn(row);
    updateWarningColumn(row);
}

void SearchJobWidget::updateSourcesDisplay(const int row)
{
    const RowInfo &info = m_rowInfo.at(row);
    const QModelIndex index = m_searchListModel->index(row, SearchSortModel::ENGINE_NAME);

    QStringList sites;
    for (const QString &site : info.sources)
    {
        if (!sites.contains(site))
            sites.append(site);
    }
    const qsizetype otherSites = sites.size() - 1;
    const qsizetype listings = info.sources.size();

    QString display = siteName(info.engine);
    if (otherSites > 0)
        display = tr("%1 +%2").arg(display).arg(otherSites);
    else if (listings > 1)
        display = tr("%1 (%2 uploads)").arg(display).arg(listings);

    m_searchListModel->setData(index, display, Qt::DisplayRole);
    m_searchListModel->setData(index, info.engine, SearchSortModel::UnderlyingDataRole);
    m_searchListModel->setData(index, sites, SearchSortModel::SourcesRole);

    QString tooltip;
    if (listings > 1)
    {
        QStringList lines {tr("Listed %1 times. Downloads use the one with the most seeders.").arg(listings)};
        for (qsizetype i = 0; i < listings; ++i)
            lines.append(tr("%1: %2 seeders").arg(siteName(info.sources[i])).arg(info.sourceSeeds[i]));
        tooltip = lines.join(u'\n');
    }
    m_searchListModel->setData(index, tooltip, Qt::ToolTipRole);
}

void SearchJobWidget::setCell(const int row, const int column, const QString &display, const QVariant &underlying, const QString &tooltip)
{
    const QModelIndex index = m_searchListModel->index(row, column);
    m_searchListModel->setData(index, display, Qt::DisplayRole);
    m_searchListModel->setData(index, underlying, SearchSortModel::UnderlyingDataRole);
    m_searchListModel->setData(index, (tooltip.isEmpty() ? QVariant() : QVariant(tooltip)), Qt::ToolTipRole);
}

void SearchJobWidget::updateQualityColumns(const int row)
{
    const RowInfo &info = m_rowInfo.at(row);
    const ReleaseInfo &release = info.release;
    const auto tip = [&info](const int column) { return info.fromPage.contains(column) ? tr("Read from the torrent's page") : QString(); };
    setCell(row, SearchSortModel::RESOLUTION, resolutionText(release.resolution), release.resolution, tip(SearchSortModel::RESOLUTION));
    setCell(row, SearchSortModel::HDR_FORMAT, release.hdrText, release.hdr, tip(SearchSortModel::HDR_FORMAT));
    setCell(row, SearchSortModel::SOURCE, release.sourceText, release.source, tip(SearchSortModel::SOURCE));
    setCell(row, SearchSortModel::AUDIO, release.audioText, release.audio, tip(SearchSortModel::AUDIO));
    setCell(row, SearchSortModel::CODEC, release.codec, release.codec, tip(SearchSortModel::CODEC));
}

// What the name says it is
void SearchJobWidget::updateNameColumns(const int row)
{
    const ReleaseInfo::Names &names = m_rowInfo.at(row).release.names;
    QString title = names.wholeTitle();
    if (!title.isEmpty())
    {
        // so "Game of Thrones" and "GAME OF THRONES" aren't two
        QString &known = m_titles[normalizeTitle(title)];
        if (known.isEmpty())
            known = title;
        title = known;
    }
    const auto place = [](const int first, const int last) { return first + (std::max(last, first) / 10'000.0); };
    setCell(row, SearchSortModel::TITLE, title, title);
    setCell(row, SearchSortModel::SEASON, names.seasonText(), ((names.season >= 0) ? QVariant(place(names.season, names.lastSeason)) : QVariant()));
    // a whole season has them all
    const bool isPack = (names.season >= 0) && (names.episode < 0);
    setCell(row, SearchSortModel::EPISODE, (isPack ? tr("All", "i.e: all episodes") : names.episodeText())
        , (isPack ? QVariant(0.0) : ((names.episode >= 0) ? QVariant(place(names.episode, names.lastEpisode)) : QVariant())));
    setCell(row, SearchSortModel::YEAR, ((names.year > 0) ? QString::number(names.year) : QString()), ((names.year > 0) ? QVariant(names.year) : QVariant()));
    setCell(row, SearchSortModel::ARTIST, names.artist, names.artist);
}

// Who it's from: the group in its name, and whoever put it on the site
void SearchJobWidget::updateUserColumn(const int row)
{
    const RowInfo &info = m_rowInfo.at(row);
    QStringList users;
    QStringList tip;
    if (const QString group = info.release.names.group; !group.isEmpty())
    {
        users.append(group);
        tip.append(tr("Released by %1").arg(group));
    }
    for (const MoreFrom::Uploader &uploader : info.uploaders)
    {
        if (!users.contains(uploader.name, Qt::CaseInsensitive))
            users.append(uploader.name);
        tip.append(tr("Uploaded to %1 by %2").arg(SearchPluginManager::instance()->pluginFullName(uploader.site), uploader.name));
    }
    QString display = users.mid(0, 2).join(u" \u00B7 "_s);
    if (users.size() > 2)
        display = tr("%1 +%2").arg(display).arg(users.size() - 2);
    setCell(row, SearchSortModel::USER, display, display, tip.join(u'\n'));
    m_searchListModel->setData(m_searchListModel->index(row, SearchSortModel::USER), (users.isEmpty() ? QVariant() : QVariant(users)), SearchSortModel::SourcesRole);
}

bool SearchJobWidget::addUploader(const int row, const MoreFrom::Uploader &uploader)
{
    static const QStringList nobody {u"anonymous"_s, u"anon"_s, u"unknown"_s, u"n/a"_s, u"none"_s, u"guest"_s, u"-"_s};
    if (uploader.name.isEmpty() || nobody.contains(uploader.name, Qt::CaseInsensitive))
        return false;
    QList<MoreFrom::Uploader> &uploaders = m_rowInfo[row].uploaders;
    if (std::ranges::any_of(uploaders, [&uploader](const MoreFrom::Uploader &other) { return other.isSame(uploader); }))
        return false;
    uploaders.append(uploader);
    return true;
}

// Its page is asked, like for pictures. One that wants to check for a robot is only read with "Look up details"
void SearchJobWidget::findUploader(const int row)
{
    const auto *pictures = Pictures::instance();
    for (const QString &page : asConst(m_rowInfo.at(row).pages))
    {
        if (!isWebPage(page) || pictures->isAsking(page) || (pictures->pageState(page) == Pictures::Page::Asks) || (pictures->pageState(page) == Pictures::Page::Failed))
            continue;
        m_uploaderWanted = page;
        sayDetails(tr("Finding out who uploaded it\u2026"), false);
        Pictures::instance()->readPages(&m_uploaderAsk, {page}, true);
        return;
    }
    sayDetails(tr("This site checks for robots first. Look Up Details can find out who uploaded it."), true);
}

// On the line above the results, and in the panel for the ones it's about
void SearchJobWidget::sayDetails(const QString &text, const bool isOver)
{
    m_detailsStatus = text;
    updateResultsCount();
    m_panelTimer->start();
    if (isOver && !text.isEmpty())
    {
        QTimer::singleShot(10s, this, [this, text]
        {
            if (!m_detailsProcess && (m_detailsStatus == text))
                sayDetails({}, true);
        });
    }
}

void SearchJobWidget::uploaderFound(const QString &page)
{
    if (m_uploaderWanted.isEmpty() || (page != m_uploaderWanted))
        return;
    const Pictures::Page state = Pictures::instance()->pageState(page);
    if ((state == Pictures::Page::Unknown) || (state == Pictures::Page::Waiting))
        return;
    m_uploaderWanted.clear();
    Pictures::instance()->readPages(&m_uploaderAsk, {});
    const int row = m_rowsByPage.value(page).value(0, -1);
    const QList<MoreFrom::Uploader> uploaders = (row >= 0) ? m_rowInfo.at(row).uploaders : QList<MoreFrom::Uploader>();
    if (!uploaders.isEmpty())
        sayDetails(tr("Uploaded by %1").arg(uploaders.first().name.toHtmlEscaped()), true);
    else if (state == Pictures::Page::Asks)
        sayDetails(tr("This site checks for robots first. Look Up Details can find out who uploaded it."), true);
    else if (state == Pictures::Page::Failed)
        sayDetails(tr("Its page couldn't be opened"), true);
    else
        sayDetails(tr("Its page doesn't say who uploaded it"), true);
}

QJsonObject SearchJobWidget::comesWith(const int row) const
{
    if ((row < 0) || (row >= m_rowInfo.size()))
        return {};
    QJsonArray uploaders;
    for (const MoreFrom::Uploader &uploader : m_rowInfo.at(row).uploaders)
        uploaders.append(uploader.toJson());
    QJsonObject with;
    if (!uploaders.isEmpty())
        with[u"uploaders"_s] = uploaders;
    return with;
}

// Counted over the rows that the other filters let through, like a spreadsheet does. The most common ones first, seasons,
// episodes and years in their order; blanks last. A long list ends after the first sixty
QList<std::pair<QString, int>> SearchJobWidget::valuesOf(const int column) const
{
    QHash<QString, int> counts;
    for (int row = 0; row < m_searchListModel->rowCount(); ++row)
    {
        if (!m_proxyModel->acceptsRowIgnoringColumn(row, column))
            continue;
        for (const QString &value : SearchSortModel::filterValues(m_searchListModel, row, column))
            ++counts[value];
    }
    const QSet<QString> current = m_proxyModel->columnValueFilter(column);
    for (const QString &value : current)
        counts.insert(value, counts.value(value));

    QList<std::pair<QString, int>> values;
    values.reserve(counts.size());
    for (auto iter = counts.cbegin(); iter != counts.cend(); ++iter)
        values.append({iter.key(), iter.value()});
    const bool isInOrder = (column == SearchSortModel::SEASON) || (column == SearchSortModel::EPISODE) || (column == SearchSortModel::YEAR);
    std::ranges::sort(values, [column, isInOrder, isLess = Utils::Compare::NaturalLessThan<Qt::CaseInsensitive>()](const auto &a, const auto &b)
    {
        if (a.first.isEmpty() != b.first.isEmpty())
            return b.first.isEmpty();
        if (!isInOrder && (a.second != b.second))
            return (a.second > b.second);
        return (column == SearchSortModel::YEAR) ? isLess(b.first, a.first) : isLess(a.first, b.first);
    });
    if (values.size() > MOST_VALUES)
    {
        const QList<std::pair<QString, int>> others = values.mid(MOST_VALUES);
        values.resize(MOST_VALUES);
        for (const auto &value : others)
        {
            if (current.contains(value.first) || value.first.isEmpty())
                values.append(value);
        }
    }
    return values;
}

void SearchJobWidget::lookUpDetails()
{
    QList<int> rows;
    for (const QModelIndex &proxyIndex : m_ui->resultsBrowser->selectionModel()->selectedRows())
        rows.append(m_proxyModel->mapToSource(proxyIndex).row());
    lookUpRows(rows);
}

void SearchJobWidget::lookUpRows(const QList<int> &rows)
{
    if (m_detailsProcess)
        return;

    m_detailsRows.clear();
    QStringList urls;
    for (const int sourceRow : rows)
    {
        const QString url = m_searchListModel->index(sourceRow, SearchSortModel::DESC_LINK).data(SearchSortModel::UnderlyingDataRole).toString();
        if (!url.startsWith(u"http", Qt::CaseInsensitive))
            continue;
        if (!m_detailsRows.contains(url))
        {
            if (urls.size() >= 50)
                break;
            urls.append(url);
        }
        m_detailsRows[url].append(sourceRow);
    }
    if (urls.isEmpty())
    {
        sayDetails(tr("There's no page to look up details on"), true);
        return;
    }

    const QString python = DioExtras::isHelperInstalled()
        ? DioExtras::helperPython().data() : Utils::ForeignApps::pythonInfo().executablePath.data();
    const Path script = SearchPluginManager::engineLocation() / Path(u"dio_details.py"_s);

    m_detailsProcess = new QProcess(this);
    m_detailsProcess->setUnixProcessParameters(QProcess::UnixProcessFlag::CloseFileDescriptors);
    m_detailsProcess->setProgram(python);
    m_detailsProcess->setArguments(QStringList {Utils::ForeignApps::PYTHON_UTF8_MODE_FLAG, script.data()} + urls);
    m_detailsProcess->setWorkingDirectory(SearchPluginManager::engineLocation().data());
    connect(m_detailsProcess, &QProcess::readyReadStandardOutput, this, &SearchJobWidget::readDetailsOutput);
    connect(m_detailsProcess, &QProcess::finished, this, [this]()
    {
        readDetailsOutput();
        m_detailsProcess->deleteLater();
        m_detailsProcess = nullptr;
        const int failed = static_cast<int>(m_detailsFailures.size()) + (m_detailsTotal - m_detailsDone);
        QString text;
        if (m_detailsTotal == 1)
            text = (failed > 0) ? tr("Its page couldn't be opened") : (m_detailsImproved > 0) ? tr("Details added") : tr("Its page has nothing new");
        else if (failed == m_detailsTotal)
            text = tr("None of the %1 pages could be opened").arg(m_detailsTotal);
        else
            text = tr("Details added for %1 of %2").arg(m_detailsImproved).arg(m_detailsTotal) + ((failed > 0) ? tr(", %1 couldn't be opened").arg(failed) : QString());
        sayDetails(text, true);
    });
    connect(m_detailsProcess, &QProcess::errorOccurred, this, [this](const QProcess::ProcessError error)
    {
        if (error == QProcess::FailedToStart)
        {
            m_detailsProcess->deleteLater();
            m_detailsProcess = nullptr;
            sayDetails(tr("The details couldn't be looked up"), true);
        }
    });
    QTimer::singleShot(5min, m_detailsProcess, &QProcess::kill);

    m_detailsTotal = urls.size();
    m_detailsDone = 0;
    m_detailsImproved = 0;
    m_detailsFailures.clear();
    m_detailsBuffer.clear();
    sayProgress();
    m_detailsProcess->start(QIODevice::ReadOnly);
}

void SearchJobWidget::sayProgress()
{
    sayDetails(((m_detailsTotal == 1) ? tr("Looking up details\u2026")
        : tr("Looking up details, %1 of %2\u2026").arg(std::min((m_detailsDone + 1), m_detailsTotal)).arg(m_detailsTotal)), false);
}

void SearchJobWidget::readDetailsOutput()
{
    if (!m_detailsProcess)
        return;
    m_detailsBuffer += m_detailsProcess->readAllStandardOutput();
    qsizetype newline = m_detailsBuffer.indexOf('\n');
    while (newline >= 0)
    {
        const QByteArray line = m_detailsBuffer.left(newline).trimmed();
        m_detailsBuffer.remove(0, newline + 1);
        if (!line.isEmpty())
            applyDetails(QJsonDocument::fromJson(line).object());
        newline = m_detailsBuffer.indexOf('\n');
    }
}

void SearchJobWidget::applyDetails(const QJsonObject &details)
{
    const QString url = details.value(u"url").toString();
    ++m_detailsDone;
    if (!details.value(u"ok").toBool())
    {
        m_detailsFailures.append(u"%1: %2"_s.arg(QUrl(url).host(), details.value(u"error").toString()));
    }
    else
    {
        const QJsonArray pictures = details.value(u"pictures").toArray();
        Pictures::instance()->setPage(url, pictures);
        bool improved = !pictures.isEmpty();
        for (const int row : m_detailsRows.value(url))
            improved = addDetails(row, details, url) || improved;
        if (improved)
            ++m_detailsImproved;
    }
    if (m_detailsProcess)
        sayProgress();
}

bool SearchJobWidget::addDetails(const int row, const QJsonObject &details, const QString &page)
{
    if ((row < 0) || (row >= m_rowInfo.size()))
        return false;

    RowInfo &info = m_rowInfo[row];
    ReleaseInfo &release = info.release;
    bool improved = false;
    // only ever add to what the name says
    if (details.value(u"hdr").toInt() > release.hdr)
    {
        release.hdr = details.value(u"hdr").toInt();
        release.hdrText = details.value(u"hdrText").toString();
        info.fromPage.insert(SearchSortModel::HDR_FORMAT);
        improved = true;
    }
    if (details.value(u"audio").toInt() > release.audio)
    {
        release.audio = details.value(u"audio").toInt();
        release.audioText = details.value(u"audioText").toString();
        info.fromPage.insert(SearchSortModel::AUDIO);
        improved = true;
    }
    if ((release.resolution == 0) && (details.value(u"resolution").toInt() > 0))
    {
        release.resolution = details.value(u"resolution").toInt();
        info.fromPage.insert(SearchSortModel::RESOLUTION);
        improved = true;
    }
    if ((release.source < 0) && details.contains(u"source"))
    {
        release.source = details.value(u"source").toInt();
        release.sourceText = details.value(u"sourceText").toString();
        info.fromPage.insert(SearchSortModel::SOURCE);
        improved = true;
    }
    if (release.codec.isEmpty() && details.contains(u"codec"))
    {
        release.codec = details.value(u"codec").toString();
        info.fromPage.insert(SearchSortModel::CODEC);
        improved = true;
    }
    if (addUploader(row, {.name = details.value(u"uploader").toString(), .page = details.value(u"uploaderUrl").toString(), .site = info.siteOfPage.value(page)}))
        updateUserColumn(row);
    if (improved)
    {
        updateQualityColumns(row);
        updateWarningColumn(row);
        updatePlexColumn(row);
    }
    return improved;
}

void SearchJobWidget::stopDetailsLookup()
{
    if (!m_detailsProcess)
        return;
    m_detailsProcess->disconnect(this);
    m_detailsProcess->kill();
    m_detailsProcess->deleteLater();
    m_detailsProcess = nullptr;
    m_detailsRows.clear();
    m_detailsStatus.clear();
}

void SearchJobWidget::checkSameNameSizes(const int row)
{
    // Fakes copy the names of popular releases: flag listings that share a name but not a size
    RowInfo &info = m_rowInfo[row];
    if ((info.size <= 0) || (info.normName.size() < MIN_MERGE_NAME_LENGTH))
        return;
    // ... which a plain "Big Buck Bunny" isn't: it can be anything, of any size
    const ReleaseInfo &release = info.release;
    const bool saysWhichOne = (release.resolution > 0) || (release.source >= 0) || !release.codec.isEmpty();
    if ((release.names.kind == ReleaseInfo::Kind::Other) || ((release.names.kind == ReleaseInfo::Kind::Video) && !saysWhichOne))
        return;
    for (const int other : m_rowsByNameKey.value(info.normName.left(NAME_KEY_LENGTH)))
    {
        if (other == row)
            continue;
        RowInfo &otherInfo = m_rowInfo[other];
        if ((otherInfo.normName != info.normName) || (otherInfo.size <= 0) || sizesClose(otherInfo.size, info.size, 0.08))
            continue;
        // once is enough, however many of them there are
        const auto warn = [](RowInfo &one, const RowInfo &another)
        {
            if (!one.extraWarnings.isEmpty())
                return false;
            one.extraWarnings.append(tr("Same name, very different size (this one %1, another %2)")
                .arg(Utils::Misc::friendlyUnit(one.size), Utils::Misc::friendlyUnit(another.size)));
            return true;
        };
        warn(info, otherInfo);
        if (warn(otherInfo, info))
            updateWarningColumn(other);
    }
}

void SearchJobWidget::updateWarningColumn(const int row)
{
    const RowInfo &info = m_rowInfo.at(row);
    const QStringList warnings = info.release.warnings(info.size) + info.extraWarnings;
    QString display;
    if (!warnings.isEmpty())
        display = (warnings.size() > 1) ? tr("%1 (+%2 more)").arg(warnings.first()).arg(warnings.size() - 1) : warnings.first();
    setCell(row, SearchSortModel::WARNING, display, static_cast<int>(warnings.size()), warnings.join(u'\n'));
    m_searchListModel->setData(m_searchListModel->index(row, SearchSortModel::NAME)
        , (warnings.isEmpty() ? QVariant() : QVariant(UIThemeManager::instance()->getIcon(u"dialog-warning"_s))), Qt::DecorationRole);
}

void SearchJobWidget::updatePlexColumn(const int row)
{
    const RowInfo &info = m_rowInfo.at(row);
    const QString name = m_searchListModel->index(row, SearchSortModel::NAME).data(SearchSortModel::UnderlyingDataRole).toString();
    const PlexLibrary::Match match = PlexLibrary::instance()->lookup(name, info.release);
    setCell(row, SearchSortModel::IN_PLEX, match.text, match.rank, match.tooltip);
    const QModelIndex index = m_searchListModel->index(row, SearchSortModel::IN_PLEX);
    // already in qBittorrent: a down arrow instead of the word "Downloading"
    m_searchListModel->setData(index, (match.downloading ? QVariant(UIThemeManager::instance()->getIcon(u"downloading"_s)) : QVariant()), Qt::DecorationRole);
    m_searchListModel->setData(index, (match.filterValue.isEmpty() ? QVariant() : QVariant(match.filterValue)), SearchSortModel::FilterValueRole);
    m_searchListModel->setData(index, (match.phrase.isEmpty() ? QVariant() : QVariant(match.phrase)), PhraseRole);
}

void SearchJobWidget::updateAllPlexColumns()
{
    for (int row = 0; row < m_rowInfo.size(); ++row)
        updatePlexColumn(row);
}

void SearchJobWidget::placeQualityColumns()
{
    // The first time these columns exist: put them after Leechers, with sensible widths
    const QString placedKey = u"Search/Dio/QualityColumnsPlaced"_s;
    auto *storage = SettingsStorage::instance();
    if (storage->loadValue<bool>(placedKey))
        return;

    QHeaderView *headerView = header();
    int target = headerView->visualIndex(SearchSortModel::LEECHES) + 1;
    const QList<std::pair<int, int>> columns
    {
        {SearchSortModel::RESOLUTION, 80}, {SearchSortModel::HDR_FORMAT, 90}, {SearchSortModel::SOURCE, 80},
        {SearchSortModel::AUDIO, 110}, {SearchSortModel::IN_PLEX, 70}, {SearchSortModel::WARNING, 220}
    };
    for (const auto &[column, width] : columns)
    {
        m_ui->resultsBrowser->setColumnHidden(column, false);
        headerView->moveSection(headerView->visualIndex(column), target++);
        m_ui->resultsBrowser->setColumnWidth(column, width);
    }
    m_ui->resultsBrowser->setColumnHidden(SearchSortModel::CODEC, true);
    m_ui->resultsBrowser->setColumnWidth(SearchSortModel::CODEC, 70);

    storage->storeValue(placedKey, true);
    saveSettings();
}

// The same for what the name says: right after it, with the ones that are only sometimes useful hidden
void SearchJobWidget::placeNameColumns()
{
    const QString placedKey = u"Search/Dio/NameColumnsPlaced"_s;
    auto *storage = SettingsStorage::instance();
    if (storage->loadValue<bool>(placedKey))
        return;

    QHeaderView *headerView = header();
    int target = headerView->visualIndex(SearchSortModel::NAME) + 1;
    const QList<std::tuple<int, int, bool>> columns
    {
        {SearchSortModel::TITLE, 170, true}, {SearchSortModel::SEASON, 60, true}, {SearchSortModel::EPISODE, 64, true},
        {SearchSortModel::USER, 130, true}, {SearchSortModel::YEAR, 56, false}, {SearchSortModel::ARTIST, 140, false}
    };
    for (const auto &[column, width, isShown] : columns)
    {
        m_ui->resultsBrowser->setColumnHidden(column, false);
        headerView->moveSection(headerView->visualIndex(column), target++);
        m_ui->resultsBrowser->setColumnWidth(column, width);
        m_ui->resultsBrowser->setColumnHidden(column, !isShown);
    }

    storage->storeValue(placedKey, true);
    saveSettings();
}

void SearchJobWidget::onEngineStatuses(const QList<SearchEngineStatus> &statuses)
{
    const auto rank = [](const QString &state) { return (state == u"ok") ? 4 : (state == u"empty") ? 3 : (state == u"asks") ? 2 : 1; };
    for (const SearchEngineStatus &status : statuses)
    {
        const auto it = m_siteStatus.find(status.plugin);
        if (it == m_siteStatus.end())
            m_siteStatus.insert(status.plugin, status);
        else if (rank(status.state) > rank(it->state))
            *it = status;
    }
    if (m_status == Status::Ongoing)
        updateSiteStatus(false);
}

void SearchJobWidget::updateSiteStatus(const bool searchFinished)
{
    QStringList failedNames;
    QStringList details;
    QStringList newlyFailed;
    QStringList asking;
    bool anyBlocked = false;

    // how many searches in a row each site has failed, to suggest turning off dead ones
    auto *storage = SettingsStorage::instance();
    const QString streakKey = u"Search/Dio/SiteFailStreak"_s;
    QVariantMap streaks = storage->loadValue<QVariantMap>(streakKey);
    m_turnOffCandidates.clear();
    QStringList turnOffNames;

    for (const SearchEngineStatus &status : asConst(m_siteStatus))
    {
        const bool failed = (status.state != u"ok") && (status.state != u"empty");
        if (searchFinished && !m_siteStatusCounted)
            streaks[status.plugin] = failed ? (streaks.value(status.plugin).toInt() + 1) : 0;
        if (!failed)
            continue;
        if (status.state == u"asks")
        {
            asking.append(status.name);
            details.append(tr("%1 (wants to see a person first)").arg(status.name));
            continue;
        }

        QString reason;
        if (status.state == u"blocked")
        {
            reason = tr("blocked by Cloudflare");
            anyBlocked = true;
        }
        else if (status.state == u"down")
        {
            reason = tr("site down or not answering");
        }
        else
        {
            reason = status.message.isEmpty() ? tr("error") : tr("error: %1").arg(status.message.left(90));
        }
        failedNames.append(status.name);
        details.append(u"%1 (%2)"_s.arg(status.name, reason));

        const int streak = streaks.value(status.plugin).toInt();
        if (streak <= 1)
            newlyFailed.append(status.name);
        if (streak >= 5)
        {
            m_turnOffCandidates.append(status.plugin);
            turnOffNames.append(status.name);
        }
    }
    if (searchFinished && !m_siteStatusCounted)
    {
        storage->storeValue(streakKey, streaks);
        m_siteStatusCounted = true;
    }

    m_askButton->setVisible(searchFinished && !asking.isEmpty());
    if (failedNames.isEmpty() && asking.isEmpty())
    {
        m_siteStatusBar->hide();
        return;
    }

    QString text = failedNames.isEmpty() ? QString() : (failedNames.size() == 1) ? tr("%1 didn\u2019t answer.").arg(failedNames.first())
        : tr("%1 sites didn\u2019t answer: %2.").arg(failedNames.size()).arg(failedNames.join(u", "_s));
    if (!turnOffNames.isEmpty() && (turnOffNames.size() == failedNames.size()))
        text = tr("%1 hasn\u2019t answered for a while.").arg(turnOffNames.join(u", "_s));
    else if (!turnOffNames.isEmpty())
        text += u' ' + tr("%1 hasn\u2019t for a while.").arg(turnOffNames.join(u", "_s));
    if (!asking.isEmpty())
    {
        text += (text.isEmpty() ? QString() : u" "_s) + ((asking.size() == 1) ? tr("%1 wants to see a person first. Open it in Chrome once, then try again.").arg(asking.first())
            : tr("%1 want to see a person first. Open them in Chrome once, then try again.").arg(asking.join(u", "_s)));
    }
    m_siteStatusLabel->setText(text);
    m_siteStatusBar->setToolTip(details.join(u'\n'));
    m_retrySitesButton->setVisible(searchFinished && !m_retrying);
    m_cloudflareButton->setVisible(searchFinished && anyBlocked);
    m_cloudflareButton->setText(DioExtras::isHelperInstalled() ? tr("Get Past Cloudflare and Try Again") : tr("Set Up Cloudflare Helper\u2026"));
    m_turnOffButton->setVisible(!turnOffNames.isEmpty());
    m_turnOffButton->setText(tr("Turn Off %1").arg(turnOffNames.join(u", "_s)));
    m_turnOffButton->setProperty("names", turnOffNames.join(u", "_s));
    m_siteStatusBar->show();

    // A notification only when a site that was working stops; ongoing failures stay in the tab
    if (searchFinished && !m_retrying && !newlyFailed.isEmpty())
    {
        app()->desktopIntegration()->showNotification(tr("Search: %1").arg(m_searchPattern)
            , tr("%1 didn't return results. The search tab has the details and a retry button.").arg(newlyFailed.join(u", "_s)));
    }
}

void SearchJobWidget::retryFailedSites()
{
    QStringList failed;
    for (const SearchEngineStatus &status : asConst(m_siteStatus))
    {
        if ((status.state != u"ok") && (status.state != u"empty"))
            failed.append(status.plugin);
    }
    if (failed.isEmpty() || m_queries.isEmpty() || !m_searchHandlers.isEmpty())
        return;

    // the same searches, only on the sites that failed; results join the ones already here
    m_plugins = failed;
    m_pendingQueries = m_queries;
    m_failedSearches = 0;
    m_searchCancelled = false;
    m_retrying = true;
    m_siteStatusBar->hide();
    setStatus(Status::Ongoing);
    startPendingSearches();
    if (m_searchHandlers.isEmpty())
        setStatus(m_noSearchResults ? Status::NoResults : Status::Finished);
}

QString SearchJobWidget::category() const
{
    return m_category;
}

QStringList SearchJobWidget::plugins() const
{
    return m_askedPlugins;
}

// The same as the panel under the list, for the phone. Which film or album it is gets looked up now
QJsonObject SearchJobWidget::phoneAbout(const int row, const QString &name)
{
    const auto nameOf = [this](const int row) { return m_searchListModel->index(row, SearchSortModel::NAME).data().toString(); };
    if ((row < 0) || (row >= m_rowInfo.size()) || (nameOf(row) != name))
        return {{u"ok"_s, false}, {u"why"_s, tr("The results changed. Try again")}};
    if (!isPrivateSite(m_rowInfo.at(row).engine))
    {
        const int like = rowThatKnows(row);
        if (const BitTorrent::TorrentID title = Titles::idOf(m_rowInfo.at(like).release); title.isValid() && !Titles::instance()->isKnown(title))
            Titles::instance()->wantResult(nameOf(like), m_rowInfo.at(like).release);
    }
    return PhoneAbout::of(aboutOf(row));
}

// What's in one of the results, for the phone
QJsonObject SearchJobWidget::phoneFiles(const int row)
{
    if ((row < 0) || (row >= m_rowInfo.size()))
        return {{u"ok"_s, false}, {u"why"_s, tr("That changed. Try again")}};
    const ResultStills::Wish wish = filesOf(row);
    auto *contents = Contents::instance();
    if (contents->state(wish) == Contents::State::Unknown)
        contents->want(wish);
    const Contents::State state = contents->state(wish);
    QJsonArray files;
    for (const Contents::File &file : contents->files(wish))
        files.append(QJsonArray {file.path, file.size});
    return {{u"ok"_s, true}, {u"state"_s, ((state == Contents::State::Known) ? u"known"_s : (state == Contents::State::Failed) ? u"failed"_s : u"looking"_s)}
        , {u"text"_s, contents->message(wish)}, {u"files"_s, files}};
}

QJsonObject SearchJobWidget::phoneState(const int limit)
{
    // the phone looks at this tab, whether or not it's open here
    m_phoneAsked.start();
    m_phoneRows = limit;
    readPagesSoon();

    QJsonArray rows;
    const auto *stills = ResultStills::instance();
    const int shown = m_proxyModel->rowCount();
    for (int i = 0; i < std::min(shown, limit); ++i)
    {
        const auto cell = [this, i](const int column, const int role = Qt::DisplayRole)
        {
            return m_proxyModel->index(i, column).data(role);
        };
        const QString page = cell(SearchSortModel::DESC_LINK).toString();
        QJsonArray quality;
        for (const int column : {SearchSortModel::RESOLUTION, SearchSortModel::HDR_FORMAT, SearchSortModel::SOURCE, SearchSortModel::AUDIO, SearchSortModel::CODEC})
        {
            if (const QString text = cell(column).toString(); !text.isEmpty())
                quality.append(text);
        }
        const int sourceRow = m_proxyModel->mapToSource(m_proxyModel->index(i, 0)).row();
        const QStringList pages = m_rowInfo.at(sourceRow).pages;
        const bool isAsking = std::ranges::any_of(pages, [](const QString &p) { return Pictures::instance()->pageState(p) == Pictures::Page::Asks; });
        QJsonArray more;
        for (const auto &choice : moreOf(sourceRow))
            more.append(choice.first);
        for (const MoreFrom::Who &who : peopleOf(sourceRow))
            more.append(who.label());
        rows.append(QJsonObject {
            {u"user"_s, cell(SearchSortModel::USER).toString()},
            {u"more"_s, more},
            {u"new"_s, cell(SearchSortModel::NAME, FreshRole).toBool()},
            {u"row"_s, sourceRow},
            {u"pics"_s, PhonePictures::instance()->list(picturesOrArt(sourceRow))},
            {u"art"_s, picturesOf(sourceRow).isEmpty()},        // what's there is the film's artwork, which the page also gets with everything else about it
            {u"asks"_s, isAsking},
            {u"looking"_s, (m_detailsProcess && m_detailsRows.contains(page))},
            {u"making"_s, ((stills->state(pages.value(0)) == ResultStills::State::Working) ? stills->message(pages.value(0)) : QString())},
            {u"hint"_s, pictureHint(sourceRow)},
            {u"play"_s, canSample(sourceRow)},
            {u"music"_s, (PictureRow::kindOf(cell(SearchSortModel::NAME).toString()) == PictureRow::Kind::Music)},
            {u"name"_s, cell(SearchSortModel::NAME).toString()},
            {u"size"_s, cell(SearchSortModel::SIZE).toString()},
            {u"seeds"_s, cell(SearchSortModel::SEEDS, SearchSortModel::UnderlyingDataRole).toInt()},
            {u"leeches"_s, cell(SearchSortModel::LEECHES, SearchSortModel::UnderlyingDataRole).toInt()},
            {u"site"_s, cell(SearchSortModel::ENGINE_NAME).toString()},
            {u"date"_s, cell(SearchSortModel::PUB_DATE, SearchSortModel::UnderlyingDataRole).toDateTime().toString(Qt::ISODate)},
            {u"quality"_s, quality},
            {u"have"_s, cell(SearchSortModel::IN_PLEX, PhraseRole).toString()},
            {u"warning"_s, cell(SearchSortModel::WARNING, Qt::ToolTipRole).toString()},
            {u"page"_s, (page.startsWith(u"http") ? page : QString())},
            {u"added"_s, m_phoneAdded.value(cell(SearchSortModel::DL_LINK).toString())},
            {u"way"_s, !m_rowInfo.at(sourceRow).isLinkMissing},
            {u"link"_s, (cell(SearchSortModel::DL_LINK).toString().startsWith(u"http") ? cell(SearchSortModel::DL_LINK).toString() : QString())},
            {u"bytes"_s, m_rowInfo.at(sourceRow).size},
            {u"mine"_s, inSession(m_rowInfo.at(sourceRow).infoHash)}
        });
    }

    // what each column can be limited to, counted over what the other filters let through
    QJsonArray columns;
    for (const int column : VALUE_COLUMNS)
    {
        const QSet<QString> current = m_proxyModel->columnValueFilter(column);
        QJsonArray list;
        for (const auto &[value, count] : valuesOf(column))
            list.append(QJsonArray {value, count, current.contains(value)});
        columns.append(QJsonObject {{u"id"_s, column}, {u"name"_s, m_columnTitles.value(column)}, {u"values"_s, list}});
    }

    QJsonArray sort;
    for (const SearchSortModel::SortKey &key : m_proxyModel->sortKeys())
        sort.append(QJsonArray {key.column, (key.order == Qt::DescendingOrder)});
    QJsonArray sortColumns;
    for (int i = 0; i < SearchSortModel::NB_SEARCH_COLUMNS; ++i)
    {
        if ((i != SearchSortModel::DL_LINK) && (i != SearchSortModel::DESC_LINK) && (i != SearchSortModel::ENGINE_URL))
            sortColumns.append(QJsonArray {i, m_columnTitles.value(i), isTextColumn(i)});
    }

    // the sites this search goes without, and whether that's for you to answer
    QJsonArray missing;
    for (const SearchEngineStatus &status : asConst(m_siteStatus))
    {
        if ((status.state != u"ok") && (status.state != u"empty"))
            missing.append(QJsonArray {status.name, status.state});
    }

    // Who the only torrent of a page is from, or whose list this is: with a button to follow them
    QJsonArray from;
    const auto addWho = [&from](const MoreFrom::Who &who, const QString &detail)
    {
        from.append(QJsonObject {{u"name"_s, who.more.user}, {u"detail"_s, detail}, {u"on"_s, who.isFollowed()}, {u"label"_s, who.label()}});
    };
    const Following::Page *followed = m_isFollowed ? Following::instance()->page(m_id) : nullptr;
    if (!m_listAddress.isEmpty() && (m_rowInfo.size() == 1))
    {
        for (const MoreFrom::Who &who : peopleOf(0))
            addWho(who, (who.more.site.isEmpty() ? tr("Release group") : tr("Uploader on %1").arg(SearchPluginManager::instance()->pluginFullName(who.more.site))));
    }

    return {
        {u"ok"_s, true},
        {u"id"_s, m_id},
        {u"pattern"_s, (followed ? followed->user : m_searchPattern)},
        {u"busy"_s, ((m_status == Status::Ongoing) || (followed && followed->isLooking))},
        {u"from"_s, from},
        {u"followed"_s, (followed ? QJsonObject {{u"looked"_s, followed->looked}, {u"fresh"_s, followed->fresh.size()}, {u"count"_s, followed->count}} : QJsonObject())},
        {u"status"_s, statusText(m_status)},
        {u"total"_s, m_searchListModel->rowCount()},
        {u"shown"_s, shown},
        {u"queries"_s, QJsonArray::fromStringList(m_queries)},
        {u"rows"_s, rows},
        {u"filters"_s, QJsonArray::fromStringList(searchFilterRows())},
        {u"all"_s, searchFiltersMatchAll()},
        {u"names"_s, m_proxyModel->isNameFilterEnabled()},
        {u"columns"_s, columns},
        {u"sort"_s, sort},
        {u"sortColumns"_s, sortColumns},
        {u"list"_s, m_listAddress},
        {u"wants"_s, QJsonArray::fromStringList(m_wantedPages.first(std::min<qsizetype>(m_wantedPages.size(), 24)))},
        {u"left"_s, static_cast<int>(m_wantedPages.size())},
        {u"trouble"_s, (m_siteStatusBar->isHidden() ? QString() : m_siteStatusLabel->text())},
        {u"missing"_s, missing}
    };
}

QJsonObject SearchJobWidget::phoneAct(const QString &what, const QJsonObject &request)
{
    const auto done = []() { return QJsonObject {{u"ok"_s, true}}; };
    const auto no = [](const QString &why) { return QJsonObject {{u"ok"_s, false}, {u"why"_s, why}}; };

    if (what == u"filter")
    {
        QStringList rows;
        for (const QJsonValue &row : request[u"rows"_s].toArray())
            rows.append(row.toString());
        setSearchFilters(rows, request[u"all"_s].toBool(true));
        return done();
    }
    if (what == u"names")
    {
        const int mode = static_cast<int>(request[u"on"_s].toBool() ? NameFilteringMode::OnlyNames : NameFilteringMode::Everywhere);
        m_ui->filterMode->setCurrentIndex(m_ui->filterMode->findData(mode));
        return done();
    }
    if (what == u"values")
    {
        const int column = request[u"column"_s].toInt(-1);
        if ((column < 0) || (column >= SearchSortModel::NB_SEARCH_COLUMNS))
            return no(tr("Unknown"));
        QSet<QString> values;
        for (const QJsonValue &value : request[u"values"_s].toArray())
            values.insert(value.toString());
        m_proxyModel->setColumnValueFilter(column, values);
        updateColumnFilterTitles();
        updateResultsCount();
        return done();
    }
    if (what == u"clear")
    {
        setSearchFilters({}, true);
        m_proxyModel->clearColumnValueFilters();
        updateColumnFilterTitles();
        updateResultsCount();
        return done();
    }
    if (what == u"sort")
    {
        QStringList keys;
        for (const QJsonValue &value : request[u"keys"_s].toArray())
        {
            const QJsonArray key = value.toArray();
            keys.append(u"%1:%2"_s.arg(key.at(0).toInt(-1)).arg(key.at(1).toBool() ? u'd' : u'a'));
        }
        applySortKeys(SearchSortModel::sortKeysFromString(keys.join(u',')));
        return done();
    }
    if (what == u"retry")
    {
        retryFailedSites();
        return done();
    }
    // the list may have been read again since the phone saw it, so the name has to fit too
    const QModelIndex index = m_searchListModel->index(request[u"row"_s].toInt(-1), SearchSortModel::NAME);
    const bool isThere = index.isValid() && (index.data().toString() == request[u"name"_s].toString());
    if ((what == u"look") || (what == u"stills") || (what == u"sample"))
    {
        if (!isThere)
            return no(tr("The results changed. Try again"));
        if (what == u"look")
        {
            if (m_detailsProcess)
                return no(tr("Other pages are still being read. Try again in a moment"));
            lookUpRows({index.row()});
            return m_detailsProcess ? done() : no(tr("This site has no page to read"));
        }
        if (!Sample::isPossible())
            return no(tr("Samples need ffmpeg on your computer"));
        if (what == u"stills")
        {
            makeStills(index.row());
            return done();
        }
        Sample *sample = openSample(index.row());
        sample->setForPhone(true);
        sample->play();
        return PhonePictures::instance()->keep(sample);
    }
    if (what == u"get")
    {
        if (!isThere)
            return no(tr("The results changed. Try again"));
        const QString link = index.siblingAtColumn(SearchSortModel::DL_LINK).data().toString();
        const QString engine = index.siblingAtColumn(SearchSortModel::ENGINE_NAME).data(SearchSortModel::UnderlyingDataRole).toString();
        if (link.isEmpty())
            return no(tr("This result has no download link"));
        // the browser fetched it: only there it's signed in
        const QByteArray file = QByteArray::fromBase64(request[u"file"_s].toString().toLatin1());
        // nobody is at the computer to answer a dialog
        const QString page = bestPage(index.row());
        const auto add = [this, link, page, with = comesWith(index.row()), phone = request[u"phone"_s].toString()](const QString &source)
        {
            Pictures::instance()->comesFrom(source, page, with);
            if (auto *control = PhoneControl::instance())
                control->forPhone(source, phone);
            m_phoneAdded[link] = app()->addTorrentManager()->addTorrent(source, {}, AddTorrentOption::SkipDialog)
                ? u"added"_s : tr("It couldn't be added. It may already be in the list");
        };
        const auto elsewhere = [this, link, add, wish = twinWish(index.row())](const QString &why)
        {
            m_phoneAdded[link] = u"adding"_s;
            getElsewhere(wish, [this, link, add, why](const TwinFinder::Twin &twin)
            {
                if (twin.isSame)
                    add(twin.link);
                else
                    m_phoneAdded[link] = why.isEmpty() ? tr("Its site didn't hand over the torrent, and no other one has the same") : why;
            });
        };
        if (link.startsWith(u"magnet:", Qt::CaseInsensitive))
        {
            add(link);
        }
        else if (file.isEmpty() && (m_rowInfo.at(index.row()).isLinkMissing || request[u"twin"_s].toBool()))
        {
            elsewhere({});
        }
        else if (!file.isEmpty())
        {
            if (!BitTorrent::TorrentDescriptor::load(file))
                return no(tr("The site didn't hand over the torrent"));
            QTemporaryFile kept {(Utils::Fs::tempPath() / Path(u"sharewright-XXXXXX.torrent"_s)).toString()};
            kept.setAutoRemove(false);
            if (!kept.open() || (kept.write(file) != file.size()))
                return no(tr("The torrent file couldn't be kept"));
            kept.close();
            QTimer::singleShot(60s, qApp, [name = kept.fileName()] { QFile::remove(name); });      // it has been read by then
            add(kept.fileName());
        }
        else
        {
            m_phoneAdded[link] = u"adding"_s;
            SearchDownloadHandler *handler = SearchPluginManager::instance()->downloadTorrent(engine, link);
            connect(handler, &SearchDownloadHandler::picturesFound, Pictures::instance()
                , [page](const QJsonArray &pictures) { Pictures::instance()->setPage(page, pictures); });
            connect(handler, &SearchDownloadHandler::downloadFinished, this
                , [handler, add, elsewhere](const QString &source, const QString &errorMessage)
            {
                if (source.isEmpty())
                    elsewhere(errorMessage.trimmed().left(160));
                else
                    add(source);
                handler->deleteLater();
            });
        }
        if (const QModelIndex shown = m_proxyModel->mapFromSource(index); shown.isValid())
            setRowVisited(shown.row());
        const QString result = m_phoneAdded.value(link);
        return ((result == u"added") || (result == u"adding")) ? done() : no(result);
    }
    return no(tr("Unknown"));
}

void SearchJobWidget::setSearchFilters(const QStringList &rows, const bool matchAll)
{
    m_resultsFilterBuilder->setRows(rows, matchAll);
}

QStringList SearchJobWidget::searchFilterRows() const
{
    return m_resultsFilterBuilder->serializedRows();
}

bool SearchJobWidget::searchFiltersMatchAll() const
{
    return m_resultsFilterBuilder->matchAll();
}

QStringList SearchJobWidget::filterWords() const
{
    return m_resultsFilterBuilder->requiredWords();
}

void SearchJobWidget::clearResults()
{
    stopDetailsLookup();
    forgetPictures();
    if (m_window)
        m_window->close();
    m_pictureList->clear();
    m_searchListModel->removeRows(0, m_searchListModel->rowCount());
    m_rowsByPage.clear();
    m_rowInfo.clear();
    m_rowByHash.clear();
    m_rowsByNameKey.clear();
    m_filmRows.clear();
    m_titles.clear();
    m_artAsked.clear();
    m_mergedCount = 0;
}

void SearchJobWidget::keyPressEvent(QKeyEvent *event)
{
    switch (event->key())
    {
    case Qt::Key_Enter:
    case Qt::Key_Return:
        downloadTorrents();
        break;
    default:
        QWidget::keyPressEvent(event);
    }
}

// ---- Pictures and samples

void SearchJobWidget::createPictures()
{
    QTreeView *list = m_ui->resultsBrowser;
    const auto rowOf = [this](const QModelIndex &index) { return m_proxyModel->mapToSource(index).row(); };
    m_pictureList = new PictureList(list, SearchSortModel::NAME, [this, rowOf](const QModelIndex &index)
    {
        const int row = rowOf(index);
        return PictureList::Entry {.key = QString::number(row), .pictures = picturesOrArt(row)};
    });
    m_pictureList->setHint([this, rowOf](const QModelIndex &index) { return pictureHint(rowOf(index)); });
    list->setItemDelegate(new ResultDelegate(m_pictureList, this));
    list->setUniformRowHeights(true);
    list->installEventFilter(this);
    // the first time there's a picture in front of the name
    if (SettingValue<bool> isPlaced {u"Search/Dio/PicturesPlaced"_s}; !isPlaced.get(false))
    {
        header()->resizeSection(SearchSortModel::NAME, std::max(420, (header()->sectionSize(SearchSortModel::NAME) + PictureRow::BOX.width() + 16)));
        isPlaced = true;
    }

    m_viewer = new PicturePane(PicturePane::Place::Gallery, this);
    m_viewer->hide();
    connectPane(m_viewer);
    connect(m_viewer, &QWidget::customContextMenuRequested, this, [this](const QPoint &at)
    {
        QContextMenuEvent event {QContextMenuEvent::Mouse, at, m_viewer->mapToGlobal(at)};
        contextMenuEvent(&event);
    });

    m_splitter = new QSplitter(Qt::Vertical, this);
    m_splitter->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_splitter->setFrameShape(QFrame::NoFrame);
    delete m_ui->verticalLayout->replaceWidget(list, m_splitter);
    m_ui->verticalLayout->setStretchFactor(m_splitter, 1);
    m_splitter->addWidget(list);
    m_panel = new ResultPanel(m_splitter);
    m_splitter->addWidget(m_panel);
    m_splitter->setChildrenCollapsible(false);
    m_splitter->setStretchFactor(0, 1);
    m_splitter->setStretchFactor(1, 0);
    connect(m_splitter, &QSplitter::splitterMoved, m_panel, &ResultPanel::rememberHeight);
    connect(m_panel, &ResultPanel::openChanged, this, [this](const bool isOpen)
    {
        updatePanel();
        emit panelShown(isOpen);
    });
    connect(m_panel, &ResultPanel::turnedTo, this, &SearchJobWidget::updatePanel);

    const AboutPanel *about = m_panel->about();
    connect(about, &AboutPanel::downloadRequested, this, [this] { downloadTorrent(shownIndex()); });
    connect(about, &AboutPanel::sampleRequested, this, [this] { playSample(); });
    connect(about, &AboutPanel::stillsRequested, this, [this] { makeStills(currentRow()); });
    connect(about, &AboutPanel::lookUpRequested, this, [this] { lookUpRows({currentRow()}); });
    connect(about, &AboutPanel::pageRequested, this, &SearchJobWidget::openPageOfCurrent);
    connect(about, &AboutPanel::pictureRequested, this, &SearchJobWidget::showLarge);
    connect(about, &AboutPanel::pictureTurned, this, [this](const int picture)
    {
        if (const int row = currentRow(); (row >= 0) && (picture >= 0))
            m_pictureList->setCurrent(QString::number(row), picture);
    });
    connect(about, &AboutPanel::moreRequested, this, &SearchJobWidget::moreRequested);
    connect(about, &AboutPanel::lookRequested, this, &SearchJobWidget::lookRequested);
    connect(m_panel->files(), &FileTree::askRequested, this, [this] { findFiles(currentRow()); });
    connect(m_panel->files(), &FileTree::playRequested, this, &SearchJobWidget::playSample);

    const auto choose = [this, rowOf](const QModelIndex &index, const int picture)
    {
        QItemSelectionModel *selection = m_ui->resultsBrowser->selectionModel();
        selection->setCurrentIndex(index, (selection->isRowSelected(index.row(), index.parent()) ? QItemSelectionModel::NoUpdate
            : (QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows)));
        m_pictureList->setCurrent(QString::number(rowOf(index)), picture);
    };
    // the panel under the list turns to it. Without the panel it opens large
    connect(m_pictureList, &PictureList::opened, this, [this, choose](const QModelIndex &index, const int picture)
    {
        choose(index, picture);
        if (!m_panel->about()->isVisible())
            return showLarge(picture);
        updatePanel();
        m_panel->about()->showPicture(picture);
    });
    connect(m_pictureList, &PictureList::enlarged, this, [this, choose](const QModelIndex &index, const int picture)
    {
        choose(index, picture);
        showLarge(picture);
    });
    connect(list->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this]
    {
        updatePanel();
        emit selectionChanged();
    });
    connect(list->selectionModel(), &QItemSelectionModel::currentChanged, this, [this]
    {
        updatePanel();
        readPagesSoon();
    });
    // what comes in while the search goes on
    m_panelTimer = new QTimer(this);
    m_panelTimer->setSingleShot(true);
    m_panelTimer->setInterval(120ms);
    connect(m_panelTimer, &QTimer::timeout, this, &SearchJobWidget::updatePanel);
    connect(m_searchListModel, &QAbstractItemModel::dataChanged, this, [this](const QModelIndex &from, const QModelIndex &to)
    {
        if (const int row = currentRow(); (row >= from.row()) && (row <= to.row()))
            m_panelTimer->start();
    });
    connect(m_searchListModel, &QAbstractItemModel::rowsRemoved, m_panelTimer, qOverload<>(&QTimer::start));

    m_filesTimer = new QTimer(this);
    m_filesTimer->setSingleShot(true);
    m_filesTimer->setInterval(600);
    connect(m_filesTimer, &QTimer::timeout, this, [this]
    {
        if (isVisible() && m_panel->isOpen())
            findFiles(currentRow());
    });
    connect(Contents::instance(), &Contents::changed, this, [this]
    {
        if (isVisible())
            updatePanel();
    });

    // which film or album it is, a little sooner
    m_titleTimer = new QTimer(this);
    m_titleTimer->setSingleShot(true);
    m_titleTimer->setInterval(250ms);
    connect(m_titleTimer, &QTimer::timeout, this, [this]
    {
        if (const int row = currentRow(); (row >= 0) && isVisible() && m_panel->isOpen() && !isPrivateSite(m_rowInfo.at(row).engine))
        {
            const int like = rowThatKnows(row);
            Titles::instance()->wantResult(m_searchListModel->index(like, SearchSortModel::NAME).data().toString(), m_rowInfo.at(like).release);
        }
    });
    connect(Titles::instance(), &Titles::changed, this, [this](const BitTorrent::TorrentID &id)
    {
        if (const int row = currentRow(); (row >= 0) && (Titles::idOf(m_rowInfo.at(rowThatKnows(row)).release) == id))
            updatePanel();
    });
    connect(Titles::instance(), &Titles::artReady, this, [this](const BitTorrent::TorrentID &id)
    {
        if (!m_artAsked.contains(id))
            return;
        m_ui->resultsBrowser->viewport()->update();
        if (const int row = currentRow(); m_views && m_views->isGallery() && (row >= 0) && (m_rowInfo.at(row).art == id))
            updatePanel();
    });

    // the same torrent, where it can be had
    const auto twinNews = [this](const QString &page)
    {
        const QList<int> rows = m_rowsByPage.value(page);
        if (rows.isEmpty())
            return;
        readPagesSoon();
        if (rows.contains(currentRow()))
            updatePanel();
    };
    connect(TwinFinder::instance(), &TwinFinder::found, this, [this, twinNews](const QString &page)
    {
        takeTwin(page, false);
        twinNews(page);
    });
    connect(TwinFinder::instance(), &TwinFinder::over, this, [this, twinNews](const QString &page)
    {
        takeTwin(page, true);
        twinNews(page);
    });

    createViews();

    m_pagesTimer = new QTimer(this);
    m_pagesTimer->setSingleShot(true);
    m_pagesTimer->setInterval(150ms);
    connect(m_pagesTimer, &QTimer::timeout, this, &SearchJobWidget::readPages);
    connect(list->verticalScrollBar(), &QScrollBar::valueChanged, this, &SearchJobWidget::readPagesSoon);
    connect(m_proxyModel, &QAbstractItemModel::rowsInserted, this, &SearchJobWidget::readPagesSoon);
    connect(m_proxyModel, &QAbstractItemModel::rowsRemoved, this, &SearchJobWidget::readPagesSoon);
    connect(m_proxyModel, &QAbstractItemModel::layoutChanged, this, &SearchJobWidget::readPagesSoon);

    const auto *pictures = Pictures::instance();
    connect(pictures, &Pictures::pageRead, this, [this](const QString &page, const QJsonObject &details)
    {
        // a page with several torrents doesn't say which of them it means
        if (const QList<int> rows = m_rowsByPage.value(page); rows.size() == 1)
            addDetails(rows.first(), details, page);
        uploaderFound(page);
    });
    connect(pictures, &Pictures::pageChanged, this, [this](const QString &page)
    {
        const QList<int> rows = m_rowsByPage.value(page);
        if (rows.isEmpty())
            return;
        uploaderFound(page);
        m_ui->resultsBrowser->viewport()->update();
        // so it's there already when you scroll to it
        if (m_isFresh)
        {
            if (const QList<Picture> found = Pictures::instance()->ofPage(page); !found.isEmpty())
                Pictures::instance()->prefetch(found.first().small);
        }
        readPagesSoon();
        if (rows.contains(currentRow()))
            updatePanel();
    });
    connect(pictures, &Pictures::switched, this, [this]
    {
        updatePanel();
        readPagesSoon();
    });
    connect(ResultStills::instance(), &ResultStills::changed, this, [this](const QString &page)
    {
        const QList<int> rows = m_rowsByPage.value(page);
        if (rows.isEmpty())
            return;
        // the pages of the ones that have none are read instead
        if (ResultStills::instance()->isOver(page))
            readPagesSoon();
        if (rows.contains(currentRow()))
            updatePanel();
    });
}

void SearchJobWidget::createViews()
{
    const auto cell = [](const QModelIndex &index, const int column) { return index.siblingAtColumn(column).data().toString(); };
    const auto value = [](const QModelIndex &index, const int column) { return index.siblingAtColumn(column).data(SearchSortModel::UnderlyingDataRole); };
    const auto phrase = [](const QModelIndex &index) { return index.siblingAtColumn(SearchSortModel::IN_PLEX).data(PhraseRole).toString(); };
    const auto quality = [cell](const QModelIndex &index)
    {
        QString text = cell(index, SearchSortModel::RESOLUTION);
        if (text == u"2160p")
            text = u"4K"_s;
        if (const QString hdr = cell(index, SearchSortModel::HDR_FORMAT); !hdr.isEmpty() && (hdr != u"SDR"))
            text += (text.isEmpty() ? QString() : u" "_s) + hdr;
        return text;
    };

    m_views = new ListViews(m_ui->resultsBrowser, SearchSortModel::NAME, m_pictureList, m_viewer, Look::of(Look::Where::Search));
    m_views->setSortColumns({SearchSortModel::NAME, SearchSortModel::SIZE, SearchSortModel::SEEDS, SearchSortModel::LEECHES, SearchSortModel::PUB_DATE
        , SearchSortModel::RESOLUTION, SearchSortModel::ENGINE_NAME});
    m_views->setGroupings({
        {u"site"_s, tr("Site"), [value](const QModelIndex &index) { return PictureGrid::Place {0, siteName(value(index, SearchSortModel::ENGINE_NAME).toString())}; }},
        {u"resolution"_s, tr("Resolution"), [cell](const QModelIndex &index)
        {
            const QString text = cell(index, SearchSortModel::RESOLUTION);
            const int lines = QStringView(text).left(qMax(qsizetype(0), text.indexOf(u'p'))).toInt();
            return (lines > 0) ? PictureGrid::Place {static_cast<double>(-lines), ((lines == 2160) ? tr("4K") : text)} : PictureGrid::Place {1, (text.isEmpty() ? tr("Not Said") : text)};
        }},
        {u"kind"_s, tr("Kind"), [cell](const QModelIndex &index) { return ListViews::byKind(PictureRow::kindOf(cell(index, SearchSortModel::NAME))); }},
        {u"date"_s, tr("Date"), [value](const QModelIndex &index) { return ListViews::byDate(value(index, SearchSortModel::PUB_DATE).toDateTime()); }},
        {u"size"_s, tr("Size"), [value](const QModelIndex &index) { return ListViews::bySize(value(index, SearchSortModel::SIZE).toLongLong()); }},
        {u"owned"_s, tr("Ownership"), [phrase](const QModelIndex &index)
        {
            const QString text = phrase(index);
            return text.isEmpty() ? PictureGrid::Place {0, tr("Not Yet Yours")} : PictureGrid::Place {1, text};
        }}
    });
    m_views->setTiles([cell, value, quality, phrase](const QModelIndex &index)
    {
        PictureGrid::Tile tile;
        tile.title = cell(index, SearchSortModel::NAME);
        tile.kind = PictureRow::kindOf(tile.title);
        tile.badge = quality(index);
        if (index.siblingAtColumn(SearchSortModel::NAME).data(FreshRole).toBool())
            tile.flag = tr("New");
        QStringList detail {cell(index, SearchSortModel::SIZE)};
        if (const int seeds = value(index, SearchSortModel::SEEDS).toInt(); seeds >= 0)
            detail.append((seeds == 1) ? tr("1 seeder") : tr("%1 seeders").arg(QLocale().toString(seeds)));
        tile.detail = detail.join(u" \u00B7 "_s);
        QStringList more {cell(index, SearchSortModel::ENGINE_NAME)};
        if (const QString owned = phrase(index); !owned.isEmpty())
            more.prepend(owned);
        else if (const QDateTime date = value(index, SearchSortModel::PUB_DATE).toDateTime(); date.isValid())
            more.append(QLocale().toString(date.toLocalTime().date(), QLocale::ShortFormat));
        tile.more = more.join(u" \u00B7 "_s);
        tile.isDone = index.siblingAtColumn(0).data(LinkVisitedRole).toBool();
        return tile;
    });
    connect(m_views, &ListViews::shown, this, &SearchJobWidget::updatePanel);
    connect(m_views, &ListViews::scrolled, this, &SearchJobWidget::readPagesSoon);
}

ListViews *SearchJobWidget::views() const
{
    return m_views;
}

void SearchJobWidget::rememberPage(const int row, const QString &page, const bool isMain)
{
    RowInfo &info = m_rowInfo[row];
    if (!info.pages.contains(page))
    {
        info.pages.append(page);
        m_rowsByPage[page].append(row);
    }
    if (isMain && (info.pages.first() != page))
        info.pages.move(info.pages.indexOf(page), 0);
}

// The same release may be on several sites: the page that shows the most of it
QString SearchJobWidget::bestPage(const int row) const
{
    if ((row < 0) || (row >= m_rowInfo.size()))
        return {};
    const QStringList &pages = m_rowInfo.at(row).pages;
    QString best = pages.value(0);
    qsizetype most = 0;
    for (const QString &page : pages)
    {
        const QList<Picture> pictures = Pictures::instance()->ofPage(page);
        const qsizetype worth = pictures.size() + ((!pictures.isEmpty() && pictures.first().small.startsWith(u"file:")) ? 1000 : 0);
        if (worth > most)
        {
            most = worth;
            best = page;
        }
    }
    return best;
}

// The stills, and then what the page that says the most shows
QList<Picture> SearchJobWidget::picturesOf(const int row) const
{
    if ((row < 0) || (row >= m_rowInfo.size()))
        return {};
    QList<Picture> stills;
    QList<Picture> shown;
    const auto look = [this, &stills, &shown](const int which)
    {
        for (const QString &page : m_rowInfo.at(which).pages)
        {
            const QList<Picture> pictures = Pictures::instance()->ofPage(page);
            const auto middle = std::ranges::find_if(pictures, [](const Picture &p) { return !p.small.startsWith(u"file:"); });
            if (stills.isEmpty())
                stills = QList<Picture>(pictures.cbegin(), middle);
            if (std::distance(middle, pictures.cend()) > shown.size())
                shown = QList<Picture>(middle, pictures.cend());
        }
    };
    look(row);
    // the same torrent may be on another site, too
    if (const QString hash = m_rowInfo.at(row).infoHash; stills.isEmpty() && !hash.isEmpty())
    {
        if (const int other = m_rowByHash.value(hash, row); (other != row) && (other < m_rowInfo.size()))
            look(other);
    }
    return stills + shown;
}

QList<Picture> SearchJobWidget::picturesOrArt(const int row) const
{
    QList<Picture> pictures = picturesOf(row);
    if (!pictures.isEmpty() || (row < 0) || (row >= m_rowInfo.size()))
        return pictures;
    const BitTorrent::TorrentID id = m_rowInfo.at(row).art;
    return id.isValid() ? Titles::instance()->asStill(id) : QList<Picture>();
}

// "Big Buck Bunny 1080p Surround" doesn't say from which year it is, and one that's called "Big Buck Bunny" and nothing else not even that it's a film
int SearchJobWidget::rowThatKnows(const int row) const
{
    using Kind = ReleaseInfo::Kind;
    const RowInfo &info = m_rowInfo.at(row);
    const ReleaseInfo::Names &names = info.release.names;
    // small ones are books and music
    const bool isPlain = (names.kind == Kind::Other) && (info.size > (40 * 1024 * 1024));
    if (((names.kind != Kind::Video) && !isPlain) || (names.season >= 0) || (names.year > 0) || isPrivateSite(info.engine))
        return row;
    const QString title = normalizedName(names.title.isEmpty() ? m_searchListModel->index(row, SearchSortModel::NAME).data().toString() : names.title);
    const int other = title.isEmpty() ? -1 : m_filmRows.value(title, -1);
    return (other >= 0) ? other : row;
}

// Only for what's looked at, and only films and shows: their names say what they are
void SearchJobWidget::wantArt(const int row)
{
    if (m_rowInfo.at(row).art.isValid() || isPrivateSite(m_rowInfo.at(row).engine) || !picturesOf(row).isEmpty())
        return;
    const int like = rowThatKnows(row);
    const ReleaseInfo &release = m_rowInfo.at(like).release;
    if ((release.names.kind != ReleaseInfo::Kind::Video) || ((release.names.season < 0) && (release.names.year <= 0)))
        return;
    const BitTorrent::TorrentID id = Titles::idOf(release);
    if (!id.isValid() || (!m_artAsked.contains(id) && (m_artAsked.size() >= 60)))
        return;
    m_rowInfo[row].art = id;
    if (m_artAsked.contains(id))
        return;
    m_artAsked.insert(id);
    Titles::instance()->wantResult(m_searchListModel->index(like, SearchSortModel::NAME).data().toString(), release);
}

TwinFinder::Wish SearchJobWidget::twinWish(const int row) const
{
    const RowInfo &info = m_rowInfo.at(row);
    return {.page = info.pages.value(0), .name = m_searchListModel->index(row, SearchSortModel::NAME).data().toString(), .size = info.size};
}

void SearchJobWidget::getElsewhere(const TwinFinder::Wish &wish, const std::function<void (const TwinFinder::Twin &twin)> &then)
{
    m_elsewhere[wish.page].append(then);
    TwinFinder::instance()->wantNow(wish);
}

void SearchJobWidget::takeTwin(const QString &page, const bool isOver)
{
    if (!m_elsewhere.contains(page))
        return;
    const TwinFinder::Twin twin = TwinFinder::instance()->of(page);
    if (!twin.isSame && !isOver)
        return;
    for (const auto &then : asConst(m_elsewhere.take(page)))
        then(twin);
}

QString SearchJobWidget::pageToRead(const int row) const
{
    if ((row < 0) || (row >= m_rowInfo.size()))
        return {};
    const auto *pictures = Pictures::instance();
    // one that has pictures is enough
    const QStringList &pages = m_rowInfo.at(row).pages;
    if (!m_listAddress.isEmpty())
    {
        const auto next = std::ranges::find_if(pages, [this](const QString &page) { return isWebPage(page) && !m_takenPages.contains(page); });
        const bool isDone = !m_rowInfo.at(row).isLinkMissing && std::ranges::any_of(pages, [pictures](const QString &page) { return !pictures->ofPage(page).isEmpty(); });
        return ((next == pages.cend()) || isDone) ? QString() : *next;
    }
    if (std::ranges::any_of(pages, [pictures](const QString &page) { return !pictures->ofPage(page).isEmpty(); }))
        return {};
    QString last;
    for (const QString &page : pages)
    {
        if (!isWebPage(page))
            continue;
        const Pictures::Page state = pictures->pageState(page);
        if ((state != Pictures::Page::Unknown) && (state != Pictures::Page::Waiting))
            continue;
        // sites that check for a robot take longer, so they come last
        if (!pictures->isAsking(page))
            return page;
        if (last.isEmpty())
            last = page;
    }
    return last;
}

bool SearchJobWidget::hasStills(const int row) const
{
    if ((row < 0) || (row >= m_rowInfo.size()) || !Pictures::instance()->areSearchStillsEnabled() || !Sample::isPossible())
        return false;
    const RowInfo &info = m_rowInfo.at(row);
    if ((info.seeds == 0) || ((info.size > 0) && (info.size < (20LL * 1024 * 1024))))
        return false;
    const PictureRow::Kind kind = PictureRow::kindOf(m_searchListModel->index(row, SearchSortModel::NAME).data().toString());
    return (kind == PictureRow::Kind::Video) || (kind == PictureRow::Kind::Other);
}

ResultStills::Wish SearchJobWidget::stillsOf(const int row) const
{
    const RowInfo &info = m_rowInfo.at(row);
    ResultStills::Wish wish {.page = info.pages.value(0), .hash = info.infoHash
        , .engine = m_searchListModel->index(row, SearchSortModel::ENGINE_NAME).data(SearchSortModel::UnderlyingDataRole).toString()
        , .link = {}, .seeds = static_cast<int>(info.seeds)};
    const QString link = m_searchListModel->index(row, SearchSortModel::DL_LINK).data().toString();
    if (link.startsWith(u"magnet:", Qt::CaseInsensitive))
    {
        wish.link = link;
        return wish;
    }
    if (const QUrl url {link}; url.path().endsWith(u".torrent", Qt::CaseInsensitive) && !Pictures::instance()->isAsking(link))
    {
        wish.link = link;
        return wish;
    }
    for (const QString &page : info.pages)
    {
        if (const QString magnet = Pictures::instance()->pageDetails(page)[u"magnet"_s].toString(); !magnet.isEmpty())
        {
            wish.link = magnet;
            return wish;
        }
    }
    // the same torrent on another site
    if (const TwinFinder::Twin twin = TwinFinder::instance()->of(wish.page); !twin.link.isEmpty())
    {
        wish.link = twin.link;
        wish.engine = twin.site;
    }
    return wish;
}

// What was saved for this search goes with it. Another one may show the same results, though
void SearchJobWidget::forgetPictures()
{
    QStringList pages;
    for (auto iter = m_rowsByPage.cbegin(); iter != m_rowsByPage.cend(); ++iter)
    {
        const bool isElsewhere = std::ranges::any_of(asConst(openTabs()), [this, &iter](const SearchJobWidget *tab) { return (tab != this) && tab->m_rowsByPage.contains(iter.key()); });
        if (!isElsewhere)
            pages.append(iter.key());
    }
    ResultStills::instance()->want(this, {}, false);
    Pictures::instance()->readPages(this, {});
    Pictures::instance()->readPages(&m_uploaderAsk, {});
    m_uploaderWanted.clear();
    ResultStills::instance()->forget(pages);
    Pictures::instance()->forgetPages(pages);
}

QString SearchJobWidget::pictureHint(const int row) const
{
    if ((row < 0) || (row >= m_rowInfo.size()) || !picturesOf(row).isEmpty())
        return {};
    bool isAsking = false;
    bool isComing = false;
    bool hasPage = false;
    for (const QString &page : m_rowInfo.at(row).pages)
    {
        if (!isWebPage(page))
            continue;
        hasPage = true;
        const Pictures::Page state = Pictures::instance()->pageState(page);
        isAsking = isAsking || (state == Pictures::Page::Asks);
        isComing = isComing || (state == Pictures::Page::Unknown) || (state == Pictures::Page::Waiting);
    }
    const QString why = ResultStills::instance()->message(m_rowInfo.at(row).pages.value(0));
    const ResultStills::State state = ResultStills::instance()->state(m_rowInfo.at(row).pages.value(0));
    if ((state == ResultStills::State::Waiting) || (state == ResultStills::State::Working))
        return why;
    if (TwinFinder::instance()->isLooking(m_rowInfo.at(row).pages.value(0)))
        return tr("Looking for the same torrent on other sites...");
    if (hasStills(row) && (state == ResultStills::State::Unknown))
        return isComing ? tr("Its page is read first, to get to the video...") : isAsking ? tr("This site checks for robots first. Look Up Details gets its pictures.") : QString();
    if (!why.isEmpty())
        return isComing ? tr("%1. Looking for pictures on its page...").arg(why) : why;
    if (isComing)
        return tr("Looking for pictures...");
    if (isAsking)
        return tr("This site checks for robots first. Look Up Details gets its pictures.");
    if (hasPage)
        return tr("There are no pictures on its page");
    return tr("This site has no page to get pictures from");
}

void SearchJobWidget::readPagesSoon()
{
    if (!m_pagesTimer->isActive())
        m_pagesTimer->start();
}

// Stills for the videos, what their pages show for everything else. What's on screen first, then what comes next, then all the
// rest. It goes on while another tab is open, and doesn't wait for the search to end. Results from last time are only looked at
// when they're shown
void SearchJobWidget::readPages()
{
    auto *pictures = Pictures::instance();
    auto *stills = ResultStills::instance();
    const bool isOnPhone = m_phoneAsked.isValid() && !m_phoneAsked.hasExpired(30'000);
    const bool isInFront = isVisible() || isOnPhone;
    const bool isList = !m_listAddress.isEmpty();
    m_wantedPages.clear();
    if (isList && !pictures->isEnabled())
    {
        for (int i = 0; i < m_proxyModel->rowCount(); ++i)
        {
            const RowInfo &info = m_rowInfo.at(m_proxyModel->mapToSource(m_proxyModel->index(i, 0)).row());
            if (info.isLinkMissing && !m_takenPages.contains(info.pages.value(0)))
                m_wantedPages.append(info.pages.value(0));
        }
    }
    if (!pictures->isEnabled() || (!isInFront && !m_isFresh))
    {
        pictures->readPages(this, {});
        stills->want(this, {}, false);
        TwinFinder::instance()->want(this, {}, false);
        return;
    }

    const int count = m_proxyModel->rowCount();
    QList<int> order;
    order.reserve(count + 200);
    if (const QModelIndex current = m_ui->resultsBrowser->currentIndex(); current.isValid())
        order.append(current.row());
    if (isVisible())
        order += m_views->rowsInView();
    if (isOnPhone)
    {
        for (int row = 0; row < std::min(count, 12); ++row)
            order.append(row);
    }
    const qsizetype inView = order.size();
    if (isVisible() && !order.isEmpty())
    {
        for (int row = order.last(); row < std::min(count, (order.value(inView - 1) + (m_isFresh ? 40 : 6))); ++row)
            order.append(row);
    }
    for (int row = 0; (row < count) && m_isFresh; ++row)
        order.append(row);

    QStringList pages;
    QStringList later;
    QList<ResultStills::Wish> wishes;
    QList<TwinFinder::Wish> twins;
    qsizetype firstUnseen = -1;
    QList<bool> seen(count, false);
    for (qsizetype i = 0; i < order.size(); ++i)
    {
        const int shownRow = order[i];
        if ((shownRow >= count) || seen[shownRow])
            continue;
        seen[shownRow] = true;
        if ((i >= inView) && (firstUnseen < 0))
            firstUnseen = wishes.size();
        const int row = m_proxyModel->mapToSource(m_proxyModel->index(shownRow, 0)).row();
        if ((i < inView) || (isOnPhone && (shownRow < m_phoneRows)))   // the phone doesn't say how far down it's been scrolled
            wantArt(row);
        if (!hasStills(row))
        {
            if (const QString page = pageToRead(row); !page.isEmpty())
                pages.append(page);
            continue;
        }

        ResultStills::Wish wish = stillsOf(row);
        wish.isInView = (i < inView);
        if (wish.link.isEmpty() && wish.hash.isEmpty())
        {
            // only its page knows the way to the torrent. Where that can't be read just so, another site may have the same one
            const QString page = pageToRead(row);
            if (!page.isEmpty())
                pages.append(page);
            if ((page.isEmpty() || isList || pictures->isAsking(page)) && !isPrivateSite(m_rowInfo.at(row).engine))
                twins.append(twinWish(row));
        }
        else if (stills->isOver(wish.page))
        {
            if (const QString page = pageToRead(row); !page.isEmpty())
                later.append(page);
        }
        else if (!wish.page.isEmpty())
        {
            wishes.append(wish);
        }
    }
    // the more people share it, the sooner it's there
    if (firstUnseen >= 0)
        std::ranges::stable_sort((wishes.begin() + firstUnseen), wishes.end(), std::ranges::greater(), &ResultStills::Wish::seeds);
    if (isList)
    {
        // you're on that site already: the browser reads them, the way you would
        m_wantedPages = pages + later;
        pages.clear();
        later.clear();
    }
    pictures->readPages(this, (pages + later), isInFront);
    stills->want(this, wishes, isInFront);
    TwinFinder::instance()->want(this, twins, isInFront);
}

// The one that the panel is about. A list makes its first line the current one when it gets the keyboard, without choosing it
QModelIndex SearchJobWidget::shownIndex() const
{
    const QModelIndex index = m_ui->resultsBrowser->currentIndex();
    const QItemSelectionModel *selection = m_ui->resultsBrowser->selectionModel();
    if ((m_views && m_views->isGallery()) || (index.isValid() && selection->isRowSelected(index.row(), index.parent())))
        return index;
    return selection->selectedRows().value(0);
}

int SearchJobWidget::currentRow() const
{
    const QModelIndex index = shownIndex();
    return index.isValid() ? m_proxyModel->mapToSource(index).row() : -1;
}

ResultPanel *SearchJobWidget::panel() const
{
    return m_panel;
}

void SearchJobWidget::connectPane(const PicturePane *pane)
{
    connect(pane, &PicturePane::currentChanged, m_pictureList, &PictureList::setCurrent);
    connect(pane, &PicturePane::sampleRequested, this, [this] { playSample(); });
    connect(pane, &PicturePane::stillsRequested, this, [this] { makeStills(currentRow()); });
    connect(pane, &PicturePane::lookUpRequested, this, [this] { lookUpRows({currentRow()}); });
    connect(pane, &PicturePane::downloadRequested, this, [this] { downloadTorrent(shownIndex()); });
    connect(pane, &PicturePane::pageRequested, this, &SearchJobWidget::openPageOfCurrent);
}

void SearchJobWidget::openPageOfCurrent()
{
    const int row = currentRow();
    const QString page = (row >= 0) ? m_searchListModel->index(row, SearchSortModel::DESC_LINK).data().toString() : QString();
    if (isWebPage(page))
        QDesktopServices::openUrl(QUrl(page));
}

PictureWindow *SearchJobWidget::pictureWindow()
{
    if (!m_window)
    {
        m_window = new PictureWindow(window());
        connect(this, &QObject::destroyed, m_window.data(), &QObject::deleteLater);
        connectPane(m_window->pane());
    }
    return m_window;
}

void SearchJobWidget::showLarge(const int picture)
{
    const int row = currentRow();
    if (row < 0)
        return;
    PicturePane::Subject subject = subjectOf(row);
    if (picture < 0)
    {
        const Path file = Titles::instance()->artFile(Titles::idOf(m_rowInfo.at(rowThatKnows(row)).release), Titles::Art::Poster);
        if (file.exists())
        {
            subject.pictures = {Picture {.small = QUrl::fromLocalFile(file.data()).toString(), .big = {}, .via = {}}};
            subject.isArtwork = true;
        }
    }
    if (!subject.pictures.isEmpty())
        pictureWindow()->open(subject, picture);
}

void SearchJobWidget::showFiles()
{
    m_panel->showFiles();
    findFiles(currentRow());
}

PicturePane::Subject SearchJobWidget::subjectOf(const int row) const
{
    const auto cell = [this, row](const int column) { return m_searchListModel->index(row, column).data().toString(); };
    PicturePane::Subject subject;
    subject.key = QString::number(row);
    subject.title = cell(SearchSortModel::NAME);
    const int seeds = m_searchListModel->index(row, SearchSortModel::SEEDS).data(SearchSortModel::UnderlyingDataRole).toInt();
    QStringList detail {cell(SearchSortModel::SIZE)};
    if (seeds >= 0)
        detail.append((seeds == 1) ? tr("1 seeder") : tr("%1 seeders").arg(QLocale().toString(seeds)));
    detail.append(cell(SearchSortModel::ENGINE_NAME));
    for (const int column : {SearchSortModel::RESOLUTION, SearchSortModel::HDR_FORMAT, SearchSortModel::SOURCE, SearchSortModel::AUDIO, SearchSortModel::CODEC})
    {
        if (const QString text = cell(column); !text.isEmpty() && (text != u"SDR"))
            detail.append(text);
    }
    subject.detail = detail.join(u" \u00B7 "_s);
    subject.note = pictureHint(row);
    subject.pictures = picturesOf(row);
    subject.current = m_pictureList->current(subject.key);
    subject.isMusic = (PictureRow::kindOf(subject.title) == PictureRow::Kind::Music);
    subject.canSample = canSample(row);
    const QString page = m_rowInfo.at(row).pages.value(0);
    subject.canMakeStills = subject.canSample && !subject.isMusic && (ResultStills::instance()->state(page) != ResultStills::State::Working);
    subject.canDownload = true;
    subject.canOpenPage = isWebPage(cell(SearchSortModel::DESC_LINK));
    subject.canLookUp = subject.canOpenPage && !m_detailsProcess;
    return subject;
}

void SearchJobWidget::updatePanel()
{
    const int row = currentRow();
    const auto *stills = ResultStills::instance();
    const QString page = (row >= 0) ? m_rowInfo.at(row).pages.value(0) : QString();
    const QString doing = ((row >= 0) && (stills->state(page) == ResultStills::State::Working)) ? stills->message(page) : QString();
    if (m_views && m_views->isGallery())
    {
        PicturePane::Subject subject = (row >= 0) ? subjectOf(row) : PicturePane::Subject();
        if ((row >= 0) && subject.pictures.isEmpty())
            subject.pictures = picturesOrArt(row);
        m_viewer->show((row >= 0) ? subject : PicturePane::Subject {.key = {}, .title = {}, .detail = {}
            , .note = ((m_status == Status::Ongoing) ? tr("Searching...") : tr("Nothing here")), .pictures = {}});
        if (!doing.isEmpty())
            m_viewer->setBusy(doing);
    }
    if ((row >= 0) && m_window && m_window->isOpenFor(QString::number(row)) && !m_window->pane()->isArtwork())
        m_window->pane()->show(subjectOf(row));
    if (!m_panel->isOpen())
        return m_filesTimer->stop();

    fillAbout(row);
    m_panel->setEmpty(row < 0);
    if (row < 0)
        return m_filesTimer->stop();
    if (const BitTorrent::TorrentID title = Titles::idOf(m_rowInfo.at(rowThatKnows(row)).release); title.isValid() && !Titles::instance()->isKnown(title))
        m_titleTimer->start();
    else
        m_titleTimer->stop();
    const ResultStills::Wish wish = filesOf(row);
    const auto *contents = Contents::instance();
    m_panel->files()->show(QString::number(row), contents->state(wish), contents->message(wish), contents->files(wish));
    // by itself once somebody stays on it, like the stills
    if ((contents->state(wish) == Contents::State::Unknown) && (Pictures::instance()->areSearchStillsEnabled() || m_panel->areFilesShown()))
        m_filesTimer->start();
    else
        m_filesTimer->stop();
}

void SearchJobWidget::fillAbout(const int row)
{
    m_panel->about()->setResult((row < 0) ? AboutPanel::Result() : aboutOf(row));
}

// Everything that's known of a result, in the order somebody asks for it
AboutPanel::Result SearchJobWidget::aboutOf(const int row)
{
    const RowInfo &info = m_rowInfo.at(row);
    const auto cell = [this, row](const int column) { return m_searchListModel->index(row, column).data().toString(); };
    const auto number = [this, row](const int column) { return m_searchListModel->index(row, column).data(SearchSortModel::UnderlyingDataRole).toLongLong(); };
    const PicturePane::Subject subject = subjectOf(row);
    const QList<Contents::File> files = Contents::instance()->files(filesOf(row));

    AboutPanel::Result result;
    result.key = m_id + u'/' + subject.key;
    result.name = subject.title;
    const AboutFacts::Thing thing {.name = subject.title
        , .files = [&files]
        {
            QStringList names;
            for (const Contents::File &file : files)
                names.append(file.path);
            return names;
        }
        , .largest = [&files, &subject]
        {
            const auto most = std::ranges::max_element(files, {}, &Contents::File::size);
            return (most != files.cend()) ? most->path.section(u'/', -1) : subject.title;
        }};
    result.release = info.release;
    result.title = Titles::idOf(m_rowInfo.at(rowThatKnows(row)).release);
    const QJsonObject film = Titles::instance()->of(result.title);
    result.head = AboutFacts::headOf(thing, film, info.release);
    // its page knows more than its name does
    QStringList quality;
    for (const int column : {SearchSortModel::HDR_FORMAT, SearchSortModel::AUDIO, SearchSortModel::SOURCE})
    {
        static const QHash<QString, QString> spelled {{u"DV"_s, u"Dolby Vision"_s}, {u"Atmos"_s, u"Dolby Atmos"_s}};
        if (const QString text = cell(column); info.fromPage.contains(column) && !text.isEmpty() && (text != u"SDR"))
            quality.append(spelled.value(text, text));
    }
    for (const QString &badge : asConst(quality))
    {
        if (!result.head.badges.contains(badge))
            result.head.badges.append(badge);
    }

    const auto add = [&result](const QString &key, const QString &label, const QString &text, const QString &link = {}, const int lines = 2)
    {
        if (!text.trimmed().isEmpty())
            result.facts.append({.key = key, .label = label, .text = text.trimmed(), .link = link, .lines = lines});
    };
    add(u"size"_s, tr("Size"), cell(SearchSortModel::SIZE));
    if (const qlonglong seeds = number(SearchSortModel::SEEDS); seeds >= 0)
    {
        const qlonglong leechers = number(SearchSortModel::LEECHES);
        add(u"seeds"_s, tr("Seeders"), QLocale().toString(seeds) + ((leechers > 0) ? tr(", and %1 still downloading").arg(QLocale().toString(leechers)) : QString()));
    }
    add(u"owned"_s, tr("In Your Library"), cell(SearchSortModel::IN_PLEX));
    add(u"warning"_s, tr("Be Careful"), cell(SearchSortModel::WARNING), {}, 5);
    const QString page = cell(SearchSortModel::DESC_LINK);
    QStringList sites;
    for (const QString &source : info.sources)
    {
        if (const QString name = siteName(source); !sites.contains(name))
            sites.append(name);
    }
    add(u"site"_s, ((sites.size() > 1) ? tr("Sites") : tr("Site")), sites.join(u", "_s), (isWebPage(page) ? page : QString()));
    if (const QDateTime date = m_searchListModel->index(row, SearchSortModel::PUB_DATE).data(SearchSortModel::UnderlyingDataRole).toDateTime(); date.isValid())
        add(u"date"_s, tr("Added There"), QLocale().toString(date.toLocalTime().date(), u"MMM d, yyyy"_s));
    add(u"user"_s, tr("From"), cell(SearchSortModel::USER), u"user:"_s);
    result.facts.append(AboutFacts::factsOf(subject.title, film, info.release));
    add(u"codec"_s, tr("Codec"), cell(SearchSortModel::CODEC));
    add(u"files"_s, tr("Files"), files.isEmpty() ? QString() : QLocale().toString(files.size()));
    add(u"name"_s, tr("Name"), subject.title, {}, 4);

    result.uploaders = info.uploaders;
    result.pictures = Pictures::instance()->isEnabled() ? subject.pictures : QList<Picture>();
    const auto *stills = ResultStills::instance();
    const QString first = info.pages.value(0);
    const bool isAsked = std::ranges::any_of(asConst(m_detailsRows), [row](const QList<int> &rows) { return rows.contains(row); });
    result.note = (isAsked && !m_detailsStatus.isEmpty()) ? m_detailsStatus : (stills->state(first) == ResultStills::State::Working) ? stills->message(first)
        : (result.pictures.isEmpty() && Pictures::instance()->isEnabled()) ? subject.note : QString();
    result.isMusic = subject.isMusic;
    result.isHere = m_searchListModel->index(row, 0).data(LinkVisitedRole).toBool();
    result.canSample = subject.canSample;
    result.canMakeStills = subject.canMakeStills;
    result.canLookUp = subject.canLookUp;
    result.canOpenPage = subject.canOpenPage;
    return result;
}

// Where the list of its files can come from
ResultStills::Wish SearchJobWidget::filesOf(const int row) const
{
    ResultStills::Wish wish = stillsOf(row);
    // it's for the one that somebody looks at, so the site's plugin may get the torrent
    if (wish.link.isEmpty())
        wish.link = m_searchListModel->index(row, SearchSortModel::DL_LINK).data().toString();
    if (wish.page.isEmpty())
        wish.page = wish.link;
    return wish;
}

void SearchJobWidget::findFiles(const int row)
{
    if ((row >= 0) && (row < m_rowInfo.size()))
        Contents::instance()->want(filesOf(row));
}

void SearchJobWidget::playSample(const int file)
{
    const int row = currentRow();
    if (row < 0)
        return;
    Sample *sample = openSample(row);
    sample->play(file);
    if (m_views->isGallery())
        m_viewer->play(sample);
    else
        pictureWindow()->play(subjectOf(row), sample);
}

bool SearchJobWidget::canSample(const int row) const
{
    const PictureRow::Kind kind = PictureRow::kindOf(m_searchListModel->index(row, SearchSortModel::NAME).data().toString());
    return Sample::isPossible() && (kind != PictureRow::Kind::Game) && (kind != PictureRow::Kind::Book);
}

Sample *SearchJobWidget::openSample(const int row)
{
    auto *sample = new Sample(this);
    Contents::instance()->letGo(filesOf(row));
    const QString page = m_rowInfo.at(row).pages.value(0);
    ResultStills::instance()->hold(page, sample);
    QString link = m_searchListModel->index(row, SearchSortModel::DL_LINK).data().toString();
    QString engine = m_searchListModel->index(row, SearchSortModel::ENGINE_NAME).data(SearchSortModel::UnderlyingDataRole).toString();
    // where the site has to be asked for it, another one that has the same torrent is quicker
    if (const TwinFinder::Twin twin = TwinFinder::instance()->of(page); twin.isSame && !link.startsWith(u"magnet:", Qt::CaseInsensitive))
    {
        link = twin.link;
        engine = twin.site;
    }
    sample->openResult(engine, link);
    return sample;
}

void SearchJobWidget::makeStills(const int row)
{
    if ((row < 0) || (row >= m_rowInfo.size()))
        return;
    ResultStills::Wish wish = stillsOf(row);
    // somebody asked for it, so the site's plugin may get the torrent
    if (wish.link.isEmpty())
        wish.link = m_searchListModel->index(row, SearchSortModel::DL_LINK).data().toString();
    ResultStills::instance()->makeNow(wish);
    if (row == currentRow())
        updatePanel();
}

void SearchJobWidget::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    readPagesSoon();
}

void SearchJobWidget::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    readPagesSoon();
}

bool SearchJobWidget::eventFilter(QObject *watched, QEvent *event)
{
    if ((watched == m_ui->resultsBrowser) && (event->type() == QEvent::Resize))
        placeEmptyState();
    if ((watched == m_ui->resultsBrowser) && (event->type() == QEvent::KeyPress) && Pictures::instance()->isEnabled())
    {
        const auto *key = static_cast<QKeyEvent *>(event);
        if (m_views->isGallery())
        {
            if (m_viewer->handleKey(key))
                return true;
        }
        else if (!(key->modifiers() & ~Qt::KeypadModifier) && (currentRow() >= 0))
        {
            // like a quick look in the Finder
            if (key->key() == Qt::Key_Space)
            {
                showLarge(m_pictureList->current(QString::number(currentRow())));
                return true;
            }
            if (((key->key() == Qt::Key_Left) || (key->key() == Qt::Key_Right)) && m_panel->about()->isVisible())
            {
                m_panel->about()->stepPicture((key->key() == Qt::Key_Left) ? -1 : 1);
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}
