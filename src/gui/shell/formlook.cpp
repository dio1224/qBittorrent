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

#include "formlook.h"

#include <algorithm>
#include <cmath>

#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSlider>
#include <QTextEdit>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>

#include "base/global.h"
#include "motion.h"
#include "shellstyle.h"
#include "wording.h"

namespace
{
    const int PAD = 14;             // from the edge of a box to what's in it
    const int ROW_HEIGHT = 40;
    const int GAP = 16;             // from one box to the next
    const int FIELD = 190;
    const int PATH = 250;
    const int CHOICE = 290;
    const QString HEADING = u"formHeading"_s;

    // Out of sight because somebody said so
    bool isGone(const QWidget *widget)
    {
        return widget->isHidden() && widget->testAttribute(Qt::WA_WState_ExplicitShowHide);
    }

    QString plain(QString text)
    {
        text.replace(u"&&"_s, u"\u0001"_s).remove(u'&').replace(u'\u0001', u'&');
        text = text.trimmed();
        while (text.endsWith(u':'))
            text.chop(1);
        return text;
    }

    bool isPicture(const QLabel *label)
    {
        return !label->pixmap().isNull() || label->text().isEmpty();
    }

    // Text and lists, which are as high as there's room
    bool isTall(const QWidget *widget)
    {
        return qobject_cast<const QAbstractScrollArea *>(widget);
    }

    // The knob of a switch glides
    class Glide final : public QObject
    {
    public:
        explicit Glide(QCheckBox *box)
            : QObject(box)
            , m_box {box}
        {
            m_place.onChange([this](const double value)
            {
                m_box->setProperty("switchPlace", value);
                m_box->update();
            });
            m_place.set(goal());
            connect(box, &QCheckBox::checkStateChanged, this, [this]
            {
                if (m_box->isVisible())
                    m_place.go(goal(), 220);
                else
                    m_place.set(goal());
            });
            box->installEventFilter(this);
        }

    private:
        // in the middle when it's different for several things
        double goal() const
        {
            return (m_box->checkState() == Qt::Checked) ? 1 : (m_box->checkState() == Qt::PartiallyChecked) ? 0.5 : 0;
        }

        bool eventFilter(QObject *watched, QEvent *event) override
        {
            // it can be set without anybody being told
            if ((watched == m_box) && (event->type() == QEvent::Paint) && !qFuzzyCompare((m_place.goal() + 1), (goal() + 1)))
                m_place.set(goal());
            return QObject::eventFilter(watched, event);
        }

        QCheckBox *m_box = nullptr;
        Motion::Value m_place;
    };

    // What a switch is called. A click on it counts, as it did when it was a part of it
    class SwitchName final : public QLabel
    {
    public:
        explicit SwitchName(QCheckBox *box)
            : QLabel(plain(box->text()))
            , m_box {box}
        {
            setToolTip(box->toolTip());
        }

    protected:
        void mousePressEvent(QMouseEvent *event) override
        {
            event->setAccepted(event->button() == Qt::LeftButton);
        }

        void mouseReleaseEvent(QMouseEvent *event) override
        {
            if ((event->button() == Qt::LeftButton) && rect().contains(event->position().toPoint()) && m_box)
                m_box->click();
        }

    private:
        QPointer<QCheckBox> m_box;
    };

    class Card;

    class Row final : public QWidget
    {
    public:
        Row(Card *card, QList<QWidget *> widgets, QWidget *owner);
        Row(Card *card, QLabel *name, QWidget *tall, QWidget *owner);
        Row(Card *card, QLayout *layout, QWidget *owner);

        bool canHaveNotes() const { return m_names && !m_hasSlider; }
        void addNote(QLabel *note);
        void look();

    private:
        bool eventFilter(QObject *watched, QEvent *event) override;
        void begin(Card *card, QWidget *owner);
        void watch(QWidget *widget);

        Card *m_card = nullptr;
        QVBoxLayout *m_names = nullptr;         // what it's called, and what there's to say about it
        QPointer<QWidget> m_name;
        bool m_hasSlider = false;               // it leaves too little room for more words
        QPointer<QWidget> m_owner;              // what it was in. It isn't shown itself, but may be told to go
        QPointer<QWidget> m_main;               // the control the name is about
        QList<QPointer<QWidget>> m_parts;       // without them there's nothing to show
    };

