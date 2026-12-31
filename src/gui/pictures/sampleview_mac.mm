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
#include "sampleview.h"

#import <AVFoundation/AVFoundation.h>
#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>

#include <cmath>

#include <QVBoxLayout>
#include <QWindow>

// A plain surface for Apple's player. Clicks go through it, to the window around it
@interface DioSampleSurface : NSView
{
    AVPlayerLayer *_playerLayer;
}
- (AVPlayerLayer *)playerLayer;
@end

@implementation DioSampleSurface

- (instancetype)initWithFrame:(NSRect)frame
{
    if ((self = [super initWithFrame:frame]))
    {
        self.layer = [CALayer layer];
        self.layer.backgroundColor = CGColorGetConstantColor(kCGColorBlack);
        self.wantsLayer = YES;
        _playerLayer = [[AVPlayerLayer alloc] init];
        _playerLayer.videoGravity = AVLayerVideoGravityResizeAspect;
        [self.layer addSublayer:_playerLayer];
    }
    return self;
}

- (void)dealloc
{
    [_playerLayer release];
    [super dealloc];
}

- (AVPlayerLayer *)playerLayer
{
    return _playerLayer;
}

- (void)layout
{
    [super layout];
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    _playerLayer.frame = self.bounds;
    [CATransaction commit];
}

- (NSView *)hitTest:(NSPoint)point
{
    return nil;
}

@end

namespace
{
    class MacView final : public SampleView
    {
    public:
        explicit MacView(QWidget *parent)
            : SampleView(parent)
            , m_surface {[[DioSampleSurface alloc] initWithFrame:NSMakeRect(0, 0, 320, 180)]}
        {
            QWindow *window = QWindow::fromWinId(reinterpret_cast<WId>(m_surface));
            QWidget *container = QWidget::createWindowContainer(window, this);
            container->setFocusPolicy(Qt::NoFocus);
            container->setAttribute(Qt::WA_TransparentForMouseEvents);
            auto *layout = new QVBoxLayout(this);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->addWidget(container);
        }

        ~MacView() override
        {
            MacView::close();
            [m_surface release];
        }

        void open(const QUrl &address) override
        {
            close();
            m_player = [[AVPlayer alloc] initWithURL:address.toNSURL()];
            m_player.actionAtItemEnd = AVPlayerActionAtItemEndPause;
            m_player.muted = m_isMuted;
            m_surface.playerLayer.player = m_player;
            [m_player play];
        }

        void close() override
        {
            if (!m_player)
                return;
            [m_player pause];
            m_surface.playerLayer.player = nil;
            [m_player replaceCurrentItemWithPlayerItem:nil];
            [m_player release];
            m_player = nil;
        }

        void setPlaying(const bool playing) override
        {
            if (!playing)
                [m_player pause];
            else
                [m_player play];
        }

        void setMuted(const bool muted) override
        {
            m_isMuted = muted;
            m_player.muted = muted;
        }

        void seek(const double seconds) override
        {
            [m_player seekToTime:CMTimeMakeWithSeconds(seconds, 600) toleranceBefore:CMTimeMake(1, 4) toleranceAfter:CMTimeMake(1, 4)];
            [m_player play];
        }

        bool isPlaying() const override
        {
            return m_player && (m_player.timeControlStatus == AVPlayerTimeControlStatusPlaying);
        }

        bool isOver() const override
        {
            AVPlayerItem *item = m_player.currentItem;
            if (!item || !CMTIME_IS_NUMERIC(item.duration))
                return false;
            return CMTimeGetSeconds(m_player.currentTime) >= (CMTimeGetSeconds(item.duration) - 0.15);
        }

        double time() const override
        {
            if (!m_player)
                return 0;
            const double seconds = CMTimeGetSeconds(m_player.currentTime);
            return std::isfinite(seconds) ? std::max(0.0, seconds) : 0;
        }

        QString problem() const override
        {
            AVPlayerItem *item = m_player.currentItem;
            if (item.status != AVPlayerItemStatusFailed)
                return {};
            NSString *reason = item.error.localizedDescription;
            return reason ? QString::fromNSString(reason) : QString(u'?');
        }

    private:
        DioSampleSurface *m_surface = nil;
        AVPlayer *m_player = nil;
        bool m_isMuted = false;
    };
}

SampleView *SampleView::create(QWidget *parent)
{
    return new MacView(parent);
}
