/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "StudioAnimation.h"

#include <algorithm>
#include <memory>

#include <QAction>

#include <KisCanvasAnimationState.h>
#include <animation/KisFrameDisplayProxy.h>
#include <animation/KisMediaEncoderWrapper.h>
#include <KisPart.h>
#include <KisPlaybackEngine.h>
#include <KisViewManager.h>
#include <commands_new/KisImageAnimSettingCommand.h>
#include <kis_action.h>
#include <kis_action_manager.h>
#include <kis_canvas2.h>
#include <kis_command_utils.h>
#include <kis_config.h>
#include <kis_processing_applicator.h>
#include <kis_properties_configuration.h>
#include <kis_image.h>
#include <kis_image_animation_interface.h>
#include <kis_image_config.h>
#include <kis_keyframe_channel.h>
#include <kis_layer_properties_icons.h>
#include <kis_layer_utils.h>
#include <kis_node.h>
#include <kis_node_manager.h>
#include <kis_onion_skin_compositor.h>
#include <kis_time_span.h>
#include <kundo2command.h>

StudioAnimation::StudioAnimation(KisViewManager *view, QObject *parent)
    : QObject(parent)
    , m_view(view)
{
    m_drawingsTimer.setSingleShot(true);
    m_drawingsTimer.setInterval(0);
    connect(&m_drawingsTimer, &QTimer::timeout, this, &StudioAnimation::updateDrawings);

    connect(view->nodeManager(), &KisNodeManager::sigNodeActivated, this, [this] {
        m_drawingsTimer.start();
        Q_EMIT onionChanged();
    });
}

KisCanvas2 *StudioAnimation::canvas() const
{
    return m_view ? m_view->canvasBase() : nullptr;
}

KisImageAnimationInterface *StudioAnimation::interface() const
{
    return m_image ? m_image->animationInterface() : nullptr;
}

void StudioAnimation::attach()
{
    KisImageWSP image = m_view ? m_view->image() : nullptr;
    if (image != m_image) {
        if (KisImageAnimationInterface *old = interface()) {
            old->disconnect(this);
            m_image->disconnect(this);
        }
        m_image = image;
        if (KisImageAnimationInterface *anim = interface()) {
            connect(anim, &KisImageAnimationInterface::sigUiTimeChanged, this, &StudioAnimation::frameChanged);
            connect(anim, &KisImageAnimationInterface::sigFramerateChanged, this, &StudioAnimation::rangeChanged);
            connect(anim, &KisImageAnimationInterface::sigDocumentRangeChanged, this, [this] {
                m_drawingsTimer.start();
                Q_EMIT rangeChanged();
            });
            // These two may come from worker threads: always queue.
            connect(anim, &KisImageAnimationInterface::sigKeyframeAdded, this,
                    [this] { m_drawingsTimer.start(); }, Qt::QueuedConnection);
            connect(anim, &KisImageAnimationInterface::sigKeyframeRemoved, this,
                    [this] { m_drawingsTimer.start(); }, Qt::QueuedConnection);
            connect(m_image.data(), &KisImage::sigNodeChanged, this,
                    [this] { Q_EMIT onionChanged(); }, Qt::QueuedConnection);
        }
        if (KisCanvas2 *c = canvas()) {
            connect(c->animationState(), &KisCanvasAnimationState::sigPlaybackStateChanged,
                    this, &StudioAnimation::playingChanged, Qt::UniqueConnection);
            // The frame shown during playback is not the image's current time.
            connect(c->animationState(), &KisCanvasAnimationState::sigFrameChanged,
                    this, &StudioAnimation::frameChanged, Qt::UniqueConnection);
        }
    }
    updateDrawings();
    Q_EMIT frameChanged();
    Q_EMIT rangeChanged();
    Q_EMIT playingChanged();
    Q_EMIT onionChanged();
}

int StudioAnimation::frame() const
{
    if (m_scrubFrame >= 0) {
        return m_scrubFrame;
    }
    if (playing()) {
        return canvas()->animationState()->displayProxy()->activeFrame();
    }
    return interface() ? interface()->currentUITime() : 0;
}

void StudioAnimation::setFrame(int frame)
{
    if (interface() && frame >= 0) {
        KisPart::instance()->playbackEngine()->seek(frame);
    }
}

int StudioAnimation::start() const
{
    return interface() ? interface()->documentPlaybackRange().start() : 0;
}

int StudioAnimation::end() const
{
    return interface() ? interface()->documentPlaybackRange().end() : 0;
}

void StudioAnimation::setEnd(int end)
{
    if (interface() && end >= start()) {
        pushSettings(fps(), end);
    }
}