    // Rows that belong together
    class Card final : public QWidget
    {
    public:
        Card(QWidget *parent, const bool isFirst)
            : QWidget(parent)
            , m_top {isFirst ? 0 : GAP}
            , m_column {new QVBoxLayout(this)}
        {
            m_column->setContentsMargins(0, m_top, 0, 0);
            m_column->setSpacing(0);
        }

        Row *add(Row *row)
        {
            m_column->addWidget(row);
            m_rows.append(row);
            row->look();
            return row;
        }

        // What's in the other one goes on in the same box
        void goOnWith(Card *next)
        {
            m_next = next;
            next->m_isNext = true;
            next->m_top = 0;
            next->m_column->setContentsMargins({});
        }

        Row *firstRow() const
        {
            return m_rows.value(0);
        }

        void look()
        {
            const bool isWanted = std::ranges::any_of(asConst(m_rows), [](const Row *row) { return !isGone(row); });
            if (isWanted == isGone(this))
                setVisible(isWanted);
            update();
            // the one above ends in a different way when this one goes, and words above nothing say nothing
            const QList<QWidget *> others = parentWidget()->findChildren<QWidget *>(Qt::FindDirectChildrenOnly);
            QWidget *heading = nullptr;
            bool isAnyThere = false;
            for (QWidget *other : others)
            {
                other->update();
                if (other->objectName() == HEADING)
                    heading = other;
                else if (!isGone(other) && (qobject_cast<QGroupBox *>(other) || dynamic_cast<Card *>(other)))
                    isAnyThere = true;
            }
            if (heading && (isAnyThere == isGone(heading)))
                heading->setVisible(isAnyThere);
        }

    protected:
        void paintEvent(QPaintEvent *) override
        {
            QPainter painter {this};
            painter.setRenderHint(QPainter::Antialiasing);
            // where the box goes on in another one, the edge is out of sight
            QRectF box = QRectF(rect()).adjusted(0.5, (m_top + 0.5), -0.5, -0.5);
            if (m_isNext)
                box.setTop(-20);
            if (m_next && m_next->isVisibleTo(parentWidget()))
                box.setBottom(height() + 20);
            painter.setPen(QPen(Shell::line(palette()), 1));
            painter.setBrush(Shell::box(palette()));
            painter.drawRoundedRect(box, Shell::BOX_RADIUS, Shell::BOX_RADIUS);

            bool isFirst = !m_isNext;
            for (const Row *row : asConst(m_rows))
            {
                if (isGone(row))
                    continue;
                if (!isFirst)
                    painter.fillRect(QRectF(PAD, row->y(), (width() - PAD - 0.5), 0.5), Shell::faded(Shell::ink(palette()), 0.12));
                isFirst = false;
            }
        }

    private:
        int m_top = 0;
        QVBoxLayout *m_column = nullptr;
        QList<Row *> m_rows;
        QPointer<Card> m_next;
        bool m_isNext = false;
    };

    void Row::begin(Card *card, QWidget *owner)
    {
        m_card = card;
        m_owner = owner;
        setParent(card);
        setProperty("formRow", true);
        if (owner)
            owner->installEventFilter(this);
    }

    void Row::watch(QWidget *widget)
    {
        m_parts.append(widget);
        widget->installEventFilter(this);
    }

