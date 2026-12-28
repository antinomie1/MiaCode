// Palette and moving playhead adapted from MajdataViewAlpha's KaraokeLayer (GPL-3.0).
#include "app/ui/editor/ScintillaPlaybackFill.h"
#include "app/ui/editor/ScintillaEditorBridge.h"
#include "editor/PlaybackFillTimeline.h"

#include <QFontInfo>
#include <QFontMetricsF>
#include <QHash>
#include <QImage>
#include <QMatrix4x4>
#include <QPainter>
#include <QPointer>
#include <QQuickWindow>
#include <QSGClipNode>
#include <QSGGeometry>
#include <QSGImageNode>
#include <QSGOpacityNode>
#include <QSGRectangleNode>
#include <QSGTextNode>
#include <QSGTexture>
#include <QTextLayout>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <utility>

namespace miacode::ui {
namespace {

using editor::PlaybackFillColor;
using editor::PlaybackFillSpan;

struct Colors {
    QColor ink;
    QColor glow;
};

Colors colors(PlaybackFillColor kind, bool dark)
{
    const auto pair = [dark](QRgb light, QRgb night, QRgb glow) -> Colors {
        return {QColor::fromRgb(dark ? night : light), QColor::fromRgb(glow)};
    };
    switch (kind) {
    case PlaybackFillColor::Tap: return pair(0xC2146C, 0xFF8CC4, 0xFF5FB0);
    case PlaybackFillColor::Slide: return pair(0x00708C, 0x6FE9FF, 0x28C4FF);
    case PlaybackFillColor::Each: return pair(0x856000, 0xFFE15C, 0xFFC800);
    case PlaybackFillColor::Break: return pair(0xB84300, 0xFFA25C, 0xFF7A1A);
    case PlaybackFillColor::Touch: return pair(0x1557C9, 0x7FB8FF, 0x3C8CFF);
    case PlaybackFillColor::Mine: return pair(0x5E5A66, 0xC9C6D0, 0xA09CA8);
    }
    Q_UNREACHABLE();
}

struct Row {
    int begin;
    int span;
    bool head;
    QRectF rect;
    QPointF baseline;
    QString text;
    QFont font;
    Colors paint;
    // Progress uses the full note width, including rows outside the viewport.
    double preceding = 0;
    double total = 0;
};

struct Viewport {
    QSizeF size;
    int firstRow;
    int scrollX;
    qreal gutter;
    int lineHeight;
    int spacing;
    bool wrap;
    bool dark;
    QFont font;
    bool operator==(const Viewport&) const = default;
};

QSGTextNode::RenderType renderType()
{
    switch (QQuickWindow::textRenderType()) {
    case QQuickWindow::NativeTextRendering: return QSGTextNode::NativeRendering;
    case QQuickWindow::CurveTextRendering: return QSGTextNode::CurveRendering;
    default: return QSGTextNode::QtRendering;
    }
}

// Rasterize just the small leading glow and star once. The progress clip
// and opacity change independently of the glyphs, even on slow holds.
class FillRowNode final : public QSGTransformNode
{
public:
    FillRowNode(QQuickWindow* window, const Row& row, bool slide)
        : opacity_(new QSGOpacityNode)
        , track_(window->createRectangleNode())
        , clip_(new QSGClipNode)
        , layout_(row.text, row.font)
    {
        const QRectF local(QPointF(), row.rect.size());
        appendChildNode(opacity_);
        track_->setRect(local);
        opacity_->appendChildNode(track_);
        clip_->setIsRectangular(true);
        clip_->setGeometry(new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), 4));
        clip_->setFlag(OwnsGeometry);
        opacity_->appendChildNode(clip_);

        auto* tint = window->createRectangleNode();
        tint->setRect(local);
        QColor color = row.paint.glow;
        color.setAlphaF(.20);
        tint->setColor(color);
        clip_->appendChildNode(tint);
        color.setAlphaF(.09);
        trackColor_ = color;

        auto* ink = window->createTextNode();
        ink->setRenderType(renderType());
        ink->setColor(row.paint.ink);
        QTextOption option;
        option.setWrapMode(QTextOption::NoWrap);
        option.setTextDirection(Qt::LeftToRight);
        layout_.setTextOption(option);
        layout_.beginLayout();
        auto line = layout_.createLine();
        if (line.isValid()) line.setLineWidth(1000000.);
        layout_.endLayout();
        if (line.isValid())
            ink->addTextLayout(row.baseline - row.rect.topLeft() - QPointF(0, line.ascent()), &layout_);
        clip_->appendChildNode(ink);
        if (!row.head) makeCursor(window, row, slide);
    }

