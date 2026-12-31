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

#include "filetree.h"

#include <algorithm>
#include <functional>

#include <QHBoxLayout>
#include <QHash>
#include <QHeaderView>
#include <QLabel>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "base/global.h"
#include "base/utils/compare.h"
#include "base/utils/misc.h"
#include "gui/shell/controls.h"
#include "gui/shell/shellstyle.h"
#include "gui/shell/symbols.h"

namespace
{
    const int NAME = 0;
    const int SIZE = 1;
    const int FILE_ROLE = Qt::UserRole;
    const int MOST_OPEN = 60;       // rows, before the folders stay closed

    QString signOf(const QString &name)
    {
        static const QHash<QString, QString> signs = []
        {
            QHash<QString, QString> all;
            const auto add = [&all](const QString &sign, const QString &endings)
            {
                for (const QString &ending : endings.split(u' '))
                    all.insert(ending, sign);
            };
            add(u"film"_s, u"mkv mp4 m4v avi mov ts m2ts wmv webm mpg mpeg vob flv divx ogm"_s);
            add(u"music.note"_s, u"mp3 flac m4a aac ogg opus wav wma ape m4b aiff alac dsf wv mka"_s);
            add(u"captions.bubble"_s, u"srt ass ssa sub idx vtt sup"_s);
            add(u"photo"_s, u"jpg jpeg png webp gif bmp tif tiff heic avif"_s);
            add(u"book.closed"_s, u"epub mobi azw3 azw pdf cbr cbz djvu fb2"_s);
            add(u"zipper.page"_s, u"zip rar 7z tar gz xz bz2 r00 r01 r02 001"_s);
            add(u"opticaldisc"_s, u"iso img bin cue nrg mdf"_s);
            add(u"app"_s, u"exe msi dmg pkg apk app nsp xci"_s);
            return all;
        }();
        return signs.value(name.section(u'.', -1).toLower(), u"document"_s);
    }

    class Item final : public QTreeWidgetItem
    {
    public:
        using QTreeWidgetItem::QTreeWidgetItem;

        qint64 size = 0;
        bool isFolder = false;
    };
}

