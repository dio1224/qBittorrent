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

#include "searchsortmodel.h"

#include <algorithm>
#include <cmath>

#include "base/global.h"
#include "base/search/searchpluginmanager.h"
#include "searchsynonyms.h"

namespace
{
    // What the sites are called. Their plugins' files have other names
    QStringList siteNames(const QStringList &engines)
    {
        QStringList names;
        for (const QString &engine : engines)
        {
            const QString name = SearchPluginManager::instance() ? SearchPluginManager::instance()->pluginFullName(engine) : QString();
            names.append(name.isEmpty() ? engine : name);
        }
        return names;
    }
}

SearchSortModel::SearchSortModel(QObject *parent)
    : base(parent)
{
    setSortRole(UnderlyingDataRole);
    setFilterRole(UnderlyingDataRole);
}

void SearchSortModel::enableNameFilter(const bool enabled)
{
    if (m_isNameFilterEnabled == enabled)
        return;

#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    beginFilterChange();
    m_isNameFilterEnabled = enabled;
    endFilterChange(Direction::Rows);
#else
    m_isNameFilterEnabled = enabled;
    invalidateRowsFilter();
#endif
}

void SearchSortModel::setNameFilter(const QString &searchTerm)
{
    if (m_searchTerm == searchTerm)
        return;

#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    beginFilterChange();

    m_searchTerm = searchTerm;
    if ((searchTerm.length() > 2) && searchTerm.startsWith(u'"') && searchTerm.endsWith(u'"'))
        m_searchTermWords = QStringList(m_searchTerm.sliced(1, (m_searchTerm.length() - 2)));
    else
        m_searchTermWords = SearchSynonyms::splitTerms(searchTerm);
    compileSearchTermWords();

    endFilterChange(Direction::Rows);
#else
    m_searchTerm = searchTerm;
    if ((searchTerm.length() > 2) && searchTerm.startsWith(u'"') && searchTerm.endsWith(u'"'))
        m_searchTermWords = QStringList(m_searchTerm.sliced(1, (m_searchTerm.length() - 2)));
    else
        m_searchTermWords = SearchSynonyms::splitTerms(searchTerm);
    compileSearchTermWords();

    invalidateRowsFilter();
#endif
}

void SearchSortModel::setSizeFilter(qint64 minSize, qint64 maxSize)
{
    minSize = std::max<qint64>(0, minSize);
    maxSize = std::max<qint64>(-1, maxSize);

    if ((m_minSize == minSize) && (m_maxSize == maxSize))
        return;

#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    beginFilterChange();
    m_minSize = minSize;
    m_maxSize = maxSize;
    endFilterChange(Direction::Rows);
#else
    m_minSize = minSize;
    m_maxSize = maxSize;
    invalidateRowsFilter();
#endif
}

void SearchSortModel::setSeedsFilter(int minSeeds, int maxSeeds)
{
    minSeeds = std::max(0, minSeeds);
    maxSeeds = std::max(-1, maxSeeds);

    if ((m_minSeeds == minSeeds) && (m_maxSeeds == maxSeeds))
        return;

#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    beginFilterChange();
    m_minSeeds = minSeeds;
    m_maxSeeds = maxSeeds;
    endFilterChange(Direction::Rows);
#else
    m_minSeeds = minSeeds;
    m_maxSeeds = maxSeeds;
    invalidateRowsFilter();
#endif
}

void SearchSortModel::setLeechesFilter(int minLeeches, int maxLeeches)
{
    minLeeches = std::max(0, minLeeches);
    maxLeeches = std::max(-1, maxLeeches);

    if ((m_minLeeches == minLeeches) && (m_maxLeeches == maxLeeches))
        return;

#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    beginFilterChange();
    m_minLeeches = minLeeches;
    m_maxLeeches = maxLeeches;
    endFilterChange(Direction::Rows);
#else
    m_minLeeches = minLeeches;
    m_maxLeeches = maxLeeches;
    invalidateRowsFilter();
#endif
}

bool SearchSortModel::isNameFilterEnabled() const
{
    return m_isNameFilterEnabled;
}

QString SearchSortModel::searchTerm() const
{
    return m_searchTerm;
}

int SearchSortModel::minSeeds() const
{
    return m_minSeeds;
}