    quint64 lastFrame = 0;

    void apply(const Row& row, const PlaybackFillSpan& span, double second)
    {
        if (origin_ != row.rect.topLeft()) {
            origin_ = row.rect.topLeft();
            QMatrix4x4 translation;
            translation.translate(origin_.x(), origin_.y());
            setMatrix(translation);
        }
        const double progress = row.head ? 1. : span.progress(second);
        const double left = row.total * progress - row.preceding;
        const auto width = row.head ? row.rect.width() : std::clamp(left, 0., row.rect.width());
        opacity_->setOpacity(span.opacity(second));
        track_->setColor(progress < 1. ? trackColor_ : QColor(Qt::transparent));
        const QRectF area(0., 0., width, row.rect.height());
        if (area != clip_->clipRect()) {
            clip_->setClipRect(area);
            QSGGeometry::updateRectGeometry(clip_->geometry(), area);
            clip_->markDirty(DirtyGeometry);
        }
        if (!cursor_) return;
        if (second < span.fillStart || progress >= 1. || left < 0. || left > row.rect.width()
            || (left == 0. && row.preceding > 0.)) {
            cursor_->setRect(QRectF());
            return;
        }
        const double trim = qMax(0., cursorLead_ - qMax(width, cursorRadius_));
        const QSizeF size(cursorSize_.width() - trim, cursorSize_.height());
        cursor_->setSourceRect(QRectF(QPointF(trim, 0) * cursorDpr_, size * cursorDpr_));
        cursor_->setRect(QRectF(QPointF(area.right() - cursorLead_ + trim, area.top()), size));
    }

private:
    void makeCursor(QQuickWindow* window, const Row& row, bool slide)
    {
        cursorDpr_ = window->effectiveDevicePixelRatio();
        cursorRadius_ = slide ? qMax(3., .36 * QFontInfo(row.font).pixelSize()) : 0.;
        cursorLead_ = qMax(12., cursorRadius_ + 1.);
        const qreal h = row.rect.height();
        QImage image(QSize(qCeil((cursorLead_ + cursorRadius_ + 1.) * cursorDpr_),
                           qCeil((h + cursorRadius_ + 1.) * cursorDpr_)), QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(cursorDpr_);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        QLinearGradient gradient(cursorLead_ - 12., 0, cursorLead_, 0);
        auto glow = row.paint.glow;
        glow.setAlphaF(0);
        gradient.setColorAt(0, glow);
        glow.setAlphaF(.55);
        gradient.setColorAt(1, glow);
        painter.fillRect(QRectF(cursorLead_ - 12., 0., 12., h), gradient);
        if (slide) {
            QPolygonF star;
            for (int i = 0; i < 10; ++i) {
                const double angle = i * std::numbers::pi / 5.;
                const double radius = i % 2 ? .48 * cursorRadius_ : cursorRadius_;
                star << QPointF(cursorLead_ + radius * std::sin(angle), h - radius * std::cos(angle));
            }
            painter.setPen(Qt::NoPen);
            painter.setBrush(row.paint.ink);
            painter.drawPolygon(star);
        }
        painter.end();
        cursorSize_ = image.deviceIndependentSize();
        cursor_ = window->createImageNode();
        cursor_->setOwnsTexture(true);
        cursor_->setTexture(window->createTextureFromImage(image));
        cursor_->setFiltering(QSGTexture::Linear);
        opacity_->appendChildNode(cursor_);
    }

    QPointF origin_;
    QSGOpacityNode* opacity_;
    QSGRectangleNode* track_;
    QSGClipNode* clip_;
    QTextLayout layout_;
    QColor trackColor_;
    QSGImageNode* cursor_ = nullptr;
    QSizeF cursorSize_;
    qreal cursorDpr_ = 1;
    qreal cursorLead_ = 0;
    qreal cursorRadius_ = 0;
};

class FillRoot final : public QSGNode
{
public:
    QHash<int, FillRowNode*> nodes;
    quint64 layoutRevision = 0;
    quint64 frame = 0;
};

}  // namespace

