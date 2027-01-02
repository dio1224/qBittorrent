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
#include "phonecontrol.h"

#include <algorithm>
#include <chrono>
#include <utility>

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInterface>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSysInfo>
#include <QTemporaryFile>
#include <QTimer>

#include "base/addtorrentmanager.h"
#include "base/bittorrent/downloadpriority.h"
#include "base/bittorrent/infohash.h"
#include "base/bittorrent/session.h"
#include "base/bittorrent/sessionstatus.h"
#include "base/bittorrent/torrent.h"
#include "base/bittorrent/torrentdescriptor.h"
#include "base/global.h"
#include "base/net/vpnline.h"
#include "base/http/constants.h"
#include "base/http/environment.h"
#include "base/http/request.h"
#include "base/http/response.h"
#include "base/http/responsewriter.h"
#include "base/http/server.h"
#include "base/logger.h"
#include "base/path.h"
#include "base/utils/fs.h"

using namespace std::chrono_literals;

namespace
{
    const quint16 PORT = 8788;
    const auto CODE_LIFE = 5min;
    const int MAX_WRONG_CODES = 5;

    QString randomKey()
    {
        QByteArray bytes(32, Qt::Uninitialized);
        for (char &byte : bytes)
            byte = static_cast<char>(QRandomGenerator::system()->bounded(256));
        return QString::fromLatin1(bytes.toHex());
    }

    QString fingerprint(const QString &key)
    {
        return QString::fromLatin1(QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha256).toHex());
    }

    QHostAddress plain(const QHostAddress &address)
    {
        bool isIPv4 = false;
        const quint32 ipv4 = address.toIPv4Address(&isIPv4);
        return isIPv4 ? QHostAddress(ipv4) : address;
    }

    bool isTailscale(const QHostAddress &address)
    {
        return plain(address).isInSubnet(QHostAddress(u"100.64.0.0"_s), 10);
    }

    // A home network or Tailscale, never the internet
    bool isNear(const QHostAddress &address)
    {
        const QHostAddress a = plain(address);
        return a.isLoopback() || a.isPrivateUse() || a.isLinkLocal() || isTailscale(a);
    }

    // The name it was called by has to be one of ours, so a web page can't point its own name at this computer
    bool isOurName(const QString &hostHeader)
    {
        static const QRegularExpression portPattern {u":\\d+$"_s};
        QString host = hostHeader.toLower();
        host.remove(portPattern);
        if ((host == u"localhost") || host.endsWith(u".local") || host.endsWith(u".ts.net"))
            return true;
        if (host.startsWith(u'[') && host.endsWith(u']'))
            host = host.sliced(1, host.size() - 2);
        const QHostAddress address {host};
        return !address.isNull() && isNear(address);
    }

    QString stateName(const BitTorrent::TorrentState state)
    {
        using BitTorrent::TorrentState;
        switch (state)
        {
        case TorrentState::Error: return u"error"_s;
        case TorrentState::MissingFiles: return u"missingFiles"_s;
        case TorrentState::Uploading: return u"uploading"_s;
        case TorrentState::StoppedUploading: return u"stoppedUP"_s;
        case TorrentState::QueuedUploading: return u"queuedUP"_s;
        case TorrentState::StalledUploading: return u"stalledUP"_s;
        case TorrentState::CheckingUploading: return u"checkingUP"_s;
        case TorrentState::ForcedUploading: return u"forcedUP"_s;
        case TorrentState::Downloading: return u"downloading"_s;
        case TorrentState::DownloadingMetadata:
        case TorrentState::ForcedDownloadingMetadata: return u"metaDL"_s;
        case TorrentState::StoppedDownloading: return u"stoppedDL"_s;
        case TorrentState::QueuedDownloading: return u"queuedDL"_s;
        case TorrentState::StalledDownloading: return u"stalledDL"_s;
        case TorrentState::CheckingDownloading: return u"checkingDL"_s;
        case TorrentState::ForcedDownloading: return u"forcedDL"_s;
        case TorrentState::CheckingResumeData: return u"checkingResumeData"_s;
        case TorrentState::Moving: return u"moving"_s;
        default: return u"unknown"_s;
        }
    }

    QByteArray toJson(const QJsonObject &object)
    {
        return QJsonDocument(object).toJson(QJsonDocument::Compact);
    }

    QByteArray refusal(const QString &why)
    {
        return toJson({{u"ok"_s, false}, {u"why"_s, why}});
    }

    QString linkFolder()
    {
        const QString testFolder = qEnvironmentVariable("SHAREWRIGHT_LINK_DIR");
        return testFolder.isEmpty() ? (QDir::homePath() + u"/.sharewright"_s) : testFolder;
    }

    quint16 port()
    {
        const int testPort = qEnvironmentVariableIntValue("SHAREWRIGHT_PHONE_PORT");
        return (testPort > 0) ? static_cast<quint16>(testPort) : PORT;
    }
}