int SearchSortModel::maxSeeds() const
{
    return m_maxSeeds;
}

qint64 SearchSortModel::minSize() const
{
    return m_minSize;
}

qint64 SearchSortModel::maxSize() const
{
    return m_maxSize;
}

int SearchSortModel::compareColumn(const int column, const Qt::SortOrder order, const QModelIndex &left, const QModelIndex &right) const
{
    const QModelIndex l = left.siblingAtColumn(column);
    const QModelIndex r = right.siblingAtColumn(column);
    if (column >= USER)
    {
        // the ones without come last, whichever way it's sorted
        const bool isLeftEmpty = l.data(sortRole()).toString().isEmpty();
        const bool isRightEmpty = r.data(sortRole()).toString().isEmpty();
        if (isLeftEmpty && isRightEmpty)
            return 0;
        if (isLeftEmpty || isRightEmpty)
            return (isLeftEmpty == (order == Qt::AscendingOrder)) ? 1 : -1;
    }
    if ((column == NAME) || (column == ENGINE_URL) || (column == ENGINE_NAME) || (column == CODEC) || (column == USER) || (column == TITLE) || (column == ARTIST))
    {
        const QString strL = l.data(sortRole()).toString();
        const QString strR = r.data(sortRole()).toString();
        if (strL == strR)
            return 0;
        return m_naturalLessThan(strL, strR) ? -1 : (m_naturalLessThan(strR, strL) ? 1 : 0);
    }
    const QVariant vL = l.data(sortRole());
    const QVariant vR = r.data(sortRole());
    if (!vL.isValid() || !vR.isValid())
        return (vL.isValid() == vR.isValid()) ? 0 : (vL.isValid() ? 1 : -1);  // blanks count as lowest
    const QPartialOrdering result = QVariant::compare(vL, vR);
    if (result == QPartialOrdering::Less)
        return -1;
    if (result == QPartialOrdering::Greater)
        return 1;
    return 0;
}

bool SearchSortModel::lessThan(const QModelIndex &left, const QModelIndex &right) const
{
    if ((m_sortKeys.size() > 1) && (m_sortKeys.first().column == sortColumn()))
    {
        // Qt flips the whole result for a descending main sort, so a tie-break column whose
        // direction differs from the main one compares the other way round
        for (qsizetype level = 0; level < m_sortKeys.size(); ++level)
        {
            const SortKey &key = m_sortKeys[level];
            int result = 0;
            if ((key.tolerance > 0) && (level < (m_sortKeys.size() - 1)) && supportsTolerance(key.column))
            {
                // bands are numbered from the largest values down
                const int bandL = bandOf(key.column, key.tolerance, left.row());
                const int bandR = bandOf(key.column, key.tolerance, right.row());
                result = (bandL == bandR) ? 0 : ((bandL > bandR) ? -1 : 1);
            }
            else
            {
                result = compareColumn(key.column, key.order, left, right);
            }
            if (result == 0)
                continue;
            return (key.order == sortOrder()) ? (result < 0) : (result > 0);
        }
        return false;
    }

    switch (sortColumn())
    {
    case NAME:
    case ENGINE_URL:
        {
            const QString strL = left.data().toString();
            const QString strR = right.data().toString();
            return m_naturalLessThan(strL, strR);
        }
        break;
    case USER:
    case TITLE:
    case SEASON:
    case EPISODE:
    case YEAR:
    case ARTIST:
        return compareColumn(sortColumn(), sortOrder(), left, right) < 0;
    default:
        return base::lessThan(left, right);
    };
}

bool SearchSortModel::supportsTolerance(const int column)
{
    return (column == SIZE) || (column == SEEDS) || (column == LEECHES);
}

void SearchSortModel::setSourceModel(QAbstractItemModel *sourceModel)
{
    // connected before the proxy's own handlers, so the bands are marked stale before it re-sorts
    if (sourceModel)
    {
        const auto markDirty = [this]() { m_bandsDirty = true; };
        connect(sourceModel, &QAbstractItemModel::rowsInserted, this, markDirty);
        connect(sourceModel, &QAbstractItemModel::rowsRemoved, this, markDirty);
        connect(sourceModel, &QAbstractItemModel::dataChanged, this, markDirty);
        connect(sourceModel, &QAbstractItemModel::modelReset, this, markDirty);
        connect(sourceModel, &QAbstractItemModel::layoutChanged, this, markDirty);
    }
    m_bandsDirty = true;
    base::setSourceModel(sourceModel);
}

