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

#include "searchfilterbuilder.h"

#include <QActionGroup>
#include <QComboBox>
#include <QDate>
#include <QDateEdit>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QMenu>
#include <QSpinBox>
#include <QStackedWidget>
#include <QLocale>
#include <QVBoxLayout>

#include "base/global.h"
#include "base/settingsstorage.h"
#include "gui/flowlayout.h"
#include "gui/shell/controls.h"

using Field = SearchSortModel::FilterRule::Field;
using Op = SearchSortModel::FilterRule::Op;

namespace
{
    const QString KEY_RULES = u"Search/FilterBuilder/Rules2"_s;
    const QString KEY_MATCH_ALL = u"Search/FilterBuilder/MatchAll"_s;
    const QString KEY_SEND_WORDS = u"Search/FilterBuilder/SendWordsToSites"_s;

    enum Editor
    {
        TextEditor,
        NumberEditor,
        DateEditor,
        DaysEditor
    };

    enum class Kind
    {
        Text,
        Number,
        Date
    };

    Kind kindOf(const Field field)
    {
        switch (field)
        {
        case Field::Size:
        case Field::Seeds:
        case Field::Leeches:
            return Kind::Number;
        case Field::PubDate:
            return Kind::Date;
        default:
            return Kind::Text;
        }
    }

    QList<std::pair<Op, QString>> opsFor(const Kind kind)
    {
        switch (kind)
        {
        case Kind::Number:
            return {
                {Op::Equal, SearchFilterBuilder::tr("equals")},
                {Op::NotEqual, SearchFilterBuilder::tr("does not equal")},
                {Op::Greater, SearchFilterBuilder::tr("is greater than")},
                {Op::GreaterOrEqual, SearchFilterBuilder::tr("is at least")},
                {Op::Less, SearchFilterBuilder::tr("is less than")},
                {Op::LessOrEqual, SearchFilterBuilder::tr("is at most")}
            };
        case Kind::Date:
            return {
                {Op::After, SearchFilterBuilder::tr("is after")},
                {Op::Before, SearchFilterBuilder::tr("is before")},
                {Op::WithinLastDays, SearchFilterBuilder::tr("is within the last")},
                {Op::OlderThanDays, SearchFilterBuilder::tr("is older than")}
            };
        default:
            return {
                {Op::Contains, SearchFilterBuilder::tr("contains")},
                {Op::DoesNotContain, SearchFilterBuilder::tr("does not contain")},
                {Op::ContainsWord, SearchFilterBuilder::tr("contains the word")},
                {Op::DoesNotContainWord, SearchFilterBuilder::tr("does not contain the word")},
                {Op::Is, SearchFilterBuilder::tr("equals")},
                {Op::IsNot, SearchFilterBuilder::tr("does not equal")},
                {Op::StartsWith, SearchFilterBuilder::tr("starts with")},
                {Op::DoesNotStartWith, SearchFilterBuilder::tr("does not start with")},
                {Op::EndsWith, SearchFilterBuilder::tr("ends with")},
                {Op::DoesNotEndWith, SearchFilterBuilder::tr("does not end with")},
                {Op::MatchesPattern, SearchFilterBuilder::tr("matches pattern (regex)")},
                {Op::DoesNotMatchPattern, SearchFilterBuilder::tr("does not match pattern (regex)")}
            };
        }
    }

    const QString KEY_PRESETS = u"Search/FilterBuilder/Presets"_s;

    // Saved filter sets: {"name": {"rules": ["field|op|unit|value", ...], "matchAll": true}}
    QJsonObject loadPresets()
    {
        const QString text = SettingsStorage::instance()->loadValue<QString>(KEY_PRESETS);
        if (text.isEmpty())
        {
            // starting examples (Name contains ...)
            return QJsonObject
            {
                {u"4K Dolby Vision"_s, QJsonObject {{u"rules"_s, QJsonArray {u"0|0|1|2160p"_s, u"0|0|1|DV"_s}}, {u"matchAll"_s, true}}},
                {u"4K Dolby Vision REMUX"_s, QJsonObject {{u"rules"_s, QJsonArray {u"0|0|1|2160p"_s, u"0|0|1|DV"_s, u"0|0|1|REMUX"_s}}, {u"matchAll"_s, true}}}
            };
        }
        return QJsonDocument::fromJson(text.toUtf8()).object();
    }

