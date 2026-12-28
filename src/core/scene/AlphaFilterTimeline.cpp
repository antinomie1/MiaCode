#include "core/scene/AlphaFilterTimeline.h"

#include <QtMath>
#include <algorithm>
#include <array>
#include <cmath>

namespace miacode::preview::scene {
namespace {

// Port of MajdataViewAlpha's ScreenEffectController.EffectTrack and
// MajdataCore.EffectEnvelope. FADE and FLASH share one signed channel.
enum Channel {
    Gaussian, Neon, Trail, Flash, Brightness, Saturation, Contrast, Rainbow, Vignette, Zoom,
    Glitch, TVNoise, Hue, Tint, Flip, Move, Rotate, Shake,
    Shatter, RadialBlur, Ripple, Pixelate, LensDistort, Split, Kaleidoscope, Bloom, Invert, Posterize,
    KaleidoscopeVisibility, ChannelCount
};

constexpr const char* names[] = {
    "GAUSSIAN", "NEON", "TRAIL", "FLASH", "BRIGHTNESS", "SATURATION", "CONTRAST", "RAINBOW", "VIGNETTE", "ZOOM",
    "GLITCH", "TVNOISE", "HUE", "TINT", "FLIP", "MOVE", "ROTATE", "SHAKE",
    "SHATTER", "RADIALBLUR", "RIPPLE", "PIXELATE", "LENSDISTORT", "SPLIT", "KALEIDOSCOPE", "BLOOM", "INVERT", "POSTERIZE"
};
static_assert(std::size(names) == KaleidoscopeVisibility);

float unit(float x)
{
    return std::clamp(x, 0.0f, 1.0f);
}

double seconds(const QString& text, double bpm)
{
    const auto colon = text.indexOf(u':');
    if (colon < 0) return text.toDouble();
    return 240.0 / bpm * text.mid(colon + 1).toDouble() / text.left(colon).toDouble();
}

struct Source {
    double start = 0;
    quint32 color = 0;
    bool gradient = true;
    float angle = 0;
    float frequency = 18;
    bool directional = false;
};

struct Value {
    float amount = 0;
    QPointF displacement;
};

struct Change {
    Source source;
    Value target;
    double time = 0;
    double duration = 0;
    double attack = 0;
    double hold = 0;
    double release = 0;
    bool stateful = false;
    bool enabled = false;
};

// Arguments have already been checked by the chart parser. Convert time
// signatures and angles once rather than splitting strings on the render path.
Change changeFor(const alpha::Event& event, Channel channel)
{
    const auto& args = event.arguments;
    Change change;
    change.time = change.source.start = event.second;
    const auto durationAt = [&](int i) { return seconds(args.value(i), event.bpm); };
    const bool instant = args.front().compare(u"Instant", Qt::CaseInsensitive) == 0;
    change.enabled = args.front().compare(u"True", Qt::CaseInsensitive) == 0;
    change.stateful = change.enabled || args.front().compare(u"False", Qt::CaseInsensitive) == 0;
    int end = int(args.size());
    if (channel == Vignette && end >= 3 && (args.back().isEmpty()
        || args.back().compare(u"True", Qt::CaseInsensitive) == 0
        || args.back().compare(u"False", Qt::CaseInsensitive) == 0)) {
        change.source.gradient = args.back().compare(u"False", Qt::CaseInsensitive) != 0;
        --end;
    }
    if (change.stateful && !change.enabled) {
        change.duration = end > 1 ? durationAt(1) : 0;
        return change;
    }
    if (instant) {
        change.hold = change.duration = durationAt(--end);
    } else if (!change.stateful) {
        change.attack = durationAt(0);
        change.hold = durationAt(1);
        change.release = durationAt(2);
        change.duration = change.attack + change.hold + change.release;
    }
    const bool envelope = !instant && !change.stateful;
    int index = envelope ? 3 : 1;
    if (channel == Move) {
        change.target.amount = 1;
        change.target.displacement = {args.value(index).toDouble(), args.value(index + 1).toDouble()};
        index += 2;
    } else if (channel == Flip) {
        change.target.amount = 1;
        change.source.angle = args.value(index++).toFloat();
    } else if (channel == Tint) {
        change.source.color = args.value(envelope ? 4 : 1).toUInt(nullptr, 16);
        change.target.amount = args.value(envelope ? 3 : 2).toFloat();
        index += 2;
    } else {
        change.target.amount = args.value(index++).toFloat();
        if (channel == Zoom) change.target.amount -= 1.f;
        if (event.name == u"FADE") change.target.amount = -std::abs(change.target.amount);
        if (channel == Shake) {
            const auto frequency = args.value(index++).toFloat();
            if (frequency > 0) change.source.frequency = frequency;
            if (index < end && !args.at(index).isEmpty()) {
                change.source.directional = true;
                change.source.angle = qDegreesToRadians(args.at(index).toFloat());
            }
            ++index;
        }
    }
    if (change.stateful && end > index) change.duration = durationAt(index);
    return change;
}

struct Segment {
    Change change;
    Value from;
    double lastEnd = 0;