int SearchSortModel::bandOf(const int column, const double tolerance, const int sourceRow) const
{
    if (m_bandsDirty)
    {
        m_bands.clear();
        m_bandsDirty = false;
    }
    auto it = m_bands.find(column);
    if (it == m_bands.end())
    {
        // Walk the values from the largest down; a band holds every value within the tolerance
        // of the band's largest value. Grouping this way keeps "equal" consistent for sorting.
        const QAbstractItemModel *model = sourceModel();
        const int rows = model ? model->rowCount() : 0;
        QList<std::pair<double, int>> values;
        values.reserve(rows);
        for (int row = 0; row < rows; ++row)
            values.append({model->index(row, column).data(sortRole()).toDouble(), row});
        std::sort(values.begin(), values.end(), [](const auto &a, const auto &b) { return a.first > b.first; });

        QList<int> bands(rows, 0);
        int band = -1;
        double top = 0;
        // counts like seeders also allow a difference of 1, so 4 and 5 seeders aren't split
        const double minGap = (column == SIZE) ? 0 : 1;
        for (const auto &[value, row] : values)
        {
            if ((band < 0) || (value < (top - std::max(top * tolerance, minGap))))
            {
                ++band;
                top = value;
            }
            bands[row] = band;
        }
        it = m_bands.insert(column, bands);
    }
    return it->value(sourceRow, 0);
}

void SearchSortModel::setSortKeys(const QList<SortKey> &keys)
{
    m_sortKeys = keys;
    m_bandsDirty = true;
    if (keys.isEmpty())
        return;
    // sort from scratch, so rows don't keep an order left over from the previous keys
    sort(-1);
    sort(keys.first().column, keys.first().order);
}

QList<SearchSortModel::SortKey> SearchSortModel::sortKeys() const
{
    return m_sortKeys;
}

QString SearchSortModel::sortKeysToString(const QList<SortKey> &keys)
{
    QStringList parts;
    for (const SortKey &key : keys)
        parts.append(u"%1:%2:%3"_s.arg(key.column).arg((key.order == Qt::AscendingOrder) ? u'a' : u'd')
            .arg(qRound(key.tolerance * 100)));
    return parts.join(u',');
}

QList<SearchSortModel::SortKey> SearchSortModel::sortKeysFromString(const QString &text)
{
    QList<SortKey> keys;
    for (const QString &part : text.split(u',', Qt::SkipEmptyParts))
    {
        const QStringList bits = part.split(u':');
        bool ok = false;
        const int column = bits.value(0).toInt(&ok);
        if (!ok || (column < 0) || (column >= NB_SEARCH_COLUMNS) || (column == DL_LINK) || (column == DESC_LINK))
            continue;
        if (std::any_of(keys.cbegin(), keys.cend(), [column](const SortKey &key) { return key.column == column; }))
            continue;
        const double tolerance = !supportsTolerance(column) ? 0
            : ((bits.size() < 3) ? DEFAULT_TOLERANCE : (std::clamp(bits.value(2).toInt(), 0, 50) / 100.0));
        keys.append({column, (bits.value(1) == u"d") ? Qt::DescendingOrder : Qt::AscendingOrder, tolerance});
    }
    return keys;
}

void SearchSortModel::compileSearchTermWords()
{
    m_searchTermRegexes.clear();
    for (const QString &word : asConst(m_searchTermWords))
    {
        m_searchTermRegexes.append(QRegularExpression(SearchSynonyms::namePattern(word)
            , QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption));
    }
}

void SearchSortModel::refreshSynonyms()
{
    compileSearchTermWords();
    m_filterRules = compileRules(m_rawFilterRules);
    m_localRules = compileRules(m_rawLocalRules);
    invalidateRowsFilter();
}

void SearchSortModel::setFilterRules(const QList<FilterRule> &rules, const bool matchAll)
{
    m_rawFilterRules = rules;
    m_filterRules = compileRules(rules);
    m_filterRulesMatchAll = matchAll;
    invalidateRowsFilter();
}