    Row::Row(Card *card, QList<QWidget *> widgets, QWidget *owner)
    {
        begin(card, owner);
        auto *line = new QHBoxLayout(this);
        line->setContentsMargins(PAD, 7, PAD, 7);
        line->setSpacing(10);
        line->addStrut(ROW_HEIGHT - 14);

        QCheckBox *toggle = qobject_cast<QCheckBox *>(widgets.first());
        QLabel *name = nullptr;
        const bool areAllWords = std::ranges::all_of(asConst(widgets), [](const QWidget *widget) { return qobject_cast<const QLabel *>(widget); });
        if (toggle)
        {
            widgets.removeFirst();
            name = new SwitchName(toggle);
            FormLook::makeSwitch(toggle);
            m_main = toggle;
            watch(toggle);
        }
        else if (auto *label = qobject_cast<QLabel *>(widgets.first()); label && (widgets.size() > 1) && !isPicture(label))
        {
            widgets.removeFirst();
            name = label;
            name->setText(plain(name->text()));
        }

        if (name)
        {
            m_name = name;
            name->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
            name->setWordWrap(true);
            name->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
            m_names = new QVBoxLayout;
            m_names->setContentsMargins({});
            m_names->setSpacing(2);
            m_names->addWidget(name);
            line->addLayout(m_names, 1);
        }

        const bool areButtons = !name && std::ranges::all_of(asConst(widgets), [](const QWidget *widget)
        {
            return qobject_cast<const QPushButton *>(widget) || qobject_cast<const QToolButton *>(widget);
        });
        if (areButtons)
            line->addStretch(1);
        for (QWidget *widget : asConst(widgets))
        {
            int stretch = 0;
            if (auto *label = qobject_cast<QLabel *>(widget))
            {
                if (!isPicture(label))
                    label->setForegroundRole(QPalette::PlaceholderText);
                // words by themselves
                if (!name && (widget == widgets.last()))
                {
                    if (areAllWords)
                        label->setFont(Shell::font(11.5));
                    label->setWordWrap(true);
                    stretch = 1;
                }
            }
            else if (qobject_cast<QLineEdit *>(widget))
            {
                widget->setMinimumWidth(std::max(widget->minimumWidth(), FIELD));
                stretch = 1;
            }
            else if (qobject_cast<QSlider *>(widget))
            {
                m_hasSlider = true;
                widget->setMinimumWidth(150);
                stretch = 3;
            }
            else if (widget->inherits("FileSystemPathEdit"))
            {
                widget->setMinimumWidth(PATH);
                stretch = name ? 0 : 1;
            }
            else if (auto *combo = qobject_cast<QComboBox *>(widget))
            {
                combo->setMinimumWidth(0);
                combo->setMaximumWidth(CHOICE);
                combo->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
                if (combo->isEditable())
                {
                    combo->setMinimumWidth(FIELD);
                    QEvent event {QEvent::StyleChange};
                    QCoreApplication::sendEvent(combo, &event);
                }
            }
            else if (qobject_cast<QAbstractSpinBox *>(widget))
            {
                widget->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
            }
            line->addWidget(widget, stretch);

            const bool isControl = !qobject_cast<QLabel *>(widget);
            if (isControl && !m_main)
                m_main = widget;
            // a switch with something else at its side goes by itself
            if (!toggle && (isControl || areAllWords))
                watch(widget);
        }
        if (std::ranges::all_of(asConst(widgets), [](const QWidget *widget) { return qobject_cast<const QRadioButton *>(widget); }) && !name)
            line->addStretch(1);
        if (toggle)
            line->addWidget(toggle);
        if (m_main && (m_main != toggle))
            m_main->installEventFilter(this);
    }

    Row::Row(Card *card, QLabel *name, QWidget *tall, QWidget *owner)
    {
        begin(card, owner);
        auto *column = new QVBoxLayout(this);
        column->setContentsMargins(PAD, 10, PAD, 10);
        column->setSpacing(6);
        if (name)
        {
            name->setText(plain(name->text()));
            m_name = name;
            m_main = tall;
            column->addWidget(name);
        }
        // the box is its frame
        auto *area = static_cast<QAbstractScrollArea *>(tall);
        area->setFrameShape(QFrame::NoFrame);
        area->viewport()->setAutoFillBackground(false);
        QPalette palette = area->viewport()->palette();
        palette.setColor(QPalette::Base, Qt::transparent);
        area->viewport()->setPalette(palette);
        column->addWidget(tall);
        const bool isView = qobject_cast<QAbstractItemView *>(tall);
        tall->setMinimumHeight(isView ? 140 : qobject_cast<QScrollArea *>(tall) ? 40 : 76);
        tall->setMaximumHeight(isView ? 140 : 100);
        if (auto *tree = qobject_cast<QTreeView *>(tall))
        {
            QPalette head = tree->header()->palette();
            head.setColor(QPalette::Base, Qt::transparent);
            tree->header()->setPalette(head);
            tree->header()->viewport()->setAutoFillBackground(false);
            tree->header()->setStretchLastSection(true);
        }
        watch(tall);
    }

