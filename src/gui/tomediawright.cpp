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

#include "tomediawright.h"

#include <algorithm>
#include <chrono>

#include <QCheckBox>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>

#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/global.h"
#include "base/phonecontrol.h"
#include "base/settingvalue.h"
#include "base/torrentfilter.h"
#include "forget.h"
#include "pictures/pictures.h"

#ifdef Q_OS_MACOS
#include "macutilities.h"
#endif

using namespace std::chrono_literals;

namespace
{
    const QString MEDIAWRIGHT = u"app.mediawright.mac"_s;
    const qint64 LONGEST_QUIET = 9'000;     // ms. It's here every three seconds when it's open
    const qint64 OPEN_AGAIN = 60'000;
    const auto LET_GO = 1h;

    SettingValue<QStringList> &wishes()
    {
        static SettingValue<QStringList> value {u"Dio/ToMediawright"_s};
        return value;
    }

    SettingValue<bool> &isAsking()
    {
        static SettingValue<bool> value {u"Dio/ToMediawrightAsks"_s};
        return value;
    }

    // Tests never open the real one
    QString testFile()
    {
        const QString folder = qEnvironmentVariable("SHAREWRIGHT_TEST_DIR");
        return folder.isEmpty() ? QString() : (folder + u"/mediawright.txt"_s);
    }
}

ToMediawright *ToMediawright::m_instance = nullptr;

ToMediawright::ToMediawright(QObject *parent)
    : QObject(parent)
    , m_timer {new QTimer(this)}
{
    m_instance = this;
    for (const QString &hash : asConst(wishes().get()))
    {
        if (const auto id = BitTorrent::TorrentID::fromString(hash); id.isValid())
            m_moves.insert(id, {});
    }
    PhoneControl::setMovesHandler([this](const QJsonObject &body) { return answer(body); });
    TorrentFilter::setExcused([](const BitTorrent::Torrent *torrent) { return stateOf(torrent) != torrent->state(); });
    connect(BitTorrent::Session::instance(), &BitTorrent::Session::torrentAboutToBeRemoved, this, [this](const BitTorrent::Torrent *torrent)
    {
        if (m_moves.remove(torrent->id()))
            keep();
    });
    connect(m_timer, &QTimer::timeout, this, &ToMediawright::look);
    if (!m_moves.isEmpty())
        m_timer->start(4s);
}

ToMediawright::~ToMediawright()
{
    PhoneControl::setMovesHandler({});
    TorrentFilter::setExcused({});
    m_instance = nullptr;
}

ToMediawright *ToMediawright::instance()
{
    return m_instance;
}