void SearchSortModel::setLocalFilterRules(const QList<FilterRule> &rules, const bool matchAll)
{
    m_rawLocalRules = rules;
    m_localRules = compileRules(rules);
    m_localRulesMatchAll = matchAll;
    invalidateRowsFilter();
}

QList<SearchSortModel::CompiledRule> SearchSortModel::compileRules(const QList<FilterRule> &rules) const
{
    using Op = FilterRule::Op;
    using Field = FilterRule::Field;

    QList<CompiledRule> compiled;
    for (const FilterRule &rule : rules)
    {
        CompiledRule c;
        c.rule = rule;
        const QString text = rule.text.trimmed();
        if (text.isEmpty())
            continue;

        switch (rule.field)
        {
        case Field::Name:
        case Field::Engine:
            {
                // Names: spaces/dots/dashes are interchangeable and synonyms count
                // ("2160p" also matches "4K" and "UHD"). Engines: plain text.
                const QString esc = (rule.field == Field::Name)
                    ? SearchSynonyms::namePattern(text) : QRegularExpression::escape(text);
                const QString notWordChar = u"[\\p{L}\\p{N}]"_s;
                QString pattern;
                switch (rule.op)
                {
                case Op::ContainsWord:
                case Op::DoesNotContainWord:
                    pattern = u"(?<!"_s + notWordChar + u")"_s + esc + u"(?!"_s + notWordChar + u")"_s;
                    break;
                case Op::Is:
                case Op::IsNot:
                    pattern = u"^"_s + esc + u"$"_s;
                    break;
                case Op::StartsWith:
                case Op::DoesNotStartWith:
                    pattern = u"^"_s + esc;
                    break;
                case Op::EndsWith:
                case Op::DoesNotEndWith:
                    pattern = esc + u"$"_s;
                    break;
                case Op::MatchesPattern:
                case Op::DoesNotMatchPattern:
                    pattern = text;
                    break;
                default:
                    pattern = esc;
                    break;
                }
                c.regex = QRegularExpression(pattern, QRegularExpression::CaseInsensitiveOption);
                if (!c.regex.isValid())
                    continue;   // half-typed pattern: ignore until it's valid
            }
            break;
        case Field::Size:
        case Field::Seeds:
        case Field::Leeches:
            {
                bool ok = false;
                c.number = text.toDouble(&ok);
                if (!ok)
                    continue;
            }
            break;
        case Field::PubDate:
            if ((rule.op == Op::WithinLastDays) || (rule.op == Op::OlderThanDays))
            {
                bool ok = false;
                c.days = text.toLongLong(&ok);
                if (!ok)
                    continue;
            }
            else
            {
                c.dateTime = QDateTime(QDate::fromString(text, Qt::ISODate), QTime(0, 0));
                if (!c.dateTime.isValid())
                    continue;
            }
            break;
        }
        compiled.append(c);
    }
    return compiled;
}

bool SearchSortModel::rulesPass(const QList<CompiledRule> &rules, const bool matchAll, const int sourceRow, const QModelIndex &sourceParent) const
{
    if (rules.isEmpty())
        return true;
    for (const CompiledRule &rule : rules)
    {
        const bool ok = ruleMatches(sourceRow, sourceParent, rule);
        if (matchAll && !ok)
            return false;
        if (!matchAll && ok)
            return true;
    }
    return matchAll;
}

