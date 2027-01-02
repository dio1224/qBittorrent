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
#include "phonepictures.h"

#include <algorithm>
#include <chrono>

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QThreadPool>
#include <QTimer>

#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/global.h"
#include "base/http/constants.h"
#include "base/http/request.h"
#include "base/http/response.h"
#include "base/http/responsewriter.h"
#include "base/phonecontrol.h"
#include "base/utils/misc.h"
#include "gui/tomediawright.h"
#include "titles.h"

using namespace std::chrono_literals;

namespace
{
    const int LARGE_SIDE = 1800;
    const qint64 LONGEST_UNUSED = 3 * 60 * 1000;
    const int MOST_SAMPLES = 2;

    QByteArray readFile(const Path &path)
    {
        QFile file {path.data()};
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    void send(Http::ResponseWriter &writer, const int status, const QString &type, const QByteArray &data, const bool isLasting = false, Http::HeaderMap more = {})
    {
        more[Http::HEADER_CONTENT_TYPE] = type;
        more[Http::HEADER_CACHE_CONTROL] = isLasting ? u"private, max-age=604800, immutable"_s : u"no-store"_s;
        more[Http::HEADER_X_CONTENT_TYPE_OPTIONS] = u"nosniff"_s;
        writer.setResponse({.status = {status, {}}, .headers = more, .content = data});
    }

    // Answers once, now or later; the phone may have hung up by then
    class Waiter final : public QObject
    {
    public:
        explicit Waiter(Http::ResponseWriter &writer)
            : QObject(&writer)
            , m_writer {&writer}
        {
        }

        void answer(const int status, const QString &type, const QByteArray &data)
        {
            if (m_isDone)
                return;
            m_isDone = true;
            send(*m_writer, status, type, data, (status == 200));
            deleteLater();
        }

    private:
        Http::ResponseWriter *m_writer = nullptr;
        bool m_isDone = false;
    };
}

PhonePictures *PhonePictures::m_instance = nullptr;

PhonePictures::PhonePictures(QObject *parent)
    : QObject(parent)
{
    m_instance = this;
    PhoneControl::setMediaHandler([this](const Http::Request &request, const QJsonObject &body, Http::ResponseWriter &writer) { answer(request, body, writer); });
    PhoneControl::setTorrentHandler([this](const BitTorrent::Torrent *torrent)
    {
        const auto *pictures = Pictures::instance();
        const bool isMedia = Sample::isPossible() && torrent->hasMetadata() && std::ranges::any_of(torrent->filePaths(), &Utils::Misc::isPreviewable);
        QList<Picture> shown = pictures->ofTorrent(torrent->id());
        const bool isArt = shown.isEmpty();
        if (isArt)
            shown = Titles::instance()->artOf(torrent);
        QJsonObject more {{u"pics"_s, list(shown)}, {u"art"_s, isArt}, {u"music"_s, pictures->isMusic(torrent->id())}, {u"play"_s, isMedia}
            , {u"stills"_s, Pictures::canMakeStills(torrent)}, {u"lookup"_s, pictures->isEnabled()}};
        if (const QString page = pictures->pageOf(torrent->id()); !page.isEmpty())
            more[u"page"_s] = page;
        if (const ToMediawright *moves = ToMediawright::instance())
        {
            more[u"send"_s] = moves->isPossible(torrent);
            if (const QString line = moves->line(torrent->id()); !line.isEmpty())
                more[u"nas"_s] = line;
        }
        if (const QString doing = pictures->doing(torrent->id()); !doing.isEmpty())
        {
            more[u"doing"_s] = doing;
            more[u"busy"_s] = pictures->isMakingStills(torrent->id()) || pictures->isLookingUp(torrent->id());
        }
        return more;
    });
    PhoneControl::setActionHandler([](const QString &what, BitTorrent::Torrent *torrent) -> QString
    {
        if (what == u"tonas")
        {
            ToMediawright *moves = ToMediawright::instance();
            if (!moves || !moves->isPossible(torrent))
                return tr("This one can't be sent to Mediawright");
            moves->send({torrent->id()}, nullptr);
            return {};
        }
        auto *pictures = Pictures::instance();
        if (!pictures->isEnabled())
            return tr("Pictures are switched off on your computer");
        if (what == u"stills")
        {
            if (!Pictures::canMakeStills(torrent))
                return tr("There's no video in it");
            pictures->makeStillsOf(torrent);
            return {};
        }
        if (what == u"lookup")
        {
            pictures->lookUp(torrent);
            return {};
        }
        return tr("Unknown");
    });
    PhoneControl::setPageHandler([](const QString &source, BitTorrent::Torrent *torrent, const QString &page, const QString &html)
    {
        auto *pictures = Pictures::instance();
        pictures->readGiven(page, html);
        if (torrent)
            pictures->setPageOf(torrent, page);
        else
            pictures->comesFrom(source, page);
    });
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &PhonePictures::clearUp);
    timer->start(15s);
}

