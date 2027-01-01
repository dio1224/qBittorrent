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

#include "chromereader.h"

#include <chrono>
#include <memory>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

#include "base/global.h"
#include "base/logger.h"
#include "base/phonecontrol.h"

#ifdef Q_OS_MACOS
#include "gui/macutilities.h"
#endif

using namespace std::chrono_literals;

namespace
{
    const QString CHROME = u"com.google.Chrome"_s;
    const qint64 LARGEST_PAGE = 4 * 1024 * 1024;
    const auto LONGEST = 45s;       // for the extension to say something

    QString word()
    {
        QString text;
        for (int i = 0; i < 2; ++i)
            text += QString::number(QRandomGenerator::system()->generate64(), 16).rightJustified(16, u'0');
        return text;
    }

    // Mediawright leaves it there: what its extension answers to
    QString pairWord()
    {
        const QString testFolder = qEnvironmentVariable("SHAREWRIGHT_LINK_DIR");
        QFile file {(testFolder.isEmpty() ? (QDir::homePath() + u"/.sharewright"_s) : testFolder) + u"/chrome.json"_s};
        if (!file.open(QIODevice::ReadOnly))
            return {};
        const QString pair = QJsonDocument::fromJson(file.readAll()).object()[u"pair"_s].toString();
        return (pair.size() == 32) ? pair : QString();
    }

    bool isChromeOpen()
    {
#ifdef Q_OS_MACOS
        return qEnvironmentVariableIsSet("SHAREWRIGHT_TEST_CHROME") || MacUtils::isRunning(CHROME);
#else
        return false;
#endif
    }

    void openInChrome(const QString &address)
    {
#ifdef Q_OS_MACOS
        const auto fromOutside = [address]
        {
            // a test stands in for the browser
            if (const QString file = qEnvironmentVariable("SHAREWRIGHT_TEST_CHROME"); !file.isEmpty())
            {
                if (QFile out {file}; out.open(QIODevice::WriteOnly))
                    out.write(address.toUtf8());
                return;
            }
            MacUtils::openQuietly(address, CHROME);
        };
        // The extension opens it itself when it's on the line. Opened from outside, it can land in another Chrome that happens to run
        if (auto *control = PhoneControl::instance(); !control || !control->openInBrowser(address, fromOutside))
            fromOutside();
#else
        Q_UNUSED(address);
#endif
    }
}

ChromeReader *ChromeReader::instance()
{
    static ChromeReader *one = new ChromeReader;
    return one;
}

ChromeReader::ChromeReader()
    : QObject(qApp)
    , m_server {new QTcpServer(this)}
    , m_key {word()}
    , m_doorKey {word()}
    , m_watch {new QTimer(this)}
    , m_hold {new QTimer(this)}
{
    connect(m_server, &QTcpServer::newConnection, this, [this]
    {
        while (QTcpSocket *socket = m_server->nextPendingConnection())
        {
            connect(socket, &QAbstractSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QIODevice::readyRead, this, [this, socket] { read(socket); });
        }
    });
    m_watch->setSingleShot(true);
    connect(m_watch, &QTimer::timeout, this, [this]
    {
        // no answer at all: no extension, or an old one, or its window was closed
        ++m_deaf;
        LogMsg(tr("The Mediawright extension in Chrome didn't answer, so pages of sites that check for a robot weren't read"), Log::INFO);
        over();
    });
    m_hold->setSingleShot(true);
    connect(m_hold, &QTimer::timeout, this, [this]
    {
        // nothing more for a while: the window can go
        if (++m_idle > 2)
        {
            say({});
            over();
        }
        else
        {
            say({{u"wait"_s, true}});
            m_watch->start(LONGEST);
        }
    });
}

bool ChromeReader::canRead(const QString &site) const
{
    if ((m_deaf >= 2) || (m_old >= 3) || m_asking.contains(site))
        return false;
    // it's asked about every result there is
    static QDeadlineTimer fresh;
    static bool isThere = false;
    if (fresh.hasExpired())
    {
        isThere = isChromeOpen() && !pairWord().isEmpty();
        fresh.setRemainingTime(2s);
    }
    return isThere;
}

void ChromeReader::startAfresh()
{
    m_asking.clear();
    m_deaf = 0;
    m_old = 0;
}

