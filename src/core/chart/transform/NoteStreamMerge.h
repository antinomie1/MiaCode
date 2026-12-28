#pragma once

#include <QString>

namespace miacode::chart_transform {

enum class StreamMergeFailure {
    None,
    OutsideStream,
    InvalidSource,
    ShortMainStream,
    GridLimit,
    TooManySlots,
    TimingConflict,
};

// One UTF-16 replacement. The caller owns the editor's undo history.
struct StreamMergeResult {
    StreamMergeFailure failure = StreamMergeFailure::None;
    int start = 0;
    int end = 0;
    QString text;
};

bool selectionInNoteStream(const QString& text, int anchor, int position);
StreamMergeResult mergeNoteStream(const QString& text, int anchor, int position);

}  // namespace miacode::chart_transform