PhonePictures::~PhonePictures()
{
    m_instance = nullptr;
    PhoneControl::setMediaHandler({});
    PhoneControl::setTorrentHandler({});
    PhoneControl::setActionHandler({});
    PhoneControl::setPageHandler({});
    for (const Shown &shown : asConst(m_samples))
        delete shown.sample.data();
}

PhonePictures *PhonePictures::instance()
{
    return m_instance;
}

QJsonArray PhonePictures::list(const QList<Picture> &pictures)
{
    QJsonArray ids;
    for (const Picture &picture : pictures)
    {
        const QString id = QString::fromLatin1(QCryptographicHash::hash(picture.small.toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
        if (!m_pictures.contains(id))
        {
            m_pictures.insert(id, picture);
            if (ids.isEmpty() && Pictures::instance()->smallFile(picture.small).isEmpty())
                Pictures::instance()->fetch(picture.small);
        }
        ids.append(id);
    }
    return ids;
}

QJsonObject PhonePictures::keep(Sample *sample)
{
    clearUp();
    while (m_samples.size() >= MOST_SAMPLES)
    {
        const auto oldest = std::max_element(m_samples.begin(), m_samples.end(), [](const Shown &left, const Shown &right) { return left.since.elapsed() < right.since.elapsed(); });
        if (oldest->sample)
            oldest->sample->deleteLater();
        m_samples.erase(oldest);
    }
    Shown shown {.sample = sample, .since = {}, .turn = 1};
    shown.since.start();
    sample->setParent(this);
    m_samples.insert(sample->key(), shown);
    return {{u"ok"_s, true}, {u"key"_s, sample->key()}};
}

void PhonePictures::clearUp()
{
    m_samples.removeIf([](const std::pair<const QString &, Shown &> entry)
    {
        const Shown &shown = entry.second;
        if (shown.sample && !shown.since.hasExpired(LONGEST_UNUSED))
            return false;
        if (shown.sample)
            shown.sample->deleteLater();
        return true;
    });
}

void PhonePictures::answer(const Http::Request &request, const QJsonObject &body, Http::ResponseWriter &writer)
{
    if (request.path == u"/api/sample")
        return send(writer, 200, Http::CONTENT_TYPE_JSON, QJsonDocument(answerSample(body)).toJson(QJsonDocument::Compact));
    if (request.path.startsWith(u"/api/clip/"))
        return answerClip(request, writer);

    // a film's own picture, an album's cover
    static const QRegularExpression art {u"^/api/art/([0-9a-f]{40,64})-(poster|backdrop|logo)$"_s};
    if (const QRegularExpressionMatch match = art.match(request.path); match.hasMatch())
    {
        const auto *titles = Titles::instance();
        const auto id = BitTorrent::TorrentID::fromString(match.captured(1));
        const Titles::Art which = (match.captured(2) == u"poster") ? Titles::Art::Poster : (match.captured(2) == u"logo") ? Titles::Art::Logo : Titles::Art::Backdrop;
        const QByteArray data = (titles && titles->hasArt(id, which)) ? readFile(titles->artFile(id, which)) : QByteArray();
        if (data.isEmpty())
            return send(writer, 404, Http::CONTENT_TYPE_TXT, {});
        return send(writer, 200, (data.startsWith("\x89PNG") ? Http::CONTENT_TYPE_PNG : data.startsWith("RIFF") ? u"image/webp"_s : Http::CONTENT_TYPE_JPEG), data, true);
    }

    static const QRegularExpression pattern {u"^/api/pic/([0-9a-f]{16})/([sb])$"_s};
    if (const QRegularExpressionMatch match = pattern.match(request.path); match.hasMatch())
        return answerPicture(match.captured(1), (match.captured(2) == u"b"), writer);
    send(writer, 404, Http::CONTENT_TYPE_TXT, {});
}

void PhonePictures::answerPicture(const QString &id, const bool isLarge, Http::ResponseWriter &writer)
{
    auto *pictures = Pictures::instance();
    const Picture picture = m_pictures.value(id);
    if (picture.small.isEmpty())
        return send(writer, 404, Http::CONTENT_TYPE_TXT, {});

    if (!isLarge)
    {
        if (const Path file = pictures->smallFile(picture.small); !file.isEmpty())
            return send(writer, 200, Http::CONTENT_TYPE_JPEG, readFile(file), true);
        auto *waiter = new Waiter(writer);
        connect(pictures, &Pictures::pictureReady, waiter, [waiter, pictures, picture](const QString &address)
        {
            if (address == picture.small)
                waiter->answer(200, Http::CONTENT_TYPE_JPEG, readFile(pictures->smallFile(picture.small)));
        });
        // the page asks again; a phone only has a few connections, and they aren't for waiting
        QTimer::singleShot(4s, waiter, [waiter] { waiter->answer(404, Http::CONTENT_TYPE_TXT, {}); });
        pictures->fetch(picture.small);
        return;
    }

    // as large as a phone can show it
    const Path file = pictures->stillFolder() / Path(id + u".p.jpg"_s);
    if (file.exists())
        return send(writer, 200, Http::CONTENT_TYPE_JPEG, readFile(file), true);
    auto *waiter = new Waiter(writer);
    const auto make = [waiter, pictures, picture, file]
    {
        const Path big = pictures->bigFile(picture);
        QThreadPool::globalInstance()->start([waiter = QPointer<Waiter>(waiter), file, source = (big.isEmpty() ? pictures->smallFile(picture.small) : big)]
        {
            QImageReader reader {source.data()};
            reader.setDecideFormatFromContent(true);
            reader.setAutoTransform(true);
            if (const QSize size = reader.size(); (size.width() > LARGE_SIDE) || (size.height() > LARGE_SIDE))
                reader.setScaledSize(size.scaled(LARGE_SIDE, LARGE_SIDE, Qt::KeepAspectRatio));
            const QImage image = reader.read();
            QSaveFile out {file.data()};
            const bool isDone = !image.isNull() && out.open(QIODevice::WriteOnly) && image.convertToFormat(QImage::Format_RGB32).save(&out, "JPG", 86) && out.commit();
            QMetaObject::invokeMethod(qApp, [waiter, file, isDone]
            {
                if (waiter)
                    waiter->answer((isDone ? 200 : 404), (isDone ? Http::CONTENT_TYPE_JPEG : Http::CONTENT_TYPE_TXT), (isDone ? readFile(file) : QByteArray()));
            }, Qt::QueuedConnection);
        });
    };
    connect(pictures, &Pictures::bigReady, waiter, [make, picture](const QString &small)
    {
        if (small == picture.small)
            make();
    });
    QTimer::singleShot(20s, waiter, make);
    pictures->fetchBig(picture);
}

void PhonePictures::answerClip(const Http::Request &request, Http::ResponseWriter &writer)
{
    static const QRegularExpression pattern {u"^/api/clip/(\\w+)/(\\d+)/([\\w.]+)$"_s};
    const QRegularExpressionMatch match = pattern.match(request.path);
    const auto iter = m_samples.find(match.captured(1));
    if ((iter == m_samples.end()) || !iter->sample || (iter->turn != match.captured(2).toInt()))
        return send(writer, 404, Http::CONTENT_TYPE_TXT, {});

    iter->since.restart();
    auto *waiter = new QObject(&writer);
    iter->sample->clipFile(match.captured(3), waiter, [waiter, &writer, wanted = request.headers.value(Http::HEADER_RANGE)](const QByteArray &data, const QString &type)
    {
        waiter->deleteLater();
        if (type.isEmpty())
            return send(writer, 404, Http::CONTENT_TYPE_TXT, {});

        static const QRegularExpression range {u"^bytes=(\\d+)-(\\d*)$"_s};
        const QRegularExpressionMatch part = range.match(wanted.trimmed());
        const qint64 from = part.captured(1).toLongLong();
        if (!part.hasMatch() || (from >= data.size()))
            return send(writer, 200, type, data, false, {{Http::HEADER_ACCEPT_RANGES, u"bytes"_s}});
        const qint64 to = part.captured(2).isEmpty() ? (data.size() - 1) : std::min<qint64>(part.captured(2).toLongLong(), (data.size() - 1));
        send(writer, 206, type, data.mid(from, (to - from + 1)), false, {{Http::HEADER_ACCEPT_RANGES, u"bytes"_s}
            , {Http::HEADER_CONTENT_RANGE, u"bytes %1-%2/%3"_s.arg(QString::number(from), QString::number(to), QString::number(data.size()))}});
    });
}

QJsonObject PhonePictures::answerSample(const QJsonObject &body)
{
    const auto no = [](const QString &why) { return QJsonObject {{u"ok"_s, false}, {u"why"_s, why}}; };
    const QString what = body[u"do"_s].toString();

    if (what == u"start")
    {
        const BitTorrent::Torrent *torrent = BitTorrent::Session::instance()->getTorrent(BitTorrent::TorrentID::fromString(body[u"hash"_s].toString()));
        if (!torrent)
            return no(tr("That torrent isn't in the list any more"));
        if (!Sample::isPossible())
            return no(tr("Samples need ffmpeg on your computer"));
        auto *sample = new Sample(this);
        sample->setForPhone(true);
        sample->openTorrent(torrent);
        sample->play();
        return keep(sample);
    }

    const auto iter = m_samples.find(body[u"key"_s].toString());
    if ((iter == m_samples.end()) || !iter->sample)
        return {{u"ok"_s, false}, {u"gone"_s, true}, {u"why"_s, tr("This sample was closed because it wasn't used")}};
    Sample *sample = iter->sample;
    if (what == u"stop")
    {
        sample->deleteLater();
        m_samples.erase(iter);
        return {{u"ok"_s, true}};
    }

    iter->since.restart();
    if (what == u"play")
    {
        ++iter->turn;
        sample->play(body[u"file"_s].toInt(sample->file()), body[u"at"_s].toDouble(-1));
    }
    const Sample::State state = sample->state();
    QJsonArray files;
    if (sample->files().size() > 1)
    {
        for (const Sample::File &file : asConst(sample->files()))
            files.append(QJsonArray {file.index, file.name.section(u'/', -1)});
    }
    return {
        {u"ok"_s, true}, {u"key"_s, sample->key()}, {u"turn"_s, iter->turn}, {u"text"_s, sample->message()},
        {u"state"_s, ((state == Sample::State::Ready) ? u"ready"_s : (state == Sample::State::Failed) ? u"failed"_s : u"loading"_s)},
        {u"video"_s, sample->hasVideo()}, {u"length"_s, sample->length()}, {u"at"_s, sample->at()}, {u"clip"_s, sample->clipLength()},
        {u"w"_s, sample->videoSize().width()}, {u"h"_s, sample->videoSize().height()}, {u"files"_s, files}, {u"file"_s, sample->file()}
    };
}
