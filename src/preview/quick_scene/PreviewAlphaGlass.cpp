#include "preview/quick_scene/PreviewAlphaGlass.h"

#include <QSGMaterial>
#include <QSGMaterialShader>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>
#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <utility>

namespace {

// MajdataViewAlpha's AlphaGlassMesh uses a fixed System.Random(6173)
// sequence. Match the subtractive generator so fractures line up on seek
// and different platforms build the same geometry.
class GlassRandom {
public:
    GlassRandom()
    {
        int n = 161803398 - 6173;
        int m = 1;
        values_[55] = n;
        for (int i = 1; i < 55; ++i) {
            const int slot = (21 * i) % 55;
            values_[slot] = m;
            m = difference(n, m);
            n = values_[slot];
        }
        for (int pass = 0; pass < 4; ++pass)
            for (int i = 1; i <= 55; ++i)
                values_[i] = difference(values_[i], values_[1 + (i + 30) % 55]);
    }

    float next()
    {
        a_ = a_ % 55 + 1;
        b_ = b_ % 55 + 1;
        values_[a_] = difference(values_[a_], values_[b_]);
        return float(double(values_[a_]) / 2147483647.0);
    }

private:
    static int difference(int a, int b)
    {
        const int delta = a - b;
        return delta < 0 ? delta + 2147483647 : delta;
    }