PhoneControl *PhoneControl::m_instance = nullptr;
PhoneControl::SearchHandler PhoneControl::m_searchHandler;
PhoneControl::MediaHandler PhoneControl::m_mediaHandler;
PhoneControl::TorrentHandler PhoneControl::m_torrentHandler;
PhoneControl::RoomHandler PhoneControl::m_roomHandler;
PhoneControl::FindHandler PhoneControl::m_findHandler;
PhoneControl::ActionHandler PhoneControl::m_actionHandler;
PhoneControl::MovesHandler PhoneControl::m_movesHandler;
PhoneControl::PageHandler PhoneControl::m_pageHandler;

PhoneControl *PhoneControl::instance()
{
    return m_instance;
}

PhoneControl::PhoneControl(AddTorrentManager *addTorrentManager, QObject *parent)
    : QObject(parent)
    , m_addTorrentManager {addTorrentManager}
    , m_server {new Http::Server(this, this)}
    , m_retryTimer {new QTimer(this)}
    , m_codeTimer {new QTimer(this)}
    , m_linkKey {randomKey()}
    , m_storeEnabled {u"Dio/PhoneControl"_s}
    , m_storeDevices {u"Dio/PhoneDevices"_s}
    , m_storeDoor {u"Dio/BrowserDoor"_s}
    , m_storeForPhone {u"Dio/ForPhone"_s}
    , m_lineTimer {new QTimer(this)}
    , m_lineName {randomKey().left(12)}
{
    m_instance = this;
    m_lineTimer->setSingleShot(true);
    connect(m_lineTimer, &QTimer::timeout, this, &PhoneControl::answerLine);

    const QJsonArray stored = QJsonDocument::fromJson(m_storeDevices.get().toUtf8()).array();
    for (const QJsonValue &value : stored)
    {
        const QJsonObject o = value.toObject();
        m_devices.append({o[u"name"_s].toString(), o[u"print"_s].toString(), o[u"added"_s].toInteger()});
    }

    for (const QString &entry : asConst(m_storeForPhone.get()))
    {
        if (const auto id = BitTorrent::TorrentID::fromString(entry.section(u' ', 0, 0)); id.isValid())
            m_forPhone.insert(id, entry.section(u' ', 1));
    }
    const auto take = [this](const QString &source, const BitTorrent::Torrent *torrent)
    {
        if (const QString device = m_sourcesForPhone.take(source); !device.isEmpty())
            setForPhone(torrent->id(), device);
    };
    connect(m_addTorrentManager, &AddTorrentManager::torrentAdded, this, take);
    connect(m_addTorrentManager, &AddTorrentManager::duplicateTorrentDetected, this, take);
    connect(m_addTorrentManager, &AddTorrentManager::addTorrentFailed, this, [this](const QString &source) { m_sourcesForPhone.remove(source); });
    const auto *session = BitTorrent::Session::instance();
    connect(session, &BitTorrent::Session::torrentAboutToBeRemoved, this, [this](const BitTorrent::Torrent *torrent) { setForPhone(torrent->id(), {}); });
    // one that was added by half of its name gets the whole of it with what's in it
    connect(session, &BitTorrent::Session::torrentMetadataReceived, this, [this](const BitTorrent::Torrent *torrent)
    {
        const auto before = BitTorrent::TorrentID::fromSHA1Hash(torrent->infoHash().v1());
        if (const QString device = m_forPhone.value(before); !device.isEmpty() && (before != torrent->id()))
        {
            setForPhone(before, {});
            setForPhone(torrent->id(), device);
        }
    });

    m_codeTimer->setSingleShot(true);
    connect(m_codeTimer, &QTimer::timeout, this, &PhoneControl::endCode);
    m_retryTimer->setSingleShot(true);
    connect(m_retryTimer, &QTimer::timeout, this, &PhoneControl::listen);
    listen();
}