    Row::Row(Card *card, QLayout *layout, QWidget *owner)
    {
        begin(card, owner);
        for (int i = 0; i < layout->count(); ++i)
        {
            if (QWidget *widget = layout->itemAt(i)->widget())
                watch(widget);
        }
        QWidget *before = layout->parentWidget();
        setLayout(layout);
        delete before;
        layout->setContentsMargins(PAD, 10, PAD, 10);
    }

    void Row::addNote(QLabel *note)
    {
        note->setFont(Shell::font(11.5));
        note->setForegroundRole(QPalette::PlaceholderText);
        note->setWordWrap(true);
        note->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        // one that says nothing yet takes no room
        class Item final : public QWidgetItem
        {
        public:
            using QWidgetItem::QWidgetItem;
            bool isEmpty() const override { return QWidgetItem::isEmpty() || static_cast<const QLabel *>(wid)->text().isEmpty(); }
        };
        note->setParent(this);
        m_names->addItem(new Item(note));
    }

    void Row::look()
    {
        const bool isWanted = !(m_owner && isGone(m_owner)) && (m_parts.isEmpty() || std::ranges::any_of(asConst(m_parts), [](const QPointer<QWidget> &part)
        {
            return part && !isGone(part);
        }));
        if (isWanted == isGone(this))
            setVisible(isWanted);
        if (m_owner && (m_owner->isEnabledTo(m_owner->parentWidget()) != isEnabledTo(m_card)))
            setEnabled(m_owner->isEnabledTo(m_owner->parentWidget()));
        if (m_name && m_main)
            m_name->setEnabled(m_main->isEnabledTo(this));
        m_card->look();
    }

    bool Row::eventFilter(QObject *watched, QEvent *event)
    {
        switch (event->type())
        {
        case QEvent::HideToParent:
        case QEvent::ShowToParent:
        case QEvent::EnabledChange:
            look();
            break;
        default:
            break;
        }
        return QWidget::eventFilter(watched, event);
    }

    // The switch of a group stands above what it's for, and goes where the group goes
    class GroupSwitch final : public QCheckBox
    {
    public:
        explicit GroupSwitch(QGroupBox *group)
            : QCheckBox(plain(group->title()))
            , m_group {group}
        {
            setObjectName(group->objectName() + u"Switch");
            setToolTip(group->toolTip());
            setChecked(group->isChecked());
            connect(group, &QGroupBox::toggled, this, &QCheckBox::setChecked);
            connect(this, &QCheckBox::toggled, group, &QGroupBox::setChecked);
            group->installEventFilter(this);
            // it can be set without anybody being told. What's in it always notices
            for (QWidget *part : group->findChildren<QWidget *>(Qt::FindDirectChildrenOnly))
                part->installEventFilter(this);
        }

        void follow()
        {
            const bool isWanted = !isGone(m_group);
            if (isWanted == isGone(this))
                setVisible(isWanted);
            if (QWidget *around = m_group->parentWidget(); around && (m_group->isEnabledTo(around) != isEnabled()))
                setEnabled(m_group->isEnabledTo(around));
        }

    private:
        bool eventFilter(QObject *watched, QEvent *event) override
        {
            if ((watched == m_group) && ((event->type() == QEvent::HideToParent) || (event->type() == QEvent::ShowToParent) || (event->type() == QEvent::EnabledChange)))
                follow();
            else if ((watched != m_group) && (event->type() == QEvent::EnabledChange))
                setChecked(m_group->isChecked());
            return QCheckBox::eventFilter(watched, event);
        }

        QGroupBox *m_group = nullptr;
    };

    // What a switch is for is only there when it's on. It comes out from under the row with the switch, and goes back there
    class Fold final : public QWidget
    {
    public:
        Fold(QWidget *parent, QGroupBox *group, const QCheckBox *toggle, Card *head)
            : QWidget(parent)
            , m_group {group}
            , m_head {head}
            , m_isOpen {toggle->isChecked()}
            , m_part {m_isOpen ? 1.0 : 0.0}
        {
            QSizePolicy policy {QSizePolicy::Preferred, QSizePolicy::Fixed};
            policy.setHeightForWidth(true);
            setSizePolicy(policy);
            // set explicitly, somebody may have hidden it before
            const bool wasGone = isGone(group);
            group->setParent(this);
            group->setVisible(!wasGone);
            setVisible(m_isOpen);
            m_part.onChange([this](double) { updateGeometry(); });
            m_part.onDone([this] { setVisible(m_isOpen); m_head->update(); });
            connect(toggle, &QCheckBox::toggled, this, [this](const bool isOn)
            {
                m_isOpen = isOn;
                if (!m_head->isVisible())
                {
                    m_part.set(isOn ? 1 : 0);
                    setVisible(isOn);
                    return;
                }
                if (isOn)
                    show();
                m_head->update();
                m_part.go((isOn ? 1 : 0), 260);
            });
        }