int StudioAnimation::fps() const
{
    return interface() ? interface()->framerate() : 24;
}

void StudioAnimation::setFps(int fps)
{
    if (interface()) {
        pushSettings(qBound(1, fps, 120), end());
    }
}

void StudioAnimation::pushSettings(int fps, int end)
{
    // Taps in a row merge into one undo step, as in the timeline docker.
    KisImageAnimSettingCommand *command = new KisImageAnimSettingCommand(interface(), {fps, start(), end});
    KisProcessingApplicator applicator(m_image, nullptr, KisProcessingApplicator::NONE, KisImageSignalVector(),
                                       command->text(), nullptr, command->id());
    applicator.applyCommand(command);
    applicator.end();
}

bool StudioAnimation::playing() const
{
    return canvas() && canvas()->animationState()->playbackState() == PlaybackState::PLAYING;
}

void StudioAnimation::togglePlay()
{
    if (canvas()) {
        KisPart::instance()->playbackEngine()->playPause();
    }
}

void StudioAnimation::scrub(int frame)
{
    if (!canvas() || frame == m_scrubFrame) {
        return;
    }
    m_scrubFrame = qMax(0, frame);
    KisPart::instance()->playbackEngine()->seek(m_scrubFrame, SEEK_PUSH_AUDIO);
    Q_EMIT frameChanged();
}

void StudioAnimation::finishScrub()
{
    if (m_scrubFrame < 0) {
        return;
    }
    const int frame = m_scrubFrame;
    m_scrubFrame = -1;
    setFrame(frame);
    Q_EMIT frameChanged();
}

void StudioAnimation::step(int frames)
{
    if (!interface()) {
        return;
    }
    const int length = end() - start() + 1;
    int target = frame() + frames;
    if (length > 1) {
        target = start() + ((target - start()) % length + length) % length;
    }
    setFrame(target);
}

void StudioAnimation::flip(int direction)
{
    if (m_drawings.isEmpty()) {
        return;
    }
    const int current = currentDrawing();
    const int count = m_drawings.size();
    const int target = current < 0 ? (direction > 0 ? 0 : count - 1) : (current + direction + count) % count;
    setFrame(m_drawings.at(target).toMap().value("time").toInt());
}

void StudioAnimation::updateDrawings()
{
    QVariantList drawings;
    KisNodeSP node = m_view && m_image ? m_view->nodeManager()->activeNode() : nullptr;
    KisKeyframeChannel *channel = node ? node->getKeyframeChannel(KisKeyframeChannel::Raster.id()) : nullptr;
    if (channel) {
        QList<int> times = channel->allKeyframeTimes().values();
        std::sort(times.begin(), times.end());
        for (int i = 0; i < times.size(); ++i) {
            const int next = i + 1 < times.size() ? times.at(i + 1) : qMax(end() + 1, times.at(i) + 1);
            drawings << QVariantMap{{"time", times.at(i)}, {"hold", next - times.at(i)}};
        }
    }
    if (drawings != m_drawings) {
        m_drawings = drawings;
        Q_EMIT drawingsChanged();
    }
    if (m_showFrame >= 0) {
        const int frame = m_showFrame;
        m_showFrame = -1;
        setFrame(frame);
    }
}

int StudioAnimation::currentDrawing() const
{
    // The drawing on screen is the last one that starts at or before now.
    int current = -1;
    for (int i = 0; i < m_drawings.size(); ++i) {
        if (m_drawings.at(i).toMap().value("time").toInt() <= frame()) {
            current = i;
        }
    }
    return current;
}

// ---------------------------------------------------------------- editing

namespace {
const QString RASTER = KisKeyframeChannel::Raster.id();

/// Moves every drawing from `from` on by `by` frames, in an order in which none
/// lands on one that still has to move.
void shiftDrawings(KisKeyframeChannel *channel, int from, int by, KUndo2Command *undo)
{
    QList<int> times = channel->allKeyframeTimes().values();
    std::sort(times.begin(), times.end());
    if (by > 0) {
        std::reverse(times.begin(), times.end());
    }
    for (int time : qAsConst(times)) {
        if (time >= from) {
            channel->moveKeyframe(time, time + by, undo);
        }
    }
}
}

KisNodeSP StudioAnimation::activePaintNode() const
{
    KisNodeSP node = m_view && m_image ? m_view->nodeManager()->activeNode() : nullptr;
    return node && node->inherits("KisPaintLayer") && node->isEditable(false) ? node : nullptr;
}

