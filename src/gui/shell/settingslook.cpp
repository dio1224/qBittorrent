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

#include "settingslook.h"

#include <algorithm>

#include <QAbstractButton>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QHeaderView>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPixmap>
#include <QRegularExpression>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

#include "base/global.h"
#include "formlook.h"
#include "gui/lineedit.h"
#include "motion.h"
#ifdef Q_OS_MACOS
#include "nativetoolbar.h"
#endif
#include "shellstyle.h"
#include "sidebar.h"
#include "symbols.h"
#include "wording.h"

namespace
{
    const int SIDE = 224;
    const int EDGE = 8;
    const int HEAD = 52;        // where the window's buttons and the title are
    const int MOST_MATCHES = 6;

    // A white symbol on a colored tile
    QIcon tile(const SettingsLook::Sign &sign)
    {
        QIcon icon;
        for (const qreal ratio : {1.0, 2.0, 3.0})
        {
            QPixmap pixmap {QSize(20, 20) * ratio};
            pixmap.setDevicePixelRatio(ratio);
            pixmap.fill(Qt::transparent);
            QPainter painter {&pixmap};
            painter.setRenderHint(QPainter::Antialiasing);
            QLinearGradient light {0, 0, 0, 20};
            light.setColorAt(0, sign.color.lighter(116));
            light.setColorAt(1, sign.color);
            painter.setPen(Qt::NoPen);
            painter.setBrush(light);
            painter.drawRoundedRect(QRectF(0, 0, 20, 20), 5.2, 5.2);
            Symbols::paint(&painter, QRectF(0, 0, 20, 20), sign.symbol, 11, Qt::white, 600);
            painter.end();
            icon.addPixmap(pixmap);
        }
        return icon;
    }

    class Frame final : public QWidget
    {
    public:
        using QWidget::QWidget;

    protected:
        void paintEvent(QPaintEvent *) override
        {
            QPainter painter {this};
            painter.setRenderHint(QPainter::Antialiasing);
            painter.fillRect(rect(), Shell::content(palette()));
            Shell::paintPanel(&painter, QRectF(EDGE, EDGE, SIDE, (height() - (2 * EDGE))), palette());
        }
    };

    // Where something that was looked for is
    class Flash final : public QWidget
    {
    public:
        Flash(QWidget *parent, const QRect &rect)
            : QWidget(parent)
        {
            setAttribute(Qt::WA_TransparentForMouseEvents);
            setGeometry(rect);
            m_strength.onChange([this](double) { update(); });
            m_strength.onDone([this] { deleteLater(); });
            QTimer::singleShot(650, this, [this] { m_strength.go(0, 700); });
            show();
            raise();
        }

    protected:
        void paintEvent(QPaintEvent *) override
        {
            QPainter painter {this};
            painter.setRenderHint(QPainter::Antialiasing);
            const QColor color = Shell::accent(palette());
            painter.setPen(QPen(Shell::faded(color, (0.8 * m_strength.now())), 1.5));
            painter.setBrush(Shell::faded(color, (0.16 * m_strength.now())));
            painter.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 8, 8);
        }

    private:
        Motion::Value m_strength {1};
    };

    QString plain(QString text)
    {
        text.remove(u'&');
        if (text.contains(u'<'))
            text.remove(QRegularExpression(u"<[^>]*>"_s));
        return text.simplified();
    }
}