    void storePresets(const QJsonObject &presets)
    {
        SettingsStorage::instance()->storeValue(KEY_PRESETS, QString::fromUtf8(QJsonDocument(presets).toJson(QJsonDocument::Compact)));
    }

    // size units offered next to the number box
    const QList<std::pair<QString, double>> SIZE_UNITS
    {
        {u"MB"_s, 1e6},
        {u"GB"_s, 1e9},
        {u"TB"_s, 1e12}
    };
}

SearchFilterBuilder::SearchFilterBuilder(QWidget *parent, const Mode mode)
    : QWidget(parent)
    , m_flow {new FlowLayout(this, 0, 6, 6)}
    , m_button {new Pill(tr("Filter"), u"line.3.horizontal.decrease"_s, this)}
    , m_searchAgain {new Pill(tr("Search Again"), u"arrow.clockwise"_s, this)}
    , m_menu {new QMenu(this)}
    , m_mode(mode)
{
    QSizePolicy policy {QSizePolicy::Expanding, QSizePolicy::Preferred};
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
    m_button->setObjectName(u"filterMenu"_s);
    m_button->setToolTip(tr("Show only what fits: resolution, size, seeds, words in the name"));
    m_button->setMenu(m_menu);
    m_flow->addWidget(m_button);
    connect(m_menu, &QMenu::aboutToShow, this, &SearchFilterBuilder::fillMenu);
    fillMenu();

    m_searchAgain->setToolTip((mode == Mode::Search)
        ? tr("Starts a new search with these filters, sending their words to the sites")
        : tr("Runs this search again from scratch, sending these filters' words to the sites"));
    connect(m_searchAgain, &QAbstractButton::clicked, this, &SearchFilterBuilder::searchAgainRequested);
    m_flow->addWidget(m_searchAgain);

    if (m_mode == Mode::Search)
        load();
    updateChips();
}

void SearchFilterBuilder::addWidget(QWidget *widget, const bool isFirst)
{
    m_flow->addWidget(widget);
    if (!isFirst)
        return;
    // a flow only takes things at its end, so the others go behind it
    for (int i = 0, others = m_flow->count() - 1; i < others; ++i)
        m_flow->addItem(m_flow->takeAt(0));
}

void SearchFilterBuilder::fillMenu()
{
    m_menu->clear();
    m_menu->addAction(tr("Add Filter\u2026"), this, [this] { addRow(); });
    m_menu->addSeparator();

    const QJsonObject presets = loadPresets();
    m_menu->addSection(tr("Presets"));
    for (auto iter = presets.constBegin(); iter != presets.constEnd(); ++iter)
    {
        const QJsonObject preset = iter.value().toObject();
        QStringList rows;
        for (const QJsonValue &row : preset.value(u"rules").toArray())
            rows.append(row.toString());
        const bool isAll = preset.value(u"matchAll").toBool(true);
        QAction *action = m_menu->addAction(iter.key(), this, [this, rows, isAll] { setRows(rows, isAll); });
        action->setCheckable(true);
        action->setChecked(!rows.isEmpty() && (rows == serializedRows()) && (isAll == matchAll()));
    }
    QAction *saveAction = m_menu->addAction(tr("Save as Preset\u2026"), this, &SearchFilterBuilder::savePreset);
    saveAction->setEnabled(!m_rows.isEmpty());
    if (!presets.isEmpty())
    {
        QMenu *deleteMenu = m_menu->addMenu(tr("Delete Preset"));
        for (auto iter = presets.constBegin(); iter != presets.constEnd(); ++iter)
        {
            deleteMenu->addAction(iter.key(), this, [name = iter.key()]
            {
                QJsonObject all = loadPresets();
                all.remove(name);
                storePresets(all);
            });
        }
    }

    m_menu->addSeparator();
    auto *match = new QActionGroup(m_menu);
    for (const auto &[label, isAll] : {std::pair(tr("Match All Filters"), true), std::pair(tr("Match Any Filter"), false)})
    {
        QAction *action = m_menu->addAction(label, this, [this, isAll = isAll] { setMatchAll(isAll); });
        action->setCheckable(true);
        action->setActionGroup(match);
        action->setChecked(m_matchAll == isAll);
        action->setEnabled(m_rows.size() > 1);
    }
    if (m_mode == Mode::Search)
    {
        QAction *send = m_menu->addAction(tr("Send Their Words to the Sites"), this, [this](const bool isOn)
        {
            m_sendWords = isOn;
            onChanged();
        });
        send->setCheckable(true);
        send->setChecked(m_sendWords);
        send->setToolTip(tr("Adds the words from \"Name contains\" rules to the searches sent to the sites, so they return "
            "those releases instead of only their top results for the title. The plain search always runs too, and synonyms "
            "(2160p, 4K, UHD...) get their own searches. Other rules filter the results here."));
    }
    m_menu->addSeparator();
    QAction *clear = m_menu->addAction(tr("Clear Filters"), this, [this]
    {
        clearRows();
        onChanged();
    });
    clear->setEnabled(!m_rows.isEmpty());
}

