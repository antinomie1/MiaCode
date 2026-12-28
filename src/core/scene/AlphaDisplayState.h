#pragma once

#include "core/chart/alpha/AlphaSyntax.h"

#include <QColor>
#include <QMap>

namespace miacode::preview::scene {

struct PreviewFrameState;

struct AlphaCaption {
    alpha::Subtitle subtitle;
    double opacity = 1;
};

struct AlphaDisplayFrame {
    bool lineOverride = false;
    int style = -1; // -1 follows the selected MiaCode outline
    double lineOpacity = 1;
    double areaOpacity = 0;
    QColor lineColor = Qt::white;
    bool expanded = false;
    double expandDegrees = 0;
    double tapJudgeOpacity = 1;
    double touchJudgeOpacity = 1;
    double breakJudgeOpacity = 1;
    double slideJudgeOpacity = 1;
    double judgeInfoOpacity = 0;
    double comboInfoOpacity = 0;
    double centerOpacity = 0;
    QString centerMode;
    QMap<int, AlphaCaption> captions;
};

QMap<int, AlphaCaption> alphaCaptionsAt(const QVector<alpha::Event>& events, double second);

// SHOWCOMBOINFO also controls the existing MiaCode object statistics HUD.
double alphaObjectStatsOpacity(const PreviewFrameState& state);

// Apply to the current frame copy, never to persistent render preferences.
void applyAlphaDisplay(PreviewFrameState& state, bool includeCaptions = true);

}  // namespace miacode::preview::scene