        bool isOpen() const { return m_isOpen; }
        Card *head() const { return m_head; }

        QSize sizeHint() const override { return {m_group->sizeHint().width(), heightForWidth(m_group->sizeHint().width())}; }
        QSize minimumSizeHint() const override { return {m_group->minimumSizeHint().width(), heightForWidth(std::max(width(), m_group->minimumSizeHint().width()))}; }
        bool hasHeightForWidth() const override { return true; }
        int heightForWidth(const int width) const override { return static_cast<int>(std::lround(m_part.now() * wholeHeight(width))); }

    protected:
        bool event(QEvent *event) override
        {
            if (event->type() == QEvent::LayoutRequest)
            {
                updateGeometry();
                place();
            }
            return QWidget::event(event);
        }

        void resizeEvent(QResizeEvent *event) override
        {
            QWidget::resizeEvent(event);
            place();
        }

    private:
        int wholeHeight(const int width) const
        {
            const QLayout *inside = m_group->layout();
            if (isGone(m_group) || !inside)
                return 0;
            return inside->hasHeightForWidth() ? inside->totalHeightForWidth(width) : inside->totalSizeHint().height();
        }

        void place()
        {
            m_group->setGeometry(0, 0, width(), wholeHeight(width()));
        }

        QGroupBox *m_group = nullptr;
        Card *m_head = nullptr;
        bool m_isOpen = false;
        Motion::Value m_part;
    };

    struct Piece
    {
        enum class Kind
        {
            Line,       // widgets next to each other
            Tall,
            Other,      // a layout that's kept as it is
            Group,
            Loose       // not in a box
        };

        Kind kind = Kind::Line;
        QList<QWidget *> widgets;
        QLayout *layout = nullptr;
        QWidget *owner = nullptr;
        bool goesOn = false;        // from the line before
    };

    bool isAcross(const QLayout *layout)
    {
        const auto *box = qobject_cast<const QBoxLayout *>(layout);
        return box && ((box->direction() == QBoxLayout::LeftToRight) || (box->direction() == QBoxLayout::RightToLeft));
    }

    bool isDown(const QLayout *layout)
    {
        return qobject_cast<const QBoxLayout *>(layout) && !isAcross(layout);
    }

    bool areOnlyButtons(QLayout *layout)
    {
        for (int i = 0; i < layout->count(); ++i)
        {
            QLayoutItem *item = layout->itemAt(i);
            if (item->layout() || (item->widget() && !qobject_cast<QAbstractButton *>(item->widget())))
                return false;
        }
        return true;
    }

    // Whether every part of it can go into a line
    bool isPlain(QLayout *layout)
    {
        const auto *grid = qobject_cast<QGridLayout *>(layout);
        for (int i = 0; i < layout->count(); ++i)
        {
            QLayoutItem *item = layout->itemAt(i);
            if (QLayout *inner = item->layout())
            {
                if (!isAcross(inner) || !isPlain(inner))
                    return false;
            }
            else if (QWidget *widget = item->widget())
            {
                if (isAcross(layout) && (isTall(widget) || qobject_cast<QGroupBox *>(widget)))
                    return false;
                if (grid)
                {
                    int row = 0, column = 0, rows = 0, columns = 0;
                    grid->getItemPosition(i, &row, &column, &rows, &columns);
                    const auto *label = qobject_cast<QLabel *>(widget);
                    if ((rows > 1) && !(label && isPicture(label)))
                        return false;
                }
            }
        }
        return true;
    }