int StudioAnimation::changedEnd(int frames) const
{
    int wanted = end() + frames;
    if (frames < 0) {
        const KisNodeSP active = activePaintNode();
        KisLayerUtils::recursiveApplyNodes(KisNodeSP(m_image->root()), [&wanted, active](KisNodeSP node) {
            const QMap<QString, KisKeyframeChannel *> channels = node->keyframeChannels();
            for (KisKeyframeChannel *channel : channels) {
                if (node != active || channel->id() != RASTER) {
                    wanted = qMax(wanted, channel->lastKeyframeTime());
                }
            }
        });
    }
    return qMax(start(), wanted);
}

void StudioAnimation::run(const KUndo2MagicString &title,
                          std::function<void(KisKeyframeChannel *, KUndo2Command *)> edit,
                          int showFrame, int newEnd)
{
    if (playing()) {
        togglePlay();
    }
    m_showFrame = showFrame;

    KisNodeSP node = activePaintNode();
    KisImageAnimationInterface *anim = interface();
    const KisImageAnimSettingCommand::Settings settings {fps(), start(), newEnd};
    KUndo2Command *command = new KisCommandUtils::LambdaCommand(
        title, [node, anim, settings, edit]() mutable -> KUndo2Command * {
            if (!node->getKeyframeChannel(RASTER)) {
                node->enableAnimation();
            }
            KisKeyframeChannel *channel = node->getKeyframeChannel(RASTER, true);
            if (!channel) {
                return nullptr;
            }
            std::unique_ptr<KUndo2Command> undo(new KUndo2Command());
            edit(channel, undo.get());
            KUndo2Command *length = new KisImageAnimSettingCommand(anim, settings);
            length->redo();
            new KisCommandUtils::SkipFirstRedoWrapper(length, undo.get());
            return undo.release();
        });
    KisProcessingApplicator::runSingleCommandStroke(m_image, command, KisStrokeJobData::BARRIER,
                                                    KisStrokeJobData::EXCLUSIVE);
}

void StudioAnimation::addDrawing(bool copy)
{
    if (!activePaintNode()) {
        return;
    }
    const int current = currentDrawing();
    // A layer without animation: what is on it becomes the drawing on frame 1.
    const int shown = current < 0 ? 0 : m_drawings.at(current).toMap().value("time").toInt();
    // Standing in the middle of a hold, the new drawing starts right there.
    const int time = current >= 0 && frame() > shown ? frame() : shown + 1;
    const bool taken = current >= 0 && current + 1 < m_drawings.size()
        && m_drawings.at(current + 1).toMap().value("time").toInt() == time;

    int newEnd = qMax(end(), time);
    if (!interface()->hasAnimation()) {
        // Krita starts every animation at 101 frames. Grow with the drawings
        // instead, so that play loops what is there.
        newEnd = time;
    } else if (taken) {
        newEnd = changedEnd(1);
    }
    run(copy ? kundo2_i18n("Duplicate Drawing") : kundo2_i18n("New Drawing"),
        [shown, time, taken, copy](KisKeyframeChannel *channel, KUndo2Command *undo) {
            if (taken) {
                shiftDrawings(channel, time, 1, undo);
            }
            if (copy) {
                channel->copyKeyframe(shown, time, undo);
            } else {
                channel->addKeyframe(time, undo);
            }
        },
        time, newEnd);
}

void StudioAnimation::changeHold(int frames)
{
    const int current = currentDrawing();
    if (!activePaintNode() || current < 0 || !frames) {
        return;
    }
    const int start = m_drawings.at(current).toMap().value("time").toInt();
    const int hold = m_drawings.at(current).toMap().value("hold").toInt();
    if (hold + frames < 1) {
        return;
    }
    const int next = start + hold;
    run(kundo2_i18n("Change Hold"),
        [next, frames](KisKeyframeChannel *channel, KUndo2Command *undo) {
            shiftDrawings(channel, next, frames, undo);
        },
        start, changedEnd(frames));
}

void StudioAnimation::removeDrawing()
{
    const int current = currentDrawing();
    if (!activePaintNode() || current < 0) {
        return;
    }
    const int start = m_drawings.at(current).toMap().value("time").toInt();
    const int hold = m_drawings.at(current).toMap().value("hold").toInt();
    const bool last = current + 1 >= m_drawings.size();
    const int show = last && current > 0 ? m_drawings.at(current - 1).toMap().value("time").toInt() : start;
    run(kundo2_i18n("Remove Drawing"),
        [start, hold](KisKeyframeChannel *channel, KUndo2Command *undo) {
            // Krita puts an empty drawing on frame 1 when that one goes.
            channel->removeKeyframe(start, undo);
            shiftDrawings(channel, start + hold, -hold, undo);
        },
        show, m_drawings.size() > 1 ? changedEnd(-hold) : end());
}

