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

#include "pictures.h"
#include "sample.h"

class QComboBox;
class QLabel;
class QSlider;
class QTimer;

class GlyphButton;
class Pill;
class PictureStage;
class PictureStrip;

// Dio: one picture as large as there's room for, the others to flip through, and samples. It stands over the lists' gallery, and opens
// in a window of its own for a picture or a sample from the panel under a list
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
        bool isArtwork = false;     // only that, not its pictures
    };

    enum class Place
    {
        Gallery,
        Window          // which has the title, and where Space and Esc close it
    };

    explicit PicturePane(Place place, QWidget *parent = nullptr);
    ~PicturePane() override;

    void show(const Subject &subject);
    void setCurrent(int index);
    void step(int by);
    int current() const;
    QString key() const;
    bool isSampling() const;
    bool isArtwork() const;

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
    void closeRequested();

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void updateWords();
    void updatePicture();
    void updateSample();
    void updateButtons();
    void jumpTo(double at);

    Subject m_subject;
    int m_current = 0;
    QPointer<Sample> m_sample;
    bool m_isSliding = false;
    bool m_wasOpened = false;       // the player has the clip
    Place m_place = Place::Gallery;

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
    QTimer *m_timer = nullptr;
};
