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

#include <utility>

#include <QJsonObject>
#include <QObject>
#include <QString>

#include "base/settingvalue.h"

// Dio: how a list is shown, like a folder in the Finder: as icons, as a list or as a gallery, how large, and in which
// groups. Downloads and search results each have their own, and so has each section of the downloads that was changed once
class Look final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(Look)

public:
    enum class Mode
    {
        Icons,
        List,
        Gallery
    };
    enum class Where
    {
        Downloads,
        Search
    };

    static Look *of(Where where);

    // The section of the sidebar that's shown, or nothing for all of them. What nobody has changed yet looks like all of them
    void setPlace(const QString &place);

    Mode mode() const;
    void setMode(Mode mode);

    // How wide the pictures are, for each mode
    int size() const;
    int size(Mode mode) const;
    void setSize(int size);
    void scale(double by);              // two fingers on the trackpad
    static std::pair<int, int> range(Mode mode);

    int spacing() const;                // 0 to 100
    void setSpacing(int spacing);
    int textSize() const;               // in points; 0: the computer's own
    void setTextSize(int size);
    bool isTextBeside() const;
    void setTextBeside(bool beside);
    bool isInfoShown() const;
    void setInfoShown(bool shown);
    QString group() const;              // empty: none
    void setGroup(const QString &group);

    // The other list and all the sections look like this one from now on
    void useEverywhere();

signals:
    void changed();
    void modeChanged();

private:
    explicit Look(const QString &name);

    void load(const QString &text);
    QString toText() const;
    void change();

    SettingValue<QString> m_store;
    SettingValue<QString> m_placeStore;
    QJsonObject m_places;               // section -> how it looks
    QString m_place;
    Mode m_mode = Mode::List;
    int m_icons = 200;
    int m_list = 72;
    int m_strip = 116;
    double m_exact = 0;                 // while it's being pinched
    int m_spacing = 35;
    int m_textSize = 0;
    bool m_isTextBeside = false;
    bool m_isInfoShown = true;
    QString m_group;
};