SettingsLook::SettingsLook(QDialog *dialog, QListWidget *list, QStackedWidget *pages, QDialogButtonBox *buttons, const QList<Sign> &signs)
    : QObject(dialog)
    , m_dialog {dialog}
    , m_list {list}
    , m_pages {pages}
{
    for (const Sign &sign : signs)
        m_icons.append(tile(sign));

    dialog->setWindowFlag(Qt::ExpandedClientAreaHint);
    dialog->setWindowFlag(Qt::NoTitleBarBackgroundHint);
    dialog->setAttribute(Qt::WA_ContentsMarginsRespectsSafeArea, false);
    dialog->setMinimumSize(780, 520);

    auto *frame = new Frame(dialog);
    frame->setAttribute(Qt::WA_ContentsMarginsRespectsSafeArea, false);
    auto *side = new QWidget(frame);
    side->setFixedWidth(SIDE);
    auto *sideLayout = new QVBoxLayout(side);
    sideLayout->setContentsMargins(0, HEAD, 0, (EDGE + 8));
    sideLayout->setSpacing(6);
    m_field = new LineEdit(side);
    m_field->setProperty("capsule", true);
    m_field->setFixedHeight(28);
    m_field->setPlaceholderText(tr("Search"));
    m_field->setObjectName(u"settingsSearch"_s);
    auto *fieldRow = new QHBoxLayout;
    fieldRow->setContentsMargins(10, 0, 10, 0);
    fieldRow->addWidget(m_field);
    sideLayout->addLayout(fieldRow);
    m_sidebar = new Sidebar(side);
    m_sidebar->setObjectName(u"settingsList"_s);
    sideLayout->addWidget(m_sidebar, 1);

    auto *main = new QVBoxLayout;
    main->setContentsMargins(0, 0, 0, 0);
    main->setSpacing(0);
    m_title = new QLabel(frame);
    m_title->setFont(Shell::font(15, QFont::Bold));
    m_title->setFixedHeight(HEAD);
    m_title->setIndent(20);
    main->addWidget(m_title);
    pages->setParent(frame);
    main->addWidget(pages, 1);
    auto *buttonRow = new QHBoxLayout;
    buttonRow->setContentsMargins(20, 12, 20, 16);
    buttons->setParent(frame);
    buttonRow->addWidget(buttons);
    main->addLayout(buttonRow);

    auto *all = new QHBoxLayout(frame);
    all->setContentsMargins(EDGE, 0, 0, 0);
    all->setSpacing(0);
    all->addWidget(side);
    all->addLayout(main, 1);

    // what was there gives its place to the frame
    QLayout *old = dialog->layout();
    while (QLayoutItem *item = old->takeAt(0))
    {
        if (item->widget() && (item->widget() != buttons))
            item->widget()->hide();
        delete item;
    }
    old->setContentsMargins(0, 0, 0, 0);
    old->addWidget(frame);
    pages->show();
    buttons->show();

    for (QScrollArea *area : pages->findChildren<QScrollArea *>())
    {
        area->setFrameShape(QFrame::NoFrame);
        area->viewport()->setAutoFillBackground(false);
        if (QWidget *content = area->widget(); content && content->layout())
        {
            content->setAutoFillBackground(false);
            FormLook::apply(content, {20, 4, 20, 20});
        }
    }

    // notes in between are said more quietly
    for (QLabel *label : pages->findChildren<QLabel *>())
    {
        if (!label->font().italic())
            continue;
        label->setFont(Shell::font(11.5));
        label->setForegroundRole(QPalette::PlaceholderText);
    }
    for (QTableWidget *table : pages->findChildren<QTableWidget *>())
    {
        if (QLayout *around = table->parentWidget()->layout())
            around->setContentsMargins(20, 4, 20, 0);
        table->setFrameShape(QFrame::StyledPanel);
        table->horizontalHeader()->hide();
        table->verticalHeader()->hide();
        table->setShowGrid(false);
        table->setSelectionMode(QAbstractItemView::NoSelection);
        table->setFocusPolicy(Qt::NoFocus);
        table->horizontalHeader()->setStretchLastSection(false);
        table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
        table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
        table->horizontalHeader()->resizeSection(1, 230);
        for (int row = 0; row < table->rowCount(); ++row)
        {
            table->setRowHeight(row, 34);
            if (auto *box = qobject_cast<QCheckBox *>(table->cellWidget(row, 1)))
                FormLook::makeSwitch(box);
            if (auto *name = qobject_cast<QLabel *>(table->cellWidget(row, 0)))
            {
                name->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
                name->setIndent(8);
                name->setWordWrap(true);
            }
        }
    }

    connect(m_sidebar, &Sidebar::activated, this, &SettingsLook::activate);
    connect(list, &QListWidget::currentRowChanged, this, &SettingsLook::update);
    connect(m_field, &QLineEdit::textChanged, this, &SettingsLook::update);
    m_field->installEventFilter(this);
    update();
#ifdef Q_OS_MACOS
    dialog->winId();
    NativeToolbar::makeRoom(dialog);
    NativeToolbar::letMove(dialog, [dialog](const QPoint &pos)
    {
        const QWidget *under = dialog->childAt(pos);
        return (pos.y() < HEAD) && (!under || (under->focusPolicy() == Qt::NoFocus));
    });
#endif
}

bool SettingsLook::eventFilter(QObject *watched, QEvent *event)
{
    if ((watched == m_field) && (event->type() == QEvent::KeyPress))
    {
        // these two would close the window
        const int key = static_cast<QKeyEvent *>(event)->key();
        if ((key == Qt::Key_Return) || (key == Qt::Key_Enter))
        {
            const QString wanted = m_field->text().trimmed();
            const auto first = wanted.isEmpty() ? m_spots.cend() : std::ranges::find_if(std::as_const(m_spots), [&wanted](const Spot &spot)
            {
                return spot.widget && spot.text.contains(wanted, Qt::CaseInsensitive);
            });
            if (first != m_spots.cend())
                show(*first);       // to the first thing that was found
            return true;
        }
        if ((key == Qt::Key_Escape) && !m_field->text().isEmpty())
        {
            m_field->clear();
            return true;
        }
    }
    return QObject::eventFilter(watched, event);
}