    // Everything out of a line, in order. It's gone afterwards
    void empty(QLayout *layout, QList<QWidget *> &widgets)
    {
        while (QLayoutItem *item = layout->takeAt(0))
        {
            if (QLayout *inner = item->layout())
            {
                empty(inner, widgets);
                continue;
            }
            if (item->widget())
                widgets.append(item->widget());
            delete item;
        }
        delete layout;
    }

    void take(QLayout *layout, QList<Piece> &pieces, QWidget *owner);

    void takeWidget(QWidget *widget, QList<Piece> &pieces, QWidget *owner)
    {
        if (qobject_cast<QGroupBox *>(widget))
            return pieces.append({.kind = Piece::Kind::Group, .widgets = {widget}, .owner = owner});
        if (qobject_cast<QDialogButtonBox *>(widget))
            return pieces.append({.kind = Piece::Kind::Loose, .widgets = {widget}, .owner = owner});
        if (isTall(widget))
            return pieces.append({.kind = Piece::Kind::Tall, .widgets = {widget}, .owner = owner});
        // something that only held others together is still there to be told to go, but takes no room
        if (QLayout *inside = widget->layout(); inside && ((qstrcmp(widget->metaObject()->className(), "QWidget") == 0) || widget->property("formPart").toBool()))
        {
            take(inside, pieces, widget);
            widget->setAttribute(Qt::WA_TransparentForMouseEvents);
            widget->setFixedSize(0, 0);
            return;
        }
        pieces.append({.kind = Piece::Kind::Line, .widgets = {widget}, .owner = owner});
    }

    void takeLine(const QList<QWidget *> &widgets, QList<Piece> &pieces, QWidget *owner)
    {
        QList<QWidget *> line;
        bool goesOn = false;
        const auto finish = [&]
        {
            if (line.isEmpty())
                return;
            if (line.size() == 1)
            {
                const qsizetype before = pieces.size();
                takeWidget(line.first(), pieces, owner);
                if (pieces.size() > before)
                    pieces[before].goesOn = goesOn;
            }
            else
            {
                pieces.append({.kind = Piece::Kind::Line, .widgets = line, .owner = owner, .goesOn = goesOn});
            }
            goesOn = true;
            line.clear();
        };
        for (qsizetype i = 0; i < widgets.size(); ++i)
        {
            QWidget *widget = widgets[i];
            const auto *label = qobject_cast<QLabel *>(widget);
            const bool isName = label && label->text().trimmed().endsWith(u':') && ((i + 1) < widgets.size()) && !qobject_cast<QLabel *>(widgets[i + 1]);
            if (isTall(widget))
            {
                // with its name in front of it
                const bool hasName = (line.size() == 1) && qobject_cast<QLabel *>(line.first());
                pieces.append({.kind = Piece::Kind::Tall, .widgets = (hasName ? QList<QWidget *> {line.takeFirst(), widget} : QList<QWidget *> {widget}), .owner = owner});
                finish();
                continue;
            }
            if (isName && !line.isEmpty() && std::ranges::all_of(asConst(line), [](const QWidget *before)
            {
                const auto *label = qobject_cast<const QLabel *>(before);
                return label && isPicture(label);
            }))
            {
                // a sign in front of a name goes behind it
                line.prepend(widget);
                continue;
            }
            if (isName || qobject_cast<QCheckBox *>(widget) || qobject_cast<QGroupBox *>(widget))
                finish();
            line.append(widget);
            if (qobject_cast<QGroupBox *>(widget))
                finish();
        }
        finish();
    }

