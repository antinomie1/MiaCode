#include "preview/quick_scene/PreviewAlphaDisplayLayer.h"

#include "core/scene/AlphaDisplayState.h"
#include "core/scene/PreviewFrameState.h"
#include "core/scene/PreviewSceneGeometry.h"
#include "core/video/AssetPaths.h"
#include "preview/quick_scene/PreviewTextureRepository.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QHash>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>
#include <QSGGeometryNode>
#include <QSGMaterial>
#include <QSGMaterialShader>
#include <QSGOpacityNode>
#include <QSGSimpleTextureNode>
#include <QTransform>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <utility>

namespace miacode::preview {
namespace {

class OutlineShader final : public QSGMaterialShader
{
public:
    OutlineShader()
    {
        setShaderFileName(VertexStage, QStringLiteral(":/src/preview/quick_scene/shaders/AlphaOutline.vert.qsb"));
        setShaderFileName(FragmentStage, QStringLiteral(":/src/preview/quick_scene/shaders/AlphaOutline.frag.qsb"));
    }
    bool updateUniformData(RenderState&, QSGMaterial*, QSGMaterial*) override;
    void updateSampledImage(RenderState&, int, QSGTexture**, QSGMaterial*, QSGMaterial*) override;
};

class OutlineMaterial final : public QSGMaterial
{
public:
    OutlineMaterial()
    {
        setFlag(Blending);
        setFlag(NoBatching);
    }
    QSGMaterialType* type() const override
    {
        static QSGMaterialType type;
        return &type;
    }
    QSGMaterialShader* createShader(QSGRendererInterface::RenderMode) const override { return new OutlineShader; }
    int compare(const QSGMaterial* other) const override
    {
        return other == this ? 0 : std::less<const QSGMaterial*>{}(this, other) ? -1 : 1;
    }
    QSGTexture* texture = nullptr;
    QColor color;
    float opacity = 1;
};

bool OutlineShader::updateUniformData(RenderState& state, QSGMaterial* value, QSGMaterial*)
{
    const auto* m = static_cast<OutlineMaterial*>(value);
    const auto alpha = m->opacity * state.opacity() * m->color.alphaF();
    const float rgba[] = {m->color.redF() * alpha, m->color.greenF() * alpha, m->color.blueF() * alpha, alpha};
    auto* data = state.uniformData();
    std::memcpy(data->data(), state.combinedMatrix().constData(), 64);
    std::memcpy(data->data() + 64, rgba, sizeof(rgba));
    return true;
}

void OutlineShader::updateSampledImage(RenderState& state, int, QSGTexture** texture, QSGMaterial* value, QSGMaterial*)
{
    *texture = static_cast<OutlineMaterial*>(value)->texture;
    if (*texture) (*texture)->commitTextureOperations(state.rhi(), state.resourceUpdateBatch());
}

class OutlineNode final : public QSGGeometryNode
{
public:
    OutlineNode()
    {
        setGeometry(&geometry_);
        setMaterial(&material_);
    }