// ------------------------------------------------------------ onion skins

bool StudioAnimation::onionSkin() const
{
    KisNodeSP node = m_view && m_image ? m_view->nodeManager()->activeNode() : nullptr;
    return node && KisLayerPropertiesIcons::nodeProperty(node, KisLayerPropertiesIcons::onionSkins, false).toBool();
}

void StudioAnimation::setOnionSkin(bool on)
{
    KisNodeSP node = m_view && m_image ? m_view->nodeManager()->activeNode() : nullptr;
    if (node && on != onionSkin()) {
        KisLayerPropertiesIcons::setNodePropertyAutoUndo(node, KisLayerPropertiesIcons::onionSkins, on, m_image);
        Q_EMIT onionChanged();
    }
}

int StudioAnimation::onionCount() const
{
    KisImageConfig cfg(true);
    int count = 0;
    while (count < 10 && cfg.onionSkinState(count + 1)) {
        ++count;
    }
    return count;
}

void StudioAnimation::setOnionCount(int count)
{
    count = qBound(1, count, 10);
    KisImageConfig cfg(false);
    cfg.setNumberOfOnionSkins(10);
    for (int i = 1; i <= 10; ++i) {
        cfg.setOnionSkinState(i, i <= count);
        cfg.setOnionSkinState(-i, i <= count);
        if (i <= count) {
            // Fades out evenly over the visible neighbours.
            const int opacity = qRound(180.0 * (count - i + 1) / count);
            cfg.setOnionSkinOpacity(i, opacity);
            cfg.setOnionSkinOpacity(-i, opacity);
        }
    }
    cfg.setOnionSkinState(0, true);
    KisOnionSkinCompositor::instance()->configChanged();
    Q_EMIT onionChanged();
}

QColor StudioAnimation::onionBefore() const
{
    return KisImageConfig(true).onionSkinTintColorBackward();
}

void StudioAnimation::setOnionBefore(const QColor &color)
{
    KisImageConfig(false).setOnionSkinTintColorBackward(color);
    KisOnionSkinCompositor::instance()->configChanged();
    Q_EMIT onionChanged();
}

QColor StudioAnimation::onionAfter() const
{
    return KisImageConfig(true).onionSkinTintColorForward();
}

void StudioAnimation::setOnionAfter(const QColor &color)
{
    KisImageConfig(false).setOnionSkinTintColorForward(color);
    KisOnionSkinCompositor::instance()->configChanged();
    Q_EMIT onionChanged();
}

// ----------------------------------------------------------------- export

QVariantList StudioAnimation::exportPresets() const
{
    QVariantList presets;
#ifdef Q_OS_ANDROID
    // The tablet's own encoder for MP4, libav for GIF: list what is really there.
    const struct { const char *key; const char *name; } wanted[] = {
        {"android:mp4:h264", "MP4 video"},
        {"libav:gif", "GIF"},
        {"libav:webp", "Animated WebP"},
    };
    for (const auto &format : wanted) {
        if (KisMediaEncoderWrapper::getFormatByKey(QLatin1String(format.key))) {
            presets << QVariantMap{{"id", format.key}, {"name", format.name}};
        }
    }
#else
    presets << QVariantMap{{"id", "video/mp4"}, {"name", "MP4 video"}}
            << QVariantMap{{"id", "image/gif"}, {"name", "GIF"}};
#endif
    presets << QVariantMap{{"id", "frames"}, {"name", "PNG for each frame"}};
    return presets;
}

void StudioAnimation::exportAs(const QString &id)
{
    if (!m_view) {
        return;
    }
    {
        // The render dialog starts from the last used settings, so set those.
        KisConfig cfg(false);
        KisPropertiesConfigurationSP settings = cfg.exportConfiguration("ANIMATION_EXPORT");
        const bool frames = id == QLatin1String("frames");
        settings->setProperty("encode_video", !frames);
        if (frames) {
            settings->setProperty("frame_mimetype", "image/png");
#ifndef Q_OS_ANDROID
            settings->setProperty("delete_sequence", false);
#endif
        } else {
#ifdef Q_OS_ANDROID
            settings->setProperty("video_format_key", id);
#else
            settings->setProperty("video_mimetype", id);
            settings->setProperty("delete_sequence", true);
#endif
        }
        cfg.setExportConfiguration("ANIMATION_EXPORT", settings);
    }
    if (QAction *render = m_view->actionManager()->actionByName("render_animation")) {
        // Queued: the dialog should not open inside the tap that asked for it.
        QMetaObject::invokeMethod(render, "trigger", Qt::QueuedConnection);
    }
}