FileTree::FileTree(QWidget *parent)
    : QWidget(parent)
    , m_title {new QLabel(tr("Files"), this)}
    , m_facts {new QLabel(this)}
    , m_button {new Pill(tr("Show Files"), {}, this)}
    , m_tree {new QTreeWidget(this)}
{
    m_title->setFont(Shell::font(13, QFont::DemiBold));
    m_facts->setFont(Shell::font(12));
    m_facts->setForegroundRole(QPalette::PlaceholderText);
    m_facts->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

    m_tree->setObjectName(u"resultFiles"_s);
    m_tree->setColumnCount(2);
    m_tree->setHeaderHidden(true);
    m_tree->setFrameShape(QFrame::NoFrame);
    m_tree->setIndentation(14);
    m_tree->setUniformRowHeights(true);
    m_tree->setTextElideMode(Qt::ElideMiddle);
    m_tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->viewport()->setAutoFillBackground(false);
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setSectionResizeMode(NAME, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(SIZE, QHeaderView::ResizeToContents);
    m_tree->setMinimumHeight(110);

    auto *head = new QHBoxLayout;
    head->setSpacing(8);
    head->addWidget(m_title);
    head->addWidget(m_facts, 1);
    head->addWidget(m_button);
    auto *all = new QVBoxLayout(this);
    all->setContentsMargins(0, 6, 0, 0);
    all->setSpacing(4);
    all->addLayout(head);
    all->addWidget(m_tree, 1);
    all->addStretch(0);

    connect(m_button, &QAbstractButton::clicked, this, &FileTree::askRequested);
    connect(m_tree, &QTreeWidget::itemActivated, this, [this](const QTreeWidgetItem *item)
    {
        if (const QVariant file = item->data(NAME, FILE_ROLE); file.isValid())
            emit playRequested(file.toInt());
    });
}

void FileTree::show(const QString &key, const Contents::State state, const QString &message, const QList<Contents::File> &files)
{
    const bool isKnown = (state == Contents::State::Known);
    m_tree->setVisible(isKnown);
    m_button->setVisible(!isKnown && (state != Contents::State::Looking));
    m_button->setText((state == Contents::State::Failed) ? tr("Try Again") : tr("Show Files"));
    if (!isKnown)
    {
        m_key.clear();
        m_facts->setText((state == Contents::State::Looking) ? (message + u'\u2026') : message);
        m_facts->setToolTip(message);
        QWidget::show();
        return;
    }
    if ((key != m_key) || (files.size() != m_count))
    {
        m_key = key;
        m_count = files.size();
        fill(files);
    }
    QWidget::show();
}

void FileTree::fill(const QList<Contents::File> &files)
{
    m_tree->clear();
    qint64 whole = 0;
    // the folder that everything is in says nothing new
    QString root = files.isEmpty() ? QString() : files.first().path.section(u'/', 0, 0);
    for (const Contents::File &file : files)
    {
        whole += file.size;
        if (!file.path.contains(u'/') || (file.path.section(u'/', 0, 0) != root))
            root.clear();
    }

    QHash<QString, Item *> folders;
    QTreeWidgetItem *top = m_tree->invisibleRootItem();
    const std::function<QTreeWidgetItem *(const QString &)> folderOf = [&](const QString &path) -> QTreeWidgetItem *
    {
        if (path.isEmpty())
            return top;
        if (Item *known = folders.value(path))
            return known;
        QTreeWidgetItem *parent = folderOf(path.contains(u'/') ? path.section(u'/', 0, -2) : QString());
        auto *folder = new Item(parent);
        folder->isFolder = true;
        folder->setText(NAME, path.section(u'/', -1));
        folder->setIcon(NAME, Symbols::icon(u"folder.fill"_s, Symbols::Tint::Accent));
        folders.insert(path, folder);
        return folder;
    };
    for (qsizetype i = 0; i < files.size(); ++i)
    {
        const QString path = root.isEmpty() ? files[i].path : files[i].path.sliced(root.size() + 1);
        const QString name = path.section(u'/', -1);
        auto *item = new Item(folderOf(path.contains(u'/') ? path.section(u'/', 0, -2) : QString()));
        item->size = files[i].size;
        item->setText(NAME, name);
        item->setToolTip(NAME, name);
        item->setData(NAME, FILE_ROLE, static_cast<int>(i));
        item->setIcon(NAME, Symbols::icon(signOf(name), Symbols::Tint::Secondary));
        for (QTreeWidgetItem *parent = item->parent(); parent; parent = parent->parent())
            static_cast<Item *>(parent)->size += files[i].size;
    }

    // like the Finder: by name, and numbers count as numbers
    const Utils::Compare::NaturalLessThan<Qt::CaseInsensitive> inOrder;
    int rows = 0;
    const QColor quiet = Shell::quiet(palette());
    const std::function<void (QTreeWidgetItem *)> finish = [&](QTreeWidgetItem *parent)
    {
        QList<QTreeWidgetItem *> children = parent->takeChildren();
        std::ranges::stable_sort(children, [&inOrder](const QTreeWidgetItem *left, const QTreeWidgetItem *right) { return inOrder(left->text(NAME), right->text(NAME)); });
        parent->addChildren(children);
        for (QTreeWidgetItem *child : asConst(children))
        {
            ++rows;
            child->setText(SIZE, Utils::Misc::friendlyUnit(static_cast<Item *>(child)->size));
            child->setTextAlignment(SIZE, (Qt::AlignRight | Qt::AlignVCenter));
            child->setForeground(SIZE, quiet);
            if (child->childCount() > 0)
                finish(child);
        }
    };
    finish(top);
    m_tree->setRootIsDecorated(!folders.isEmpty());
    if (rows <= MOST_OPEN)
        m_tree->expandAll();
    m_facts->setText(((files.size() == 1) ? tr("1 file") : tr("%1 files").arg(files.size())) + u" \u00B7 "_s + Utils::Misc::friendlyUnit(whole));
    m_facts->setToolTip({});
}
