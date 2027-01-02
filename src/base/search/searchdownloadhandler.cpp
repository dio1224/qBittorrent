/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2018-2024  Vladimir Golovnev <glassez@yandex.ru>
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

#include "searchdownloadhandler.h"

#include <chrono>

#include <QtLogging>
#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTimer>

#include "base/global.h"
#include "base/logger.h"
#include "base/path.h"
#include "base/utils/foreignapps.h"
#include "base/utils/fs.h"
#include "searchpluginmanager.h"

using namespace std::chrono_literals;

SearchDownloadHandler::SearchDownloadHandler(const QString &pluginName, const QString &url, SearchPluginManager *manager)
    : QObject(manager)
    , m_pluginName {pluginName}
    , m_url {url}
    , m_manager {manager}
    , m_downloadProcess {new QProcess(this)}
{
    QProcessEnvironment environment = m_manager->proxyEnvironment();
    environment.insert(u"DIO_PICTURES"_s, u"1"_s);  // see picturesFound()
    // the torrent file that a site hands over is saved in the app's own temporary folder, which goes when the app is closed
    environment.insert(u"DIO_TEMP"_s, Utils::Fs::tempPath().toString());
    if (const QString door = SearchPluginManager::browserDoor ? SearchPluginManager::browserDoor() : QString(); !door.isEmpty())
        environment.insert(u"DIO_BROWSER"_s, door);
    m_downloadProcess->setProcessEnvironment(environment);
#ifdef Q_OS_UNIX
    m_downloadProcess->setUnixProcessParameters(QProcess::UnixProcessFlag::CloseFileDescriptors);
#endif
    connect(m_downloadProcess, qOverload<int, QProcess::ExitStatus>(&QProcess::finished)
            , this, &SearchDownloadHandler::downloadProcessFinished);
    const QStringList params
    {
        Utils::ForeignApps::PYTHON_ISOLATE_MODE_FLAG,
        Utils::ForeignApps::PYTHON_UTF8_MODE_FLAG,
        (SearchPluginManager::engineLocation() / Path(u"nova2dl.py"_s)).toString(),
        pluginName,
        url
    };
    // Launch search
    m_downloadProcess->start(Utils::ForeignApps::pythonInfo().executablePath.data(), params, QIODevice::ReadOnly);
}

void SearchDownloadHandler::downloadProcessFinished(const int exitcode)
{
    const auto errMsg = QString::fromUtf8(m_downloadProcess->readAllStandardError()).trimmed();
    if (!errMsg.isEmpty())
    {
        qWarning("%s", qUtf8Printable(errMsg));
        LogMsg(tr("Error occurred when downloading torrent via search engine. Engine: \"%1\". URL: \"%2\". Error: \"%3\".")
            .arg(m_pluginName, m_url, errMsg), Log::WARNING);
    }

    QString path;
    if ((exitcode == 0) && (m_downloadProcess->exitStatus() == QProcess::NormalExit))
    {
        QByteArray output = m_downloadProcess->readAllStandardOutput();
        // Dio: "pictures [...]" may come on a line of its own first
        if (const QByteArray sign = "pictures "; output.startsWith(sign))
        {
            const qsizetype end = output.indexOf('\n');
            const QJsonArray pictures = QJsonDocument::fromJson(output.mid(sign.size(), ((end < 0) ? -1 : (end - sign.size())))).array();
            if (!pictures.isEmpty())
                emit picturesFound(pictures);
            output = (end < 0) ? QByteArray() : output.mid(end + 1);
        }
        const QString line = QString::fromUtf8(output).trimmed();
        const QList<QStringView> parts = QStringView(line).split(u' ');
        // an address may have spaces in it
        if ((parts.size() == 2) || ((parts.size() > 2) && Path(parts[0].toString()).exists()))
            path = parts[0].toString();
    }

    emit downloadFinished(path, errMsg);

    // Dio: whoever asked for the file has read it by now. They used to stay until the Mac was restarted
    if (!path.startsWith(u"magnet:", Qt::CaseInsensitive) && path.startsWith(QDir::tempPath()))
        QTimer::singleShot(60s, qApp, [file = Path(path)] { Utils::Fs::removeFile(file); });
}
