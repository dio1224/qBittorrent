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

#include <QWidget>

#include "gui/shell/motion.h"

class QLabel;
class QStackedWidget;

class AboutPanel;
class FileTree;
class Pill;
class SegmentedBar;

// Dio: under the search results, like the one under the downloads: what the result is, with its pictures, and which files are in it.
// It lies in a splitter under the list, as its second part
class ResultPanel final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(ResultPanel)

public:
    explicit ResultPanel(QWidget *parent);

    AboutPanel *about() const;
    FileTree *files() const;

    void showFiles();
    void setEmpty(bool isEmpty);    // nothing is selected

    bool isOpen() const;
    void setOpen(bool isOpen);
    bool areFilesShown() const;
    void rememberHeight();          // somebody pulled at its edge

signals:
    void openChanged(bool isOpen);
    void turnedTo(bool isFiles);

protected:
    void showEvent(QShowEvent *event) override;

private:
    int barHeight() const;
    void showPage(int index);
    void slide(int height, const std::function<void ()> &done);
    void applyOpen(bool isSliding);

    SegmentedBar *m_bar = nullptr;
    Pill *m_button = nullptr;
    QStackedWidget *m_pages = nullptr;
    AboutPanel *m_about = nullptr;
    QWidget *m_filesPage = nullptr;
    FileTree *m_files = nullptr;
    QLabel *m_words = nullptr;
    bool m_isOpen = true;
    bool m_isPlaced = false;
    int m_handleWidth = -1;
    Motion::Value m_slide;
};
