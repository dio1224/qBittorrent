/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2025  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2013  sledgehammer999 <hammered999@gmail.com>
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

#include <QSortFilterProxyModel>
#include <QDateTime>
#include <QList>
#include <QRegularExpression>
#include <QHash>
#include <QSet>
#include <QStringList>

#include "base/utils/compare.h"

class SearchSortModel final : public QSortFilterProxyModel
{
    using base = QSortFilterProxyModel;

public:
    enum SearchColumn
    {
        NAME,
        SIZE,
        SEEDS,
        LEECHES,
        ENGINE_NAME,
        ENGINE_URL,
        PUB_DATE,
        DL_LINK,
        DESC_LINK,
        // Dio's build: read from the release name, Plex and checks
        RESOLUTION,
        HDR_FORMAT,
        SOURCE,
        AUDIO,
        CODEC,
        IN_PLEX,
        WARNING,
        USER,               // who released it, and who uploaded it
        TITLE,              // of the movie, the show, the album, the book
        SEASON,
        EPISODE,
        YEAR,
        ARTIST,             // or the author
        NB_SEARCH_COLUMNS
    };

    enum SearchDataRole
    {
        UnderlyingDataRole = Qt::UserRole,
        SourcesRole,                        // QStringList: every site that listed a merged result
        FilterValueRole                     // what a column value filter compares, when it differs from the text
    };

    // One condition from the filter builder
    struct FilterRule
    {
        enum class Field
        {
            Name,
            Size,
            Seeds,
            Leeches,
            Engine,
            PubDate
        };

        enum class Op
        {
            // text (Name, Engine)
            Contains,
            DoesNotContain,
            ContainsWord,       // whole word, so "DV" doesn't match "DVD"
            DoesNotContainWord,
            Is,
            IsNot,
            StartsWith,
            DoesNotStartWith,
            EndsWith,
            DoesNotEndWith,
            MatchesPattern,     // regular expression
            DoesNotMatchPattern,
            // numbers (Size in bytes, Seeds, Leeches)
            Equal,
            NotEqual,
            Greater,
            GreaterOrEqual,
            Less,
            LessOrEqual,
            // dates (PubDate)
            After,
            Before,
            WithinLastDays,
            OlderThanDays
        };

        Field field = Field::Name;
        Op op = Op::Contains;
        QString text;       // text value, or the number/date as text
    };

    explicit SearchSortModel(QObject *parent = nullptr);

    //! \brief Sets the filter builder's rules
    //! \param matchAll true: every rule must pass; false: any one rule passing is enough
    void setFilterRules(const QList<FilterRule> &rules, bool matchAll);
    //! \brief Extra rules for one results tab, applied on top of the search's rules
    void setLocalFilterRules(const QList<FilterRule> &rules, bool matchAll);
    //! \brief Recompiles the name filter and rules after the synonym list changed
    void refreshSynonyms();

    // Column value filters, like a spreadsheet's: show only rows whose cell is one of `values`
    // (an empty set removes the column's filter). Engine matches any site that listed a row.
    void setColumnValueFilter(int column, const QSet<QString> &values);
    QSet<QString> columnValueFilter(int column) const;
    bool hasColumnValueFilters() const;
    // Whether a source row passes every filter except `column`'s value filter (for the filter menu's counts)
    bool acceptsRowIgnoringColumn(int sourceRow, int column) const;
    void clearColumnValueFilters();
    // The value a column filter compares for one source row ("Too small for 4K" without the size)
    static QString filterValue(const QAbstractItemModel *model, int sourceRow, int column, const QModelIndex &parent = {});
    // The same for a cell that stands for several: every site that listed it, its group and its uploader
    static QStringList filterValues(const QAbstractItemModel *model, int sourceRow, int column, const QModelIndex &parent = {});

    void enableNameFilter(bool enabled);
    void setNameFilter(const QString &searchTerm = {});
    // Only what's from this group or person, however it's written, and about this
    void setUserFilter(const QString &user, const QString &subject = {});
    QString userFilter() const;