bool ToMediawright::isThere() const
{
    if (!testFile().isEmpty())
        return true;
#ifdef Q_OS_MACOS
    static QElapsedTimer looked;
    static bool isInstalled = false;
    if (!looked.isValid() || looked.hasExpired(60'000))
    {
        isInstalled = MacUtils::isInstalled(MEDIAWRIGHT);
        looked.start();
    }
    return isInstalled;
#else
    return false;
#endif
}

bool ToMediawright::isFit(const BitTorrent::Torrent *torrent)
{
    return torrent->hasMetadata() && PhoneControl::wasComplete(torrent)
        && std::ranges::any_of(asConst(torrent->filePaths()), [](const Path &path) { return Pictures::isVideoFile(path.data()); });
}

bool ToMediawright::isPossible(const BitTorrent::Torrent *torrent) const
{
    return isThere() && isFit(torrent) && !isOnItsWay(torrent->id());
}

bool ToMediawright::isOnItsWay(const BitTorrent::TorrentID &id) const
{
    const auto iter = m_moves.constFind(id);
    return (iter != m_moves.cend()) && iter->trouble.isEmpty();
}

BitTorrent::TorrentState ToMediawright::stateOf(const BitTorrent::Torrent *torrent)
{
    const BitTorrent::TorrentState state = torrent->state();
    return ((state == BitTorrent::TorrentState::MissingFiles) && m_instance && m_instance->isOnItsWay(torrent->id()))
        ? BitTorrent::TorrentState::Moving : state;
}

QString ToMediawright::line(const BitTorrent::TorrentID &id) const
{
    const auto iter = m_moves.constFind(id);
    if (iter == m_moves.cend())
        return {};
    if (!iter->trouble.isEmpty())
        return tr("Mediawright: %1").arg(iter->trouble);
    if (iter->isTaken)
        return iter->line.isEmpty() ? tr("On its way to the NAS") : iter->line;
    return tr("Waiting for Mediawright...");
}

void ToMediawright::send(const QList<BitTorrent::TorrentID> &ids, QWidget *window)
{
    QList<BitTorrent::TorrentID> fit;
    QString name;
    for (const BitTorrent::TorrentID &id : ids)
    {
        const BitTorrent::Torrent *torrent = BitTorrent::Session::instance()->getTorrent(id);
        if (torrent && isPossible(torrent))
        {
            fit.append(id);
            name = torrent->name();
        }
    }
    if (fit.isEmpty())
        return;

    if (window && isAsking().get(true))
    {
        auto *box = new QMessageBox(window);
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->setIcon(QMessageBox::NoIcon);
        box->setText((fit.size() == 1) ? tr("Send \u201C%1\u201D to Mediawright?").arg(name.size() > 90 ? (name.left(88) + u'\u2026') : name)
            : tr("Send %1 downloads to Mediawright?").arg(fit.size()));
        box->setInformativeText(tr("Mediawright checks it, finishes it and copies it to the NAS. When every video in it is confirmed there, the torrent and all its files are deleted from this Mac."));
        auto *never = new QCheckBox(tr("Don't ask again"), box);
        box->setCheckBox(never);
        QPushButton *yes = box->addButton(tr("Send"), QMessageBox::AcceptRole);
        box->addButton(QMessageBox::Cancel);
        box->setDefaultButton(yes);
        connect(box, &QMessageBox::buttonClicked, this, [this, box, yes, never, fit](const QAbstractButton *button)
        {
            if (static_cast<const QAbstractButton *>(yes) != button)
                return;
            if (never->isChecked())
                isAsking() = false;
            send(fit, nullptr);
        });
        box->open();
        return;
    }

    for (const BitTorrent::TorrentID &id : asConst(fit))
        m_moves.insert(id, {});
    keep();
    for (const BitTorrent::TorrentID &id : asConst(fit))
        emit changed(id);
    look();
    if (!m_timer->isActive())
        m_timer->start(4s);
}

// It asks when it's open. When it isn't, it's opened, without getting in the way
void ToMediawright::look()
{
    QList<BitTorrent::TorrentID> over;
    m_moves.removeIf([&over](const std::pair<const BitTorrent::TorrentID &, Move &> entry)
    {
        const bool isOver = entry.second.until.hasExpired();
        if (isOver)
            over.append(entry.first);
        return isOver;
    });
    for (const BitTorrent::TorrentID &id : asConst(over))
        emit changed(id);

    const bool isWaiting = std::ranges::any_of(asConst(m_moves), [](const Move &move) { return !move.isTaken && move.trouble.isEmpty(); });
    if (!isWaiting)
    {
        if (m_moves.isEmpty())
            m_timer->stop();
        return;
    }
    if ((m_asked.isValid() && !m_asked.hasExpired(LONGEST_QUIET)) || (m_opened.isValid() && !m_opened.hasExpired(OPEN_AGAIN)))
        return;
    m_opened.start();
    if (const QString file = testFile(); !file.isEmpty())
    {
        QFile out {file};
        if (out.open(QIODevice::Append))
            out.write("open\n");
        return;
    }
#ifdef Q_OS_MACOS
    MacUtils::launchQuietly(MEDIAWRIGHT);
#endif
}

QJsonObject ToMediawright::answer(const QJsonObject &body)
{
    // the history was cleared there, for both
    if (body[u"do"_s].toString() == u"forget")
    {
        Forget::instance()->all(false);
        return {{u"ok"_s, true}};
    }

    m_asked.start();
    const QJsonObject lines = body[u"lines"_s].toObject();
    const QJsonObject refused = body[u"refused"_s].toObject();
    const auto *session = BitTorrent::Session::instance();
    QList<BitTorrent::TorrentID> news;

    for (auto iter = lines.constBegin(); iter != lines.constEnd(); ++iter)
    {
        const auto id = BitTorrent::TorrentID::fromString(iter.key());
        if (!session->getTorrent(id))
            continue;
        Move &move = m_moves[id];
        const QString text = iter.value().toString();
        if (move.isTaken && (move.line == text))
            continue;
        move = {.isTaken = true, .line = text, .trouble = {}};
        news.append(id);
    }
    for (auto iter = refused.constBegin(); iter != refused.constEnd(); ++iter)
    {
        const auto id = BitTorrent::TorrentID::fromString(iter.key());
        const auto move = m_moves.find(id);
        if (move == m_moves.end())
            continue;
        // it had this one already and let go of it: says why for a while, then it's a download like any other again
        if (move->isTaken)
        {
            *move = {};
            move->until.setRemainingTime(LET_GO);
            if (!m_timer->isActive())
                m_timer->start(4s);
        }
        move->trouble = iter.value().toString();
        news.append(id);
    }
    // it had some that it doesn't have any more
    m_moves.removeIf([&lines, &news](const std::pair<const BitTorrent::TorrentID &, Move &> entry)
    {
        const bool isOver = entry.second.isTaken && !lines.contains(entry.first.toString());
        if (isOver)
            news.append(entry.first);
        return isOver;
    });

    QJsonArray wanted;
    for (auto iter = m_moves.cbegin(); iter != m_moves.cend(); ++iter)
    {
        if (!iter->isTaken && iter->trouble.isEmpty())
            wanted.append(iter.key().toString());
    }
    if (!news.isEmpty())
        keep();
    for (const BitTorrent::TorrentID &id : asConst(news))
        emit changed(id);
    QJsonObject result {{u"ok"_s, true}, {u"send"_s, wanted}};
    if (Forget::instance()->takeForMediawright())
        result[u"forget"_s] = true;
    return result;
}

// Those that Mediawright doesn't have yet are still wanted after a restart
void ToMediawright::keep() const
{
    QStringList list;
    for (auto iter = m_moves.cbegin(); iter != m_moves.cend(); ++iter)
    {
        if (!iter->isTaken && iter->trouble.isEmpty())
            list.append(iter.key().toString());
    }
    wishes() = list;
}
