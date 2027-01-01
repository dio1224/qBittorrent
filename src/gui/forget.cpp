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


#include "forget.h"

#include <chrono>

#include <QCheckBox>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QMetaMethod>
#include <QPixmapCache>
#include <QPushButton>
#include <QTimer>

#ifdef Q_OS_UNIX
#include <signal.h>
#endif

#include "base/logger.h"
#include "base/path.h"
#include "base/profile.h"
#include "base/settingsstorage.h"
#include "gui/pictures/pictures.h"
#include "gui/pictures/titles.h"
#include "gui/pictures/twinfinder.h"
#include "gui/tomediawright.h"

using namespace std::chrono_literals;

namespace
{
    // The helper has a browser of its own. Its sign-ins and what it was let in with stay
    void forgetVisits()
    {
        const QString base = qEnvironmentVariable("SHAREWRIGHT_TEST_DIR").isEmpty() ? (QDir::homePath() + u"/.qbt-cf"_s) : (qEnvironmentVariable("SHAREWRIGHT_TEST_DIR") + u"/qbt-cf"_s);
        if (QFile log {base + u"/cfpass.log"_s}; log.exists())
            log.resize(0);
#ifdef Q_OS_UNIX
        // "computer.local-4711"
        const QString lock = QFileInfo(base + u"/chrome-profile/SingletonLock"_s).symLinkTarget();
        const int pid = lock.section(u'-', -1).toInt();
        if ((pid > 0) && (::kill(pid, 0) == 0))
            return;
#endif
        const QDir profile {base + u"/chrome-profile/Default"_s};
        if (!profile.exists())
            return;
        for (const QString &name : {u"History"_s, u"Visited Links"_s, u"Top Sites"_s, u"Favicons"_s, u"Shortcuts"_s, u"Network Action Predictor"_s})
        {
            for (const QString &file : QStringList {name, (name + u"-journal"_s)})
                QFile::remove(profile.filePath(file));
        }
        QDir(profile.filePath(u"Sessions"_s)).removeRecursively();
    }
}

Forget *Forget::instance()
{
    static Forget *one = new Forget;
    return one;
}

Forget::Forget()
    : QObject(qApp)
    , m_storeMediawright {u"Dio/ForgetInMediawright"_s}
{
}

void Forget::ask(QWidget *parent)
{
    QMessageBox box {QMessageBox::NoIcon, {}, tr("Clear All History?"), QMessageBox::NoButton, parent};
    box.setInformativeText(tr("All searches close, with their results and pictures. What you typed in before, the folders you picked and the log are deleted, and so is where the search helper has been. This can't be undone.\n\n"
        "Your torrents, files, settings and feeds stay."));
    QPushButton *go = box.addButton(tr("Clear History"), QMessageBox::DestructiveRole);
    QPushButton *cancel = box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(cancel);
    box.setEscapeButton(cancel);
    QCheckBox *too = nullptr;
    if (const auto *mediawright = ToMediawright::instance(); mediawright && mediawright->isThere())
    {
        too = new QCheckBox(tr("Clear Mediawright's history, too"), &box);
        too->setChecked(true);
        box.setCheckBox(too);
    }
    box.exec();
    if (box.clickedButton() == go)
        all(too && too->isChecked());
}

void Forget::all(const bool isMediawrightToo)
{
    emit forgotten();

    TwinFinder::instance()->forget();
    if (auto *titles = Titles::instance())
        titles->forgetResults();
    if (auto *pictures = Pictures::instance())
        pictures->forgetSearches();
    QPixmapCache::clear();

    auto *settings = SettingsStorage::instance();
    for (const QString &key : {u"AddNewTorrentDialog/SavePathHistory"_s, u"AddNewTorrentDialog/DownloadPathHistory"_s, u"Search/Dio/TabFilters"_s, u"Search/Dio/TabPeople"_s})
        settings->removeValue(key);
    // with the search switched off nobody else does it
    const Path searches = specialFolderLocation(SpecialFolder::Data) / Path(u"SearchUI"_s);
    if (!isSignalConnected(QMetaMethod::fromSignal(&Forget::forgotten)))
        QDir(searches.data()).removeRecursively();
    forgetVisits();

    if (isMediawrightToo)
        m_storeMediawright = true;
    settings->save();
    // what the searches had to say when they closed goes, too
    QTimer::singleShot(500ms, this, [] { Logger::instance()->clear(); });
}

bool Forget::takeForMediawright()
{
    if (!m_storeMediawright.get(false))
        return false;
    m_storeMediawright = false;
    return true;
}
