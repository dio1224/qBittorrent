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

#include "resultstills.h"

#include <algorithm>
#include <chrono>

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTimer>

#include "base/bittorrent/session.h"
#include "base/global.h"
#include "pictures.h"
#include "sample.h"

using namespace std::chrono_literals;

namespace
{
    const int MOST_AT_ONCE = 24;
    const int STILLS = 6;
    const int TRIES = 2;

    // for one result (Dio, Dec 31)
    const qint64 SECOND = 1000;
    const qint64 FIRST_TRY = 30 * SECOND;           // until something comes
    const qint64 LONGEST_FIRST = 75 * SECOND;       // when something does
    const qint64 LONGEST_SECOND = 90 * SECOND;
    const qint64 LONGEST_ASKED = 120 * SECOND;
    const qint64 LONGEST_QUIET = 15 * SECOND;       // and then nothing more

    // For tests: how long each part of it takes
    void note(const QString &text)
    {
        static const QString folder = qEnvironmentVariable("SHAREWRIGHT_TEST_DIR");
        if (folder.isEmpty())
            return;
        static QElapsedTimer clock = [] { QElapsedTimer t; t.start(); return t; }();
        QFile file {folder + u"/stills.log"_s};
        if (file.open(QIODevice::Append))
            file.write((QString::number(clock.elapsed() / 1000.0, 'f', 1) + u' ' + text + u'\n').toUtf8());
    }
}

ResultStills *ResultStills::instance()
{
    static ResultStills *one = new ResultStills;
    return one;
}

ResultStills::ResultStills()
    : QObject(qApp)
    , m_timer {new QTimer(this)}
{
    connect(m_timer, &QTimer::timeout, this, &ResultStills::check);
    m_timer->setInterval(1s);
    connect(Pictures::instance(), &Pictures::switched, this, [this]
    {
        if (Pictures::instance()->isEnabled() && Pictures::instance()->areSearchStillsEnabled())
            return;
        m_lists.clear();
        for (auto iter = m_jobs.begin(); iter != m_jobs.end(); ++iter)
        {
            if ((iter->state == State::Working) && !iter->isAsked)
            {
                stop(*iter, false);
                iter->state = State::Waiting;
                tell(*iter);
            }
        }
    });
}

QString ResultStills::keyOf(const Wish &wish)
{
    // the same torrent on two sites is still the same torrent
    static const QRegularExpression pattern {u"(?:^|btih:)([0-9a-f]{40}|[a-z2-7]{32})(?:&|$)"_s, QRegularExpression::CaseInsensitiveOption};
    for (const QString &text : {wish.hash, (wish.link.startsWith(u"magnet:", Qt::CaseInsensitive) ? wish.link : QString())})
    {
        const QString hash = pattern.match(text).captured(1).toLower();
        if (hash.size() == 40)
            return hash;
        if (hash.size() != 32)
            continue;
        // the short way to write it
        QByteArray bytes;
        quint64 bits = 0;
        int count = 0;
        for (const QChar c : hash)
        {
            bits = (bits << 5) | static_cast<quint64>(c.isDigit() ? (c.unicode() - u'2' + 26) : (c.unicode() - u'a'));
            count += 5;
            if (count >= 8)
            {
                count -= 8;
                bytes.append(static_cast<char>((bits >> count) & 0xFF));
            }
        }
        return QString::fromLatin1(bytes.toHex());
    }
    return QString::fromLatin1(QCryptographicHash::hash((wish.link.isEmpty() ? wish.page : wish.link).toUtf8(), QCryptographicHash::Sha1).toHex());
}

void ResultStills::tell(const Job &job)
{
    for (const QString &page : job.pages)
        emit changed(page);
}

void ResultStills::take(const Wish &wish)
{
    // one that turned out to be the same as another belongs to that one now
    const QString known = m_keys.value(wish.page);
    const QString key = m_jobs.contains(known) ? known : keyOf(wish);
    Job &job = m_jobs[key];
    if (job.wish.page.isEmpty() || (job.wish.link.isEmpty() && !wish.link.isEmpty()))
        job.wish = wish;
    if (job.pages.contains(wish.page))
        return;
    job.pages.insert(wish.page);
    m_keys[wish.page] = key;
    // it's on another site, too, and that one was first
    if (!job.files.isEmpty())
        Pictures::instance()->setStills(wish.page, job.files);
}