void SearchFilterBuilder::setMatchAll(const bool matchAll)
{
    if (matchAll == m_matchAll)
        return;
    m_matchAll = matchAll;
    onChanged();
}

void SearchFilterBuilder::addEmptyRow()
{
    addRow();
}

bool SearchFilterBuilder::matchAll() const
{
    return m_matchAll;
}

QStringList SearchFilterBuilder::searchWords() const
{
    QStringList words;
    if ((m_mode != Mode::Search) || !m_sendWords)
        return words;
    for (const Row &row : m_rows)
    {
        const SearchSortModel::FilterRule rule = ruleOf(row);
        if ((rule.field == Field::Name) && ((rule.op == Op::Contains) || (rule.op == Op::ContainsWord)))
        {
            const QString text = rule.text.simplified();
            if (!text.isEmpty())
                words.append(text);
        }
    }
    return words;
}

bool SearchFilterBuilder::sendsWordsToSites() const
{
    return m_sendWords;
}

void SearchFilterBuilder::setSendsWordsToSites(const bool isOn)
{
    if (m_sendWords == isOn)
        return;
    m_sendWords = isOn;
    onChanged();
}

QJsonObject SearchFilterBuilder::presets()
{
    return loadPresets();
}

void SearchFilterBuilder::setPreset(const QString &name, const QStringList &rows, const bool matchAll)
{
    QJsonObject all = loadPresets();
    if (rows.isEmpty())
        all.remove(name);
    else
        all.insert(name, QJsonObject {{u"rules"_s, QJsonArray::fromStringList(rows)}, {u"matchAll"_s, matchAll}});
    storePresets(all);
}

QJsonObject SearchFilterBuilder::vocabulary()
{
    const auto opList = [](const Kind kind)
    {
        QJsonArray list;
        for (const auto &[op, label] : opsFor(kind))
            list.append(QJsonArray {static_cast<int>(op), label});
        return list;
    };
    const auto field = [](const Field f, const QString &label, const QString &kind)
    {
        return QJsonArray {static_cast<int>(f), label, kind};
    };
    QJsonArray units;
    for (const auto &unit : SIZE_UNITS)
        units.append(unit.first);
    return {
        {u"fields"_s, QJsonArray {
            field(Field::Name, tr("Name"), u"text"_s), field(Field::Size, tr("Size"), u"number"_s),
            field(Field::Seeds, tr("Seeders"), u"number"_s), field(Field::Leeches, tr("Leechers"), u"number"_s),
            field(Field::Engine, tr("Engine"), u"text"_s), field(Field::PubDate, tr("Published"), u"date"_s)}},
        {u"text"_s, opList(Kind::Text)}, {u"number"_s, opList(Kind::Number)}, {u"date"_s, opList(Kind::Date)},
        {u"units"_s, units}, {u"days"_s, QJsonArray {static_cast<int>(Op::WithinLastDays), static_cast<int>(Op::OlderThanDays)}}
    };
}