void ChromeReader::setWanted(const QStringList &pages)
{
    m_wanted = pages;
    if (!m_page.isEmpty())
        m_wanted.removeAll(m_page);
    if (m_waiting && !m_wanted.isEmpty())
        answer();
    else if (!m_isOpen && !m_wanted.isEmpty())
        open();
}

void ChromeReader::fetch(const QString &page, Done done)
{
    const QString site = QUrl(page).host();
    if (!canRead(site))
        return done({}, m_asking.contains(site));
    m_urgent.append({page, std::move(done)});
    if (m_waiting)
        answer();
    else if (!m_isOpen)
        open();
}

void ChromeReader::show(const QString &page)
{
#ifdef Q_OS_MACOS
    MacUtils::openInFront(page, CHROME);
#else
    Q_UNUSED(page);
#endif
}

QString ChromeReader::door()
{
    if (!isChromeOpen() || pairWord().isEmpty() || (!m_server->isListening() && !m_server->listen(QHostAddress::LocalHost)))
        return {};
    return u"http://127.0.0.1:%1/%2/page?u="_s.arg(QString::number(m_server->serverPort()), m_doorKey);
}

// A plugin waits on its end of the line until the page is there
void ChromeReader::fetchFor(QTcpSocket *plugin, const QString &page)
{
    const auto isOver = std::make_shared<bool>(false);
    const auto reply = [plugin = QPointer<QTcpSocket>(plugin), isOver](const int status, const QByteArray &body)
    {
        if (std::exchange(*isOver, true) || !plugin)
            return;
        plugin->write("HTTP/1.1 " + QByteArray::number(status) + " Done\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: "
            + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
        plugin->disconnectFromHost();
    };
    if (!page.startsWith(u"http"))
        return reply(400, {});
    fetch(page, [reply](const QString &html, const bool isAsking) { reply((isAsking ? 403 : html.isEmpty() ? 502 : 200), html.toUtf8()); });
    QTimer::singleShot(100s, this, [reply] { reply(504, {}); });
}

// What came of a page goes to whoever wanted it
void ChromeReader::finish(const QString &page, const QString &html, const bool isAsking)
{
    if (const Done done = std::exchange(m_done, {}))
        return done(html, isAsking);
    if (isAsking)
        emit siteAsks(QUrl(page).host());
    else if (html.isEmpty())
        emit pageFailed(page);
    else
        emit pageRead(page, html);
}

QString ChromeReader::nextPage()
{
    while (!m_urgent.isEmpty())
    {
        Urgent next = m_urgent.takeFirst();
        if (m_asking.contains(QUrl(next.page).host()))
        {
            next.done({}, true);
            continue;
        }
        m_done = std::move(next.done);
        return next.page;
    }
    while (!m_wanted.isEmpty())
    {
        const QString page = m_wanted.takeFirst();
        if (!m_asking.contains(QUrl(page).host()))
            return page;
    }
    return {};
}

void ChromeReader::open()
{
    m_pair = pairWord();
    if (m_pair.isEmpty() || (m_deaf >= 2) || !m_rest.hasExpired() || !isChromeOpen() || (!m_server->isListening() && !m_server->listen(QHostAddress::LocalHost)))
        return;
    m_page = nextPage();
    if (m_page.isEmpty())
        return;

    m_isOpen = true;
    m_token = word();
    QUrl address {u"http://127.0.0.1:%1/%2/read"_s.arg(QString::number(m_server->serverPort()), m_key)};
    const auto encoded = [](const QString &text) { return QString::fromLatin1(QUrl::toPercentEncoding(text)); };
    openInChrome(address.toString() + u"?s="_s + m_pair + u"&t="_s + m_token + u"&k=html"_s + (m_done ? u"&r=1"_s : QString()) + u"&u="_s + encoded(m_page));
    m_watch->start(LONGEST);
}

void ChromeReader::over()
{
    m_isOpen = false;
    m_watch->stop();
    m_hold->stop();
    m_idle = 0;
    if (!m_page.isEmpty())
        finish(std::exchange(m_page, {}), {}, false);
    // a search may be waiting for more
    if (m_urgent.isEmpty())
        return;
    if (m_deaf < 2)
    {
        QTimer::singleShot(0, this, [this] { if (!m_isOpen) open(); });
        return;
    }
    for (const Urgent &left : std::exchange(m_urgent, {}))
        left.done({}, false);
}

void ChromeReader::read(QTcpSocket *socket)
{
    const QByteArray asked = socket->property("asked").toByteArray() + socket->readAll();
    if (asked.size() > LARGEST_PAGE)
        return socket->abort();
    socket->setProperty("asked", asked);
    const qsizetype headEnd = asked.indexOf("\r\n\r\n");
    if ((headEnd < 0) || socket->property("answered").toBool())
        return;

    static const QRegularExpression first {u"^(GET|POST|OPTIONS) /(\\w+)(/read\\?\\S*)? HTTP"_s};
    static const QRegularExpression wanted {u"^GET /(\\w+)/page\\?u=(\\S+) HTTP"_s};
    static const QRegularExpression length {u"\\r\\nContent-Length: *(\\d+)"_s, QRegularExpression::CaseInsensitiveOption};
    const QString head = QString::fromLatin1(asked.left(headEnd + 2));
    if (const QRegularExpressionMatch plugin = wanted.match(head); plugin.hasMatch() && (plugin.captured(1) == m_doorKey))
    {
        socket->setProperty("answered", true);
        return fetchFor(socket, QUrl::fromPercentEncoding(plugin.captured(2).toLatin1()));
    }
    const QRegularExpressionMatch match = first.match(head);
    if (!match.hasMatch() || (match.captured(2) != m_key))
    {
        socket->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
        return socket->disconnectFromHost();
    }
    if (match.captured(1) != u"POST")
    {
        // the address the window begins with: the extension takes over from there
        socket->setProperty("answered", true);
        socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nContent-Length: 15\r\nConnection: close\r\n\r\n<!DOCTYPE html>");
        return socket->disconnectFromHost();
    }
    if ((asked.size() - headEnd - 4) < length.match(head).captured(1).toLongLong())
        return;

    socket->setProperty("answered", true);
    m_waiting = socket;
    take(asked.mid(headEnd + 4));
}

void ChromeReader::take(const QByteArray &data)
{
    const QJsonObject o = QJsonDocument::fromJson(data).object();
    m_isOpen = true;
    m_deaf = 0;
    m_watch->stop();
    if (!m_page.isEmpty() && (o[u"read"_s].toString() == m_token))
    {
        const QString page = std::exchange(m_page, {});
        const QString html = o[u"html"_s].toString();
        if (!o.contains(u"html"_s) && !o[u"person"_s].toBool())
        {
            // an older copy of the extension did what it knows, and takes in its newer self right after that
            say({});
            m_isOpen = false;
            if (++m_old >= 3)
            {
                LogMsg(tr("The Mediawright extension in Chrome is an older one, so pages of sites that check for a robot weren't read"), Log::INFO);
                finish(page, {}, false);
                for (const Urgent &left : std::exchange(m_urgent, {}))
                    left.done({}, false);
                return;
            }
            if (m_done)
                m_urgent.prepend({page, std::exchange(m_done, {})});
            else
                m_wanted.prepend(page);
            m_rest.setRemainingTime(7s);
            QTimer::singleShot(7500ms, this, [this]
            {
                if (!m_isOpen && !(m_wanted.isEmpty() && m_urgent.isEmpty()))
                    open();
            });
            return;
        }
        if (o[u"person"_s].toBool())
        {
            m_asking.insert(QUrl(page).host());
            LogMsg(tr("%1 wants to see a person first, so its pages aren't read by themselves").arg(QUrl(page).host()), Log::INFO);
            finish(page, {}, true);
        }
        else
        {
            finish(page, html, false);
        }
    }
    answer();
}

void ChromeReader::say(const QJsonObject &o)
{
    if (!m_waiting)
        return;
    const QByteArray body = QJsonDocument(o).toJson(QJsonDocument::Compact);
    m_waiting->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nAccess-Control-Allow-Origin: *\r\nContent-Length: "
        + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
    m_waiting->disconnectFromHost();
    m_waiting = nullptr;
}

// The next page, or a little patience: more may be wanted in a moment
void ChromeReader::answer()
{
    if (!m_waiting)
        return;
    m_page = nextPage();
    if (m_page.isEmpty())
    {
        if (!m_hold->isActive())
            m_hold->start(15s);
        return;
    }
    m_token = word();
    m_idle = 0;
    m_hold->stop();
    QJsonObject next {{u"u"_s, m_page}, {u"t"_s, m_token}};
    if (m_done)
        next[u"r"_s] = true;        // the way the site sent it: a search plugin reads it
    say({{u"next"_s, next}});
    m_watch->start(LONGEST);
}