    // Takes a layout apart. It's gone afterwards, unless it's one that is kept
    void take(QLayout *layout, QList<Piece> &pieces, QWidget *owner)
    {
        if (isDown(layout) || !(isAcross(layout) || qobject_cast<QGridLayout *>(layout) || qobject_cast<QFormLayout *>(layout)))
        {
            while (QLayoutItem *item = layout->takeAt(0))
            {
                if (QLayout *inner = item->layout())
                {
                    take(inner, pieces, owner);
                    continue;
                }
                if (item->widget())
                    takeWidget(item->widget(), pieces, owner);
                delete item;
            }
            delete layout;
            return;
        }

        if (isAcross(layout) && (layout->count() == 2) && layout->itemAt(0)->widget() && isTall(layout->itemAt(0)->widget())
            && layout->itemAt(1)->layout() && areOnlyButtons(layout->itemAt(1)->layout()))
        {
            // a list with its buttons next to it: they go below
            QList<QWidget *> widgets;
            empty(layout, widgets);
            pieces.append({.kind = Piece::Kind::Tall, .widgets = {widgets.takeFirst()}, .owner = owner});
            pieces.append({.kind = Piece::Kind::Line, .widgets = widgets, .owner = owner});
            return;
        }

        if (!isPlain(layout))
        {
            (new QWidget)->setLayout(layout);       // that's where it waits
            pieces.append({.kind = Piece::Kind::Other, .layout = layout, .owner = owner});
            return;
        }

        if (isAcross(layout))
        {
            QList<QWidget *> widgets;
            empty(layout, widgets);
            return takeLine(widgets, pieces, owner);
        }

        // a table: line by line
        struct Cell
        {
            int row = 0;
            int column = 0;
            QLayoutItem *item = nullptr;
        };
        QList<Cell> cells;
        auto *grid = qobject_cast<QGridLayout *>(layout);
        auto *form = qobject_cast<QFormLayout *>(layout);
        while (layout->count() > 0)
        {
            Cell cell;
            int rows = 1;
            if (grid)
            {
                int columns = 1;
                grid->getItemPosition(0, &cell.row, &cell.column, &rows, &columns);
            }
            else
            {
                QFormLayout::ItemRole role;
                form->getItemPosition(0, &cell.row, &role);
                cell.column = (role == QFormLayout::FieldRole) ? 1 : 0;
            }
            cell.item = layout->takeAt(0);
            // a picture that stood next to several lines has no place anymore
            if ((rows > 1) && cell.item->widget())
            {
                cell.item->widget()->hide();
                delete cell.item;
                continue;
            }
            cells.append(cell);
        }
        std::ranges::stable_sort(cells, [](const Cell &left, const Cell &right)
        {
            return (left.row != right.row) ? (left.row < right.row) : (left.column < right.column);
        });
        for (qsizetype i = 0; i < cells.size();)
        {
            const int row = cells[i].row;
            QList<QWidget *> widgets;
            for (; (i < cells.size()) && (cells[i].row == row); ++i)
            {
                QLayoutItem *item = cells[i].item;
                if (QLayout *inner = item->layout())
                {
                    empty(inner, widgets);
                    continue;
                }
                if (item->widget())
                    widgets.append(item->widget());
                delete item;
            }
            takeLine(widgets, pieces, owner);
        }
        delete layout;
    }

    void build(QWidget *page, QVBoxLayout *column, const QList<Piece> &pieces, bool isFirst, Card *above);

    void buildGroup(QGroupBox *group, QWidget *page, QVBoxLayout *column, const bool isFirst)
    {
        group->setProperty("asForm", true);
        group->setFocusPolicy(Qt::NoFocus);
        QEvent event {QEvent::StyleChange};
        QCoreApplication::sendEvent(group, &event);     // nothing is drawn around it anymore

        QList<Piece> pieces;
        if (group->layout())
            take(group->layout(), pieces, nullptr);
        auto *inside = new QVBoxLayout(group);
        inside->setContentsMargins({});
        inside->setSpacing(0);

        if (group->isCheckable())
        {
            auto *head = new Card(page, isFirst);
            column->addWidget(head);
            build(group, inside, pieces, false, head);
            auto *toggle = new GroupSwitch(group);
            head->add(new Row(head, {toggle}, nullptr));
            column->addWidget(new Fold(page, group, toggle, head));
            toggle->follow();
            return;
        }

        if (const QString title = plain(Wording::titleOfOurs(group->title())); !title.isEmpty())
        {
            auto *heading = new QLabel(title, group);
            heading->setObjectName(HEADING);
            heading->setFont(Shell::font(13, QFont::DemiBold));
            // margins of its own are lost with a new style
            auto *line = new QHBoxLayout;
            line->setContentsMargins((PAD - 4), (isFirst ? 2 : (GAP + 8)), PAD, 8);
            line->addWidget(heading);
            inside->addLayout(line);
        }
        column->addWidget(group);
        build(group, inside, pieces, true, nullptr);
    }