QStringList SearchFilterBuilder::requiredWords() const
{
    QStringList words;
    for (const Row &row : m_rows)
    {
        const SearchSortModel::FilterRule rule = ruleOf(row);
        if ((rule.field == Field::Name) && ((rule.op == Op::Contains) || (rule.op == Op::ContainsWord)))
        {
            const QString text = rule.text.simplified();
            if (!text.isEmpty())
                words.append(text);
        }
    }
    return words;
}

QStringList SearchFilterBuilder::serializedRows() const
{
    QStringList rows;
    for (const Row &row : m_rows)
        rows.append(serialize(row));
    return rows;
}

void SearchFilterBuilder::setRows(const QStringList &rows, const bool matchAll)
{
    m_loading = true;
    clearRows();
    for (const QString &entry : rows)
    {
        // field|op|unit|value (value may contain '|')
        const QStringList parts = entry.split(u'|');
        if (parts.size() < 4)
            continue;
        addRow({parts[0], parts[1], parts.mid(3).join(u'|'), parts[2]});
    }
    m_matchAll = matchAll;
    m_loading = false;
    updateChips();
    onChanged();
}

void SearchFilterBuilder::savePreset()
{
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Save preset"), tr("Name for these filters:")
        , QLineEdit::Normal, {}, &ok).trimmed();
    if (!ok || name.isEmpty())
        return;

    QJsonArray rules;
    for (const QString &row : serializedRows())
        rules.append(row);
    QJsonObject all = loadPresets();
    all.insert(name, QJsonObject {{u"rules"_s, rules}, {u"matchAll"_s, matchAll()}});
    storePresets(all);
}

QList<SearchSortModel::FilterRule> SearchFilterBuilder::rules() const
{
    QList<SearchSortModel::FilterRule> result;
    for (const Row &row : m_rows)
        result.append(ruleOf(row));
    return result;
}

SearchSortModel::FilterRule SearchFilterBuilder::ruleOf(const Row &row) const
{
    SearchSortModel::FilterRule rule;
    rule.field = static_cast<Field>(row.field->currentData().toInt());
    rule.op = static_cast<Op>(row.op->currentData().toInt());
    switch (kindOf(rule.field))
    {
    case Kind::Text:
        rule.text = row.text->text();
        break;
    case Kind::Number:
        {
            double value = row.number->value();
            if (rule.field == Field::Size)
                value *= SIZE_UNITS.value(row.sizeUnit->currentIndex()).second;
            rule.text = QString::number(value, 'f', 0);
        }
        break;
    case Kind::Date:
        rule.text = ((rule.op == Op::WithinLastDays) || (rule.op == Op::OlderThanDays))
            ? QString::number(row.days->value())
            : row.date->date().toString(Qt::ISODate);
        break;
    }
    return rule;
}

void SearchFilterBuilder::fillOps(Row &row) const
{
    const QSignalBlocker blocker {row.op};
    row.op->clear();
    for (const auto &[op, label] : opsFor(kindOf(static_cast<Field>(row.field->currentData().toInt()))))
        row.op->addItem(label, static_cast<int>(op));
}

void SearchFilterBuilder::showEditor(Row &row) const
{
    const auto field = static_cast<Field>(row.field->currentData().toInt());
    const auto op = static_cast<Op>(row.op->currentData().toInt());
    switch (kindOf(field))
    {
    case Kind::Text:
        row.editors->setCurrentIndex(TextEditor);
        row.text->setPlaceholderText((op == Op::MatchesPattern) || (op == Op::DoesNotMatchPattern)
            ? tr("e.g. 2160p.*(REMUX|HYBRID)") : tr("e.g. REMUX"));
        break;
    case Kind::Number:
        row.editors->setCurrentIndex(NumberEditor);
        row.sizeUnit->setVisible(field == Field::Size);
        row.number->setDecimals((field == Field::Size) ? 2 : 0);
        break;
    case Kind::Date:
        row.editors->setCurrentIndex(((op == Op::WithinLastDays) || (op == Op::OlderThanDays)) ? DaysEditor : DateEditor);
        break;
    }
}

