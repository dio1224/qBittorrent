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

#include <QFrame>
#include <QList>
#include <QPointer>
#include <QString>

#include "contents.h"
#include "pictures.h"
#include "sample.h"

class QComboBox;
class QLabel;
class QSlider;
class QTimer;

class FileTree;
class GlyphButton;
class Pill;
class PictureStage;
class PictureStrip;

// Dio: the large view next to the search results and the downloads: one picture, the others to flip through, and samples
class PicturePane final : public QFrame
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(PicturePane)

public:
    struct Subject
    {
        QString key;                // the same one again keeps the picture and the sample that are open
        QString title;
        QString detail;
        QString note;               // when there are no pictures
        QList<Picture> pictures;
        int current = 0;            // to begin with
        bool isMusic = false;
        bool canSample = false;
        bool canDownload = false;
        bool canMakeStills = false;
        bool canLookUp = false;
        bool canOpenPage = false;
        bool hasFiles = false;      // there's a list of them, or there can be one
        Contents::State filesState = Contents::State::Unknown;
        QString filesNote;
        QList<Contents::File> files;
    };

    explicit PicturePane(QWidget *parent = nullptr);
    ~PicturePane() override;

    void show(const Subject &subject);
    // As the main thing instead of beside a list: the picture takes all the room, the words and buttons stand next to it
    void setLarge(bool large);
    void setCurrent(int index);
    void step(int by);
    int current() const;
    QString key() const;
    bool isSampling() const;

    // It takes the sample over
    void play(Sample *sample);
    void stopSample();
    void togglePlaying();
    void setBusy(const QString &text);      // stills are being made

    // The keys that work in a list next to it, too
    bool handleKey(const class QKeyEvent *event);

signals:
    void currentChanged(const QString &key, int index);
    void sampleRequested();
    void downloadRequested();
    void stillsRequested();
    void lookUpRequested();
    void pageRequested();
    void filesRequested();
    void fileRequested(int file);           // to be played
    void closeRequested();

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void arrange();
    void updatePicture();
    void updateSample();
    void updateButtons();
    void jumpTo(double at);

    Subject m_subject;
    int m_current = 0;
    QPointer<Sample> m_sample;
    bool m_isSliding = false;
    bool m_wasOpened = false;       // the player has the clip
    bool m_isLarge = false;

    GlyphButton *m_closeButton = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_detail = nullptr;
    PictureStage *m_stage = nullptr;
    PictureStrip *m_strip = nullptr;
    QWidget *m_playBar = nullptr;
    GlyphButton *m_playButton = nullptr;
    GlyphButton *m_muteButton = nullptr;
    QSlider *m_slider = nullptr;
    QLabel *m_time = nullptr;
    QComboBox *m_files = nullptr;
    Pill *m_sampleButton = nullptr;
    Pill *m_downloadButton = nullptr;
    Pill *m_moreButton = nullptr;
    FileTree *m_tree = nullptr;
    QTimer *m_timer = nullptr;
};