bool SearchSortModel::ruleMatches(const int sourceRow, const QModelIndex &sourceParent, const CompiledRule &c) const
{
    using Op = FilterRule::Op;
    using Field = FilterRule::Field;

    const QAbstractItemModel *const model = sourceModel();
    const auto value = [&](const int column) { return model->data(model->index(sourceRow, column, sourceParent), UnderlyingDataRole); };

    switch (c.rule.field)
    {
    case Field::Name:
    case Field::Engine:
        {
            QString subject;
            if (c.rule.field == Field::Name)
            {
                subject = value(NAME).toString();
            }
            else
            {
                // merged rows carry every site that listed them
                const QVariant sources = model->data(model->index(sourceRow, ENGINE_NAME, sourceParent), SourcesRole);
                const QStringList sites = sources.isValid() ? sources.toStringList() : QStringList {value(ENGINE_NAME).toString()};
                // "Internet Archive" finds it, and so does "internetarchive", which is what older filters say
                subject = (sites + siteNames(sites)).join(u'\n');
            }
            bool found = false;
            if (c.rule.field == Field::Engine)
            {
                for (const QString &line : subject.split(u'\n'))
                    found = found || c.regex.match(line).hasMatch();
            }
            else
            {
                found = c.regex.match(subject).hasMatch();
            }
            switch (c.rule.op)
            {
            case Op::DoesNotContain:
            case Op::DoesNotContainWord:
            case Op::IsNot:
            case Op::DoesNotStartWith:
            case Op::DoesNotEndWith:
            case Op::DoesNotMatchPattern:
                return !found;
            default:
                return found;
            }
        }
    case Field::Size:
    case Field::Seeds:
    case Field::Leeches:
        {
            const int column = (c.rule.field == Field::Size) ? SIZE : ((c.rule.field == Field::Seeds) ? SEEDS : LEECHES);
            const double v = value(column).toDouble();
            // sizes compare within half a percent so "equal to 56 GB" matches 56.03 GB
            const double tolerance = (c.rule.field == Field::Size) ? (c.number * 0.005) : 0.0;
            switch (c.rule.op)
            {
            case Op::Equal: return std::abs(v - c.number) <= tolerance;
            case Op::NotEqual: return std::abs(v - c.number) > tolerance;
            case Op::Greater: return v > c.number;
            case Op::GreaterOrEqual: return v >= c.number;
            case Op::Less: return v < c.number;
            case Op::LessOrEqual: return v <= c.number;
            default: return true;
            }
        }
    case Field::PubDate:
        {
            const QDateTime date = value(PUB_DATE).toDateTime();
            if (!date.isValid())
                return false;
            switch (c.rule.op)
            {
            case Op::After: return date >= c.dateTime.addDays(1);
            case Op::Before: return date < c.dateTime;
            case Op::WithinLastDays: return date >= QDateTime::currentDateTime().addDays(-c.days);
            case Op::OlderThanDays: return date < QDateTime::currentDateTime().addDays(-c.days);
            default: return true;
            }
        }
    }
    return true;
}

void SearchSortModel::setColumnValueFilter(const int column, const QSet<QString> &values)
{
    if (values.isEmpty())
        m_columnValueFilters.remove(column);
    else
        m_columnValueFilters.insert(column, values);
    invalidateRowsFilter();
}

QSet<QString> SearchSortModel::columnValueFilter(const int column) const
{
    return m_columnValueFilters.value(column);
}

bool SearchSortModel::acceptsRowIgnoringColumn(const int sourceRow, const int column) const
{
    m_ignoredValueColumn = column;
    const bool accepted = filterAcceptsRow(sourceRow, {});
    m_ignoredValueColumn = -1;
    return accepted;
}

bool SearchSortModel::hasColumnValueFilters() const
{
    return !m_columnValueFilters.isEmpty();
}

void SearchSortModel::clearColumnValueFilters()
{
    if (m_columnValueFilters.isEmpty())
        return;
    m_columnValueFilters.clear();
    invalidateRowsFilter();
}

void SearchSortModel::setUserFilter(const QString &user, const QString &subject)
{
    static const QStringList littleWords {u"the"_s, u"a"_s, u"an"_s, u"of"_s, u"and"_s, u"&"_s, u"-"_s};
    m_user = user;
    m_subjectRegexes.clear();
    for (const QString &word : asConst(SearchSynonyms::splitTerms(subject)))
    {
        if (!littleWords.contains(word, Qt::CaseInsensitive))
        {
            m_subjectRegexes.append(QRegularExpression(SearchSynonyms::namePattern(word)
                , QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption));
        }
    }
    invalidateRowsFilter();
}

QString SearchSortModel::userFilter() const
{
    return m_user;
}

QStringList SearchSortModel::filterValues(const QAbstractItemModel *model, const int sourceRow, const int column, const QModelIndex &parent)
{
    if ((column == ENGINE_NAME) || (column == USER))
    {
        if (const QStringList values = model->data(model->index(sourceRow, column, parent), SourcesRole).toStringList(); !values.isEmpty())
            return (column == ENGINE_NAME) ? siteNames(values) : values;
    }
    return {filterValue(model, sourceRow, column, parent)};
}