    void sync(QSGTexture* texture, QRectF rect, QColor color, double opacity, double degrees)
    {
        if (!texture) return;
        material_.texture = texture;
        material_.color = color;
        material_.opacity = float(opacity);
        texture->setFiltering(QSGTexture::Linear);
        markDirty(DirtyMaterial);
        if (rect_ == rect && rotation_ == degrees) return;
        rect_ = rect;
        rotation_ = degrees;
        QTransform transform;
        transform.translate(rect.center().x(), rect.center().y());
        transform.rotate(degrees);
        transform.scale(rect.width(), rect.height());
        auto* vertices = geometry_.vertexDataAsTexturedPoint2D();
        for (int i = 0; i < 4; ++i) {
            const float u = float(i & 1), v = float(i >> 1);
            const auto pos = transform.map(QPointF(u - .5, v - .5));
            vertices[i].set(float(pos.x()), float(pos.y()), u, v);
        }
        geometry_.markVertexDataDirty();
        markDirty(DirtyGeometry);
    }

private:
    QSGGeometry geometry_{QSGGeometry::defaultAttributes_TexturedPoint2D(), 4};
    OutlineMaterial material_;
    QRectF rect_;
    double rotation_ = 0;
};

// A procedural frame with eight lamps aligned to the same 480/540 radius
// as the normal MiaCode outline. No external skin art is required.
QImage magicalRing()
{
    QImage image(1080, 1080, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(540, 540);
    QConicalGradient rim(0, 0, 90);
    rim.setColorAt(0, QColor("#D7FFFF"));
    rim.setColorAt(.25, QColor("#23CBC2"));
    rim.setColorAt(.5, QColor("#EEFFAB"));
    rim.setColorAt(.75, QColor("#28D9B0"));
    rim.setColorAt(1, QColor("#D7FFFF"));
    p.setPen(QPen(QBrush(rim), 12));
    p.drawEllipse(QPointF(), 531, 531);
    p.setPen(QPen(QColor("#7FFB79"), 3));
    p.drawEllipse(QPointF(), 477, 477);
    p.setPen(QPen(QColor(16, 240, 185, 160), 2));
    p.drawEllipse(QPointF(), 483, 483);

    for (int lane = 0; lane < 8; ++lane) {
        p.save();
        p.setPen(Qt::NoPen);
        for (int sign : {-1, 1}) {
            p.save();
            p.scale(sign, 1);
            QPainterPath wing;
            wing.moveTo(12,-532);
            wing.cubicTo(42,-513, 94,-517, 152,-506);
            wing.cubicTo(107,-524, 51,-543, 12,-532);
            p.fillPath(wing, rim);
            p.setPen(QPen(QColor(239,255,250,215), 3));
            p.drawLine(QPointF(37,-529), QPointF(120,-514));
            p.restore();
        }
        p.setBrush(QColor("#53DDB7"));
        p.setPen(QPen(Qt::white, 2));
        p.drawPolygon(QPolygonF{{0,-538}, {11,-525}, {0,-512}, {-11,-525}});
        p.rotate(22.5);
        QRadialGradient halo(0,-480, 42);
        halo.setColorAt(0, QColor("#FFFFFF"));
        halo.setColorAt(.36, QColor("#42FAD1"));
        halo.setColorAt(.46, QColor("#FEFFA0"));
        halo.setColorAt(.63, QColor(255,170,0,137));
        halo.setColorAt(1, QColor(252,175,91,0));
        p.setPen(Qt::NoPen);
        p.setBrush(halo);
        p.drawEllipse(QPointF(0,-480), 42, 42);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor("#E48F23"), 3));
        p.drawEllipse(QPointF(0,-480), 18, 18);
        p.setPen(QPen(Qt::white, 3));
        p.drawEllipse(QPointF(0,-480), 14, 14);
        p.setPen(QPen(QColor("#90F1CE"), 2));
        for (int sign : {-1, 1}) {
            p.drawPolyline(QPolygonF{{sign * 24.,-478}, {sign * 48.,-469}, {sign * 84.,-471}});
        }
        p.restore();
        p.rotate(45);
    }
    return image;
}

class OutlineGroup final : public QSGNode {};

QFont captionFont(QString requested, const QString& directory)
{
    requested.replace(u'\\', u'/');
    const auto ext = QFileInfo(requested).suffix().toLower();
    if (ext == u"ttf" || ext == u"otf" || ext == u"ttc") {
        QStringList paths;
        if (QDir::isAbsolutePath(requested)) {
            paths.append(requested);
        } else {
            if (!directory.isEmpty()) paths.append(QDir(directory).filePath(requested));
            if (requested.startsWith(u"Fonts/", Qt::CaseInsensitive)) requested.remove(0, 6);
            const auto relative = QStringLiteral("Fonts/") + requested;
            paths.append(QDir(QCoreApplication::applicationDirPath()).filePath(relative));
            paths.append(miacode::assets::assetPath(QStringLiteral("../") + relative));
        }
        for (const auto& path : std::as_const(paths)) {
            if (!QFileInfo(path).isFile()) continue;
            const auto family = scene::previewHudFontFamilyForFile(path);
            if (!family.isEmpty()) return QFont(family);
        }
    }
    const QString key = requested.toLower().remove(u' ').remove(u'-');
    static const QHash<QString, QStringList> fontFamilies{
        {"cascadiamono", {"Cascadia Mono", "JetBrains Mono", "Cascadia Code", "Consolas", "Menlo", "DejaVu Sans Mono"}},
        {"cascadiacode", {"Cascadia Code", "Consolas", "Monaco", "DejaVu Sans Mono"}},
        {"microsoftyahei", {"Microsoft YaHei UI", "Microsoft YaHei", "PingFang SC", "Noto Sans CJK SC"}},
        {"notosanssc", {"Noto Sans SC", "Noto Sans CJK SC", "Source Han Sans SC", "PingFang SC"}},
        {"simsun", {"NSimSun", "SimSun", "STSong", "Noto Serif CJK SC"}},
        {"dengxian", {"DengXian", "Microsoft YaHei UI", "PingFang SC", "Noto Sans CJK SC"}},
        {"notoserifsc", {"Noto Serif SC", "Noto Serif CJK SC", "SimSun", "STSong"}},
        {"globalmonospace", {"Global Monospace", "Consolas", "Courier New", "DejaVu Sans Mono"}},
        {"aileron", {"Aileron", "Helvetica Neue", "Arial", "Liberation Sans"}},
        {"allerta", {"Allerta", "Helvetica Neue", "Arial", "Liberation Sans"}}
    };
    QFont font;
    const auto it = fontFamilies.constFind(key == u"yahei" ? QStringLiteral("microsoftyahei") : key);
    if (it != fontFamilies.cend()) {
        font.setFamilies(it.value());
    } else {
        font.setFamilies({"Microsoft YaHei", "PingFang SC", "Noto Sans CJK SC", "Noto Sans"});
        font.setBold(true);
    }
    return font;
}

struct TextRun {
    QString content;
    QFont font;
    QColor color = Qt::white;
    int wrap = 0;
    bool centered = false;
    bool outlined = false;
    qreal ratio = 1;
    bool operator==(const TextRun&) const = default;
};

class Label final : public QSGOpacityNode
{
public:
    void sync(const TextRun& text, QPointF anchor, qreal opacity, QQuickWindow* window)
    {
        setOpacity(opacity);
        if (text == previous_ && node_) {
            place(anchor);
            return;
        }
        const QFontMetricsF metrics(text.font);
        const int flags = (text.centered ? Qt::AlignHCenter : Qt::AlignLeft) | Qt::AlignTop | Qt::TextWordWrap;
        const auto measure = metrics.boundingRect(QRectF(0, 0, text.wrap, 100000), flags, text.content);
        const auto extent = measure.size().toSize() + QSize(8, 8);
        // Keep malformed or extremely long authored captions from allocating
        // unbounded textures in the render thread.
        const QSize pixels = (extent * text.ratio).boundedTo(QSize(8192, 4096));
        if (pixels.isEmpty()) return;
        QImage image(pixels, QImage::Format_ARGB32_Premultiplied);
        if (image.isNull()) return;
        image.setDevicePixelRatio(text.ratio);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        painter.setRenderHint(QPainter::TextAntialiasing);
        painter.setFont(text.font);
        const QRectF box(2, 2, qMax(1, extent.width() - 4), extent.height());
        painter.setPen(QColor(0, 0, 0, 217));
        painter.drawText(box.translated(2, 2), flags, text.content);
        if (text.outlined) {
            painter.setPen(QColor(255, 255, 255, 220));
            for (const auto delta : {QPointF(-1, 0), QPointF(1, 0), QPointF(0, -1), QPointF(0, 1)})
                painter.drawText(box.translated(delta), flags, text.content);
        }
        painter.setPen(text.color);
        painter.drawText(box, flags, text.content);
        painter.end();
        auto* texture = window->createTextureFromImage(image);
        if (!texture) return;
        if (!node_) {
            node_ = new QSGSimpleTextureNode;
            node_->setOwnsTexture(true);
            node_->setFiltering(QSGTexture::Linear);
            appendChildNode(node_);
        }
        node_->setTexture(texture);
        previous_ = text;
        logicalSize_ = image.deviceIndependentSize();
        place(anchor);
    }

private:
    void place(QPointF anchor)
    {
        const QPointF offset = previous_.centered
            ? QPointF(logicalSize_.width() / 2, logicalSize_.height() / 2) : QPointF(2, 2);
        node_->setRect(QRectF(anchor - offset, logicalSize_));
    }
    QSGSimpleTextureNode* node_ = nullptr;
    TextRun previous_;
    QSizeF logicalSize_;
};

class TextGroup final : public QSGNode
{
public:
    void begin() { next_ = firstChild(); }
    void draw(const TextRun& run, QPointF anchor, double alpha, QQuickWindow* window)
    {
        if (run.content.isEmpty() || alpha <= .001) return;
        auto* label = static_cast<Label*>(next_);
        if (!label) {
            label = new Label;
            appendChildNode(label);
        }
        next_ = label->nextSibling();
        label->sync(run, anchor, alpha, window);
    }
    void finish()
    {
        while (next_) {
            auto* unused = next_;
            next_ = next_->nextSibling();
            removeChildNode(unused);
            delete unused;
        }
    }

private:
    QSGNode* next_ = nullptr;
};

QString rateString(double value, int precision)
{
    const double factor = precision == 2 ? 100.0 : 10000.0;
    const auto truncated = std::floor(value * factor + 1e-8) / factor;
    return QString::number(truncated, 'f', precision);
}

void drawCenter(TextGroup& group, const scene::PreviewFrameState& state, QSize size, QQuickWindow* window)
{
    const auto& display = *state.alphaDisplay;
    const auto& mode = display.centerMode;
    if (display.centerOpacity <= .001 || mode.isEmpty()) return;
    const auto& s = state.hudStatsSnapshot;
    const int base = (s.tapTotal + s.touchTotal + 2 * s.holdTotal + 3 * s.slideTotal + 5 * s.breakTotal) * 500;
    const int score = (s.tapPlayed + s.touchPlayed + 2 * s.holdPlayed + 3 * s.slidePlayed) * 500
        + s.breakPlayed * 2600;
    const double bonus = s.breakTotal > 0 ? double(s.breakPlayed) / s.breakTotal : 0;
    QString title, value;
    QColor color = QColor("#F6886C");
    if (mode == u"COMBO") {
        if (s.combo <= 0) return;
        title = QStringLiteral("COMBO");
        value = QString::number(s.combo);
    } else if (mode == u"DXSCORE" || mode == u"DXMAX") {
        title = QStringLiteral("DX SCORE");
        value = QString::number(mode == u"DXMAX" ? s.dxScoreMax : s.dxScore);
        color = QColor("#4FA847");
    } else if (mode == u"SCORE" || mode == u"CSCORE" || mode == u"CSCOREDEDXDOWN") {
        title = QStringLiteral("SCORE");
        const auto rate = mode == u"CSCORE" ? s.deluxeRate : 100.0 + bonus;
        const int points = mode == u"SCORE" ? score : int(std::nearbyint(base * rate / 500.0)) * 5;
        value = QLocale(QLocale::English, QLocale::UnitedStates).toString(points);
        color = QColor("#DA9343");
    } else {
        title = QStringLiteral("ACHIEVEMENT");
        const bool classic = mode == u"ACC" || mode == u"ACHIEVEMENT" || mode == u"ACCDOWN";
        const double rate = mode == u"ACCDOWN" ? 100.0 + (base ? 10000.0 * s.breakPlayed / base : 0)
            : mode == u"DXACCDOWN" ? 100.0 + bonus : mode == u"DXACC101" ? 101.0
            : classic ? s.finaleRate : s.deluxeRate;
        value = rateString(rate, classic ? 2 : 4) + u'%';
        color = rate >= 100 ? QColor(200, 159, 109) : rate >= 97 ? QColor(159, 159, 159)
            : rate >= 80 ? QColor(127, 48, 32) : QColor(63, 127, 176);
    }
    const auto scale = qMin(size.width(), size.height()) * state.render.layoutSquareScale / 540.0;
    const QPointF center(size.width() * .5, size.height() * .5);
    const auto draw = [&](const QString& content, int pixelSize, int y) {
        const int height = qMax(1, qRound(scale * pixelSize));
        auto font = scene::previewHudTimestampFontForArea(state.hudFontSettings, scene::PreviewHudFontArea::CenterDisplay,
                                                         height, QFont::Black);
        font.setPixelSize(height);
        group.draw({content, font, color, size.width(), true, true, window->effectiveDevicePixelRatio()},
                   center + QPointF(0, y * scale), display.centerOpacity, window);
    };
    draw(title, 20, -38);
    draw(value, 45, -5);
}

void drawSideInfo(TextGroup& group, const scene::PreviewFrameState& state, QSize size, QQuickWindow* window)
{
    const auto& frame = *state.alphaDisplay;
    if (frame.judgeInfoOpacity <= .001 && frame.comboInfoOpacity <= .001) return;
    const auto& s = state.hudStatsSnapshot;
    const auto scale = qMin(size.width() / 960., size.height() / 540.);
    const auto side = [&](const QString& text, double x, double y, double height, double opacity) {
        const auto pixelSize = qMax(1, qRound(height * scale));
        auto font = scene::previewHudTimestampFontForArea(state.hudFontSettings, scene::PreviewHudFontArea::ObjectStats,
                                                         pixelSize, QFont::Bold);
        font.setPixelSize(pixelSize);
        const QPointF anchor(x * scale, size.height() - (540 - y) * scale);
        group.draw({text, font, Qt::white, size.width(), false, false, window->effectiveDevicePixelRatio()},
                   anchor, opacity, window);
        return font;
    };
    if (frame.judgeInfoOpacity > .001) {
        const auto font = side(QStringLiteral("Critical P\nPerfect\nGreat\nGood\nMiss\n\nFast\nLate"),
                               55, 340, 15, frame.judgeInfoOpacity);
        const auto labelWidth = QFontMetricsF(font).horizontalAdvance(QStringLiteral("Critical P"));
        const auto countX = 55. + qMax(80., labelWidth / scale + 10.);
        side(QString::number(s.combo) + QStringLiteral("\n0\n0\n0\n0\n\n0\n0"),
             countX, 340, 15, frame.judgeInfoOpacity);
    }
    if (frame.comboInfoOpacity > .001) {
        const auto x = size.width() / scale - 179;
        const auto rates = QStringLiteral("FiNALE Rate\n%1 %\nDELUXE Rate\n%2 %")
            .arg(rateString(s.finaleRate, 2).rightJustified(6, u'0'), rateString(s.deluxeRate, 4).rightJustified(8, u'0'));
        side(rates, x, 240, 20, frame.comboInfoOpacity);
        const auto counts = QStringLiteral("TAP  %1 / %2\nHOD  %3 / %4\nSLD  %5 / %6\nTOH  %7 / %8\nBRK  %9 / %10\nALL  %11 / %12")
            .arg(s.tapPlayed).arg(s.tapTotal).arg(s.holdPlayed).arg(s.holdTotal)
            .arg(s.slidePlayed).arg(s.slideTotal).arg(s.touchPlayed).arg(s.touchTotal)
            .arg(s.breakPlayed).arg(s.breakTotal).arg(s.combo).arg(s.totalNotes);
        side(counts, x, 374, 15, frame.comboInfoOpacity);
    }
}

void drawCaptions(TextGroup& group, const scene::PreviewFrameState& state, QSize size, QQuickWindow* window)
{
    for (const auto& caption : state.alphaDisplay->captions) {
        const auto& sub = caption.subtitle;
        auto font = captionFont(sub.font, state.chartDirectory);
        font.setPixelSize(sub.size > 0 ? qRound(std::clamp(sub.size, 1., 2048.)) : 32);
        QPointF anchor(sub.x * size.width(), sub.y * size.height());
        if (sub.centered) anchor += QPointF(size.width() * .5, size.height() * .5);
        const int wrap = sub.centered ? size.width()
            : qMax(font.pixelSize() * 2, int(std::clamp(size.width() - anchor.x(), 0., 8192.)));
        group.draw({sub.text, font, QColor::fromRgb(sub.rgb), wrap, sub.centered, false, window->effectiveDevicePixelRatio()},
                   anchor, caption.opacity, window);
    }
}

}  // namespace

