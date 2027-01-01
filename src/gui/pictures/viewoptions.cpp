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

#include "viewoptions.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QShortcut>
#include <QSlider>
#include <QTreeView>
#include <QVBoxLayout>

#include "base/global.h"
#include "listviews.h"
#include "picturerow.h"
#include "pictures.h"

ViewOptions::ViewOptions(QWidget *parent)
    : QWidget(parent, (Qt::Tool | Qt::WindowTitleHint | Qt::WindowCloseButtonHint | Qt::CustomizeWindowHint))
    , m_order {new QWidget(this)}
    , m_groupLabel {new QLabel(tr("Group By:"), m_order)}
    , m_group {new QComboBox(m_order)}
    , m_sort {new QComboBox(m_order)}
    , m_direction {new QComboBox(m_order)}
    , m_sizeLabel {new QLabel(this)}
    , m_size {new QSlider(Qt::Horizontal, this)}
    , m_spacingLabel {new QLabel(tr("Spacing:"), this)}
    , m_spacing {new QSlider(Qt::Horizontal, this)}
    , m_line {new QFrame(this)}
    , m_words {new QWidget(this)}
    , m_textSize {new QComboBox(m_words)}
    , m_place {new QWidget(m_words)}
    , m_below {new QRadioButton(tr("Bottom"), m_place)}
    , m_beside {new QRadioButton(tr("Right"), m_place)}
    , m_info {new QCheckBox(tr("Show item info"), this)}
    , m_pictures {new QCheckBox(tr("Show pictures"), this)}
    , m_stills {new QCheckBox(tr("Get stills from the file when\nthe page has no pictures"), this)}
    , m_everywhere {new QPushButton(tr("Use as Defaults"), this)}
{
    for (const QKeySequence &key : {QKeySequence(Qt::Key_Escape), QKeySequence(QKeySequence::Close)})
        connect(new QShortcut(key, this), &QShortcut::activated, this, &QWidget::close);
    setObjectName(u"viewOptions"_s);
    const auto line = [this]
    {
        auto *frame = new QFrame(this);
        frame->setFrameShape(QFrame::HLine);
        frame->setFrameShadow(QFrame::Sunken);
        return frame;
    };

    auto *order = new QFormLayout(m_order);
    order->setContentsMargins(0, 0, 0, 0);
    order->addRow(m_groupLabel, m_group);
    order->addRow(tr("Sort By:"), m_sort);
    order->addRow(QString(), m_direction);
    m_direction->addItem(tr("Ascending"), Qt::AscendingOrder);
    m_direction->addItem(tr("Descending"), Qt::DescendingOrder);

    m_size->setTickPosition(QSlider::TicksBelow);
    m_spacing->setRange(0, 100);
    m_spacing->setTickPosition(QSlider::TicksBelow);
    m_spacing->setTickInterval(15);

    auto *place = new QHBoxLayout(m_place);
    place->setContentsMargins(0, 0, 0, 0);
    place->addWidget(m_below);
    place->addWidget(m_beside);
    place->addStretch();
    auto *words = new QFormLayout(m_words);
    words->setContentsMargins(0, 0, 0, 0);
    words->addRow(tr("Text size:"), m_textSize);
    words->addRow(tr("Label position:"), m_place);
    m_textSize->addItem(tr("Standard"), 0);
    for (int size = 10; size <= 18; ++size)
        m_textSize->addItem(QString::number(size), size);
    m_line->setFrameShape(QFrame::HLine);
    m_line->setFrameShadow(QFrame::Sunken);
    m_everywhere->setToolTip(tr("Downloads and search results both look like this"));

    auto *all = new QVBoxLayout(this);
    all->setContentsMargins(16, 14, 16, 14);
    all->setSpacing(9);
    all->setSizeConstraint(QLayout::SetFixedSize);
    all->addWidget(m_order);
    all->addWidget(line());
    all->addWidget(m_sizeLabel);
    all->addWidget(m_size);
    all->addWidget(m_spacingLabel);
    all->addWidget(m_spacing);
    all->addWidget(m_line);
    all->addWidget(m_words);
    all->addWidget(line());
    all->addWidget(m_info);
    all->addWidget(m_pictures);
    all->addWidget(m_stills);
    all->addWidget(line());
    all->addWidget(m_everywhere, 0, Qt::AlignHCenter);
    m_size->setMinimumWidth(230);

    connect(m_group, &QComboBox::activated, this, [this](const int index)
    {
        if (m_views)
            m_views->look()->setGroup(m_group->itemData(index).toString());
    });
    const auto sort = [this]
    {
        if (m_views)
            m_views->list()->sortByColumn(m_sort->currentData().toInt(), m_direction->currentData().value<Qt::SortOrder>());
    };
    connect(m_sort, &QComboBox::activated, this, sort);
    connect(m_direction, &QComboBox::activated, this, sort);
    connect(m_size, &QSlider::valueChanged, this, [this](const int value)
    {
        if (m_views && !m_isUpdating)
            m_views->look()->setSize(value);
    });
    connect(m_spacing, &QSlider::valueChanged, this, [this](const int value)
    {
        if (m_views && !m_isUpdating)
            m_views->look()->setSpacing(value);
    });
    connect(m_textSize, &QComboBox::activated, this, [this](const int index)
    {
        if (m_views)
            m_views->look()->setTextSize(m_textSize->itemData(index).toInt());
    });
    connect(m_beside, &QRadioButton::toggled, this, [this](const bool on)
    {
        if (m_views && !m_isUpdating)
            m_views->look()->setTextBeside(on);
    });
    connect(m_info, &QCheckBox::toggled, this, [this](const bool on)
    {
        if (m_views && !m_isUpdating)
            m_views->look()->setInfoShown(on);
    });
    connect(m_pictures, &QCheckBox::toggled, this, [this](const bool on)
    {
        if (!m_isUpdating)
            Pictures::instance()->setEnabled(on);
    });
    connect(m_stills, &QCheckBox::toggled, this, [this](const bool on)
    {
        if (!m_isUpdating)
            Pictures::instance()->setSearchStillsEnabled(on);
    });
    connect(m_everywhere, &QPushButton::clicked, this, [this]
    {
        if (m_views)
            m_views->look()->useEverywhere();
    });
    connect(Pictures::instance(), &Pictures::switched, this, &ViewOptions::update);
    const auto *closeShortcut = new QShortcut((Qt::CTRL | Qt::Key_J), this);
    connect(closeShortcut, &QShortcut::activated, this, &QWidget::hide);
}