void PhoneControl::forPhone(const QString &source, const QString &device)
{
    if (device.isEmpty())
        m_sourcesForPhone.remove(source);
    else
        m_sourcesForPhone[source] = device;
}

bool PhoneControl::isForPhone(const BitTorrent::TorrentID &id) const
{
    return m_forPhone.contains(id);
}

void PhoneControl::setForPhone(const BitTorrent::TorrentID &id, const QString &device)
{
    if (m_forPhone.value(id) == device)
        return;

    if (device.isEmpty())
        m_forPhone.remove(id);
    else
        m_forPhone[id] = device;

    QStringList list;
    for (auto iter = m_forPhone.cbegin(); iter != m_forPhone.cend(); ++iter)
        list.append(iter.key().toString() + u' ' + iter.value());
    m_storeForPhone = list;
}

// Those of them that are all here
QJsonArray PhoneControl::readyForPhone() const
{
    QJsonArray list;
    const auto *session = BitTorrent::Session::instance();
    for (auto iter = m_forPhone.cbegin(); iter != m_forPhone.cend(); ++iter)
    {
        const BitTorrent::Torrent *torrent = session->getTorrent(iter.key());
        if (torrent && torrent->isFinished() && !torrent->isChecking() && !torrent->isMoving())
            list.append(QJsonArray {iter.key().toString(), iter.value()});
    }
    return list;
}

PhoneControl::~PhoneControl()
{
    m_instance = nullptr;
    delete m_server;  // before the rest, it calls back into this object
}

bool PhoneControl::isEnabled() const
{
    return m_storeEnabled;
}

void PhoneControl::setEnabled(const bool enabled)
{
    if (enabled == isEnabled())
        return;

    m_storeEnabled = enabled;
    if (!enabled)
        endCode();
    listen();
}

bool PhoneControl::isListening() const
{
    return m_server->isListening();
}

void PhoneControl::listen()
{
    m_retryTimer->stop();
    m_server->close();
    if (m_server->listen((isEnabled() ? QHostAddress::Any : QHostAddress::LocalHost), port()))
    {
        writeLink();
    }
    else
    {
        // the copy that was just closed may still hold it
        m_retryTimer->start(10s);
    }
    emit changed();
}