void SearchFilterBuilder::addRow(const QStringList &saved)
{
    Row row;
    row.chip = new Pill({}, {}, this);
    row.chip->setObjectName(u"filterChip"_s);
    row.chip->setClosable(true);
    row.chip->setOn(true);
    row.popover = new Popover(this);
    row.widget = new QWidget(row.popover);
    row.widget->setMinimumWidth(470);
    row.widget->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    row.popover->content()->addWidget(row.widget);
    auto *layout = new QHBoxLayout(row.widget);
    layout->setContentsMargins(0, 0, 0, 0);

    row.field = new QComboBox(row.widget);
    row.field->addItem(tr("Name"), static_cast<int>(Field::Name));
    row.field->addItem(tr("Size"), static_cast<int>(Field::Size));
    row.field->addItem(tr("Seeders"), static_cast<int>(Field::Seeds));
    row.field->addItem(tr("Leechers"), static_cast<int>(Field::Leeches));
    row.field->addItem(tr("Engine"), static_cast<int>(Field::Engine));
    row.field->addItem(tr("Published"), static_cast<int>(Field::PubDate));
    layout->addWidget(row.field);

    row.op = new QComboBox(row.widget);
    row.op->setToolTip(tr("\"The word\" matches whole words only, so DV doesn't match DVD."));
    layout->addWidget(row.op);

    row.editors = new QStackedWidget(row.widget);
    row.text = new QLineEdit;
    row.text->setClearButtonEnabled(true);
    row.editors->addWidget(row.text);

    auto *numberBox = new QWidget;
    auto *numberLayout = new QHBoxLayout(numberBox);
    numberLayout->setContentsMargins(0, 0, 0, 0);
    row.number = new QDoubleSpinBox;
    row.number->setRange(0, 1e9);
    numberLayout->addWidget(row.number, 1);
    row.sizeUnit = new QComboBox;
    for (const auto &unit : SIZE_UNITS)
        row.sizeUnit->addItem(unit.first);
    row.sizeUnit->setCurrentIndex(1);
    numberLayout->addWidget(row.sizeUnit);
    row.editors->addWidget(numberBox);

    row.date = new QDateEdit(QDate::currentDate().addYears(-1));
    row.date->setCalendarPopup(true);
    row.date->setDisplayFormat(u"yyyy-MM-dd"_s);
    row.editors->addWidget(row.date);

    row.days = new QSpinBox;
    row.days->setRange(0, 100000);
    row.days->setValue(30);
    row.days->setSuffix(tr(" days"));
    row.editors->addWidget(row.days);
    // keep every row one line tall, whatever editor is showing
    row.editors->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    row.editors->setFixedHeight(row.field->sizeHint().height());
    layout->addWidget(row.editors, 1);

    // restore a saved rule: field|op|value|unit
    if (saved.size() >= 3)
    {
        row.field->setCurrentIndex(qMax(0, row.field->findData(saved[0].toInt())));
        fillOps(row);
        row.op->setCurrentIndex(qMax(0, row.op->findData(saved[1].toInt())));
        const auto field = static_cast<Field>(row.field->currentData().toInt());
        switch (kindOf(field))
        {
        case Kind::Text:
            row.text->setText(saved[2]);
            break;
        case Kind::Number:
            row.number->setValue(saved[2].toDouble());
            if (saved.size() >= 4)
                row.sizeUnit->setCurrentIndex(qBound(0, saved[3].toInt(), static_cast<int>(SIZE_UNITS.size()) - 1));
            break;
        case Kind::Date:
            if (saved[2].contains(u'-'))
                row.date->setDate(QDate::fromString(saved[2], Qt::ISODate));
            else
                row.days->setValue(saved[2].toInt());
            break;
        }
    }
    else
    {
        fillOps(row);
    }
    showEditor(row);

    QWidget *rowWidget = row.widget;
    connect(row.field, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, rowWidget]()
    {
        if (Row *r = findRow(rowWidget))
        {
            fillOps(*r);
            showEditor(*r);
        }
        onChanged();
    });
    connect(row.op, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, rowWidget]()
    {
        if (Row *r = findRow(rowWidget))
            showEditor(*r);
        onChanged();
    });
    connect(row.text, &QLineEdit::textChanged, this, &SearchFilterBuilder::onChanged);
    connect(row.number, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &SearchFilterBuilder::onChanged);
    connect(row.sizeUnit, qOverload<int>(&QComboBox::currentIndexChanged), this, &SearchFilterBuilder::onChanged);
    connect(row.date, &QDateEdit::dateChanged, this, &SearchFilterBuilder::onChanged);
    connect(row.days, qOverload<int>(&QSpinBox::valueChanged), this, &SearchFilterBuilder::onChanged);
    connect(row.chip, &Pill::closeClicked, this, [this, rowWidget] { removeRow(rowWidget); });
    connect(row.chip, &QAbstractButton::clicked, row.popover, [chip = row.chip, popover = row.popover, text = row.text]
    {
        popover->popUp(chip);
        text->setFocus();
        text->selectAll();
    });
    // one that was opened and left empty isn't a filter
    connect(row.popover, &Popover::closed, this, [this, rowWidget]
    {
        if (const Row *r = findRow(rowWidget); r && (kindOf(static_cast<Field>(r->field->currentData().toInt())) == Kind::Text) && r->text->text().trimmed().isEmpty())
            QMetaObject::invokeMethod(this, [this, rowWidget] { removeRow(rowWidget); }, Qt::QueuedConnection);
    });

    // before the button that searches again
    m_flow->removeWidget(m_searchAgain);
    m_flow->addWidget(row.chip);
    m_flow->addWidget(m_searchAgain);
    row.chip->show();
    m_rows.append(row);
    updateChips();

    if (!m_loading)
    {
        onChanged();
        QMetaObject::invokeMethod(row.chip, &QAbstractButton::click, Qt::QueuedConnection);
    }
}