QString SearchSortModel::filterValue(const QAbstractItemModel *model, const int sourceRow, const int column, const QModelIndex &parent)
{
    const QModelIndex index = model->index(sourceRow, column, parent);
    if (column == ENGINE_NAME)
        return siteNames({model->data(index, UnderlyingDataRole).toString()}).first();
    if (const QVariant value = model->data(index, FilterValueRole); value.isValid())
        return value.toString();
    QString text = model->data(index, Qt::DisplayRole).toString();
    if (column == WARNING)
    {
        // group warnings by kind: "Too small for 4K (0.7 GB) (+1 more)" -> "Too small for 4K"
        static const QRegularExpression details {u"\\s*\\(.*$"_s};
        text.remove(details);
    }
    return text;
}

bool SearchSortModel::filterAcceptsRow(const int sourceRow, const QModelIndex &sourceParent) const
{
    const QAbstractItemModel *const sourceModel = this->sourceModel();

    for (auto it = m_columnValueFilters.cbegin(); it != m_columnValueFilters.cend(); ++it)
    {
        if (it.key() == m_ignoredValueColumn)
            continue;
        // a merged row passes when any site that listed it is allowed
        QStringList values = filterValues(sourceModel, sourceRow, it.key(), sourceParent);
        // a filter from before has the names of the plugins' files
        if (it.key() == ENGINE_NAME)
        {
            const QModelIndex site = sourceModel->index(sourceRow, ENGINE_NAME, sourceParent);
            values.append(site.data(UnderlyingDataRole).toString());
            values.append(site.data(SourcesRole).toStringList());
        }
        if (std::ranges::none_of(values, [&it](const QString &value) { return it.value().contains(value); }))
            return false;
    }

    if (!m_user.isEmpty())
    {
        const QStringList users = filterValues(sourceModel, sourceRow, USER, sourceParent);
        if (std::ranges::none_of(users, [this](const QString &user) { return user.compare(m_user, Qt::CaseInsensitive) == 0; }))
            return false;
    }

    if (!m_subjectRegexes.isEmpty())
    {
        const auto cell = [sourceModel, sourceRow, &sourceParent](const int column)
        {
            return sourceModel->data(sourceModel->index(sourceRow, column, sourceParent), Qt::DisplayRole).toString();
        };
        const QString text = cell(NAME) + u" | "_s + cell(TITLE) + u" | "_s + cell(ARTIST);
        if (std::ranges::any_of(m_subjectRegexes, [&text](const QRegularExpression &word) { return !word.match(text).hasMatch(); }))
            return false;
    }

    if (!rulesPass(m_filterRules, m_filterRulesMatchAll, sourceRow, sourceParent)
        || !rulesPass(m_localRules, m_localRulesMatchAll, sourceRow, sourceParent))
        return false;

    if (m_isNameFilterEnabled && !m_searchTerm.isEmpty())
    {
        const QString name = sourceModel->data(sourceModel->index(sourceRow, NAME, sourceParent), UnderlyingDataRole).toString();
        for (const QRegularExpression &word : asConst(m_searchTermRegexes))
        {
            if (!word.match(name).hasMatch())
                return false;
        }
    }

    if ((m_minSize > 0) || (m_maxSize >= 0))
    {
        const qlonglong size = sourceModel->data(sourceModel->index(sourceRow, SIZE, sourceParent), UnderlyingDataRole).toLongLong();
        if (((m_minSize > 0) && (size < m_minSize))
            || ((m_maxSize > 0) && (size > m_maxSize)))
            return false;
    }

    if ((m_minSeeds > 0) || (m_maxSeeds >= 0))
    {
        const int seeds = sourceModel->data(sourceModel->index(sourceRow, SEEDS, sourceParent), UnderlyingDataRole).toInt();
        if (((m_minSeeds > 0) && (seeds < m_minSeeds))
            || ((m_maxSeeds > 0) && (seeds > m_maxSeeds)))
            return false;
    }

    if ((m_minLeeches > 0) || (m_maxLeeches >= 0))
    {
        const int leeches = sourceModel->data(sourceModel->index(sourceRow, LEECHES, sourceParent), UnderlyingDataRole).toInt();
        if (((m_minLeeches > 0) && (leeches < m_minLeeches))
            || ((m_maxLeeches > 0) && (leeches > m_maxLeeches)))
            return false;
    }

    return base::filterAcceptsRow(sourceRow, sourceParent);
}