    Value at(double second) const
    {
        const double elapsed = second - change.time;
        if (change.stateful) {
            const auto weight = change.duration > 0 ? unit(float(elapsed / change.duration)) : 1.f;
            return {from.amount + (change.target.amount - from.amount) * weight,
                    from.displacement + (change.target.displacement - from.displacement) * weight};
        }
        if (elapsed < 0 || elapsed > change.duration) return {};
        float weight = 1;
        if (elapsed < change.attack) {
            weight = float(elapsed / change.attack);
        } else if (elapsed > change.attack + change.hold) {
            weight = change.release > 0 ? 1.f - float((elapsed - change.attack - change.hold) / change.release) : 0;
        }
        return {change.target.amount * weight, change.target.displacement * weight};
    }
};

struct Sample {
    Value value;
    Source source;
};

struct Track {
    QVector<Segment> states;
    QVector<Segment> pulses;

    void append(Change change)
    {
        if (change.stateful) {
            Segment state;
            if (!states.isEmpty()) {
                const auto& previous = states.constLast();
                state.from = previous.at(change.time);
                if (!change.enabled) change.source = previous.change.source;
            }
            state.change = change;
            states.append(state);
        } else {
            const auto end = change.time + change.duration;
            pulses.append({change, {}, pulses.isEmpty() ? end : qMax(end, pulses.constLast().lastEnd)});
        }
    }

    Sample sample(double second) const
    {
        Sample out;
        const auto started = [second](const QVector<Segment>& values) {
            return std::upper_bound(values.cbegin(), values.cend(), second,
                [](double time, const Segment& item) { return time < item.change.time; });
        };
        // Earlier pulses win ties. lastEnd bounds the overlap search even
        // when a long pulse surrounds a short one.
        const auto last = started(pulses);
        const auto first = std::lower_bound(pulses.cbegin(), last, second,
            [](const Segment& item, double time) { return item.lastEnd < time; });
        for (auto it = first; it != last; ++it) {
            const auto value = it->at(second);
            if (std::abs(value.amount) > std::abs(out.value.amount)) out = {value, it->change.source};
        }
        const auto next = started(states);
        if (next != states.cbegin()) {
            const auto& state = *(next - 1);
            const auto value = state.at(second);
            if (std::abs(value.amount) > std::abs(out.value.amount)) out = {value, state.change.source};
            // EvaluateVector uses the current state whenever there is one.
            out.value.displacement = value.displacement;
        }
        return out;
    }