SearchFilterBuilder::Row *SearchFilterBuilder::findRow(QWidget *rowWidget)
{
    for (Row &row : m_rows)
    {
        if (row.widget == rowWidget)
            return &row;
    }
    return nullptr;
}

void SearchFilterBuilder::removeRow(QWidget *rowWidget)
{
    for (qsizetype i = 0; i < m_rows.size(); ++i)
    {
        if (m_rows[i].widget == rowWidget)
        {
            const Row row = m_rows.takeAt(i);
            m_flow->removeWidget(row.chip);
            row.chip->hide();
            row.chip->deleteLater();
            row.popover->deleteLater();
            updateChips();
            onChanged();
            break;
        }
    }
}

void SearchFilterBuilder::clearRows()
{
    for (const Row &row : asConst(m_rows))
    {
        m_flow->removeWidget(row.chip);
        row.chip->hide();
        row.chip->deleteLater();
        row.popover->deleteLater();
    }
    m_rows.clear();
    updateChips();
}

// "2160p", "Not CAM", "Seeds \u2265 5"
QString SearchFilterBuilder::textOf(const Row &row) const
{
    const auto field = static_cast<Field>(row.field->currentData().toInt());
    const auto op = static_cast<Op>(row.op->currentData().toInt());
    const QString name = row.field->currentText();
    QString value;
    switch (kindOf(field))
    {
    case Kind::Text:
        value = row.text->text().trimmed();
        if (value.isEmpty())
            return tr("New Filter");
        if (field != Field::Name)
            return u"%1 %2 %3"_s.arg(name, row.op->currentText(), value);
        switch (op)
        {
        case Op::Contains:
        case Op::ContainsWord:
            return value;
        case Op::DoesNotContain:
        case Op::DoesNotContainWord:
            return tr("Not %1").arg(value);
        case Op::MatchesPattern:
            return u"/%1/"_s.arg(value);
        case Op::DoesNotMatchPattern:
            return tr("Not %1").arg(u"/%1/"_s.arg(value));
        default:
            return tr("Name %1 %2").arg(row.op->currentText(), value);
        }
    case Kind::Number:
        {
            static const QHash<int, QString> signs {{static_cast<int>(Op::Equal), u"="_s}, {static_cast<int>(Op::NotEqual), u"\u2260"_s}, {static_cast<int>(Op::Greater), u">"_s}
                , {static_cast<int>(Op::GreaterOrEqual), u"\u2265"_s}, {static_cast<int>(Op::Less), u"<"_s}, {static_cast<int>(Op::LessOrEqual), u"\u2264"_s}};
            value = QString::number(row.number->value());
            if (field == Field::Size)
                value += u' ' + row.sizeUnit->currentText();
            return u"%1 %2 %3"_s.arg(name, signs.value(static_cast<int>(op)), value);
        }
    default:
        if ((op == Op::WithinLastDays) || (op == Op::OlderThanDays))
            return ((op == Op::WithinLastDays) ? tr("Last %1 Days") : tr("Older Than %1 Days")).arg(row.days->value());
        return ((op == Op::After) ? tr("After %1") : tr("Before %1")).arg(QLocale().toString(row.date->date(), QLocale::ShortFormat));
    }
}