struct ScintillaPlaybackFill::Data {
    QPointer<PreviewModel> source;
    std::optional<editor::PlaybackFillTimeline> timeline;
    QVector<int> active;
    QVector<int> next;
    QVector<Row> rows;
    QVector<Row> previous;
    Viewport viewport{};
    quint64 layoutRevision = 1;
    double second = 0;
};

ScintillaPlaybackFill::ScintillaPlaybackFill(ScintillaEditorBridge& editor, PreviewModel& source)
    : QQuickItem(&editor), data_(std::make_unique<Data>()), editor_(editor)
{
    setFlag(ItemHasContents);
    setClip(true);
    setAcceptedMouseButtons(Qt::NoButton);
    setAcceptTouchEvents(false);
    data_->source = &source;
    connect(&source, &PreviewModel::presentationChanged, this, &ScintillaPlaybackFill::sample);
    connect(&source, &QObject::destroyed, this, &ScintillaPlaybackFill::reset);
    sample();
}

ScintillaPlaybackFill::~ScintillaPlaybackFill() = default;
PreviewModel* ScintillaPlaybackFill::source() const { return data_->source; }

void ScintillaPlaybackFill::reset()
{
    if (!data_->timeline) return;
    data_->timeline.reset();
    data_->active.clear();
    data_->rows.clear();
    ++data_->layoutRevision;
    update();
}

void ScintillaPlaybackFill::syncViewport()
{
    if (!data_->timeline) return;
    const Viewport viewport{editor_.size(), editor_.lastFirstVisibleLine_, editor_.lastXOffset_,
                            editor_.textAreaLeft_, editor_.lineHeight_, editor_.blockSpacing_, editor_.autoWrap_,
                            editor_.palette_.value(QStringLiteral("dark"), true).toBool(), editor_.effectiveFont_};
    if (data_->viewport == viewport) return;
    // Scrolling moves the existing glyph nodes without reshaping them.
    auto& previous = data_->viewport;
    previous.firstRow = viewport.firstRow;
    previous.scrollX = viewport.scrollX;
    if (previous != viewport) ++data_->layoutRevision;
    previous = viewport;
    setX(viewport.gutter);
    setSize({qMax(0., viewport.size.width() - x()), viewport.size.height()});
    if (!data_->active.isEmpty()) {
        placeNotes();
        update();
    }
}

void ScintillaPlaybackFill::sample()
{
    auto& d = *data_;
    const auto* preview = source();
    if (!preview || (!d.timeline && !preview->playing())) return;
    if (!editor_.ready_ || !editor_.navigationVisible_ || editor_.imeComposing_ || editor_.handlingIme_
        || editor_.synchronizing_ || !editor_.documentSession_ || !editor_.analysisSession_
        || (!preview->playing() && preview->stopped())) {
        reset();
        return;
    }

    // View compensates for audio positions that land just before a beat.
    const double second = preview->positionSeconds() + .002;
    if (!d.timeline) {
        const auto& parsed = editor_.analysisSession_->parsedChart();
        if (!parsed.available || parsed.documentOpenGeneration != editor_.generation_
            || parsed.revision != editor_.synchronizedRevision_
            || parsed.difficultyId != editor_.documentSession_->currentDifficultyId()
            || parsed.chartText != editor_.document_.text()) return;
        d.timeline.emplace(parsed.chartText, parsed.previewState.shiftedNoteMarkers);
        syncViewport();
    } else if (d.second == second) {
        return;
    }

    d.second = second;
    d.timeline->activeAt(d.second, d.next);
    if (d.active != d.next) {
        const bool hadRows = !d.rows.isEmpty();
        d.active.swap(d.next);
        placeNotes(true);
        if (hadRows || !d.rows.isEmpty()) update();
    } else if (!d.rows.isEmpty()) {
        update();
    }
}