void ResultStills::want(const QObject *who, const QList<Wish> &wishes, const bool isInFront)
{
    if (!m_lists.contains(who))
        connect(who, &QObject::destroyed, this, [this, who] { m_lists.remove(who); });
    for (const Wish &wish : wishes)
        take(wish);
    m_lists[who] = {.wishes = wishes, .isInFront = isInFront};
    nextSoon();
}

void ResultStills::makeNow(const Wish &wish)
{
    if (!Sample::isPossible())
        return;
    take(wish);
    const QString key = m_keys.value(wish.page);
    Job &job = m_jobs[key];
    job.isAsked = true;
    job.wish = wish;
    if (job.state == State::Working)
        return;
    // whoever has some already wants others
    if (!job.files.isEmpty())
        ++job.rounds;
    begin(key);
}

ResultStills::State ResultStills::state(const QString &page) const
{
    const auto iter = m_jobs.constFind(m_keys.value(page));
    return (iter == m_jobs.cend()) ? State::Unknown : iter->state;
}

bool ResultStills::isAskedFor(const QString &page) const
{
    const auto iter = m_jobs.constFind(m_keys.value(page));
    return (iter != m_jobs.cend()) && iter->isAsked && (iter->state == State::Working);
}

bool ResultStills::isOver(const QString &page) const
{
    const auto iter = m_jobs.constFind(m_keys.value(page));
    return (iter != m_jobs.cend()) && (iter->state == State::Failed) && (iter->tries >= TRIES);
}

QString ResultStills::message(const QString &page) const
{
    const auto iter = m_jobs.constFind(m_keys.value(page));
    if (iter == m_jobs.cend())
        return {};
    switch (iter->state)
    {
    case State::Waiting:
        return tr("Stills come when it's this one's turn...");
    case State::Working:
        return iter->maker ? iter->maker->message() : QString();
    case State::Failed:
        return (iter->tries < TRIES) ? tr("%1. There's one more try later").arg(iter->why) : iter->why;
    default:
        return {};
    }
}

void ResultStills::nextSoon()
{
    if (m_isNextDue)
        return;
    m_isNextDue = true;
    QMetaObject::invokeMethod(this, [this]
    {
        m_isNextDue = false;
        next();
    }, Qt::QueuedConnection);
}

void ResultStills::next()
{
    if (!Pictures::instance()->isEnabled() || !Pictures::instance()->areSearchStillsEnabled() || !Sample::isPossible() || BitTorrent::Session::instance()->isPaused())
        return;

    int busy = 0;
    for (const Job &job : asConst(m_jobs))
        busy += (job.state == State::Working) ? 1 : 0;

    QSet<QString> inView;
    for (const List &list : asConst(m_lists))
    {
        for (const Wish &wish : list.wishes)
        {
            if (list.isInFront && wish.isInView)
                inView.insert(m_keys.value(wish.page));
        }
    }

    // the search that's open comes before the others, and everything once before anything twice
    QStringList begins;
    for (auto iter = m_jobs.cbegin(); iter != m_jobs.cend(); ++iter)
    {
        if (iter->isAsked && (iter->state == State::Waiting) && !iter->isHeld)
        {
            ++busy;
            begins.append(iter.key());
        }
    }
    for (const bool isSecond : {false, true})
    {
        for (const bool isInFront : {true, false})
        {
            for (const List &list : asConst(m_lists))
            {
                if (list.isInFront != isInFront)
                    continue;
                for (const Wish &wish : list.wishes)
                {
                    const QString key = m_keys.value(wish.page);
                    const auto job = m_jobs.constFind(key);
                    if ((job == m_jobs.cend()) || job->isHeld || begins.contains(key))
                        continue;
                    if (isSecond ? ((job->state != State::Failed) || (job->tries >= TRIES)) : (job->state != State::Waiting))
                        continue;
                    if (isSecond && !begins.isEmpty())
                        break;
                    if (busy < MOST_AT_ONCE)
                    {
                        ++busy;
                        begins.append(key);
                        continue;
                    }
                    // somebody looks at it now. One that isn't on screen, and that nobody has answered for, can wait
                    if (isSecond || !inView.contains(key))
                        break;
                    QString other;
                    qint64 longest = 3 * SECOND;
                    for (auto iter = m_jobs.cbegin(); iter != m_jobs.cend(); ++iter)
                    {
                        if ((iter->state == State::Working) && !iter->isAsked && (iter->received == 0) && !inView.contains(iter.key()) && (iter->since.elapsed() > longest))
                        {
                            longest = iter->since.elapsed();
                            other = iter.key();
                        }
                    }
                    if (other.isEmpty())
                        break;
                    Job &waiting = m_jobs[other];
                    stop(waiting, false);
                    --waiting.tries;
                    waiting.state = State::Waiting;
                    begins.append(key);
                }
            }
        }
    }
    for (const QString &key : asConst(begins))
        begin(key);
}