    //! \brief Sets parameters for filtering by size
    //! \param minSize minimal size in bytes
    //! \param maxSize maximal size in bytes, negative value to disable filtering
    void setSizeFilter(qint64 minSize, qint64 maxSize);

    //! \brief Sets parameters for filtering by seeds number
    //! \param minSeeds minimal number of seeders
    //! \param maxSeeds maximal number of seeders, negative value to disable filtering
    void setSeedsFilter(int minSeeds, int maxSeeds);

    //! \brief Sets parameters for filtering by leeches number
    //! \param minLeeches minimal number of leechers
    //! \param maxLeeches maximal number of leechers, negative value to disable filtering
    void setLeechesFilter(int minLeeches, int maxLeeches);

    bool isNameFilterEnabled() const;

    QString searchTerm() const;

    int minSeeds() const;
    int maxSeeds() const;

    qint64 minSize() const;
    qint64 maxSize() const;

    // Spreadsheet-style sort on several columns: the first key is the main sort, the rest break ties
    struct SortKey
    {
        int column = 0;
        Qt::SortOrder order = Qt::AscendingOrder;
        // Size, Seeders and Leechers: values within this share (0.10 = 10%) of the top of their
        // band count as equal, so the next level decides their order. Ignored on the last level.
        double tolerance = 0;

        friend bool operator==(const SortKey &, const SortKey &) = default;
    };
    void setSortKeys(const QList<SortKey> &keys);
    QList<SortKey> sortKeys() const;
    static QString sortKeysToString(const QList<SortKey> &keys);
    static QList<SortKey> sortKeysFromString(const QString &text);
    static bool supportsTolerance(int column);
    static constexpr double DEFAULT_TOLERANCE = 0.10;

    void setSourceModel(QAbstractItemModel *sourceModel) override;

protected:
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    struct CompiledRule
    {
        FilterRule rule;
        QRegularExpression regex;   // text rules
        double number = 0;          // number rules
        QDateTime dateTime;         // date rules (absolute)
        qint64 days = 0;            // date rules (relative)
    };

    bool ruleMatches(int sourceRow, const QModelIndex &sourceParent, const CompiledRule &rule) const;
    QList<CompiledRule> compileRules(const QList<FilterRule> &rules) const;
    void compileSearchTermWords();
    int compareColumn(int column, Qt::SortOrder order, const QModelIndex &left, const QModelIndex &right) const;
    bool rulesPass(const QList<CompiledRule> &rules, bool matchAll, int sourceRow, const QModelIndex &sourceParent) const;

    QList<CompiledRule> m_filterRules;
    bool m_filterRulesMatchAll = true;
    QList<CompiledRule> m_localRules;
    bool m_localRulesMatchAll = true;
    bool m_isNameFilterEnabled = false;
    QString m_searchTerm;
    QStringList m_searchTermWords;
    QList<QRegularExpression> m_searchTermRegexes;
    QList<FilterRule> m_rawFilterRules;
    QList<FilterRule> m_rawLocalRules;
    QList<SortKey> m_sortKeys;
    // band number per source row for each "close enough" sort column; rebuilt when the results change
    int bandOf(int column, double tolerance, int sourceRow) const;
    mutable QHash<int, QList<int>> m_bands;
    mutable bool m_bandsDirty = true;
    QHash<int, QSet<QString>> m_columnValueFilters;
    QString m_user;
    QList<QRegularExpression> m_subjectRegexes;
    mutable int m_ignoredValueColumn = -1;
    int m_minSeeds = 0, m_maxSeeds = -1;
    int m_minLeeches = 0, m_maxLeeches = -1;
    qint64 m_minSize = 0, m_maxSize = -1;

    Utils::Compare::NaturalLessThan<Qt::CaseInsensitive> m_naturalLessThan;
};
