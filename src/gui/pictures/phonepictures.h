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

#include <QElapsedTimer>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>

#include "pictures.h"
#include "sample.h"

namespace Http
{
    struct Request;

    class ResponseWriter;
}

// Dio: the pictures and samples for the phone's page
class PhonePictures final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(PhonePictures)

public:
    explicit PhonePictures(QObject *parent = nullptr);
    ~PhonePictures() override;

    static PhonePictures *instance();

    // What the phone asks for them by. The first ones are fetched right away
    QJsonArray list(const QList<Picture> &pictures);
    // Looks after a sample that plays there. It's gone a few minutes after the phone last asked for it
    QJsonObject keep(Sample *sample);

private:
    struct Shown
    {
        QPointer<Sample> sample;
        QElapsedTimer since;    // the phone last asked
        int turn = 1;           // another spot has another address
    };

    void answer(const Http::Request &request, const QJsonObject &body, Http::ResponseWriter &writer);
    void answerPicture(const QString &id, bool isLarge, Http::ResponseWriter &writer);
    void answerClip(const Http::Request &request, Http::ResponseWriter &writer);
    QJsonObject answerSample(const QJsonObject &body);
    void clearUp();

    static PhonePictures *m_instance;

    QHash<QString, Picture> m_pictures;
    QHash<QString, Shown> m_samples;
};