void PhoneControl::writeLink() const
{
    const QString folder = linkFolder();
    if (!QDir().mkpath(folder))
        return;
    QFile::setPermissions(folder, (QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

    QSaveFile file {folder + u"/link.json"_s};
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    file.write(toJson({{u"port"_s, port()}, {u"key"_s, m_linkKey}}));
    file.commit();
}

void PhoneControl::newCode()
{
    m_code = u"%1"_s.arg(QRandomGenerator::system()->bounded(1'000'000), 6, 10, u'0');
    m_wrongCodes = 0;
    m_codeTimer->start(CODE_LIFE);
    emit changed();
}

void PhoneControl::endCode()
{
    m_codeTimer->stop();
    if (m_code.isEmpty())
        return;
    m_code.clear();
    emit changed();
}

QString PhoneControl::code() const
{
    return m_code;
}

QString PhoneControl::pair(const QString &typed, const QString &name)
{
    if (m_code.isEmpty())
        return {};
    if (typed != m_code)
    {
        // guessing ends here: a new code has to be shown on the computer
        if (++m_wrongCodes >= MAX_WRONG_CODES)
            endCode();
        return {};
    }

    const QString key = randomKey();
    m_devices.append({name.left(40), fingerprint(key), QDateTime::currentSecsSinceEpoch()});
    saveDevices();
    LogMsg(tr("Phone paired: \"%1\"").arg(name.left(40)));
    endCode();
    return key;
}

void PhoneControl::setSearchHandler(SearchHandler handler)
{
    m_searchHandler = std::move(handler);
}

void PhoneControl::setMediaHandler(MediaHandler handler)
{
    m_mediaHandler = std::move(handler);
}

void PhoneControl::setActionHandler(ActionHandler handler)
{
    m_actionHandler = std::move(handler);
}

void PhoneControl::setMovesHandler(MovesHandler handler)
{
    m_movesHandler = std::move(handler);
}

void PhoneControl::setTorrentHandler(TorrentHandler handler)
{
    m_torrentHandler = std::move(handler);
}

void PhoneControl::setRoomHandler(RoomHandler handler)
{
    m_roomHandler = std::move(handler);
}

void PhoneControl::setFindHandler(FindHandler handler)
{
    m_findHandler = std::move(handler);
}

void PhoneControl::setPageHandler(PageHandler handler)
{
    m_pageHandler = std::move(handler);
}

QList<PhoneControl::Device> PhoneControl::devices() const
{
    return m_devices;
}

void PhoneControl::forget(const QString &print)
{
    m_devices.removeIf([&print](const Device &device) { return device.print == print; });
    saveDevices();
    emit changed();
}

void PhoneControl::saveDevices()
{
    QJsonArray stored;
    for (const Device &device : asConst(m_devices))
        stored.append(QJsonObject {{u"name"_s, device.name}, {u"print"_s, device.print}, {u"added"_s, device.added}});
    m_storeDevices = QString::fromUtf8(QJsonDocument(stored).toJson(QJsonDocument::Compact));
}

bool PhoneControl::knows(const QString &key, const QHostAddress &client) const
{
    if (key.isEmpty())
        return false;
    if (key == m_linkKey)
        return plain(client).isLoopback();
    if (!isEnabled())
        return false;
    const QString print = fingerprint(key);
    return std::any_of(m_devices.cbegin(), m_devices.cend(), [&print](const Device &device) { return device.print == print; });
}

// The panel in this computer's own browser. Mediawright has paired with it and said what to know it by, so it goes on here while
// Mediawright is closed
bool PhoneControl::isBrowser(const QString &door, const QHostAddress &client) const
{
    return !door.isEmpty() && plain(client).isLoopback() && (fingerprint(door) == m_storeDoor.get());
}

bool PhoneControl::hasTailscale()
{
    const QList<QHostAddress> addresses = QNetworkInterface::allAddresses();
    return std::any_of(addresses.cbegin(), addresses.cend(), isTailscale);
}

QString PhoneControl::address() const
{
    // Over Tailscale the address is the same at home and away
    for (const QHostAddress &address : asConst(QNetworkInterface::allAddresses()))
    {
        if (isTailscale(address))
            return u"http://%1:%2"_s.arg(plain(address).toString(), QString::number(port()));
    }

    QString name = QSysInfo::machineHostName();
    if (!name.endsWith(u".local"))
        name = name.section(u'.', 0, 0) + u".local"_s;
    return u"http://%1:%2"_s.arg(name, QString::number(port()));
}

QByteArray PhoneControl::torrentList() const
{
    const auto *session = BitTorrent::Session::instance();
    QList<BitTorrent::Torrent *> torrents = session->torrents();
    std::sort(torrents.begin(), torrents.end(), [](const BitTorrent::Torrent *left, const BitTorrent::Torrent *right)
    {
        return left->addedTime() > right->addedTime();
    });

    QJsonArray list;
    for (const BitTorrent::Torrent *torrent : asConst(torrents))
    {
        QJsonObject entry {
            {u"hash"_s, torrent->id().toString()},
            {u"name"_s, torrent->name()},
            {u"size"_s, torrent->wantedSize()},
            {u"progress"_s, torrent->progress()},
            {u"dlspeed"_s, torrent->downloadPayloadRate()},
            {u"upspeed"_s, torrent->uploadPayloadRate()},
            {u"eta"_s, torrent->eta()},
            {u"state"_s, stateName(torrent->state())},
            {u"num_seeds"_s, torrent->seedsCount()},
            {u"phone"_s, m_forPhone.value(torrent->id())}
        };
        if (m_torrentHandler)
        {
            const QJsonObject more = m_torrentHandler(torrent);
            for (auto iter = more.constBegin(); iter != more.constEnd(); ++iter)
                entry.insert(iter.key(), iter.value());
        }
        list.append(entry);
    }

    const BitTorrent::SessionStatus &status = session->status();
    return toJson({{u"on"_s, true}, {u"nas"_s, true}, {u"search"_s, true}, {u"down"_s, status.payloadDownloadRate}, {u"up"_s, status.payloadUploadRate}, {u"list"_s, list}
        , {u"waits"_s, Net::VpnLine::instance()->isWaiting()}
        , {u"room"_s, (m_roomHandler ? m_roomHandler() : QJsonArray())}});
}

QString PhoneControl::act(const QString &what, const QString &hash, const QString &text, const QString &device)
{
    auto *session = BitTorrent::Session::instance();

    if (what == u"add")
    {
        const QString source = text.trimmed();
        if (!source.startsWith(u"magnet:", Qt::CaseInsensitive) && !source.startsWith(u"http://", Qt::CaseInsensitive)
                && !source.startsWith(u"https://", Qt::CaseInsensitive))
        {
            return tr("Paste a magnet link or the address of a torrent file");
        }
        forPhone(source, device);
        return m_addTorrentManager->addTorrent(source) ? QString() : tr("That torrent couldn't be added. It may already be in the list");
    }

    QList<BitTorrent::Torrent *> torrents;
    if (hash == u"all")
    {
        if ((what != u"pause") && (what != u"resume"))
            return tr("Unknown");
        torrents = session->torrents();
    }
    else if (auto *torrent = session->getTorrent(BitTorrent::TorrentID::fromString(hash)))
    {
        torrents = {torrent};
    }
    if (torrents.isEmpty())
        return (hash == u"all") ? QString() : tr("That torrent isn't in the list any more");

    if (what == u"top")
    {
        if (!session->isQueueingSystemEnabled())
            return tr("The queue is switched off, so there is no top");
        session->topTorrentsQueuePos({torrents.first()->id()});
        return {};
    }
    if ((what == u"stills") || (what == u"lookup") || (what == u"tonas"))
        return (m_actionHandler && (hash != u"all")) ? m_actionHandler(what, torrents.first()) : tr("Unknown");

    for (BitTorrent::Torrent *torrent : asConst(torrents))
    {
        if (what == u"pause")
            torrent->stop();
        else if (what == u"resume")
            torrent->start();
        else if (what == u"recheck")
            torrent->forceRecheck();
        else if (what == u"remove")
            session->removeTorrent(torrent->id(), BitTorrent::TorrentRemoveOption::KeepContent);  // the files always stay
        else
            return tr("Unknown");
    }
    return {};
}

bool PhoneControl::wasComplete(const BitTorrent::Torrent *torrent)
{
    return torrent->hasMissingFiles() ? (torrent->completedTime().isValid() || (torrent->finishedTime() > 0)) : torrent->isFinished();
}

// What only Mediawright on this computer may ask, never a phone: where a finished torrent's files are, and clearing the
// torrent away with its files once Mediawright has confirmed its videos on the NAS. Empty when it's neither of these.
QByteArray PhoneControl::actForMediawright(const QString &what, const QString &hash)
{
    if ((what != u"files") && (what != u"cleanup"))
        return {};

    auto *session = BitTorrent::Session::instance();
    auto *torrent = session->getTorrent(BitTorrent::TorrentID::fromString(hash));
    if (!torrent)
        return refusal(tr("That torrent isn't in the list any more"));

    if (what == u"files")
    {
        if (!wasComplete(torrent))
            return refusal(tr("That torrent isn't finished yet"));

        QJsonArray files;
        const QList<BitTorrent::DownloadPriority> priorities = torrent->filePriorities();
        for (int i = 0; i < torrent->filesCount(); ++i)
        {
            if (priorities.value(i) != BitTorrent::DownloadPriority::Ignored)
                files.append((torrent->actualStorageLocation() / torrent->actualFilePath(i)).toString());
        }
        return toJson({{u"ok"_s, true}, {u"name"_s, torrent->name()}, {u"files"_s, files}});
    }

    if (!torrent->isStopped() && (torrent->state() != BitTorrent::TorrentState::MissingFiles))
        return refusal(tr("That torrent is running again"));
    LogMsg(tr("Its videos are on the NAS, so the torrent and its files are removed: \"%1\"").arg(torrent->name()));
    session->removeTorrent(torrent->id(), BitTorrent::TorrentRemoveOption::RemoveContent);
    return toJson({{u"ok"_s, true}});
}

// The button in the browser found it on the page that's open there. It's added like a link that was clicked, dialog and all
QString PhoneControl::addFromPage(const QJsonObject &body)
{
    const auto isWeb = [](const QString &address) { return address.startsWith(u"http://", Qt::CaseInsensitive) || address.startsWith(u"https://", Qt::CaseInsensitive); };

    QString source = body[u"link"_s].toString().trimmed();
    const QByteArray data = QByteArray::fromBase64(body[u"file"_s].toString().toLatin1());
    auto descriptor = BitTorrent::TorrentDescriptor::load(data);
    if (descriptor)
    {
        QTemporaryFile file {(Utils::Fs::tempPath() / Path(u"sharewright-XXXXXX.torrent"_s)).toString()};
        file.setAutoRemove(false);
        if (!file.open() || (file.write(data) != data.size()))
            return tr("The torrent file couldn't be kept");
        source = file.fileName();
        QTimer::singleShot(60s, m_addTorrentManager, [source] { QFile::remove(source); });      // it has been read by then
    }
    else if (source.startsWith(u"magnet:", Qt::CaseInsensitive))
    {
        descriptor = BitTorrent::TorrentDescriptor::parse(source);
        if (!descriptor)
            return tr("That magnet link isn't complete");
    }
    else if (!isWeb(source))
    {
        return tr("There's no torrent in that link");
    }

    BitTorrent::Torrent *known = descriptor ? BitTorrent::Session::instance()->findTorrent(descriptor.value().infoHash()) : nullptr;
    if (const QString page = body[u"page"_s].toString(); m_pageHandler && isWeb(page))
        m_pageHandler(source, known, page, body[u"html"_s].toString());
    if (known)
        return {};
    return m_addTorrentManager->addTorrent(source) ? QString() : tr("That torrent couldn't be added");
}

// The extension asks over and over, and each time waits up to twenty seconds for an address
void PhoneControl::holdLine(const Http::Request &request, Http::ResponseWriter &writer)
{
    if (QString::fromUtf8(request.query.value(u"of"_s)) == m_lineName)
    {
        m_heard = std::max(m_heard, request.query.value(u"had"_s).toInt());
        m_orders.removeIf([this](const Order &order) { return order.number <= m_heard; });
    }
    answerLine();       // whoever waited before lets go
    m_onLine = &writer;
    m_lineSeen.start();
    if (m_orders.isEmpty())
        m_lineTimer->start(20s);
    else
        answerLine();
}

void PhoneControl::answerLine()
{
    m_lineTimer->stop();
    const QPointer<Http::ResponseWriter> writer = std::exchange(m_onLine, nullptr);
    if (!writer || writer->isFinished())
        return;
    m_lineSeen.start();
    QJsonObject order;
    if (!m_orders.isEmpty())
        order = {{u"n"_s, m_orders.first().number}, {u"of"_s, m_lineName}, {u"open"_s, m_orders.first().address}, {u"front"_s, false}};
    writer->setResponse({.status = {200, {}}, .headers = {{Http::HEADER_CONTENT_TYPE, Http::CONTENT_TYPE_JSON}, {Http::HEADER_CACHE_CONTROL, u"no-store"_s}}, .content = toJson(order)});
}

bool PhoneControl::openInBrowser(const QString &address, std::function<void ()> unheard)
{
    if (!m_onLine && (!m_lineSeen.isValid() || m_lineSeen.hasExpired(3000)))
        return false;
    const int number = ++m_lastOrder;
    m_orders.append({number, address});
    if (m_onLine)
        answerLine();
    QTimer::singleShot(7s, this, [this, number, unheard = std::move(unheard)]
    {
        if (m_heard >= number)
            return;
        m_orders.removeIf([number](const Order &order) { return order.number == number; });
        unheard();
    });
    return true;
}

void PhoneControl::processRequest(const Http::Request &request, const Http::Environment &env, Http::ResponseWriter &responseWriter)
{
    const auto answer = [&responseWriter](const int status, const QByteArray &content, const QString &type = Http::CONTENT_TYPE_JSON
            , const QString &cookie = {})
    {
        Http::HeaderMap headers {
            {Http::HEADER_CONTENT_TYPE, type},
            {Http::HEADER_CACHE_CONTROL, u"no-store"_s},
            {Http::HEADER_X_CONTENT_TYPE_OPTIONS, u"nosniff"_s},
            {Http::HEADER_REFERRER_POLICY, u"no-referrer"_s},
            {Http::HEADER_CONTENT_SECURITY_POLICY, u"default-src 'self'; img-src 'self' data:; media-src 'self' blob:; style-src 'self' 'unsafe-inline'; "
                    "frame-ancestors 'none'; base-uri 'none'; form-action 'none'"_s}
        };
        if (!cookie.isEmpty())
            headers[Http::HEADER_SET_COOKIE] = cookie;
        responseWriter.setResponse({.status = {status, {}}, .headers = headers, .content = content});
    };

    if (!isNear(env.clientAddress) || !isOurName(request.headers.value(Http::HEADER_HOST)))
        return answer(403, refusal(tr("Wrong address")));

    const bool isPost = (request.method == Http::HEADER_REQUEST_METHOD_POST);
    if (!isPost && (request.method != Http::HEADER_REQUEST_METHOD_GET))
        return answer(405, refusal(tr("Unknown")));

    static const QHash<QString, std::pair<QString, QString>> files
    {
        {u"/"_s, {u"index.html"_s, u"text/html; charset=utf-8"_s}},
        {u"/app.js"_s, {u"app.js"_s, u"text/javascript; charset=utf-8"_s}},
        {u"/app.css"_s, {u"app.css"_s, u"text/css; charset=utf-8"_s}},
        {u"/icon.png"_s, {u"icon.png"_s, Http::CONTENT_TYPE_PNG}},
        {u"/manifest.json"_s, {u"manifest.json"_s, Http::CONTENT_TYPE_JSON}}
    };
    if (const auto iter = files.constFind(request.path); !isPost && (iter != files.cend()))
    {
        QFile file {u":/phone/"_s + iter->first};
        if (!file.open(QIODevice::ReadOnly))
            return answer(404, refusal(tr("Unknown")));
        return answer(200, file.readAll(), iter->second);
    }

    // Another site can't add this header to a request, so it can't send commands from your browser
    if (isPost && (request.headers.value(u"x-mediawright"_s) != u"1"))
        return answer(403, refusal(tr("Not from the app")));

    const QJsonObject body = isPost ? QJsonDocument::fromJson(request.posts.value(u"j"_s).toUtf8()).object() : QJsonObject();

    if (isPost && (request.path == u"/api/pair"))
    {
        if (!isEnabled())
            return answer(401, refusal(tr("Phone control is switched off")));
        const QString key = pair(body[u"code"_s].toString(), body[u"name"_s].toString());
        if (key.isEmpty())
        {
            return answer(401, refusal(m_code.isEmpty() ? tr("Show a new code on your computer: Tools > Control From Phone")
                    : tr("That isn't the code on your computer")));
        }
        return answer(200, toJson({{u"ok"_s, true}}), Http::CONTENT_TYPE_JSON
                , u"sw=%1; Path=/; Max-Age=34560000; HttpOnly; SameSite=Strict"_s.arg(key));
    }

    if (!isPost && m_mediaHandler && request.path.startsWith(u"/api/clip/"))
        return m_mediaHandler(request, {}, responseWriter);

    QString key;
    for (const QString &cookie : asConst(request.headers.value(Http::HEADER_COOKIE).split(u';')))
    {
        if (const QString pair = cookie.trimmed(); pair.startsWith(u"sw="))
            key = pair.sliced(3);
    }
    const bool isFromBrowser = isBrowser(request.headers.value(u"x-mediawright-door"_s), env.clientAddress);
    if (!isFromBrowser && !knows(key, env.clientAddress))
        return answer(401, refusal(u"pair"_s));

    if (!isPost && isFromBrowser && (request.path == u"/api/line"))
        return holdLine(request, responseWriter);

    if (request.path == u"/api/torrents")
    {
        if (!isPost)
            return answer(200, torrentList());
        if (key == m_linkKey)
        {
            if (const QString door = body[u"door"_s].toString(); !door.isEmpty() && (door != m_storeDoor.get()))
                m_storeDoor = door;
            if (body[u"do"_s].toString() == u"push")
            {
                const QString problem = addFromPage(body);
                return answer(200, (problem.isEmpty() ? toJson({{u"ok"_s, true}}) : refusal(problem)));
            }
            if (m_findHandler && (body[u"do"_s].toString() == u"find"))
            {
                m_findHandler(body);
                return answer(200, toJson({{u"ok"_s, true}}));
            }
            if (m_movesHandler && (body[u"do"_s].toString() == u"forget"))
                return answer(200, toJson(m_movesHandler(body)));
            if (m_movesHandler && (body[u"do"_s].toString() == u"moves"))
            {
                QJsonObject moves = m_movesHandler(body);
                moves[u"phone"_s] = readyForPhone();
                return answer(200, toJson(moves));
            }
            if (body[u"do"_s].toString() == u"phone")
            {
                const auto id = BitTorrent::TorrentID::fromString(body[u"hash"_s].toString());
                if (!BitTorrent::Session::instance()->getTorrent(id))
                    return answer(200, refusal(tr("That torrent isn't in the list any more")));
                setForPhone(id, body[u"phone"_s].toString());
                return answer(200, toJson({{u"ok"_s, true}}));
            }
            if (const QByteArray result = actForMediawright(body[u"do"_s].toString(), body[u"hash"_s].toString()); !result.isEmpty())
                return answer(200, result);
        }
        const QString problem = act(body[u"do"_s].toString(), body[u"hash"_s].toString(), body[u"text"_s].toString()
                , ((key == m_linkKey) ? body[u"phone"_s].toString() : QString()));
        return answer(200, (problem.isEmpty() ? toJson({{u"ok"_s, true}}) : refusal(problem)));
    }

    if (m_mediaHandler && (isPost ? (request.path == u"/api/sample") : (request.path.startsWith(u"/api/pic/") || request.path.startsWith(u"/api/art/"))))
        return m_mediaHandler(request, body, responseWriter);

    if (isPost && (request.path == u"/api/search"))
    {
        if (!m_searchHandler)
            return answer(200, refusal(tr("Search is switched off on your computer. Turn it on there: View > Search Engine")));
        return answer(200, toJson(m_searchHandler(body)));
    }

    answer(404, refusal(tr("Unknown")));
}
