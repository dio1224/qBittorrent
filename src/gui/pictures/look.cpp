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

#include "look.h"

#include <algorithm>

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>

#include "base/global.h"

Look *Look::of(const Where where)
{
    static Look *downloads = nullptr;
    static Look *search = nullptr;
    if (!downloads)
    {
        downloads = new Look(u"Dio/Look/Downloads"_s);
        search = new Look(u"Dio/Look/Search"_s);
    }
    return (where == Where::Downloads) ? downloads : search;
}

Look::Look(const QString &name)
    : QObject(qApp)
    , m_store {name}
    , m_placeStore {name + u"/Places"_s}
    , m_places {QJsonDocument::fromJson(m_placeStore.get().toUtf8()).object()}
{
    load(m_store.get());
}

void Look::setPlace(const QString &place)
{
    if (place == m_place)
        return;
    m_place = place;
    const QString before = toText();
    const Mode mode = m_mode;
    const QString own = m_places[place].toString();
    load((place.isEmpty() || own.isEmpty()) ? m_store.get() : own);
    m_exact = 0;
    if (toText() == before)
        return;
    emit changed();
    if (mode != m_mode)
        emit modeChanged();
}

void Look::load(const QString &text)
{
    const QJsonObject all = QJsonDocument::fromJson(text.toUtf8()).object();
    const auto number = [&all](const QString &key, const int now, const int least, const int most) { return std::clamp(all[key].toInt(now), least, most); };
    const auto size = [&number](const QString &key, const int now, const Mode mode) { return number(key, now, range(mode).first, range(mode).second); };
    const QString mode = all[u"mode"_s].toString();
    m_mode = (mode == u"icons") ? Mode::Icons : (mode == u"gallery") ? Mode::Gallery : Mode::List;
    m_icons = size(u"icons"_s, m_icons, Mode::Icons);
    m_list = size(u"list"_s, m_list, Mode::List);
    m_strip = size(u"strip"_s, m_strip, Mode::Gallery);
    m_spacing = number(u"spacing"_s, m_spacing, 0, 100);
    m_textSize = number(u"text"_s, m_textSize, 0, 24);
    m_isTextBeside = all[u"beside"_s].toBool(m_isTextBeside);
    m_isInfoShown = all[u"info"_s].toBool(m_isInfoShown);
    m_group = all[u"group"_s].toString();
}

QString Look::toText() const
{
    const QJsonObject all {
        {u"mode"_s, ((m_mode == Mode::Icons) ? u"icons"_s : (m_mode == Mode::Gallery) ? u"gallery"_s : u"list"_s)},
        {u"icons"_s, m_icons}, {u"list"_s, m_list}, {u"strip"_s, m_strip}, {u"spacing"_s, m_spacing}, {u"text"_s, m_textSize},
        {u"beside"_s, m_isTextBeside}, {u"info"_s, m_isInfoShown}, {u"group"_s, m_group}};
    return QString::fromUtf8(QJsonDocument(all).toJson(QJsonDocument::Compact));
}

void Look::change()
{
    if (m_place.isEmpty())
    {
        m_store = toText();
    }
    else
    {
        m_places[m_place] = toText();
        m_placeStore = QString::fromUtf8(QJsonDocument(m_places).toJson(QJsonDocument::Compact));
    }
    emit changed();
}

std::pair<int, int> Look::range(const Mode mode)
{
    switch (mode)
    {
    case Mode::Icons:
        return {90, 480};
    case Mode::Gallery:
        return {70, 240};
    default:
        return {36, 260};
    }
}

Look::Mode Look::mode() const { return m_mode; }
int Look::size() const { return size(m_mode); }
int Look::spacing() const { return m_spacing; }
int Look::textSize() const { return m_textSize; }
bool Look::isTextBeside() const { return m_isTextBeside; }
bool Look::isInfoShown() const { return m_isInfoShown; }
QString Look::group() const { return m_group; }

int Look::size(const Mode mode) const
{
    return (mode == Mode::Icons) ? m_icons : (mode == Mode::Gallery) ? m_strip : m_list;
}

void Look::setMode(const Mode mode)
{
    if (mode == m_mode)
        return;
    m_mode = mode;
    m_exact = 0;
    change();
    emit modeChanged();
}

void Look::setSize(const int size)
{
    const auto [least, most] = range(m_mode);
    int &now = (m_mode == Mode::Icons) ? m_icons : (m_mode == Mode::Gallery) ? m_strip : m_list;
    const int wanted = std::clamp(size, least, most);
    if (wanted == now)
        return;
    now = wanted;
    change();
}

void Look::scale(const double by)
{
    // small steps add up, although a size is a whole number
    const int now = size();
    if (qRound(m_exact) != now)
        m_exact = now;
    const auto [least, most] = range(m_mode);
    m_exact = std::clamp((m_exact * by), static_cast<double>(least), static_cast<double>(most));
    setSize(qRound(m_exact));
}

void Look::setSpacing(const int spacing)
{
    if (spacing == m_spacing)
        return;
    m_spacing = std::clamp(spacing, 0, 100);
    change();
}

void Look::setTextSize(const int size)
{
    if (size == m_textSize)
        return;
    m_textSize = std::clamp(size, 0, 24);
    change();
}

void Look::setTextBeside(const bool beside)
{
    if (beside == m_isTextBeside)
        return;
    m_isTextBeside = beside;
    change();
}

void Look::setInfoShown(const bool shown)
{
    if (shown == m_isInfoShown)
        return;
    m_isInfoShown = shown;
    change();
}

void Look::setGroup(const QString &group)
{
    if (group == m_group)
        return;
    m_group = group;
    change();
}

void Look::useEverywhere()
{
    Look *other = (this == of(Where::Downloads)) ? of(Where::Search) : of(Where::Downloads);
    // what only one of them knows, like a result's site, doesn't go along
    const QString group = other->m_group;
    const Mode mode = other->m_mode;
    other->load(toText());
    static const QStringList shared {QString(), u"kind"_s, u"size"_s, u"date"_s};
    if (!shared.contains(m_group))
        other->m_group = group;
    other->change();
    if (mode != other->m_mode)
        emit other->modeChanged();
    for (Look *look : {this, other})
    {
        look->m_store = look->toText();
        look->m_places = {};
        look->m_placeStore = QString();
    }
}