void SettingsLook::collect()
{
    if (!m_spots.isEmpty())
        return;
    for (int i = 0; i < m_pages->count(); ++i)
    {
        for (QWidget *widget : m_pages->widget(i)->findChildren<QWidget *>())
        {
            QString text;
            if (const auto *box = qobject_cast<QGroupBox *>(widget))
                text = box->property("asForm").toBool() ? QString() : box->title();
            else if (const auto *label = qobject_cast<QLabel *>(widget))
                text = label->text();
            else if (const auto *button = qobject_cast<QAbstractButton *>(widget))
                text = button->text();
            else if (const auto *table = qobject_cast<QTableWidget *>(widget))
            {
                for (int row = 0; row < table->rowCount(); ++row)
                {
                    const QTableWidgetItem *item = table->item(row, 0);
                    const auto *cell = qobject_cast<QLabel *>(table->cellWidget(row, 0));
                    if (const QString name = plain(item ? item->text() : cell ? cell->text() : QString()); name.size() > 2)
                        m_spots.append({.page = i, .widget = widget, .row = row, .text = name});
                }
                continue;
            }
            text = plain(text);
            if ((text.size() > 2) && (text.size() < 160))
                m_spots.append({.page = i, .widget = widget, .text = text});
        }
    }
}

void SettingsLook::update()
{
    const QString wanted = m_field->text().trimmed();
    const int now = m_list->currentRow();
    QList<Sidebar::Row> rows;
    m_found.clear();
    if (!wanted.isEmpty())
        collect();
    for (int i = 0; i < m_list->count(); ++i)
    {
        const QListWidgetItem *item = m_list->item(i);
        if (item->isHidden())
            continue;
        QList<Sidebar::Row> matches;
        if (!wanted.isEmpty())
        {
            QStringList seen;
            for (const Spot &spot : std::as_const(m_spots))
            {
                if ((spot.page != i) || !spot.text.contains(wanted, Qt::CaseInsensitive) || seen.contains(spot.text))
                    continue;
                seen.append(spot.text);
                const QString id = u"spot/%1/%2"_s.arg(i).arg(matches.size());
                m_found.insert(id, spot);
                QString name = spot.text;
                while (name.endsWith(u':'))
                    name.chop(1);
                matches.append({.id = id, .name = name, .tip = spot.text, .depth = 1});
                if (matches.size() == MOST_MATCHES)
                    break;
            }
            if (matches.isEmpty() && !item->text().contains(wanted, Qt::CaseInsensitive))
                continue;
        }
        rows.append({.id = u"page/%1"_s.arg(i), .name = item->text(), .icon = m_icons.value(i), .isChosen = (i == now)});
        rows.append(matches);
    }
    m_sidebar->setRows(rows);
    if (now >= 0)
    {
        m_title->setText(m_list->item(now)->text());
        m_dialog->setWindowTitle(m_list->item(now)->text());
    }
}

void SettingsLook::activate(const QString &id)
{
    if (m_found.contains(id))
        show(m_found.value(id));
    else if (id.startsWith(u"page/"))
    {
        m_sidebar->setFocus();
        m_list->setCurrentRow(id.sliced(5).toInt());
    }
}

void SettingsLook::show(const Spot &spot)
{
    m_list->setCurrentRow(spot.page);
    if (!spot.widget)
        return;
    if (auto *table = qobject_cast<QTableWidget *>(spot.widget))
    {
        const QModelIndex index = table->model()->index(spot.row, 0);
        table->scrollTo(index, QAbstractItemView::PositionAtCenter);
        QTimer::singleShot(60, table, [table, index] { new Flash(table->viewport(), table->visualRect(index).united(table->visualRect(index.siblingAtColumn(1)))); });
        return;
    }
    QWidget *row = FormLook::rowOf(spot.widget);
    for (QWidget *parent = spot.widget->parentWidget(); parent; parent = parent->parentWidget())
    {
        if (auto *area = qobject_cast<QScrollArea *>(parent))
        {
            area->ensureWidgetVisible((row ? row : spot.widget.get()), 0, 80);
            break;
        }
    }
    if (row)
    {
        QTimer::singleShot(60, row, [row] { new Flash(row, row->rect().adjusted(3, 2, -3, -2)); });
        return;
    }
    QTimer::singleShot(60, spot.widget, [widget = spot.widget]
    {
        QWidget *parent = widget->parentWidget();
        QRect rect = widget->geometry();
        if (qobject_cast<QGroupBox *>(widget))
            rect.setHeight(std::min(rect.height(), 26));
        new Flash(parent, rect.adjusted(-6, -3, 6, 3));
    });
}
