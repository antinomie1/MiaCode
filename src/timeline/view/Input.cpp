#include "timeline/view/TimelineItem.h"

#include <QGuiApplication>
#include <QHoverEvent>
#include <QStyleHints>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QQuickWindow>
#include <QWheelEvent>

#include "common/DebugLog.h"
#include "common/DebugOptions.h"
#include "common/InputShortcutGesture.h"
#include "timeline/scene/SceneBuilder.h"
#include "timeline/view/State.h"

namespace miacode::timeline::view {

namespace {

double heldRate(double heldSeconds, double maxPlaybackRate)
{
    if (heldSeconds <= 0.0) {
        return 1.0;
    }
    const double accelerated = 1.0 + heldSeconds;
    return accelerated > maxPlaybackRate ? maxPlaybackRate : accelerated;
}

void logInteraction(const QString& action, const QString& payload = QString())
{
    if (!miacode::debug_options::runtimeDebugOutputEnabled()) {
        return;
    }
    QString text = QStringLiteral("action=%1").arg(action);
    if (!payload.trimmed().isEmpty()) {
        text += QStringLiteral(" ") + payload.trimmed();
    }
    miacode::debug_log::appendLine(
        miacode::debug_log::Channel::Runtime,
        QStringLiteral("timeline/interaction"),
        text
    );
}

bool withinClickThreshold(QPointF press, QPointF position)
{
    return (position - press).manhattanLength() < QGuiApplication::styleHints()->startDragDistance();
}

}  // namespace

void TimelineItem::setClickAuthoringEnabled(bool enabled)
{
    if (clickAuthoringEnabled_ == enabled) return;
    clickAuthoringEnabled_ = enabled;
    pendingNoteLane_ = 0;
    emit clickAuthoringEnabledChanged();
}

void TimelineItem::mousePressEvent(QMouseEvent* event)
{
    if (event == nullptr || event->button() != Qt::LeftButton) {
        QQuickItem::mousePressEvent(event);
        return;
    }
    pendingNoteLane_ = 0;
    const miacode::timeline::Scene state = currentSceneState();
    const double clickSecond = clampSceneSecond(
        miacode::timeline::SceneBuilder::sceneXToSecond(state, event->position().x()));
    // The number strip is the timeline's navigation area.
    const QRectF headerRect(
        state.timelineLeft,
        0.0,
        width() - state.timelineLeft,
        static_cast<qreal>(state.timelineTop));
    const QRectF bodyRect(state.timelineLeft, state.timelineTop, width() - state.timelineLeft, state.timelineHeight);
    if (clickAuthoringEnabled_ && event->modifiers() == Qt::NoModifier
        && bodyRect.contains(event->position()) && !headerRect.contains(event->position())
        && state.laneHeight > 0 && stateBridge_ && !stateBridge_->playbackCadenceActive()) {
        const int lane = 1 + int((event->position().y() - state.timelineTop) / state.laneHeight);
        // Only the numbered rows represent keys. The unnumbered touch row
        // remains a scroll surface. Defer focus/seek until this is a drag.
        if (lane >= 1 && lane <= 8) {
            pendingNoteLane_ = lane;
            notePressPoint_ = event->position();
            notePressSecond_ = clickSecond;
            event->accept();
            return;
        }
    }
    forceActiveFocus(Qt::MouseFocusReason);
    if (headerRect.contains(event->position())) {
        emit timelineUserInteractionStarted();
        emit headerNavigateRequested(clickSecond);
        event->accept();
        return;
    }
    if (!bodyRect.contains(event->position())) {
        QQuickItem::mousePressEvent(event);
        return;
    }
    if (event->modifiers().testFlag(Qt::ControlModifier) || event->modifiers().testFlag(Qt::MetaModifier)) {
        emit timelineUserInteractionStarted();
        emit headerNavigateRequested(clickSecond);
        event->accept();
        return;
    }

    beginTimelineDrag(event->position().x());
    event->accept();
}

void TimelineItem::beginTimelineDrag(qreal pressX)
{
    emit timelineUserInteractionStarted();
    if (followProgressEnabled() && !playheadCentered()) {
        const double centerSecond = scrollCenter(
            stateBridge_ != nullptr ? stateBridge_->horizontalScrollValue() : 0.0);
        emit centerNavigateRequested(centerSecond);
    }
    dragActive_ = true;
    dragStartX_ = pressX;
    dragStartScrollValue_ = stateBridge_ != nullptr ? stateBridge_->horizontalScrollValue() : 0.0;
    logInteraction(
        QStringLiteral("drag_begin"),
        QString("x=%1 scroll_start=%2")
            .arg(dragStartX_)
            .arg(dragStartScrollValue_));
    if (stateBridge_ != nullptr) {
        stateBridge_->focusPlayhead(false);
        if (followProgressEnabled()) {
            stateBridge_->suppressPlayheadIndicator();
        }
    }
    emit timelineDragStarted();
    update();
}

void TimelineItem::mouseMoveEvent(QMouseEvent* event)
{
    if (event && pendingNoteLane_) {
        if (withinClickThreshold(notePressPoint_, event->position())) {
            event->accept();
            return;
        }
        pendingNoteLane_ = 0;
        forceActiveFocus(Qt::MouseFocusReason);
        beginTimelineDrag(notePressPoint_.x());
    }
    if (event == nullptr || !dragActive_ || stateBridge_ == nullptr) {
        QQuickItem::mouseMoveEvent(event);
        return;
    }
    const double newScroll =
        dragStartScrollValue_ - (event->position().x() - dragStartX_);
    stateBridge_->setHorizontalScrollValue(newScroll);
    const double centerSecond = scrollCenter(stateBridge_->horizontalScrollValue());
    if (followProgressEnabled()) {
        emit centerNavigateRequested(centerSecond);
    }
    event->accept();
}

void TimelineItem::hoverMoveEvent(QHoverEvent* event)
{
    if (event == nullptr || window() == nullptr) {
        QQuickItem::hoverMoveEvent(event);
        return;
    }
    const miacode::timeline::Scene state = currentSceneState();
    QPointF hitPosition = event->position();
    hitPosition.rx() += state.horizontalScrollValue;
    QString tooltipText;
    for (const auto& glyph : state.muriDots) {
        if (!glyph.tooltipText.isEmpty() && glyph.rect.contains(hitPosition)) {
            tooltipText = glyph.tooltipText;
            break;
        }
    }
    if (event->position().x() >= state.timelineLeft) {
        for (const auto& glyph : state.mediaMarkers) {
            if (!glyph.rect.adjusted(-1, -1, 1, 1).contains(hitPosition)) continue;
            if (!tooltipText.isEmpty()) tooltipText.append(u'\n');
            tooltipText += glyph.tooltipText;
        }
    }
    updateHoverTooltip(tooltipText, event->position());
    QQuickItem::hoverMoveEvent(event);
}

void TimelineItem::hoverLeaveEvent(QHoverEvent* event)
{
    updateHoverTooltip(QString(), hoverTooltipPosition_);
    QQuickItem::hoverLeaveEvent(event);
}

void TimelineItem::updateHoverTooltip(const QString& text, const QPointF& position)
{
    if (hoverTooltipText_ == text && hoverTooltipPosition_ == position) {
        return;
    }
    hoverTooltipText_ = text;
    hoverTooltipPosition_ = position;
    emit hoverTooltipChanged();
}

void TimelineItem::mouseUngrabEvent()
{
    pendingNoteLane_ = 0;
    QQuickItem::mouseUngrabEvent();
}

void TimelineItem::mouseReleaseEvent(QMouseEvent* event)
{
    if (event && event->button() == Qt::LeftButton && pendingNoteLane_) {
        const int lane = pendingNoteLane_;
        pendingNoteLane_ = 0;
        if (clickAuthoringEnabled_ && event->modifiers() == Qt::NoModifier && stateBridge_
            && !stateBridge_->playbackCadenceActive() && withinClickThreshold(notePressPoint_, event->position()))
            emit noteAuthoringRequested(lane, notePressSecond_);
        event->accept();
        return;
    }
    if (event != nullptr && event->button() == Qt::LeftButton && dragActive_) {
        dragActive_ = false;
        const double centerSecond = scrollCenter(stateBridge_ != nullptr ? stateBridge_->horizontalScrollValue() : 0.0);
        logInteraction(
            QStringLiteral("drag_end"),
            QString("scroll=%1 center_second=%2")
                .arg(stateBridge_ != nullptr ? stateBridge_->horizontalScrollValue() : 0.0, 0, 'f', 3)
                .arg(centerSecond, 0, 'f', 6));
        emit timelineDragFinished(centerSecond);
        // Publish the final seek before replacing the fixed drag indicator with the playhead.
        if (stateBridge_ != nullptr && followProgressEnabled()) {
            stateBridge_->restorePlayheadIndicator(true);
        }
        update();
        event->accept();
        return;
    }
    QQuickItem::mouseReleaseEvent(event);
}

void TimelineItem::wheelEvent(QWheelEvent* event)
{
    pendingNoteLane_ = 0;
    if (event == nullptr || stateBridge_ == nullptr) {
        QQuickItem::wheelEvent(event);
        return;
    }

    const QPoint angleDelta = event->angleDelta();
    const QPoint pixelDelta = event->pixelDelta();
    // A trackpad reports a little of the other axis with every swipe.
    const auto dominant = [](QPoint p) { return qAbs(p.x()) > qAbs(p.y()) ? p.x() : p.y(); };
    const int angle = dominant(angleDelta);
    const int pixel = dominant(pixelDelta);
    if (angle == 0 && pixel == 0) {
        QQuickItem::wheelEvent(event);
        return;
    }

    // Scrolling leaves keyboard focus where it is, usually the chart editor.
    const int delta = angle != 0 ? angle : pixel;
    logInteraction(
        QStringLiteral("wheel_scroll"),
        QString("delta=%1 modifiers=%2 scroll_before=%3")
            .arg(delta)
            .arg(static_cast<int>(event->modifiers()))
            .arg(stateBridge_->horizontalScrollValue(), 0, 'f', 3));
    const bool zoomInWheel = miacode::input_shortcut::wheelEventMatchesAnyGesture(
        event,
        stateBridge_->zoomInWheelShortcuts());
    const bool zoomOutWheel = miacode::input_shortcut::wheelEventMatchesAnyGesture(
        event,
        stateBridge_->zoomOutWheelShortcuts());
    if (zoomInWheel || zoomOutWheel) {
        const miacode::timeline::Scene state = currentSceneState();
        const int steps = qMax(1, qAbs(qRound(static_cast<double>(delta) / 120.0)))
            * (zoomInWheel ? 1 : -1);
        stateBridge_->stepZoomPreset(
            steps,
            miacode::timeline::SceneBuilder::sceneXToSecond(state, state.viewportSize.width() / 2.0));
        event->accept();
        return;
    }

    emit timelineUserInteractionStarted();
    stateBridge_->focusPlayhead(false);
    const double scrollDelta = pixel != 0 ? static_cast<double>(pixel)
                                          : static_cast<double>(angle) / 2.0;
    stateBridge_->setHorizontalScrollValue(stateBridge_->horizontalScrollValue() - scrollDelta);
    const double centerSecond = scrollCenter(stateBridge_->horizontalScrollValue());
    logInteraction(
        QStringLiteral("wheel_scroll_applied"),
        QString("scroll_after=%1 center_second=%2")
            .arg(stateBridge_->horizontalScrollValue(), 0, 'f', 3)
            .arg(centerSecond, 0, 'f', 6));
    if (followProgressEnabled()) {
        emit timelineWheelNavigateRequested(centerSecond);
    }
    event->accept();
}

void TimelineItem::keyPressEvent(QKeyEvent* event)
{
    if (event != nullptr
        && stateBridge_ != nullptr
        && event->modifiers() == Qt::NoModifier
        && (event->key() == Qt::Key_Left || event->key() == Qt::Key_Right)) {
        const int direction = event->key() == Qt::Key_Left ? -1 : 1;
        if (!event->isAutoRepeat()) {
            emit timelineUserInteractionStarted();
            if (followProgressEnabled() && !playheadCentered()) {
                emit centerNavigateRequested(scrollCenter(stateBridge_->horizontalScrollValue()));
            }
            beginKeyScroll(direction, event->key());
            keyElapsedMs_ = 0;
            keyClock_.restart();
            keyTimer_.start();
        }
        event->accept();
        return;
    }
    QQuickItem::keyPressEvent(event);
}

void TimelineItem::keyReleaseEvent(QKeyEvent* event)
{
    if (event != nullptr
        && !event->isAutoRepeat()
        && event->key() == heldKey_) {
        stopKeyScroll(event->key());
        event->accept();
        return;
    }
    QQuickItem::keyReleaseEvent(event);
}

void TimelineItem::tickKeyScroll()
{
    if (!hasActiveFocus() || !window() || !window()->isActive()) {
        stopKeyScroll();
        return;
    }
    if (stateBridge_ == nullptr
        || keyDirection_ == 0
        || heldKey_ == 0
        || !keyClock_.isValid()) {
        return;
    }
    const int elapsedMs = static_cast<int>(keyClock_.elapsed());
    const int deltaMs = keyElapsedMs_ > 0
        ? (elapsedMs - keyElapsedMs_)
        : keyTickMs;
    keyElapsedMs_ = elapsedMs;
    const miacode::timeline::Scene state = currentSceneState();
    const double heldSeconds = static_cast<double>(elapsedMs) / 1000.0;
    const double totalPixelDelta =
        (((static_cast<double>(deltaMs > 0 ? deltaMs : 1) / 1000.0)
          * heldRate(heldSeconds, qMax(0.0, stateBridge_->zoomScale() * 2.0))
          * state.pixelsPerSecond * keyDirection_))
        + keyRemainder_;
    const int pixelDelta = qRound(totalPixelDelta);
    keyRemainder_ = totalPixelDelta - static_cast<double>(pixelDelta);
    if (pixelDelta != 0) {
        stateBridge_->setHorizontalScrollValue(stateBridge_->horizontalScrollValue() + pixelDelta);
        if (followProgressEnabled()) {
            emit centerNavigateRequested(scrollCenter(stateBridge_->horizontalScrollValue()));
        }
        logInteraction(
            QStringLiteral("held_key_scroll"),
            QString("direction=%1 pixel_delta=%2 scroll=%3")
                .arg(keyDirection_)
                .arg(pixelDelta)
                .arg(stateBridge_->horizontalScrollValue(), 0, 'f', 3));
    }
}

}  // namespace miacode::timeline::view