void ResultStills::begin(const QString &key)
{
    Job &job = m_jobs[key];
    stop(job, false);
    job.state = State::Working;
    job.why.clear();
    ++job.tries;
    job.received = 0;
    job.isOpen = false;
    job.made.clear();
    job.since.start();
    job.quiet.start();
    auto *maker = new Sample(this);
    job.maker = maker;
    note(key.left(8) + u" begin seeds "_s + QString::number(job.wish.seeds) + u' ' + job.wish.engine + u' ' + job.wish.link.left(8));

    connect(maker, &Sample::stillReady, this, [this, key](const Path &file)
    {
        const auto iter = m_jobs.find(key);
        if (iter == m_jobs.end())
            return;
        note(key.left(8) + u" still"_s);
        const auto inOrder = [](const Path &left, const Path &right) { return left.data() < right.data(); };
        iter->files.removeIf([&iter](const Path &other) { return iter->made.contains(other); });
        if (!iter->made.contains(file))
        {
            iter->made.append(file);
            std::ranges::sort(iter->made, inOrder);
        }
        iter->files = iter->made + iter->files;
        for (const QString &page : asConst(iter->pages))
            Pictures::instance()->setStills(page, iter->files);
    });
    connect(maker, &Sample::stillsDone, this, [this, key, maker](const int count)
    {
        // what it says about itself comes right after this, when it's a failure
        if (maker->state() != Sample::State::Failed)
            end(key, ((count > 0) ? QString() : tr("No picture could be made from it")), true);
    });
    connect(maker, &Sample::changed, this, [this, key, maker, last = -1]() mutable
    {
        if (const auto iter = m_jobs.find(key); (iter != m_jobs.end()) && iter->hash.isEmpty() && maker->infoHash().isValid())
            iter->hash = maker->infoHash().toTorrentID().toString();
        if (maker->state() == Sample::State::Failed)
        {
            if (maker->isElsewhere())
            {
                if (joinOther(key))
                    return;
                if (const auto iter = m_jobs.find(key); iter != m_jobs.end())
                {
                    stop(*iter, true);
                    iter->state = State::Waiting;
                    --iter->tries;
                    tell(*iter);
                    QTimer::singleShot(2s, this, &ResultStills::nextSoon);
                }
                return;
            }
            end(key, maker->message(), true);
            return;
        }
        if (static_cast<int>(maker->state()) != last)
        {
            last = static_cast<int>(maker->state());
            note(key.left(8) + u" state "_s + QString::number(last) + u' ' + maker->message());
        }
        if (const auto iter = m_jobs.constFind(key); iter != m_jobs.cend())
            tell(*iter);
    });
    if (!m_timer->isActive())
        m_timer->start();

    maker->openResult(job.wish.engine, (job.wish.link.isEmpty() ? (u"magnet:?xt=urn:btih:"_s + job.wish.hash) : job.wish.link));
    // it may have failed right there
    if (const auto iter = m_jobs.constFind(key); (iter != m_jobs.cend()) && (iter->maker == maker))
    {
        const int rounds = iter->rounds;
        maker->makeStills(STILLS, Pictures::instance()->stillFolder(), (u"auto-"_s + key + ((rounds > 0) ? u"-%1"_s.arg(rounds) : QString()))
            , ((rounds > 0) ? QRandomGenerator::global()->bounded(1.0) : 0));
        tell(*iter);
    }
}

// It turned out to be one that another result has as well, and that is being opened already
bool ResultStills::joinOther(const QString &key)
{
    const auto iter = m_jobs.find(key);
    if ((iter == m_jobs.end()) || iter->hash.isEmpty() || !iter->files.isEmpty())
        return false;
    QString otherKey;
    for (auto other = m_jobs.cbegin(); other != m_jobs.cend(); ++other)
    {
        if ((other.key() != key) && ((other->hash == iter->hash) || (other.key() == iter->hash)))
            otherKey = other.key();
    }
    if (otherKey.isEmpty())
        return false;
    stop(*iter, true);
    const Job job = m_jobs.take(key);
    Job &into = m_jobs[otherKey];
    for (const QString &page : job.pages)
    {
        m_keys[page] = otherKey;
        into.pages.insert(page);
        if (!into.files.isEmpty())
            Pictures::instance()->setStills(page, into.files);
        emit changed(page);
    }
    nextSoon();
    return true;
}

