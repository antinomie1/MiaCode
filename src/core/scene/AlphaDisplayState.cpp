#include "core/scene/AlphaDisplayState.h"
#include "core/scene/PreviewFrameState.h"

#include <QTextBoundaryFinder>
#include <algorithm>
#include <cmath>
#include <utility>

namespace miacode::preview::scene {
namespace {

using alpha::Event;
using alpha::Kind;
using Mode = miacode::preview_gameplay::CenterDisplayMode;

double fraction(double elapsed, double duration)
{
    return duration <= 0 ? 1.0 : std::clamp(elapsed / duration, 0.0, 1.0);
}

// MajdataViewAlpha DisplayTrack interpolates the interrupted transition at
// the new command's time, not at the previous displayed frame.
struct Track {
    explicit Track(double value) : initial(value), from(value), target(value) {}

    double at(double time) const
    {
        return std::lerp(from, target, fraction(time - start, duration));
    }
    void set(const Event& event, double value)
    {
        from = at(event.second);
        target = event.reset ? initial : value;
        start = event.second;
        duration = event.curve.duration;
    }

    double initial, from, target;
    double start = 0, duration = 0;
};

QString nativeMode(Mode mode)
{
    switch (mode) {
    case Mode::Combo: return QStringLiteral("COMBO");
    case Mode::AchievementFinalePlus: return QStringLiteral("ACC");
    case Mode::AchievementDxPlus: return QStringLiteral("DXACC");
    case Mode::AchievementDxMinus100: return QStringLiteral("DXACCDOWN");
    case Mode::AchievementDxMinus101: return QStringLiteral("DXACC101");
    case Mode::DxScorePlus: return QStringLiteral("DXSCORE");
    case Mode::DxScoreMinus: return QStringLiteral("DXMAX");
    default: return {};
    }
}

QString typewriter(const QString& text, double progress)
{
    if (progress >= 1) return text;
    if (progress <= 0) return {};
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
    QVector<qsizetype> ends;
    while (finder.toNextBoundary() >= 0) ends.append(finder.position());
    if (ends.isEmpty()) return {};
    const auto count = qsizetype(std::ceil(progress * ends.size()));
    return text.left(ends.at(count - 1));
}

}  // namespace

QMap<int, AlphaCaption> alphaCaptionsAt(const QVector<Event>& events, double now)
{
    QMap<int, const Event*> captions;
    for (const auto& e : events) {
        if (e.second > now) break;
        if (e.kind == Kind::Text) captions.insert(e.subtitle.index, &e);
    }
    QMap<int, AlphaCaption> result;
    for (const auto* event : std::as_const(captions)) {
        const auto& sub = event->subtitle;
        const double elapsed = now - event->second;
        if (sub.text.isEmpty() || (sub.duration >= 0 && elapsed > sub.duration)) continue;
        const double t = fraction(elapsed, sub.transition);
        AlphaCaption caption{sub, sub.typewriter ? 1.0 : t};
        if (sub.typewriter) caption.subtitle.text = typewriter(sub.text, t);
        result.insert(sub.index, caption);
    }
    return result;
}

double alphaObjectStatsOpacity(const PreviewFrameState& state)
{
    Track visibility(1);
    for (const auto& event : state.alphaEvents) {
        if (event.second > state.playheadSeconds) break;
        if (event.kind == Kind::Toggle && event.name == u"SHOWCOMBOINFO")
            visibility.set(event, event.curve.to.x);
    }
    return visibility.at(state.playheadSeconds);
}

void applyAlphaDisplay(PreviewFrameState& state, bool includeCaptions)
{
    const double now = state.playheadSeconds;
    const auto& events = std::as_const(state.alphaEvents);
    const auto first = std::find_if(events.begin(), events.end(), [now](const Event& e) {
        return e.second <= now && e.kind >= Kind::Text && e.kind <= Kind::Combo;
    });
    if (first == events.end()) return;

    auto frame = std::make_shared<AlphaDisplayFrame>();
    Track outer(state.render.backgroundBrightnessOuter);
    Track inner(state.render.backgroundBrightnessInner);
    Track line(1), area(0), red(1), green(1), blue(1), alpha(1);
    Track judgeInfo(0), comboInfo(0);
    auto& judge = state.muriRenderOptions;
    // SHOWJUDGETEXT covers both note labels and the Slide / WiFi "Just"
    // result. MiaCode has independent switches, so an interrupted fade or
    // Default should preserve each label's own initial visibility.
    Track initiallyOn(1), initiallyOff(0);
    const auto defaultCenter = nativeMode(state.render.centerDisplayMode);
    Track center(defaultCenter.isEmpty() ? 0 : 1);
    QString activeCenter = defaultCenter;
    const Event* comboCommand = nullptr;
    const Event* judgeCommand = nullptr;
    for (auto it = first; it != events.end() && it->second <= now; ++it) {
        const auto& e = *it;
        const auto value = e.curve.to.x;
        switch (e.kind) {
        case Kind::Outer: outer.set(e, 1 - value); break;
        case Kind::Inner: inner.set(e, 1 - value); break;
        case Kind::JudgeLine:
            frame->lineOverride = true;
            if (e.reset) frame->style = -1;
            else if (value != 0) frame->style = value == 2 || value == 3 ? int(value) : 1;
            line.set(e, value == 0 ? 0 : 1);
            area.set(e, value == 2 ? 1 : 0);
            break;
        case Kind::JLine: {
            frame->lineOverride = true;
            const auto rgba = quint32(value);
            red.set(e, (rgba >> 24) / 255.);
            green.set(e, ((rgba >> 16) & 255) / 255.);
            blue.set(e, ((rgba >> 8) & 255) / 255.);
            alpha.set(e, (rgba & 255) / 255.);
            break;
        }
        case Kind::Expand:
            frame->lineOverride = true;
            frame->expanded = value != 0;
            frame->expandDegrees = 22.5 * value * fraction(now - e.second, e.curve.duration);
            break;
        case Kind::Toggle:
            if (e.name == u"SHOWJUDGEINFO") judgeInfo.set(e, value);
            else if (e.name == u"SHOWCOMBOINFO") comboInfo.set(e, value);
            else if (e.name == u"SHOWJUDGETEXT") {
                initiallyOn.set(e, value);
                initiallyOff.set(e, value);
                judgeCommand = &e;
            }
            break;
        case Kind::Combo: {
            const auto mode = e.reset ? defaultCenter : e.arguments.value(0).toUpper();
            const bool visible = !mode.isEmpty() && mode != u"NONE" && mode != u"OFF";
            center.set(e, visible ? 1 : 0);
            if (visible) activeCenter = mode;
            comboCommand = &e;
            break;
        }
        default: break;
        }
    }

    state.render.backgroundBrightnessOuter = outer.at(now);
    state.render.backgroundBrightnessInner = inner.at(now);
    frame->lineOpacity = line.at(now);
    frame->lineColor = QColor::fromRgbF(red.at(now), green.at(now), blue.at(now), alpha.at(now));
    if (frame->style == 2) frame->areaOpacity = std::min(area.at(now), frame->lineOpacity);
    frame->judgeInfoOpacity = judgeInfo.at(now);
    frame->comboInfoOpacity = comboInfo.at(now);
    if (judgeCommand && (!judgeCommand->reset || now < judgeCommand->second + judgeCommand->curve.duration)) {
        const auto opacity = [&](bool& enabled) {
            if (judge.renderMode == RenderMode::MaimuriDxStyle) return initiallyOn.at(now);
            const auto amount = (enabled ? initiallyOn : initiallyOff).at(now);
            enabled = amount > .001;
            return amount;
        };
        frame->tapJudgeOpacity = opacity(judge.showChartReviewTapJudgeOverlay);
        frame->touchJudgeOpacity = opacity(judge.showChartReviewTouchJudgeOverlay);
        frame->breakJudgeOpacity = opacity(judge.showChartReviewBreakJudgeOverlay);
        frame->slideJudgeOpacity = opacity(judge.showChartReviewSlideJudgeOverlay);
    }
    if (comboCommand && (!comboCommand->reset || now < comboCommand->second + comboCommand->curve.duration)) {
        state.render.centerDisplayMode = Mode::Off;
        frame->centerMode = activeCenter;
        frame->centerOpacity = center.at(now);
    }

    if (includeCaptions) frame->captions = alphaCaptionsAt(events, now);
    state.alphaDisplay = std::move(frame);
}

}  // namespace miacode::preview::scene