    void build(QWidget *page, QVBoxLayout *column, const QList<Piece> &pieces, bool isFirst, Card *above)
    {
        Card *card = nullptr;
        Row *last = nullptr;
        Row *leader = nullptr;      // of rows that were one line
        const auto cardNow = [&]
        {
            if (!card)
            {
                card = new Card(page, isFirst);
                column->addWidget(card);
                if (above)
                    above->goOnWith(card);
                isFirst = false;
                above = nullptr;
            }
            return card;
        };
        for (qsizetype i = 0; i < pieces.size(); ++i)
        {
            const Piece &piece = pieces[i];
            switch (piece.kind)
            {
            case Piece::Kind::Line:
                if (auto *label = (piece.widgets.size() == 1) ? qobject_cast<QLabel *>(piece.widgets.first()) : nullptr)
                {
                    const Piece *next = ((i + 1) < pieces.size()) ? &pieces[i + 1] : nullptr;
                    if (next && (next->kind == Piece::Kind::Tall) && (next->widgets.size() == 1) && !label->text().isEmpty())
                    {
                        Card *now = cardNow();
                        last = leader = now->add(new Row(now, label, next->widgets.first(), next->owner));
                        ++i;
                        break;
                    }
                    if (leader && leader->canHaveNotes() && !piece.owner)
                    {
                        leader->addNote(label);
                        break;
                    }
                }
                {
                    Card *now = cardNow();
                    last = now->add(new Row(now, piece.widgets, piece.owner));
                    if (!piece.goesOn || !leader)
                        leader = last;
                }
                break;
            case Piece::Kind::Tall:
                {
                    Card *now = cardNow();
                    auto *name = (piece.widgets.size() > 1) ? qobject_cast<QLabel *>(piece.widgets.first()) : nullptr;
                    last = leader = now->add(new Row(now, name, piece.widgets.last(), piece.owner));
                }
                break;
            case Piece::Kind::Other:
                {
                    Card *now = cardNow();
                    last = leader = now->add(new Row(now, piece.layout, piece.owner));
                }
                break;
            case Piece::Kind::Loose:
                {
                    card = nullptr;
                    last = leader = nullptr;
                    column->addStretch(1);
                    auto *line = new QHBoxLayout;
                    line->setContentsMargins(0, (GAP + 2), 0, 0);
                    line->addWidget(piece.widgets.first());
                    column->addLayout(line);
                }
                break;
            case Piece::Kind::Group:
                card = nullptr;
                last = leader = nullptr;
                buildGroup(static_cast<QGroupBox *>(piece.widgets.first()), page, column, isFirst);
                isFirst = false;
                above = nullptr;
                break;
            }
        }
    }
}

void FormLook::makeSwitch(QCheckBox *box)
{
    if (box->property("asSwitch").toBool())
        return;
    box->setProperty("asSwitch", true);
    box->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    if (box->accessibleName().isEmpty())
        box->setAccessibleName(plain(box->text()));
    // it had room around it that a switch doesn't need
    QEvent event {QEvent::StyleChange};
    QCoreApplication::sendEvent(box, &event);
    box->updateGeometry();
    new Glide(box);
}

void FormLook::join(QWidget *part)
{
    part->setProperty("formPart", true);
}

void FormLook::apply(QWidget *page, const QMargins &margins)
{
    QLayout *layout = page->layout();
    if (!layout || page->property("asForm").toBool())
        return;
    page->setProperty("asForm", true);
    QList<Piece> pieces;
    take(layout, pieces, nullptr);
    auto *column = new QVBoxLayout(page);
    column->setContentsMargins(margins);
    column->setSpacing(0);
    build(page, column, pieces, true, nullptr);
    if (pieces.isEmpty() || (pieces.last().kind != Piece::Kind::Loose))
        column->addStretch(1);
}

QWidget *FormLook::rowOf(QWidget *widget)
{
    for (QWidget *now = widget; now && !now->isWindow(); now = now->parentWidget())
    {
        if (!now->property("formRow").toBool())
            continue;
        // in a part that isn't open: where it's opened
        QWidget *row = now;
        for (QWidget *around = now; around && !around->isWindow(); around = around->parentWidget())
        {
            if (const auto *fold = dynamic_cast<Fold *>(around); fold && !fold->isOpen())
                row = fold->head()->firstRow();
        }
        return row;
    }
    return nullptr;
}