// Nobody has to wait for a dead one, and nothing goes on forever
void ResultStills::check()
{
    QList<std::pair<QString, QString>> over;
    bool isAny = false;
    for (auto iter = m_jobs.begin(); iter != m_jobs.end(); ++iter)
    {
        if ((iter->state != State::Working) || !iter->maker)
            continue;
        isAny = true;
        if (const qint64 received = iter->maker->received(); received != iter->received)
        {
            iter->received = received;
            iter->quiet.start();
        }
        if (!iter->isOpen && (iter->maker->state() >= Sample::State::Loading))
        {
            iter->isOpen = true;
            iter->quiet.start();
        }
        const qint64 passed = iter->since.elapsed();
        const bool isFirst = !iter->isAsked && (iter->tries <= 1);
        const qint64 longest = iter->isAsked ? LONGEST_ASKED : isFirst ? LONGEST_FIRST : LONGEST_SECOND;
        const bool isAlone = (iter->maker->sources() == 0);
        const bool isIdle = iter->isOpen ? ((passed > FIRST_TRY) && iter->quiet.hasExpired(LONGEST_QUIET))
            : isFirst ? (passed > FIRST_TRY) : (isAlone && (passed > (2 * FIRST_TRY)));
        if (!isIdle && (passed < longest))
            continue;
        over.append({iter.key(), ((iter->received > 0) ? tr("The ones who share it send too little right now")
            : isAlone ? tr("Nobody is sharing it right now") : tr("The ones who share it are too busy to send anything"))});
    }
    for (const auto &[key, why] : asConst(over))
        end(key, why, false, false);
    if (!isAny)
        m_timer->stop();
}

void ResultStills::stop(Job &job, const bool isInside)
{
    if (!job.maker)
        return;
    job.maker->disconnect(this);
    // a torrent can only be open once, and it may be wanted again right away
    if (isInside)
        job.maker->deleteLater();
    else
        delete job.maker;
    job.maker = nullptr;
}

void ResultStills::end(const QString &key, const QString &why, const bool isFinal, const bool isInside)
{
    const auto iter = m_jobs.find(key);
    if ((iter == m_jobs.end()) || !iter->maker)
        return;
    note(key.left(8) + u" end "_s + key.left(8) + u' ' + iter->maker->message() + u" | "_s + why + u" | got "_s + QString::number(iter->maker->received() / 1024) + u" KB | "_s + iter->maker->account());
    stop(*iter, isInside);
    // some may be there although it didn't get to the end
    iter->state = iter->files.isEmpty() ? State::Failed : State::Done;
    iter->why = why;
    iter->isAsked = false;
    if (isFinal)
        iter->tries = TRIES;
    // the ones that were there before made room
    if (!iter->made.isEmpty() && (iter->files.size() > STILLS))
    {
        const QList<Path> gone = iter->files.sliced(STILLS);
        iter->files.resize(STILLS);
        for (const QString &page : asConst(iter->pages))
            Pictures::instance()->setStills(page, iter->files);
        for (const Path &file : gone)
            QFile::remove(file.data());
    }
    tell(*iter);
    nextSoon();
}

void ResultStills::hold(const QString &page, const QObject *by)
{
    const QString key = m_keys.value(page);
    const auto iter = m_jobs.find(key);
    if (iter == m_jobs.end())
        return;
    if (iter->maker)
    {
        // right now: a torrent can only be open once
        iter->maker->disconnect(this);
        delete iter->maker;
        iter->maker = nullptr;
        iter->state = iter->files.isEmpty() ? State::Waiting : State::Done;
        --iter->tries;
        tell(*iter);
    }
    iter->isHeld = true;
    connect(by, &QObject::destroyed, this, [this, key]
    {
        if (const auto iter = m_jobs.find(key); iter != m_jobs.end())
            iter->isHeld = false;
        nextSoon();
    });
}

void ResultStills::forget(const QStringList &pages)
{
    for (const QString &page : pages)
    {
        const QString key = m_keys.take(page);
        const auto iter = m_jobs.find(key);
        if (iter == m_jobs.end())
            continue;
        iter->pages.remove(page);
        if (!iter->pages.isEmpty())
            continue;
        stop(*iter, false);
        const QList<Path> files = iter->files;
        m_jobs.erase(iter);
        for (const Path &file : files)
            QFile::remove(file.data());
    }
    nextSoon();
}