    bool upcoming(double second) const
    {
        for (const auto* list : {&states, &pulses}) {
            const auto it = std::lower_bound(list->cbegin(), list->cend(), second,
                [](const Segment& segment, double t) { return segment.change.time < t; });
            if (it != list->cend() && it->change.time - second <= 0.5) return true;
        }
        return false;
    }
};

// Improved Perlin noise at z = 0, with the permutation and output range of
// Mathf.PerlinNoise. No mutable RNG state is consumed when seeking.
float shakeNoise(float x, float y)
{
    static constexpr uchar p[] = {
        151,160,137,91,90,15,131,13,201,95,96,53,194,233,7,225,
        140,36,103,30,69,142,8,99,37,240,21,10,23,190,6,148,
        247,120,234,75,0,26,197,62,94,252,219,203,117,35,11,32,
        57,177,33,88,237,149,56,87,174,20,125,136,171,168,68,175,
        74,165,71,134,139,48,27,166,77,146,158,231,83,111,229,122,
        60,211,133,230,220,105,92,41,55,46,245,40,244,102,143,54,
        65,25,63,161,1,216,80,73,209,76,132,187,208,89,18,169,
        200,196,135,130,116,188,159,86,164,100,109,198,173,186,3,64,
        52,217,226,250,124,123,5,202,38,147,118,126,255,82,85,212,
        207,206,59,227,47,16,58,17,182,189,28,42,223,183,170,213,
        119,248,152,2,44,154,163,70,221,153,101,155,167,43,172,9,
        129,22,39,253,19,98,108,110,79,113,224,232,178,185,112,104,
        218,246,97,228,251,34,242,193,238,210,144,12,191,179,162,241,
        81,51,145,235,249,14,239,107,49,192,214,31,181,199,106,157,
        184,84,204,176,115,121,50,45,127,4,150,254,138,236,205,93,
        222,114,67,29,24,72,243,141,128,195,78,66,215,61,156,180
    };
    x = std::fmod(std::abs(x), 256.f);
    y = std::fmod(std::abs(y), 256.f);
    if (!std::isfinite(x) || !std::isfinite(y)) return 0.5f;
    const int ix = int(x), iy = int(y);
    x -= ix;
    y -= iy;
    const auto fade = [](float t) { return t*t*t * (t * (t*6 - 15) + 10); };
    const auto gradient = [&](int dx, int dy) {
        const int h = p[p[(p[(ix + dx) & 255] + iy + dy) & 255]] & 15;
        const float u = h < 8 ? x - dx : y - dy;
        const float v = h < 4 ? y - dy : h == 12 || h == 14 ? x - dx : 0;
        return ((h & 1) ? -u : u) + ((h & 2) ? -v : v);
    };
    const auto a = std::lerp(gradient(0, 0), gradient(1, 0), fade(x));
    const auto b = std::lerp(gradient(0, 1), gradient(1, 1), fade(x));
    return (std::lerp(a, b, fade(y)) + 0.69f) / 1.483f;
}

}  // namespace

struct AlphaFilterTimeline::Data {
    std::array<Track, ChannelCount> tracks;
};

bool AlphaFilterTimeline::sync(const QVector<alpha::Event>& events)
{
    if (events_.constData() == events.constData() && events_.size() == events.size()) return false;
    events_ = events;
    std::shared_ptr<Data> next;
    for (const auto& event : events) {
        if (event.kind != alpha::Kind::Filter || event.arguments.isEmpty()) continue;
        const auto name = event.name == u"FADE" ? QStringLiteral("FLASH") : event.name;
        const auto it = std::find_if(std::begin(names), std::end(names),
            [&](const char* key) { return name == QLatin1StringView(key); });
        if (it == std::end(names)) continue;
        if (!next) next = std::make_shared<Data>();
        const auto channel = Channel(it - std::begin(names));
        auto change = changeFor(event, channel);
        next->tracks[channel].append(change);
        if (channel == Kaleidoscope) {
            change.target.amount = !change.stateful || change.enabled ? 1.f : 0.f;
            next->tracks[KaleidoscopeVisibility].append(change);
        }
    }
    data_ = std::move(next);
    return true;
}

AlphaFilterFrame AlphaFilterTimeline::frameAt(double second) const
{
    AlphaFilterFrame frame;
    if (!data_) return frame;
    const auto get = [&](Channel c) { return data_->tracks[c].sample(second); };
    const auto amount = [&](Channel c) { return get(c).value.amount; };
    frame.second = second;
    frame.zoom = std::clamp(1.f + amount(Zoom), .1f, 8.f);
    frame.movement = get(Move).value.displacement;
    frame.rotation = amount(Rotate);
    const auto flip = get(Flip);
    frame.mirrored = flip.value.amount > .0001f;
    frame.mirrorAngle = flip.source.angle;
    frame.blur = amount(Gaussian);
    frame.neon = amount(Neon);
    frame.trail = unit(amount(Trail));
    frame.seedTrail = data_->tracks[Trail].upcoming(second);
    frame.bloom = std::clamp(amount(Bloom), 0.f, 4.f);
    frame.brightness = amount(Brightness);
    frame.saturation = unit(amount(Saturation));
    frame.contrast = amount(Contrast);
    frame.rainbow = unit(amount(Rainbow));
    frame.glitch = unit(amount(Glitch));
    frame.tvNoise = unit(amount(TVNoise));
    const auto shake = get(Shake);
    if (std::abs(shake.value.amount) > .0001f) {
        const auto phase = float(second) * shake.source.frequency;
        const float displacement = (shakeNoise(phase, .37f) - .5f) * shake.value.amount * .1f;
        if (shake.source.directional) {
            frame.shake = {std::cos(shake.source.angle) * displacement, std::sin(shake.source.angle) * displacement};
        } else {
            frame.shake = {displacement, (shakeNoise(.71f, phase) - .5f) * shake.value.amount * .1f};
        }
    }
    frame.lensDistort = std::clamp(amount(LensDistort), -1.f, 1.f);
    const auto ripple = get(Ripple);
    frame.ripple = unit(ripple.value.amount);
    frame.ripplePhase = float(second - ripple.source.start);
    frame.radialBlur = unit(amount(RadialBlur));
    frame.split = unit(amount(Split));
    frame.pixelate = unit(amount(Pixelate));
    frame.kaleidoscope = unit(amount(KaleidoscopeVisibility));
    frame.kaleidoscopeAngle = qDegreesToRadians(amount(Kaleidoscope));
    const auto shatter = get(Shatter);
    frame.shatter = unit(shatter.value.amount);
    frame.shatterPhase = float(second - shatter.source.start);
    frame.invert = unit(amount(Invert));
    frame.posterize = unit(amount(Posterize));
    const auto vignette = get(Vignette);
    frame.vignette = unit(vignette.value.amount);
    frame.gradient = vignette.source.gradient;
    frame.hue = qDegreesToRadians(amount(Hue));
    frame.flash = std::clamp(amount(Flash), -1.f, 1.f);
    const auto tint = get(Tint);
    frame.tintAmount = unit(tint.value.amount);
    frame.tintColor = tint.source.color;
    frame.composite = frame.seedTrail || frame.zoom != 1.f || frame.blur > .001f || frame.neon > .001f
        || frame.trail > .001f || frame.bloom > .0001f || frame.brightness > .001f || frame.saturation > .001f
        || frame.contrast > .001f || frame.rainbow > .001f || frame.glitch > .001f || frame.tvNoise > .001f
        || !frame.shake.isNull() || std::abs(frame.lensDistort) > .0001f || frame.ripple > .0001f
        || frame.radialBlur > .0001f || frame.split > .0001f || frame.pixelate > .0001f
        || frame.kaleidoscope > .0001f || frame.shatter > .0001f || frame.invert > .0001f
        || frame.posterize > .0001f || frame.vignette > .001f || std::abs(frame.hue) > .0001f
        || std::abs(frame.flash) > .001f || frame.tintAmount > .001f;
    return frame;
}

}  // namespace miacode::preview::scene
