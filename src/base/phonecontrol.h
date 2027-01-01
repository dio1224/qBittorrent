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
#pragma once

#include <functional>

#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>

#include "base/bittorrent/infohash.h"
#include "base/http/irequesthandler.h"
#include "base/settingvalue.h"

class QTimer;

class AddTorrentManager;

namespace BitTorrent
{
    class Torrent;
}

namespace Http
{
    class ResponseWriter;
    class Server;
}

// Dio: a small page for the phone that lists and controls the torrents. It has nothing to do with the Web UI: it is
// its own server, with its own few commands. It only answers devices that were paired with a code shown on this
// computer, and only on a home network or over Tailscale. While it is switched off it listens to this computer alone,
// for Mediawright, which finds the key in ~/.sharewright/link.json.
class PhoneControl final : public QObject, public Http::IRequestHandler
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(PhoneControl)

public:
    struct Device
    {
        QString name;
        QString print;  // of its key; the key itself is only on the phone
        qint64 added = 0;
    };

    PhoneControl(AddTorrentManager *addTorrentManager, QObject *parent = nullptr);
    ~PhoneControl() override;

    static PhoneControl *instance();

    // The search tab answers the phone's searches while it exists
    using SearchHandler = std::function<QJsonObject (const QJsonObject &request)>;
    static void setSearchHandler(SearchHandler handler);

    // Pictures and samples come from the app's own window: it answers what's below /api/pic, /api/sample and /api/clip,
    // now or later, and adds what a torrent has to show to the list. A clip's address holds a long random key of its own,
    // because the phone's player doesn't always send the cookie along
    using MediaHandler = std::function<void (const Http::Request &request, const QJsonObject &body, Http::ResponseWriter &writer)>;
    static void setMediaHandler(MediaHandler handler);
    using TorrentHandler = std::function<QJsonObject (const BitTorrent::Torrent *torrent)>;
    static void setTorrentHandler(TorrentHandler handler);
    // How much room is left on this Mac and on the NAS
    using RoomHandler = std::function<QJsonArray ()>;
    static void setRoomHandler(RoomHandler handler);
    // What only the window can do for a torrent. It says what's wrong, or nothing
    using ActionHandler = std::function<QString (const QString &what, BitTorrent::Torrent *torrent)>;
    static void setActionHandler(ActionHandler handler);
    // Mediawright says how far it is with what it got, and gets what else there is for it
    using MovesHandler = std::function<QJsonObject (const QJsonObject &body)>;
    static void setMovesHandler(MovesHandler handler);
    // All of it was here once. It still is complete while its videos leave for the NAS one by one,
    // also after a restart that finds some of them gone
    static bool wasComplete(const BitTorrent::Torrent *torrent);
    // A name that was clicked in Mediawright: the film, the show, whoever is in it
    using FindHandler = std::function<void (const QJsonObject &body)>;
    static void setFindHandler(FindHandler handler);
    // The web page a torrent comes from, as the browser shows it. The torrent is there when it was in the list already
    using PageHandler = std::function<void (const QString &source, BitTorrent::Torrent *torrent, const QString &page, const QString &html)>;
    static void setPageHandler(PageHandler handler);

    bool isEnabled() const;
    void setEnabled(bool enabled);
    bool isListening() const;

    void newCode();
    void endCode();
    QString code() const;

    QList<Device> devices() const;
    void forget(const QString &print);

    static bool hasTailscale();
    QString address() const;

    // Meant for a phone from the start: once all of it is here, Mediawright hands it over there and clears it away here. The source is what the
    // torrent was added from, and the torrent itself may only be there a moment later
    void forPhone(const QString &source, const QString &device);
    bool isForPhone(const BitTorrent::TorrentID &id) const;

    // Your browser's extension waits on a line for what it's to open, out of sight. False when nobody is on it; unheard() is called when it
    // took the address and nothing came of that
    bool openInBrowser(const QString &address, std::function<void ()> unheard);

signals:
    void changed();

private:
    void processRequest(const Http::Request &request, const Http::Environment &env, Http::ResponseWriter &responseWriter) override;

    void listen();
    void writeLink() const;
    QString pair(const QString &typed, const QString &name);
    bool knows(const QString &key, const QHostAddress &client) const;
    bool isBrowser(const QString &door, const QHostAddress &client) const;
    void saveDevices();
    QByteArray torrentList() const;
    QByteArray actForMediawright(const QString &what, const QString &hash);
    QString addFromPage(const QJsonObject &body);
    QString act(const QString &what, const QString &hash, const QString &text, const QString &device = {});
    void setForPhone(const BitTorrent::TorrentID &id, const QString &device);
    QJsonArray readyForPhone() const;
    void holdLine(const Http::Request &request, Http::ResponseWriter &writer);
    void answerLine();

    static PhoneControl *m_instance;
    static SearchHandler m_searchHandler;
    static MediaHandler m_mediaHandler;
    static TorrentHandler m_torrentHandler;
    static RoomHandler m_roomHandler;
    static FindHandler m_findHandler;
    static ActionHandler m_actionHandler;
    static MovesHandler m_movesHandler;
    static PageHandler m_pageHandler;

    AddTorrentManager *m_addTorrentManager = nullptr;
    Http::Server *m_server = nullptr;
    QTimer *m_retryTimer = nullptr;
    QTimer *m_codeTimer = nullptr;
    QString m_code;
    int m_wrongCodes = 0;
    QString m_linkKey;
    QList<Device> m_devices;
    SettingValue<bool> m_storeEnabled;
    SettingValue<QString> m_storeDevices;
    SettingValue<QString> m_storeDoor;  // the print of the browser's key
    SettingValue<QStringList> m_storeForPhone;
    QHash<BitTorrent::TorrentID, QString> m_forPhone;       // the print of the phone it goes to
    QHash<QString, QString> m_sourcesForPhone;

    struct Order
    {
        int number = 0;
        QString address;
    };
    QPointer<Http::ResponseWriter> m_onLine;
    QTimer *m_lineTimer = nullptr;
    QElapsedTimer m_lineSeen;
    QString m_lineName;                 // numbers count from one each time the app starts
    QList<Order> m_orders;
    int m_lastOrder = 0;
    int m_heard = 0;
};