void ViewOptions::setViews(ListViews *views)
{
    if (m_views)
    {
        disconnect(m_views, nullptr, this, nullptr);
        disconnect(m_views->look(), nullptr, this, nullptr);
        disconnect(m_views->list()->header(), nullptr, this, nullptr);
    }
    m_views = views;
    if (!views)
    {
        hide();
        return;
    }
    connect(views, &ListViews::shown, this, &ViewOptions::update);
    connect(views->look(), &Look::changed, this, &ViewOptions::update);
    connect(views->list()->header(), &QHeaderView::sortIndicatorChanged, this, &ViewOptions::update);

    m_group->clear();
    m_group->addItem(tr("None"), QString());
    m_group->insertSeparator(1);
    for (const ListViews::Grouping &grouping : asConst(views->groupings()))
        m_group->addItem(grouping.name, grouping.id);
    m_sort->clear();
    for (const int column : asConst(views->sortColumns()))
        m_sort->addItem(views->list()->model()->headerData(column, Qt::Horizontal).toString(), column);
    update();
}

void ViewOptions::update()
{
    if (!m_views)
        return;

    m_isUpdating = true;
    const Look *look = m_views->look();
    const Look::Mode mode = m_views->mode();
    const bool isIcons = (mode == Look::Mode::Icons);
    const bool isGallery = (mode == Look::Mode::Gallery);
    const bool isSearch = (look == Look::of(Look::Where::Search));
    setWindowTitle(isSearch ? tr("Search Results") : tr("Downloads"));

    m_groupLabel->setVisible(isIcons);
    m_group->setVisible(isIcons);
    m_group->setCurrentIndex(std::max(0, m_group->findData(look->group())));
    m_sort->setCurrentIndex(m_sort->findData(m_views->list()->header()->sortIndicatorSection()));
    m_direction->setCurrentIndex(m_direction->findData(m_views->list()->header()->sortIndicatorOrder()));

    const bool hasPictures = Pictures::instance()->isEnabled();
    const QSize box = PictureRow::boxOf(look->size());
    m_sizeLabel->setText((isGallery ? tr("Pictures below: %1 \u00D7 %2") : tr("Picture size: %1 \u00D7 %2")).arg(QString::number(box.width()), QString::number(box.height())));
    const auto [least, most] = Look::range(look->mode());
    m_size->setRange(least, most);
    m_size->setTickInterval((most - least) / 8);
    m_size->setValue(look->size());
    m_size->setEnabled(hasPictures);
    m_sizeLabel->setEnabled(hasPictures);
    m_spacingLabel->setVisible(isIcons);
    m_spacing->setVisible(isIcons);
    m_spacing->setValue(look->spacing());

    m_line->setVisible(!isGallery);
    m_words->setVisible(!isGallery);
    static_cast<QFormLayout *>(m_words->layout())->setRowVisible(m_place, isIcons);
    m_textSize->setCurrentIndex(std::max(0, m_textSize->findData(look->textSize())));
    (look->isTextBeside() ? m_beside : m_below)->setChecked(true);

    m_info->setVisible(isIcons);
    m_info->setChecked(look->isInfoShown());
    m_pictures->setChecked(hasPictures);
    m_stills->setVisible(isSearch);
    m_stills->setEnabled(hasPictures);
    m_stills->setChecked(Pictures::instance()->areSearchStillsEnabled());
    m_isUpdating = false;
}