void SearchFilterBuilder::updateChips()
{
    for (const Row &row : asConst(m_rows))
    {
        row.chip->setText(textOf(row));
        row.chip->updateGeometry();
    }
    const bool isAny = !m_rows.isEmpty();
    m_button->setText((isAny && (m_rows.size() > 1) && !m_matchAll) ? tr("Any Of") : tr("Filter"));
    m_button->updateGeometry();
    m_searchAgain->setVisible(isAny && (m_mode == Mode::Results));
    updateGeometry();
}

void SearchFilterBuilder::onChanged()
{
    if (m_loading)
        return;
    updateChips();
    if (m_mode == Mode::Search)
        save();
    emit rulesChanged();
}

QString SearchFilterBuilder::serialize(const Row &row) const
{
    const auto field = static_cast<Field>(row.field->currentData().toInt());
    const auto op = static_cast<Op>(row.op->currentData().toInt());
    QString value;
    switch (kindOf(field))
    {
    case Kind::Text:
        value = row.text->text();
        break;
    case Kind::Number:
        value = QString::number(row.number->value());
        break;
    case Kind::Date:
        value = ((op == Op::WithinLastDays) || (op == Op::OlderThanDays))
            ? QString::number(row.days->value()) : row.date->date().toString(Qt::ISODate);
        break;
    }
    // value goes last but one; text values may contain '|', so it's joined back on load
    return QString::number(static_cast<int>(field)) + u'|' + QString::number(static_cast<int>(op))
        + u'|' + QString::number(row.sizeUnit->currentIndex()) + u'|' + value;
}

void SearchFilterBuilder::load()
{
    m_loading = true;
    const auto *storage = SettingsStorage::instance();
    const QStringList saved = storage->loadValue<QStringList>(KEY_RULES);
    for (const QString &entry : saved)
    {
        // stored as field|op|unit|value (value may contain '|')
        const QStringList parts = entry.split(u'|');
        if (parts.size() < 4)
            continue;
        const QString value = parts.mid(3).join(u'|');
        addRow({parts[0], parts[1], value, parts[2]});
    }
    m_matchAll = storage->loadValue<bool>(KEY_MATCH_ALL, true);
    m_sendWords = storage->loadValue<bool>(KEY_SEND_WORDS, true);
    m_loading = false;
    updateChips();
}

void SearchFilterBuilder::save() const
{
    QStringList saved;
    for (const Row &row : m_rows)
        saved.append(serialize(row));
    auto *storage = SettingsStorage::instance();
    storage->storeValue(KEY_RULES, saved);
    storage->storeValue(KEY_MATCH_ALL, matchAll());
    storage->storeValue(KEY_SEND_WORDS, m_sendWords);
}