    std::array<int, 56> values_{};
    int a_ = 0;
    int b_ = 21;
};

struct Vertex {
    QVector2D position;
    QVector3D normal;
    QVector2D uv;
    QVector4D metadata;
    QVector3D edgeDepth;
    QVector2D bevel;
};
static_assert(sizeof(Vertex) == 16 * sizeof(float));

const QSGGeometry::AttributeSet& attributes()
{
    static const QSGGeometry::Attribute list[] = {
        QSGGeometry::Attribute::create(0, 2, QSGGeometry::FloatType, true),
        QSGGeometry::Attribute::create(1, 3, QSGGeometry::FloatType),
        QSGGeometry::Attribute::create(2, 2, QSGGeometry::FloatType),
        QSGGeometry::Attribute::create(3, 4, QSGGeometry::FloatType),
        QSGGeometry::Attribute::create(4, 3, QSGGeometry::FloatType),
        QSGGeometry::Attribute::create(5, 2, QSGGeometry::FloatType)
    };
    static const QSGGeometry::AttributeSet set = {6, sizeof(Vertex), list};
    return set;
}

using Polygon = QVector<QVector2D>;

float cross(QVector2D a, QVector2D b)
{
    return a.x() * b.y() - a.y() * b.x();
}

Polygon clipToBisector(const Polygon& input, QVector2D normal, QVector2D midpoint)
{
    Polygon result;
    if (input.isEmpty()) return result;
    auto previous = input.constLast();
    auto d = QVector2D::dotProduct(previous - midpoint, normal);
    for (const auto& next : input) {
        const auto distance = QVector2D::dotProduct(next - midpoint, normal);
        if ((d <= 0) != (distance <= 0))
            result.append(previous + (next - previous) * (d / (d - distance)));
        if (distance <= 0) result.append(next);
        previous = next;
        d = distance;
    }
    return result;
}

Polygon chipEdges(const Polygon& cell)
{
    Polygon polygon;
    for (qsizetype i = 0; i < cell.size(); ++i) {
        const auto a = cell.at(i);
        const auto b = cell.at((i + 1) % cell.size());
        polygon.append(a);
        if ((std::abs(a.x()) == 0.5f && a.x() == b.x()) || (std::abs(a.y()) == 0.5f && a.y() == b.y())) continue;
        const bool reverse = a.x() > b.x() || (a.x() == b.x() && a.y() > b.y());
        const auto direction = reverse ? a - b : b - a;
        const float length = direction.length();
        if (length < .000001f) continue;
        const int divisions = std::clamp(qCeil(length / .04f), 1, 6);
        const auto normal = QVector2D(-direction.y(), direction.x()) / length;
        const auto key = (a + b) * 10000.f;
        const float seed = std::nearbyint(key.x()) * .173f + std::nearbyint(key.y()) * .317f;
        for (int j = 1; j < divisions; ++j) {
            const float t = float(j) / divisions;
            const float u = reverse ? 1.f - t : t;
            const float chip = std::sin(seed + u * 37.f) * std::sin(u * float(M_PI)) * qMin(.003f, length * .035f);
            polygon.append(a + (b - a) * t + normal * chip);
        }
    }
    return polygon;
}

QVector<Vertex> buildMesh()
{
    GlassRandom random;
    Polygon sites;
    for (int i = 0; i < 2000 && sites.size() < 66; ++i) {
        const float angle = random.next() * float(M_PI) * 2.f;
        const auto radius = std::pow(random.next(), .8f) * .78f;
        const auto point = QVector2D(std::cos(angle), std::sin(angle)) * radius;
        if (std::abs(point.x()) > .5f || std::abs(point.y()) > .5f) continue;
        const float spacing = .022f + radius * .14f;
        if (std::none_of(sites.cbegin(), sites.cend(), [&](QVector2D other) {
                return (point - other).lengthSquared() < spacing * spacing;
            })) sites.append(point);
    }

    QVector<Vertex> mesh;
    mesh.reserve(12000);
    for (const auto site : std::as_const(sites)) {
        Polygon cell{{-.5f,-.5f}, {.5f,-.5f}, {.5f,.5f}, {-.5f,.5f}};
        for (const auto other : std::as_const(sites))
            if (site != other) cell = clipToBisector(cell, other - site, (site + other) * .5f);
        if (cell.size() < 3) continue;
        const auto polygon = chipEdges(cell);
        QVector2D center;
        for (auto point : polygon) center += point;
        center /= float(polygon.size());
        float area = 0;
        for (qsizetype i = 0; i < polygon.size(); ++i)
            area += cross(polygon.at(i) - center, polygon.at((i + 1) % polygon.size()) - center) * .5f;
        const float radius = std::sqrt(qMax(0.f, area));
        const float thickness = .012f + .040f * std::clamp(radius / .14f, 0.f, 1.f);
        const QVector4D metadata(center, random.next(), radius);

        for (qsizetype i = 0; i < polygon.size(); ++i) {
            const auto a = polygon.at(i);
            const auto b = polygon.at((i + 1) % polygon.size());
            const auto edge = b - a;
            const auto length = edge.length();
            if (length < .000001f) continue;
            const auto toEdge = cross(edge, center - a) / length;
            const auto bevel = QVector2D(edge.y(), -edge.x()) / length;
            const auto vertex = [&](QVector2D point, float depth, QVector3D normal, float distance, float side) {
                mesh.append(Vertex{point - center, normal, point + QVector2D(.5f, .5f),
                                   metadata, {distance, side, depth}, bevel});
            };
            const QVector3D front(0, 0, 1), side(bevel, 0);
            vertex(center, 0, front, toEdge, 0);
            vertex(a, 0, front, 0, 0);
            vertex(b, 0, front, 0, 0);
            vertex(center, -thickness, -front, toEdge, 0);
            vertex(b, -thickness, -front, 0, 0);
            vertex(a, -thickness, -front, 0, 0);
            vertex(a, 0, side, 0, 1);
            vertex(a, -thickness, side, thickness, 1);
            vertex(b, 0, side, 0, 1);
            vertex(b, 0, side, 0, 1);
            vertex(a, -thickness, side, thickness, 1);
            vertex(b, -thickness, side, thickness, 1);
        }
    }
    return mesh;
}

class GlassShader final : public QSGMaterialShader
{
public:
    GlassShader()
    {
        setShaderFileName(VertexStage, QStringLiteral(":/src/preview/quick_scene/shaders/AlphaGlass.vert.qsb"));
        setShaderFileName(FragmentStage, QStringLiteral(":/src/preview/quick_scene/shaders/AlphaGlass.frag.qsb"));
    }
    bool updateUniformData(RenderState&, QSGMaterial*, QSGMaterial*) override;
};

class GlassMaterial final : public QSGMaterial
{
public:
    GlassMaterial()
    {
        setFlag(NoBatching);
        setFlag(RequiresFullMatrix);
    }
    QSGMaterialType* type() const override
    {
        static QSGMaterialType type;
        return &type;
    }
    QSGMaterialShader* createShader(QSGRendererInterface::RenderMode) const override { return new GlassShader; }
    int compare(const QSGMaterial* other) const override
    {
        return other == this ? 0 : std::less<const QSGMaterial*>{}(this, other) ? -1 : 1;
    }
    std::array<float, 8> parameters{};
};

bool GlassShader::updateUniformData(RenderState& state, QSGMaterial* value, QSGMaterial*)
{
    auto* material = static_cast<GlassMaterial*>(value);
    auto* data = state.uniformData();
    std::memcpy(data->data(), state.combinedMatrix().constData(), 64);
    std::memcpy(data->data() + 64, material->parameters.data(), 32);
    return true;
}

}  // namespace

PreviewAlphaGlass::PreviewAlphaGlass()
{
    static const auto mesh = buildMesh();
    auto* geometry = new QSGGeometry(attributes(), int(mesh.size()));
    geometry->setDrawingMode(QSGGeometry::DrawTriangles);
    geometry->setVertexDataPattern(QSGGeometry::StaticPattern);
    std::memcpy(geometry->vertexData(), mesh.constData(), mesh.size() * sizeof(Vertex));
    setGeometry(geometry);
    setFlag(OwnsGeometry);
    setMaterial(new GlassMaterial);
    setFlag(OwnsMaterial);
}

void PreviewAlphaGlass::setFrame(QSizeF size, float strength, float phase)
{
    auto* glass = static_cast<GlassMaterial*>(material());
    glass->parameters = {strength, phase, float(size.width() / size.height()), 0.f,
                         float(size.width()), float(size.height()), 0.f, 0.f};
    markDirty(DirtyMaterial);
}