QSGNode* updateAlphaOutline(QSGNode* old, const scene::PreviewFrameState& state, QSize size,
                            PreviewTextureRepository* textures)
{
    const auto& f = *state.alphaDisplay;
    if (f.lineOpacity <= .001 || !textures) return nullptr;
    auto* group = dynamic_cast<OutlineGroup*>(old);
    if (!group) group = new OutlineGroup;
    auto* next = group->firstChild();
    const auto rect = scene::playfieldRectForStage(scene::stageRectForSize(size), state.render.layoutSquareScale);
    const auto add = [&](const QImage& image, QColor tint, double alpha, double degrees = 0) {
        if (image.isNull() || alpha <= .001) return;
        auto* texture = textures->textureForImage(image);
        if (!texture) return;
        auto* outline = static_cast<OutlineNode*>(next);
        if (!outline) {
            outline = new OutlineNode;
            group->appendChildNode(outline);
        }
        next = outline->nextSibling();
        outline->sync(texture, rect, tint, alpha, degrees);
    };
    static const QImage line(assets::outlineLinePath());
    if (f.areaOpacity > .001) {
        static const QImage area(assets::outlineJudgeAreaPath());
        add(area, Qt::white, f.areaOpacity);
    }
    if (f.style == 3) {
        static const auto magical = magicalRing();
        add(magical, f.lineColor, f.lineOpacity);
    } else {
        add(f.style < 0 ? state.assets.outlineImage : line, f.lineColor, f.lineOpacity);
    }
    if (f.expanded) add(line, Qt::white, f.lineOpacity, f.expandDegrees);
    while (next) {
        auto* unused = next;
        next = next->nextSibling();
        group->removeChildNode(unused);
        delete unused;
    }
    return group;
}

QSGNode* updateAlphaText(QSGNode* old, const scene::PreviewFrameState& state, QSize size,
                         QQuickWindow* window, bool centerOnly)
{
    if (!state.alphaDisplay || size.isEmpty() || !window) return nullptr;
    const auto& f = *state.alphaDisplay;
    if (centerOnly ? f.centerOpacity <= .001
                   : (f.comboInfoOpacity <= .001 && f.judgeInfoOpacity <= .001 && f.captions.isEmpty()))
        return nullptr;
    auto* group = old ? static_cast<TextGroup*>(old) : new TextGroup;
    group->begin();
    if (centerOnly) drawCenter(*group, state, size, window);
    else {
        drawSideInfo(*group, state, size, window);
        drawCaptions(*group, state, size, window);
    }
    group->finish();
    return group;
}

}  // namespace miacode::preview