void ScintillaPlaybackFill::placeNotes(bool reuse)
{
    auto& d = *data_;
    if (d.active.isEmpty() || width() <= 0 || height() <= 0 || d.viewport.lineHeight <= 0) {
        d.rows.clear();
        return;
    }
    if (reuse) d.rows.swap(d.previous);
    d.rows.clear();
    const auto& document = editor_.document_;
    const int firstRow = editor_.send(SCI_GETFIRSTVISIBLELINE);
    const int firstLine = editor_.send(SCI_DOCLINEFROMVISIBLE, firstRow);
    const int lastRow = firstRow + qCeil(height() / d.viewport.lineHeight);
    const int lastLine = editor_.send(SCI_DOCLINEFROMVISIBLE, lastRow);
    const auto point = [&](int position, bool trailing, QFont* font = nullptr) {
        auto location = editor_.textBaselinePoint(document.bytePosition(position), trailing, font);
        location.rx() -= x();
        return location;
    };

    const auto addRows = [&](int index, int from, int to, bool head, PlaybackFillColor color) {
        if (from >= to) return;
        const int first = d.rows.size();
        double length = 0;
        while (from < to) {
            QFont font;
            const QPointF start = point(from, false, &font);
            int end = to;
            auto right = point(end, true);
            if (right.y() != start.y()) {
                // A soft wrap has two edges at one byte position.
                // Skin names may contain UTF-16 surrogate pairs. Never ask
                // Scintilla for a byte offset halfway through a character.
                int low = from + 1, high = to;
                if (low < to && document.text().at(low).isLowSurrogate()) ++low;
                while (low + 1 < high) {
                    int mid = low + (high - low) / 2;
                    if (document.text().at(mid).isLowSurrogate()) --mid;
                    if (mid == low) break;
                    if (point(mid, true).y() == start.y()) low = mid;
                    else high = mid;
                }
                end = low;
                right = point(end, true);
            }
            const auto width = qMax(0., right.x() - start.x());
            const qreal ascent = qFloor(QFontMetricsF(font).ascent());
            const QRectF rect(start.x(), start.y() - ascent, width,
                              qMax(1, d.viewport.lineHeight - d.viewport.spacing));
            if (rect.intersects(boundingRect())) {
                d.rows.append({from, index, head, rect, start, document.text().mid(from, end - from),
                               font, colors(color, d.viewport.dark), length});
            }
            length += width;
            from = end;
        }
        for (int i = first; i < d.rows.size(); ++i) d.rows[i].total = length;
    };

    // Both span lists are sorted. With the viewport unchanged, only a
    // newly lit note needs Scintilla to resolve its physical glyph bounds.
    qsizetype old = 0, row = 0;
    for (int index : std::as_const(d.active)) {
        if (reuse) {
            while (old < d.next.size() && d.next.at(old) < index) ++old;
            if (old < d.next.size() && d.next.at(old) == index) {
                while (row < d.previous.size() && d.previous.at(row).span < index) ++row;
                while (row < d.previous.size() && d.previous.at(row).span == index)
                    d.rows.append(std::move(d.previous[row++]));
                continue;
            }
        }
        const auto& span = d.timeline->span(index);
        const int line = document.lineAt(span.begin);
        if (line < firstLine || (lastLine >= firstLine && line > lastLine)) continue;
        addRows(index, span.begin, span.headEnd, true, span.headColor);
        addRows(index, span.headEnd, span.end, false, span.bodyColor);
    }
    d.previous.clear();
}

QSGNode* ScintillaPlaybackFill::updatePaintNode(QSGNode* old, UpdatePaintNodeData*)
{
    const auto& d = *data_;
    auto* root = static_cast<FillRoot*>(old);
    if (root && (d.rows.isEmpty() || root->layoutRevision != d.layoutRevision)) {
        delete root;
        root = nullptr;
    }
    if (d.rows.isEmpty()) return nullptr;
    if (!root) {
        root = new FillRoot;
        root->layoutRevision = d.layoutRevision;
    }
    ++root->frame;
    FillRowNode* previous = nullptr;
    for (const auto& row : d.rows) {
        const auto& span = d.timeline->span(row.span);
        auto*& node = root->nodes[row.begin];
        if (!node) {
            node = new FillRowNode(window(), row, span.slide);
            // The star can overlap the tint on the following wrapped row.
            // Reinsert returning rows in text order, even when the lower
            // rows stayed on screen and kept their nodes.
            if (previous) root->insertChildNodeAfter(node, previous);
            else root->prependChildNode(node);
        }
        previous = node;
        node->lastFrame = root->frame;
        node->apply(row, span, d.second);
    }
    if (root->nodes.size() > d.rows.size()) {
        for (auto it = root->nodes.begin(); it != root->nodes.end();) {
            if (it.value()->lastFrame == root->frame) {
                ++it;
            } else {
                delete it.value();
                it = root->nodes.erase(it);
            }
        }
    }
    return root;
}

}  // namespace miacode::ui
